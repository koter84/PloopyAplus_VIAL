# ploopy-led

Controls the A+ LEDs from your Linux computer over raw HID. You need the Vial
firmware from this repository; Ploopy's stock firmware ignores these commands.
It runs on plain Python 3 with no extra packages.

```sh
ploopy-led color blue                    # colour of the active base layer, saved
ploopy-led color '#ff8800' --slot control
ploopy-led override red                  # status light: red until 'override off'
ploopy-led override off
ploopy-led blink yellow -n 3             # blink 3x, then back to normal
ploopy-led blink red -n 0                # blink until you use the A+ (or 'ploopy-led stop')
ploopy-led blink '#00ffff' -n 5 --on 100 --off 400
ploopy-led off | on                      # what the screen lock does
ploopy-led status
```

Colours can be a name (`red`, `orange`, `yellow`, `green`, `cyan`, `blue`,
`purple`, `magenta`, `pink`, `white` …), `#rrggbb`, or `hue,sat` on QMK's
0–255 scale. Brightness always comes from the A+'s own brightness setting
(Vial, or the brightness button on the control layer).

| Command | Saved | When the LEDs are dark (idle, off key, locked) |
|---|---|---|
| `color` | yes, like Vial's colour picker | stays dark |
| `override` | no, gone after a replug | stays dark |
| `blink` | no | **blinks anyway**, so you see the notification |

`--slot` picks which colour `color` changes: `right`, `left`, `control`,
`gesture`, or `current` (the active base layer, the default).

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
