# Ploopy A+ Trackball — custom Vial firmware

This fork of [ploopyco/aplus-trackball](https://github.com/ploopyco/aplus-trackball)
adds a custom [Vial](https://get.vial.today/) firmware for the A+. It starts
right-handed with its own default layout (below). You can edit the LED colours, remap the
wheels and edit the mouse gestures in Vial. The LEDs can switch off when the A+
sits idle or when your computer locks.

Default buttons (right-handed, layer 0):

| Top, outer left | Top, inner left | Top, inner right | Top, outer right |
|---|---|---|---|
| **Drag Scroll** (toggle) | **Back** (Mouse 4) | **Middle click** | **Right click** |

| Bottom left | Bottom right | Left wheel press | Right wheel press |
|---|---|---|---|
| **Left click** | nothing | nothing | control layer |

The left wheel scrolls, the right wheel sets the volume. Drag Scroll toggles:
press it once to scroll with the ball, again to stop. While it's on the LEDs
are white (`ploopy-led color <color> --slot drag`, or Vial's colour picker
while it's on). The control layer's Drag Scroll toggle switches it to
hold-to-scroll. The gesture key isn't on a button by default;
it's in Vial's User tab. Ploopy's own layout is in
[`docs/img/keymap.pdf`](docs/img/keymap.pdf); the control layer is unchanged.

## Flashing

1. Download [`firmwares/aplus_vial.uf2`](firmwares/aplus_vial.uf2).
2. Unplug the A+, hold the **bottom-left button** (Left Click) and plug it back in.
   A drive called `RPI-RP2` appears. (With this firmware already on it, on
   Linux, `ploopy-led bootloader` does the same.)
3. Drag `aplus_vial.uf2` onto it. The A+ restarts by itself. Don't unplug it
   while copying.

If a flash was interrupted the A+ stays dead and the button no longer works.
Open it and bridge the two bootloader vias while plugging it in (see
[`docs/appendices/programming.md`](docs/appendices/programming.md)); the
`RPI-RP2` drive then appears and you can flash again.

Updating keeps your Vial keymap, macros and A+ settings. Only a build that
changes the default layout (or the settings format) resets them once, which
its commit message says. Coming from Ploopy's or another firmware, everything
starts at the defaults shown above. To go back to Ploopy's
firmware, flash [`firmwares/aplus.uf2`](firmwares/aplus.uf2) the same way.

## What's different from Ploopy's firmware

| | Ploopy's firmware | This firmware |
|---|---|---|
| Startup layer | Right-handed (layer 0) | Right-handed (layer 0), own layout (above) |
| Left-handed layout | Layer 1 | Layer 1, reached with **Mirror** on the control layer |
| Wheels | Fixed: vertical + horizontal scroll | **Remappable per layer in Vial**; default vertical scroll + volume |
| Scroll type | Smooth hi-res only (ignored by many games) | **Notched by default**, smooth or arrows selectable |
| LEDs | Fixed colours | **Colours and brightness editable in Vial**; defaults right-handed orange, left-handed green, control red |
| LEDs off | Brightness only | **Idle timeout** (default 10 min), an **On/Off key**, and off while the computer is locked |
| From your computer | — | **[`ploopy-led`](tools/ploopy-led/)**: set colours, a status colour, blink for notifications |
| Configurator | VIA, with a JSON file to load | **Vial**, detected automatically |
| Mouse gestures | Fixed | **Editable in Vial** (layer 3) |

DPI cycling, drag scroll, LED brightness, the gesture key, the OS-aware
shortcuts and saved settings work as on Ploopy's firmware.

## Customizing in Vial

Open [vial.rocks](https://vial.rocks) in Chrome or Edge, or the Vial desktop app,
and plug in the A+.

| Layer | What it is |
|---|---|
| 0 | Right-handed base, active at startup (orange) |
| 1 | Left-handed base (green) |
| 2 | Control layer (red) |
| 3 | Mouse gesture table, never switched on |
| 4–7 | Free for your own use |

- **Buttons:** click a key, pick a keycode. A+ functions (Gesture, Drag Scroll,
  DPI, LED brightness, the scroll toggles, Mirror, wheel scroll modes) are in the
  **User** tab.
- **Wheels:** each wheel is a pair of round keys under the layout:
  counter-clockwise and clockwise, for every layer.
  - Any keycode is sent once per notch (volume, media keys, arrows, macros …).
  - **Wheel V-Scrl** / **Wheel H-Scrl** (User tab) make it a scroll wheel.
    Put it in both slots; put it in only the counter-clockwise slot to reverse it.
  - **Scroll type:** notched by default, one full notch at a time like a normal
    mouse, so it works in game menus. Smooth hi-res scrolling is smoother in
    browsers but many games ignore it. Set it either way:
    - **In Vial:** put **V-Scrl Notch** or **V-Scrl Smooth** (or the H-Scrl
      versions) on a wheel. These fixed types work per wheel and per layer, so a
      gaming layer can be notched and another smooth.
    - **On the trackball:** with plain **Wheel V-Scrl / H-Scrl** on the wheel,
      the control layer's Toggle Vertical / Horizontal Scroll Type buttons cycle
      notched (3 blinks) → smooth (2 blinks) → arrow keys (1 blink).
  - **Scroll speed:** 2× Ploopy's speed by default. Put the **Scroll Speed** key
    (User tab) on any button; each press cycles 2× → 3× → 4× → 1×, and the LEDs
    blink the multiplier. The setting is saved.
- **Gestures:** layer 3's eight keys are the eight gesture directions, going
  clockwise from the top-left key (the small arrows on the keymap). A
  transparent key keeps the built-in OS-aware action; a Vial macro (`M0`, `M1` …)
  can do anything else.
- **LEDs:** open the **Lighting** tab. The colour picker sets the colour of
  whatever is lit right now: switch the A+ to a layer (Mirror for the
  left-handed layer, the right wheel press for the control layer) and pick its
  colour. To change the gesture colour, hold the gesture key while picking;
  for the drag scroll colour, switch drag scroll on first.
  Brightness applies to all colours; Effect "All Off" turns the LEDs off. Changes
  save automatically after a moment.
- **LEDs off when not in use:**
  - **Idle timeout:** after 10 minutes without use (ball, buttons, wheels) the
    LEDs go dark, and they come back on as soon as you use the A+. Change it
    from your computer with `ploopy-led timeout <minutes>` (0 = never). Saved.
  - **LED On/Off** key (User tab): LEDs off until you press it again.
  - **Screen lock (Linux):** `ploopy-led watch-lock` turns them off while the
    session is locked.
- **LEDs on click:** set from your computer with `ploopy-led click
  off|color|only|bright`: nothing special, click colour while clicking, lit
  only while clicking (the default), or full brightness while clicking. Saved.
  The click colour defaults to orange; in "only" mode Vial's colour picker sets it,
  otherwise use `ploopy-led color <color> --slot click`.
- **LEDs while the ball moves:** `ploopy-led move on` (or `off`, the default)
  lights the LEDs in the move colour while the ball moves, and goes out as soon
  as it stops. Set that colour with `ploopy-led color <color> --slot move`, or with
  Vial's colour picker while move lighting is on. Saved.
- **From your computer (Linux):** [`tools/ploopy-led`](tools/ploopy-led/) sets
  colours, shows a status colour, or blinks for a notification.
- **Unlocking** (only needed for the matrix tester or `QK_BOOT`): hold the two
  big bottom buttons when Vial asks.

More detail is in [`firmware/vial/README.md`](firmware/vial/README.md).

## Building the firmware

```sh
cd firmware/vial
./build.sh            # clones vial-qmk next to the script, or
./build.sh ~/vial-qmk # uses an existing checkout
```

The firmware carries the date and git commit of the source it was built from
(with `-dirty` for uncommitted changes); `ploopy-led version` reads it. Commit
the source first, then build, so the version names a real commit.

Needs a normal QMK build environment. The source is in
[`firmware/vial/keyboards/ploopyco/`](firmware/vial/keyboards/ploopyco/). It is
Ploopy's A+ firmware from the `ploopyco/a+` branch of
[ploopyco/qmk_firmware](https://github.com/ploopyco/qmk_firmware), ported to
[vial-qmk](https://github.com/vial-kb/vial-qmk).

To regenerate the keymap sheet after changing the layout, edit
[`firmware/vial/keymap-sheet/make_keymap.py`](firmware/vial/keymap-sheet/make_keymap.py)
and run `build_sheet.sh` in that folder. It needs `wkhtmltopdf`, `pdftoppm` and
the Montserrat font.

## The A+ itself

This repository also keeps Ploopy's design and production files and assembly
documentation for building an A+. See [Ploopy's documentation site](https://ploopyco.github.io/aplus-trackball/)
or the [`docs/`](docs/) and [`hardware/`](hardware/) folders. Ploopy's original
keymap is [`docs/img/keymap.pdf`](docs/img/keymap.pdf).

## License

As per QMK's licensing requirements, the firmware is released under GPLv3.
Hardware design files, including electronics and mechanical files, are released
under CERN OHL v2-S. See the respective directories for the full license text.
