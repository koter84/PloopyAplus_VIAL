# A+ Trackball — custom Vial firmware

Ready-to-flash file: [`firmwares/aplus_vial.uf2`](../../firmwares/aplus_vial.uf2)

Keymap sheet: [`docs/img/keymap_vial.pdf`](../../docs/img/keymap_vial.pdf)

This is Ploopy's A+ firmware (from the `ploopyco/a+` branch of
[ploopyco/qmk_firmware](https://github.com/ploopyco/qmk_firmware/tree/ploopyco/a%2B))
ported to [vial-qmk](https://github.com/vial-kb/vial-qmk), with these changes:

| Change | Stock | This firmware |
|---|---|---|
| Wheels | Fixed functions | **Remappable per layer in Vial** (any key, or smooth scrolling) |
| Wheel defaults on the base layers | One scrolls, one horizontal-scrolls | **Volume instead of horizontal scroll**; vertical scroll kept |
| Scroll type | Smooth (hi-res) only | **Notched by default** (works in game menus); smooth and arrows selectable |
| Layers | 0 = right-handed (default), 1 = left-handed | Same: 0 = right-handed (default), 1 = left-handed |
| LEDs off | Brightness only | **Idle timeout, On/Off key, off while the computer is locked** |
| Configurator | VIA (needs a JSON sideload) | **Vial** (auto-detected, no JSON needed) |
| Mouse gestures | Hard-coded | **Editable in Vial** (layer 3) |
| LED colours | Fixed | **Editable in Vial's Lighting tab**, per layer |

Everything else (DPI cycling, drag scroll, LED brightness, mirror mode, OS-aware
shortcuts, settings saved across power cycles) works as on the stock firmware.
The default DPI after an EEPROM reset is **1600**; a DPI value already saved in
EEPROM remains active.

## Flashing

1. Unplug the A+.
2. Hold the bottom-left button (Mouse 1 on the default layout) and plug it in.
   A drive called `RPI-RP2` appears.
3. Drag `aplus_vial.uf2` onto it. It reboots by itself.

To go back to stock, flash `firmwares/aplus.uf2` the same way.

## Default layout

**Layer 0: right-handed base** (active at startup, orange LED)

| | | | |
|---|---|---|---|
| Drag Scroll (toggle, white LED) | Mouse 4 (Back) | Mouse 3 (Middle) | Mouse 2 (Right) |
| Mouse 1 (Left) | | | — |
| Left wheel press: — | | | Right wheel press: TG(2) (control layer) |
| Left wheel turn: Vertical scroll | | | Right wheel turn: Volume |

— = no function (KC_NO). The gesture key isn't on a button; put it on one in
Vial (User tab) if you want gestures.

**Layer 1: left-handed base** (green LED), the mirror image of layer 0. The
control layer's **Mirror** button switches between layer 0 and layer 1
(1 blink = right, 2 blinks = left), and the choice is saved. Layer 0 is always
on underneath layer 1, so a transparent (▽) key on layer 1 falls through to
layer 0.

Updates keep the saved A+ settings and the Vial keymap. To reset them once
with a build: settings with `EECONFIG_USER_DATA_VERSION` in `config.h`, the
Vial keymap and macros with `VIAL_KEYMAP_VERSION` in `keymap.c` (bump it when
the default keymap changes; stock vial-qmk would wipe the keymap on every
build).

**Layer 2: control** (red LED), as in Ploopy's keymap PDF. Both wheels turn
the volume.

## Remapping the wheels

In Vial each wheel shows up as a pair of round keys under the layout:
**↺ counter-clockwise** and **↻ clockwise**, separately for every layer.
Clockwise is the direction that turns the volume up.

- **Any keycode** (volume, media, arrows, `MS_WHLU`/`MS_WHLD`, a macro, a layer
  key …) is tapped once per notch, with the same notch size as the stock volume
  wheel.
- **Wheel V-Scrl** / **Wheel H-Scrl** (User tab) give mouse-wheel
  scrolling. Put it in both slots for normal direction. To reverse it, put it in
  only the ↺ slot.
- **▽ (transparent)** uses the wheel's setting from the layer below.
- A wheel is ignored while its own button is held down, as on the stock firmware.

The control layer's **Toggle Vertical/Horizontal Scroll Type** buttons cycle
how those scroll wheels scroll (saved per axis):

| Mode | LED blinks | Behaviour |
|---|---|---|
| Notched (default) | 3 | One full wheel notch at a time, like a normal mouse. Works everywhere, including game menus. |
| Smooth | 2 | Ploopy's high-resolution scrolling. Smoother in browsers, but many games ignore it. |
| Arrows | 1 | Up/down (or left/right) arrow keys. |

Smooth scrolling sends tiny partial-notch steps on Windows and Linux; apps
that only react to whole notches (many games and their menus) don't scroll.
That's why notched is the default.

**Setting the scroll type in Vial.** Vial's QMK Settings tab is a fixed list
built into the Vial app, so the scroll type is chosen with wheel keycodes
instead (User tab), per wheel and per layer:

| Keycode on the wheel | Scroll type |
|---|---|
| Wheel V-Scrl / Wheel H-Scrl | Follows the control-layer toggle above (default notched) |
| V-Scrl Notch / H-Scrl Notch | Always notched |
| V-Scrl Smooth / H-Scrl Smooth | Always smooth |

Put the keycode in both of the wheel's slots (or only the counter-clockwise
slot to reverse it). For arrow keys, put the arrow keycodes in the slots.

**Scroll speed.** Scroll wheels default to 2× Ploopy's speed (one notch per
half the wheel rotation). The **Scroll Speed** keycode (User tab) cycles
2× → 3× → 4× → 1× and is saved; the LEDs blink once per 1×. It applies to
notched and smooth scrolling. The control layer has no free button, so put it
wherever you like, e.g. on layer 0 or a spare layer.

## Using Vial

Open [vial.rocks](https://vial.rocks) in Chrome/Edge, or the Vial desktop app,
and plug in the A+. It is detected automatically.

- **Layer 0** — right-handed base (startup). **Layer 1** — left-handed base. **Layer 2** — control.
- **Layers 4–7** are free for your own use.
- A+ functions (gesture key, drag scroll, LED brightness, DPI, mode toggles,
  mirror, wheel scroll modes) are in the **User** tab.
- Updating keeps your Vial keymap, unless the build bumps `VIAL_KEYMAP_VERSION`.
- **Unlocking** (needed only for the matrix tester or assigning `QK_BOOT`): hold
  the two big bottom buttons when Vial asks.

## LED colours

In Vial, open the **Lighting** tab:

- **Underglow Color** sets the colour of whatever the A+ is showing right now:
  - the active base layer (right-handed, or left-handed after Mirror),
  - the control layer, while it's on (press its wheel),
  - the drag scroll colour, while drag scroll is on (default white),
  - the move colour, whenever move lighting is on (`ploopy-led move on`),
  - the gesture colour, while you hold the gesture key.
- **Underglow Brightness** is one brightness for every colour (0 = off). The
  control layer's LED brightness button still steps 25/50/75/100%.
- **Underglow Effect**: "All Off" turns the LEDs off; any other choice is a
  solid colour (animated effects aren't supported with layer colours).
- Changes save themselves about 1.5 s after the last one; **Save** saves at once.
- Moving the ball no longer cycles the colour through hues (it drifted away
  from the colours picked in Vial). Uncomment `LED_CYCLE_ON_MOVE` in
  `keymap.c` to turn it back on.

Defaults: right-handed orange; otherwise as on Ploopy's firmware (left-handed green,
control red, gesture yellow-orange). The short confirmation blink keeps its fixed colour.

## LEDs off when not in use

- **Idle timeout:** the LEDs go dark after 10 minutes without use (ball,
  buttons, wheels) and come back on at the next use. Change it with
  `ploopy-led timeout <minutes>` (0 = never). Saved.
- **LED On/Off** keycode (User tab): off until pressed again. Not saved.
- **Click lighting**, set with `ploopy-led click off|color|only|bright`
  (saved): nothing special, the click colour while a button is held, dark
  except while clicking (the default), or full brightness while clicking. It lasts at least
  150 ms. The click colour (default orange) is set with Vial's colour picker
  in "only" mode, or `ploopy-led color <color> --slot click`.
- **Move lighting**, set with `ploopy-led move on|off` (saved, off by
  default): the move colour (default orange) while the ball moves, out
  0.1 s after it stops (`LED_MOVE_HOLD_MS`, against flicker). In "only" click mode it lights the
  dark LEDs. While it's on, Vial's colour picker sets the move colour;
  otherwise use `ploopy-led color <color> --slot move`.
- **Computer locked:** `ploopy-led watch-lock` from
  [`tools/ploopy-led`](../../tools/ploopy-led/) turns them off on lock and
  back on on unlock. Not saved.

The host tool uses raw HID command `0x50` (sub-commands documented above
`ID_APLUS_LED_CMD` in `keymap.c`): lock on/off, status, set a layer colour
(saved), a temporary colour override, a notification blink, the click
lighting, move lighting and the idle timeout.
- The LED On/Off keycode is not on a layer by default;
  put it wherever you like, for example on the bottom-right button.

## Mouse gesture layer (layer 3)

Layer 3 is never switched on. It is a table: each of its 8 keys is what one
gesture direction sends. Put the gesture key (User tab) on a button, hold it,
move the ball in a direction, release.

The keys go clockwise around the trackball, starting at the top-left button:

| Vial key on layer 3 | Gesture | Default |
|---|---|---|
| Top-left outer | ↖ North-west | Undo (Ctrl+Z) |
| Top-left inner | ↑ North | Play/Pause |
| Top-right inner | ↗ North-east | ▽ Redo (Ctrl+Y / ⌘⇧Z on macOS) |
| Top-right outer | → East | ▽ Next virtual desktop |
| Bottom-right | ↘ South-east | Paste (Ctrl+V) |
| Right wheel | ↓ South | Copy (Ctrl+C) |
| Left wheel | ↙ South-west | Cut (Ctrl+X) |
| Bottom-left | ← West | ▽ Previous virtual desktop |

- **▽ (transparent) or empty** keeps the built-in OS-aware action (it detects
  Windows / Linux / macOS and sends the right shortcut).
- A gesture can be **any key, modifier combo, media key or mouse key**.
- For anything more complex, record a **Vial macro** (Macros tab) and put
  `M0`, `M1`, … on the gesture key.
- Layer keys (MO, TG …) and A+ User keycodes can't be sent from a gesture.

## Building it yourself

```sh
cd firmware/vial
./build.sh            # clones vial-qmk next to the script, or:
./build.sh ~/vial-qmk # use an existing checkout
```

Needs a normal QMK build environment. The script pulls drashna's community
modules at the commit Ploopy used (`ac529c8`), copies `keyboards/` into
vial-qmk and builds `ploopyco/aplus/rev2_001:vial`.

The changes are in `keyboards/ploopyco/aplus/keymaps/vial/` (keymap, wheel
handling and encoder map in `keymap.c`), plus a two-line guard in `ploopyco.c`
so its optical scroll-wheel driver isn't built for the A+. The keymap's `vial.json` is also at
`firmwares/aplus_vial.json` for reference; Vial does not need it.
