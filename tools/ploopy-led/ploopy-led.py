#!/usr/bin/env python3
"""Control the Ploopy A+ LEDs from your computer (Linux).

Talks to the A+ over its raw HID interface, so it needs the Vial firmware from
this repository (the stock firmware ignores these commands). No dependencies
beyond Python 3 (and loginctl for watch-lock). The hidraw device must be
writable by you, which it already is if Vial works in your browser.

Colors: a name (red, orange, yellow, green, cyan, blue, purple, magenta,
pink, white, ...), #rrggbb, or hue,sat on QMK's 0-255 scale (e.g. 170,255).
Brightness is one setting for all colors (see 'brightness').

Examples:
  ploopy-led color blue                  right-handed layer color, saved
  ploopy-led color '#ff8800' --slot control
  ploopy-led override red                status light: red until 'override off'
  ploopy-led override off
  ploopy-led blink yellow -n 3           blink 3 times, then back to normal
  ploopy-led blink red -n 0              blink until the A+ is used (or 'stop')
  ploopy-led stop
  ploopy-led click color                other color while clicking (see --slot click)
  ploopy-led click only                  LEDs only light up while clicking
  ploopy-led click bright                same color, full brightness while clicking
  ploopy-led click off
  ploopy-led brightness 50               brightness in percent (saved)
  ploopy-led timeout 10                  LEDs dark after 10 idle minutes (0 = never)
  ploopy-led off | on                    same as the screen lock does
  ploopy-led status
  ploopy-led version                     firmware build date and git commit
  ploopy-led bootloader                  restart the A+ into flash mode
  ploopy-led flash [file.uf2]            flash firmware (default: this repo's build)
  ploopy-led watch-lock                  LEDs off while the session is locked
"""

import argparse
import colorsys
import glob
import os
import select
import shutil
import struct
import subprocess
import sys
import time

VENDOR_ID = 0x5043
PRODUCT_ID = 0x81DB
RAW_USAGE_PAGE = bytes([0x06, 0x60, 0xFF])  # Usage Page (0xFF60), QMK raw HID.
REPORT_SIZE = 32

CMD = 0x50
SUB_LOCK = 0x01
SUB_GET = 0x02
SUB_COLOR = 0x03
SUB_OVERRIDE = 0x04
SUB_BLINK = 0x05
SUB_BLINK_STOP = 0x06
SUB_CLICK = 0x07
SUB_TIMEOUT = 0x08
SUB_VERSION = 0x09
SUB_BOOTLOADER = 0x0A

# Vial's own lighting commands (the same ones its Lighting tab sends).
LIGHTING_SET = 0x07
LIGHTING_GET = 0x08
RGBLIGHT_BRIGHTNESS = 0x80

CLICK_MODES = {"off": 0, "color": 1, "only": 2, "bright": 3}
CLICK_NAMES = ["off", "color", "only", "bright"]

SLOTS = {"left": 0, "right": 1, "control": 2, "gesture": 3, "click": 4, "drag": 5, "current": 0xFF}

# Hue/saturation on QMK's 0-255 scale (as QMK's HSV_* colors).
COLORS = {
    "red": (0, 255), "coral": (11, 176), "orange": (21, 255), "gold": (36, 255),
    "yellow": (43, 255), "chartreuse": (64, 255), "green": (85, 255),
    "springgreen": (106, 255), "turquoise": (123, 90), "teal": (128, 255),
    "cyan": (128, 255), "azure": (132, 102), "blue": (170, 255),
    "purple": (191, 255), "magenta": (213, 255), "pink": (234, 128),
    "white": (0, 0),
}

POLL_SECONDS = 1.0


class Unsupported(Exception):
    pass


def parse_color(text):
    t = text.strip().lower()
    if t in COLORS:
        return COLORS[t]
    if t.startswith("#") and len(t) == 7:
        r, g, b = (int(t[i:i + 2], 16) / 255 for i in (1, 3, 5))
        h, s, _ = colorsys.rgb_to_hsv(r, g, b)
        return round(h * 255) % 256, round(s * 255)
    if "," in t:
        h, s = (int(x) for x in t.split(",", 1))
        if 0 <= h <= 255 and 0 <= s <= 255:
            return h, s
    raise argparse.ArgumentTypeError(
        f"unknown color '{text}': use a name ({', '.join(sorted(COLORS))}), "
        "#rrggbb or hue,sat (0-255)")


def find_raw_hid():
    """Paths of the A+'s raw HID interfaces (/dev/hidrawN)."""
    found = []
    hid_id = "HID_ID=0003:%08X:%08X" % (VENDOR_ID, PRODUCT_ID)
    for sysdir in sorted(glob.glob("/sys/class/hidraw/hidraw*")):
        try:
            with open(os.path.join(sysdir, "device/uevent")) as f:
                uevent = f.read()
            with open(os.path.join(sysdir, "device/report_descriptor"), "rb") as f:
                descriptor = f.read()
        except OSError:
            continue
        if hid_id in uevent.upper() and descriptor.startswith(RAW_USAGE_PAGE):
            found.append("/dev/" + os.path.basename(sysdir))
    return found


def transfer(path, payload):
    """Send one raw HID report and return the reply.

    Raises OSError on I/O problems and Unsupported if the firmware doesn't
    know the command."""
    report = bytes(payload) + bytes(REPORT_SIZE - len(payload))
    fd = os.open(path, os.O_RDWR)
    try:
        os.write(fd, b"\x00" + report)  # Report ID 0: QMK doesn't number its reports.
        deadline = time.monotonic() + 1.0
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([fd], [], [], remaining)[0]:
                raise OSError(f"{path}: no reply")
            reply = os.read(fd, REPORT_SIZE)
            if reply[:1] == b"\xff":
                raise Unsupported(f"{path}: the A+ doesn't know this command; "
                                  "flash the Vial firmware from this repository")
            if reply[:2] == report[:2]:
                return reply
    finally:
        os.close(fd)


def send_all(payload):
    devices = find_raw_hid()
    if not devices:
        print("No Ploopy A+ found.", file=sys.stderr)
        return 1
    status = 0
    for path in devices:
        try:
            transfer(path, payload)
        except (OSError, Unsupported) as e:
            print(e, file=sys.stderr)
            status = 1
    return status


def session_locked():
    """True/False for the graphical session's LockedHint, None if unknown."""
    try:
        user = os.environ.get("USER") or os.getlogin()
        session = subprocess.run(
            ["loginctl", "show-user", user, "-p", "Display", "--value"],
            capture_output=True, text=True, timeout=5).stdout.strip()
        if not session:
            return None
        hint = subprocess.run(
            ["loginctl", "show-session", session, "-p", "LockedHint", "--value"],
            capture_output=True, text=True, timeout=5).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return None
    return {"yes": True, "no": False}.get(hint)


def watch_lock():
    sent = {}  # hidraw path -> lock state last sent to it
    while True:
        locked = session_locked()
        devices = find_raw_hid()
        sent = {p: s for p, s in sent.items() if p in devices}
        if locked is not None:
            for path in devices:
                if sent.get(path) == locked:
                    continue
                try:
                    transfer(path, [CMD, SUB_LOCK, int(locked)])
                except (OSError, Unsupported) as e:
                    print(e, file=sys.stderr, flush=True)
                    continue
                sent[path] = locked
                print(f"{path}: LEDs {'off (locked)' if locked else 'on (unlocked)'}", flush=True)
        time.sleep(POLL_SECONDS)


def status():
    devices = find_raw_hid()
    if not devices:
        print("No Ploopy A+ found.", file=sys.stderr)
        return 1
    for path in devices:
        try:
            r = transfer(path, [CMD, SUB_GET])
        except (OSError, Unsupported) as e:
            print(e)
            continue
        yn = lambda b: "yes" if b else "no"
        try:
            pct = f"{round(transfer(path, [LIGHTING_GET, RGBLIGHT_BRIGHTNESS])[2] * 100 / 255)}%"
        except (OSError, Unsupported):
            pct = "?"
        print(f"{path}: LEDs {'dark' if r[3] else 'lit'}, brightness {pct}, lock-off {yn(r[2])}, "
              f"override {yn(r[4])}, blinking {yn(r[5])}, "
              f"click {CLICK_NAMES[r[6]] if r[6] < len(CLICK_NAMES) else r[6]}, "
              f"timeout {f'{r[7]} min' if r[7] else 'never'}")
    return 0


def version():
    devices = find_raw_hid()
    if not devices:
        print("No Ploopy A+ found.", file=sys.stderr)
        return 1
    status = 0
    for path in devices:
        try:
            r = transfer(path, [CMD, SUB_VERSION])
        except Unsupported:
            print(f"{path}: older firmware without a version number")
            continue
        except OSError as e:
            print(e, file=sys.stderr)
            status = 1
            continue
        date = int.from_bytes(r[2:6], "big")
        git = r[6:32].split(b"\0", 1)[0].decode("ascii", "replace")
        d = str(date)
        built = f"{d[:4]}-{d[4:6]}-{d[6:]}" if len(d) == 8 else "unknown date"
        print(f"{path}: commit {git} ({built})")
    return status


UF2_MAGIC = (0x0A324655, 0x9E5D5157, 0x0AB16F30)
RP2040_FAMILY = 0xE48BFF56
DEFAULT_UF2 = os.path.join(os.path.dirname(os.path.realpath(__file__)),
                           "..", "..", "firmwares", "aplus_vial.uf2")


def check_uf2(path):
    """Raise ValueError unless path is a complete RP2040 UF2 file."""
    with open(path, "rb") as f:
        data = f.read()
    if not data or len(data) % 512:
        raise ValueError(f"{path}: not a UF2 file")
    blocks = len(data) // 512
    for i in range(blocks):
        b = data[i * 512:(i + 1) * 512]
        m0, m1, flags, addr, size, bno, nb, family = struct.unpack("<8I", b[:32])
        if (m0, m1, struct.unpack("<I", b[508:])[0]) != UF2_MAGIC or bno != i or nb != blocks:
            raise ValueError(f"{path}: damaged UF2 file (block {i})")
        if flags & 0x2000 and family != RP2040_FAMILY:
            raise ValueError(f"{path}: not RP2040 firmware")
    return blocks


def find_bootloader_drive():
    """Mount point of the RP2040 bootloader drive (RPI-RP2), or None."""
    try:
        out = subprocess.run(["findmnt", "-nro", "TARGET", "-S", "LABEL=RPI-RP2"],
                             capture_output=True, text=True, timeout=5).stdout.split("\n")[0]
    except (OSError, subprocess.SubprocessError):
        out = ""
    candidates = [out] if out else []
    user = os.environ.get("USER", "")
    candidates += [f"/run/media/{user}/RPI-RP2", f"/media/{user}/RPI-RP2"]
    for c in candidates:
        if c and os.path.isfile(os.path.join(c, "INFO_UF2.TXT")):
            return c
    return None


def bootloader():
    """Ask every A+ to restart into its bootloader. Returns how many did."""
    done = 0
    for path in find_raw_hid():
        try:
            transfer(path, [CMD, SUB_BOOTLOADER, *b"BOOT"])
            done += 1
        except Unsupported:
            print(f"{path}: this firmware can't do that yet; unplug the A+, hold the "
                  "bottom-left button and plug it back in", file=sys.stderr)
        except OSError as e:
            print(e, file=sys.stderr)
    return done


def flash(uf2):
    try:
        blocks = check_uf2(uf2)
    except (OSError, ValueError) as e:
        print(e, file=sys.stderr)
        return 1
    drive = find_bootloader_drive()
    if not drive:
        if find_raw_hid():
            if not bootloader():
                return 1
            print("A+ restarting into flash mode ...", flush=True)
        else:
            print("Waiting for the A+ in flash mode: unplug it, hold the bottom-left "
                  "button and plug it back in ...", flush=True)
        deadline = time.monotonic() + 60
        while not drive and time.monotonic() < deadline:
            time.sleep(0.5)
            drive = find_bootloader_drive()
        if not drive:
            print("No RPI-RP2 drive appeared. Is it mounted? (GNOME/KDE do that "
                  "automatically; otherwise mount it yourself and run this again.)",
                  file=sys.stderr)
            return 1
        time.sleep(1)  # Let the mount settle.
    print(f"Flashing {os.path.basename(uf2)} ({blocks} blocks) to {drive}; "
          "don't unplug the A+ ...", flush=True)
    target = os.path.join(drive, os.path.basename(uf2))
    with open(uf2, "rb") as src, open(target, "wb") as dst:
        shutil.copyfileobj(src, dst)
        dst.flush()
        try:
            os.fsync(dst.fileno())
        except OSError:
            pass  # The drive vanishes as soon as the A+ restarts.
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        time.sleep(1)
        if find_raw_hid():
            time.sleep(1)
            return version()
    print("The A+ didn't come back within 30 s. If it stays dark, flash again "
          "(see the README for recovery).", file=sys.stderr)
    return 1


def ms_arg(text):
    ms = int(text)
    if not 10 <= ms <= 2550:
        raise argparse.ArgumentTypeError("must be 10-2550 ms")
    return ms


def main():
    p = argparse.ArgumentParser(prog="ploopy-led", description=__doc__.split("\n")[0],
                                epilog=__doc__.split("Examples:", 1)[1],
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True, metavar="command")

    c = sub.add_parser("color", help="set a layer color (saved)")
    c.add_argument("color", type=parse_color)
    c.add_argument("--slot", choices=SLOTS, default="current",
                   help="which layer color; default: the active base layer")

    o = sub.add_parser("override", help="show one color until 'override off' (not saved)")
    o.add_argument("color", help="a color, or 'off'")

    b = sub.add_parser("blink", help="blink a color, e.g. for a notification")
    b.add_argument("color", type=parse_color)
    b.add_argument("-n", "--count", type=int, default=3,
                   help="number of blinks, 1-255; 0 = until the A+ is used (default 3)")
    b.add_argument("--on", type=ms_arg, default=250, metavar="MS", help="lit time (default 250)")
    b.add_argument("--off", type=ms_arg, default=250, metavar="MS", help="dark time (default 250)")

    sub.add_parser("stop", help="stop blinking")
    k = sub.add_parser("click", help="what the LEDs do on a click (saved)")
    k.add_argument("mode", choices=["off", "color", "only", "bright"],
                   help="off; color: click color while clicking; only: dark except "
                        "while clicking; bright: full brightness while clicking")
    br = sub.add_parser("brightness", help="LED brightness in percent (saved)")
    br.add_argument("percent", type=int, nargs="?",
                    help="0-100; leave out to show the current brightness")
    t = sub.add_parser("timeout", help="LEDs dark after this many idle minutes (saved)")
    t.add_argument("minutes", type=int, nargs="?",
                   help="0-255, 0 = never; leave out to show the current timeout")
    sub.add_parser("off", help="LEDs off, as when the screen is locked (not saved)")
    sub.add_parser("on", help="undo 'off'")
    sub.add_parser("status", help="show the LED state")
    sub.add_parser("version", help="show the firmware version")
    sub.add_parser("bootloader", help="restart the A+ into flash mode (RPI-RP2 drive)")
    f = sub.add_parser("flash", help="flash a firmware .uf2 file")
    f.add_argument("uf2", nargs="?", default=os.path.normpath(DEFAULT_UF2),
                   help="default: firmwares/aplus_vial.uf2 in this repository")
    sub.add_parser("watch-lock", help="LEDs off while the session is locked (runs until stopped)")

    a = p.parse_args()

    if a.cmd == "color":
        return send_all([CMD, SUB_COLOR, SLOTS[a.slot], *a.color])
    if a.cmd == "override":
        if a.color.lower() == "off":
            return send_all([CMD, SUB_OVERRIDE, 0, 0, 0])
        try:
            h, s = parse_color(a.color)
        except argparse.ArgumentTypeError as e:
            p.error(str(e))
        return send_all([CMD, SUB_OVERRIDE, 1, h, s])
    if a.cmd == "blink":
        if not 0 <= a.count <= 255:
            p.error("--count must be 0-255")
        return send_all([CMD, SUB_BLINK, *a.color, a.count, a.on // 10, a.off // 10])
    if a.cmd == "click":
        return send_all([CMD, SUB_CLICK, CLICK_MODES[a.mode]])
    if a.cmd == "brightness":
        if a.percent is None:
            return status()
        if not 0 <= a.percent <= 100:
            p.error("percent must be 0-100")
        return send_all([LIGHTING_SET, RGBLIGHT_BRIGHTNESS, round(a.percent * 255 / 100)])
    if a.cmd == "timeout":
        if a.minutes is None:
            return status()
        if not 0 <= a.minutes <= 255:
            p.error("minutes must be 0-255")
        return send_all([CMD, SUB_TIMEOUT, 1, a.minutes])
    if a.cmd == "stop":
        return send_all([CMD, SUB_BLINK_STOP])
    if a.cmd in ("off", "on"):
        return send_all([CMD, SUB_LOCK, int(a.cmd == "off")])
    if a.cmd == "version":
        return version()
    if a.cmd == "bootloader":
        return 0 if bootloader() else 1
    if a.cmd == "flash":
        return flash(a.uf2)
    if a.cmd == "status":
        return status()
    if a.cmd == "watch-lock":
        watch_lock()
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(0)
