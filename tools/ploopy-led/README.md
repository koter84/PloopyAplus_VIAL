# ploopy-led

Controls the A+ LEDs from your Linux computer over raw HID. You need the Vial
firmware from this repository; Ploopy's stock firmware ignores these commands.
It runs on plain Python 3 with no extra packages.

```sh
ploopy-led color blue                    # color of the active base layer, saved
ploopy-led color '#ff8800' --slot control
ploopy-led override red                  # status light: red until 'override off'
ploopy-led override off
ploopy-led blink yellow -n 3             # blink 3x, then back to normal
ploopy-led blink red -n 0                # blink until you use the A+ (or 'ploopy-led stop')
ploopy-led blink '#00ffff' -n 5 --on 100 --off 400
ploopy-led click color                  # other color while clicking
ploopy-led color white --slot click      # ...this color
ploopy-led click only                    # dark, lit only while clicking
ploopy-led click bright                  # same color, full brightness while clicking
ploopy-led click off
ploopy-led move on                       # lit while the ball moves (off: 'move off')
ploopy-led color cyan --slot move        # ...in this color
ploopy-led brightness 50                 # brightness in percent, saved
ploopy-led timeout 30                    # LEDs dark after 30 idle minutes (0 = never)
ploopy-led off | on                      # what the screen lock does
ploopy-led status
ploopy-led version                       # firmware commit and date
ploopy-led bootloader                    # restart the A+ into flash mode
ploopy-led reboot                        # leave flash mode, back to a mouse
```

Colors can be a name (`red`, `orange`, `yellow`, `green`, `cyan`, `blue`,
`purple`, `magenta`, `pink`, `white` …), `#rrggbb`, or `hue,sat` on QMK's
0–255 scale. Brightness is one setting for all colors: `ploopy-led brightness`, Vial,
or the brightness button on the control layer.

| Command | Saved | When the LEDs are dark (idle, off key, locked) |
|---|---|---|
| `color` | yes, like Vial's color picker | stays dark |
| `override` | no, gone after a replug | stays dark |
| `blink` | no | **blinks anyway**, so you see the notification |

`timeout` sets after how many minutes without use the LEDs go dark (default
10, 0 = never). Saved; without a number it shows the current setting.

`--slot` picks which color `color` changes: `right`, `left`, `control`,
`gesture`, `click`, `drag` (while drag scrolling), `move` (while the ball
moves, with `move on`), or `current` (the active base layer, the default).

`click` sets what the LEDs do while a button is held (at least 150 ms, so a
quick click shows). It is saved. For `bright` to make a difference, set the normal brightness below
100%.

`move on` shows the move color (default orange) only while the ball
moves; it goes out as soon as the ball stops. In `click only` mode that lights the otherwise dark
LEDs; in the other modes it replaces the layer color while moving. Clicking,
drag scroll and the gesture key still show their own colors. Saved; off by
default.

`bootloader` restarts the A+ into flash mode, the same as holding the
bottom-left button while plugging it in: the `RPI-RP2` drive appears and you
copy a `.uf2` onto it. Don't unplug the A+ while that copy runs.

`reboot` leaves flash mode without copying anything, the same as a replug.
It talks to the RP2040's boot ROM (like `picotool reboot`), which Linux only
lets root do. To use it without sudo, install the udev rule once:

```sh
sudo install -m644 70-rp2040-bootloader.rules /etc/udev/rules.d/
sudo udevadm control --reload
```

## Examples

A notification when a long command finishes:

```sh
make; ploopy-led blink green -n 3
```

A "busy" light during meetings:

```sh
ploopy-led override red     # and afterwards: ploopy-led override off
```

## LEDs off while the screen is locked

`ploopy-led watch-lock` checks systemd-logind's `LockedHint`, which GNOME, KDE
Plasma and most other desktops set when the screen locks. It turns the LEDs
off on lock and back on on unlock. To run it in the background:

```sh
install -Dm755 ploopy-led.py ~/.local/bin/ploopy-led
install -Dm644 ploopy-led-lock.service ~/.config/systemd/user/ploopy-led-lock.service
systemctl --user daemon-reload
systemctl --user enable --now ploopy-led-lock.service
```

If the tool stops while the screen is locked, `ploopy-led on`, the **LED
On/Off** key or a replug brings the LEDs back.

## Permissions

The tool writes to `/dev/hidrawN`, just like Vial in the browser. If Vial
works, this works too. If you get "Permission denied", add the udev rule from
[Vial's Linux instructions](https://get.vial.today/manual/linux-udev.html).
