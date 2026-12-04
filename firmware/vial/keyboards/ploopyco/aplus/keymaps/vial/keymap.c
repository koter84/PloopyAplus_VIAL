/* Copyright 2023 Colin Lam (Ploopy Corporation)
 * Copyright 2020 Christopher Courtney, aka Drashna Jael're  (@drashna) <drashna@live.com>
 * Copyright 2019 Sunjun Kim
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */
#include QMK_KEYBOARD_H

#include <string.h>
#include <stddef.h>
#include "rgblight.h"
#include "eeconfig.h"
#include "via.h"
#include "printf.h"

#include "../../../common/tmag5273wheel.h"
#include "pointing_device_gestures.h"

#ifdef DYNAMIC_KEYMAP_ENABLE
#    include "dynamic_keymap.h"
#endif

/* vial-qmk predates the LCG() shorthand (Left Control + Left GUI). */
#ifndef LCG
#    define LCG(kc) (QK_LCTL | QK_LGUI | (kc))
#endif

/* State variables for wheels. */
uint16_t leftwheel_deadzone_center = 0;
uint16_t rightwheel_deadzone_center = 0;

uint16_t leftwheel_current_position = 0;
uint16_t rightwheel_current_position = 0;
uint32_t last_scroll_time = 0;

/* ============================== LED colours ==============================

   The layer colours are customizable from Vial's Lighting tab:
   - Colour:     sets the colour of whatever is lit right now: the gesture
                 colour while the gesture key is held, else the control layer,
                 else the active base layer (left- or right-handed).
   - Brightness: one brightness for everything. 0 = off.
   - Effect:     "All Off" turns the LEDs off; anything else is solid colour.
   Changes are saved automatically a moment later (or with Vial's Save).
   The confirmation blink colour stays fixed. */

/* Colour layers. Not const: the hue/sat of the first segment is edited at
   runtime. rgblight reads these through memcpy_P, which is a plain memcpy on
   the RP2040, so RAM arrays work. */
static rgblight_segment_t righty_nav_layer_colour[] =       RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_NAVBLUE} );
static rgblight_segment_t lefty_nav_layer_colour[] =        RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_NAVGREEN} );
static rgblight_segment_t control_layer_colour[] =          RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_RED} );
static rgblight_segment_t move_layer_colour[] =             RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_ORANGE} );  /* While the ball moves. */
static rgblight_segment_t click_layer_colour[] =            RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_ORANGE} );  /* Shown while clicking. */
static rgblight_segment_t drag_layer_colour[] =             RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_WHITE} );  /* While drag scrolling. */
static rgblight_segment_t gesture_layer_colour[] =          RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_GESTUREYELLOW} );
static rgblight_segment_t host_layer_colour[] =             RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_WHITE} );  /* Set by the host tool. */
const rgblight_segment_t PROGMEM option_changed_layer_colour[] = RGBLIGHT_LAYER_SEGMENTS( {0, 2, HSV_OPTIONCHANGED} );

/* Lighting layer definitions. Later layers take precedence, so these
   are defined in the order that they will be displayed in. */
const rgblight_segment_t* const PROGMEM my_rgb_layers[] = RGBLIGHT_LAYERS_LIST(
    righty_nav_layer_colour,
    lefty_nav_layer_colour,
    control_layer_colour,
    move_layer_colour,
    click_layer_colour,
    drag_layer_colour,
    gesture_layer_colour,
    host_layer_colour,
    option_changed_layer_colour
);

/* Colour layer names. */
enum {
    RIGHTY_NAV_LAYER_COLOUR = 0,
    LEFTY_NAV_LAYER_COLOUR,
    CONTROL_LAYER_COLOUR,
    MOVE_LAYER_COLOUR,
    CLICK_LAYER_COLOUR,
    DRAG_LAYER_COLOUR,
    GESTURE_LAYER_COLOUR,
    HOST_LAYER_COLOUR,
    OPTION_CHANGED_LAYER_COLOUR,
    NUM_RGB_LAYERS
};

/* Editable colour slots, in storage order. */
enum {
    LED_SLOT_LEFT = 0,
    LED_SLOT_RIGHT,
    LED_SLOT_CONTROL,
    LED_SLOT_GESTURE,
    LED_SLOT_CLICK,
    LED_SLOT_DRAG,
    LED_SLOT_MOVE,
    NUM_LED_SLOTS
};

static rgblight_segment_t *const led_slot_segment[NUM_LED_SLOTS] = {
    lefty_nav_layer_colour, righty_nav_layer_colour, control_layer_colour, gesture_layer_colour,
    click_layer_colour, drag_layer_colour, move_layer_colour,
};

/* What the LEDs do when a button is pressed. Cycled with the LED Click key.
   The LEDs stay that way while the button is held, and at least
   LED_CLICK_MIN_MS so a quick click is visible. */
enum {
    LED_CLICK_OFF = 0,  /* Nothing special (default). */
    LED_CLICK_COLOUR,   /* Click colour while clicking. */
    LED_CLICK_ONLY,     /* Dark, lit in the click colour only while clicking. */
    LED_CLICK_BRIGHT,   /* Same colour, full brightness while clicking. */
    NUM_LED_CLICK_MODES
};
#define LED_CLICK_MIN_MS 150

/* Move lighting ('ploopy-led move on'): the move colour shows while the ball
   moves. It goes out this long after the last movement report: short enough
   to look instant, long enough not to flicker during a slow, steady move
   (the sensor reports less often then). In "only on click" mode it also
   lights the otherwise dark LEDs. */
#define LED_MOVE_HOLD_MS 100

/* Default hue/sat per slot. */
static const uint8_t led_slot_default[NUM_LED_SLOTS][2] = {
    { 66,  240 },   /* Left-handed: green    (HSV_NAVGREEN)      */
    { 21,  255 },   /* Right-handed: orange  (HSV_ORANGE)        */
    { 0,   255 },   /* Control: red          (HSV_RED)           */
    { 10,  250 },   /* Gesture: Ploopy's     (HSV_GESTUREYELLOW) */
    { 21,  255 },   /* Click: orange         (HSV_ORANGE)        */
    { 0,   0   },   /* Drag scroll: white                        */
    { 21,  255 },   /* Ball moving: orange   (HSV_ORANGE)        */
};

#define LED_DEFAULT_BRIGHTNESS RGBLIGHT_LIMIT_VAL   /* 100%. */
#define LED_SAVE_DELAY_MS 1500
#define MOUSE_LED_CHANGE_INTERVAL_MS 50
#define MOUSE_LED_HUE_STEP 8

/* Moving the ball cycles the active colour through hues. Off by default, since
   it drifts away from the colours chosen in Vial; define to turn it back on. */
// #define LED_CYCLE_ON_MOVE

/* LED idle timeout in minutes: the LEDs go dark after this long without the
   A+ being used (ball, buttons, wheels) and come back on at the next use.
   0 = never. Set with 'ploopy-led timeout'. Saved. */
#define LED_IDLE_DEFAULT_MINUTES 10

/* Raw HID LED commands for the host tool (tools/ploopy-led). Every request is
   [0x50, sub-command, args...]; the reply echoes it with results filled in.
   Unknown sub-commands reply 0xFF in byte 0.

   0x01 LOCK      [off]            LEDs off while the computer is locked (1) or
                                   back on (0). Not saved.
   0x02 GET       -> [lock_off, dark, override_on, blinking, click_mode]
   0x03 COLOUR    [slot, hue, sat] Set a layer colour, as Vial's colour picker
                                   does, and save it. Slot 0 left-handed,
                                   1 right-handed, 2 control, 3 gesture,
                                   4 click, 5 drag scroll, 6 ball moving,
                                   0xFF the active base layer.
   0x04 OVERRIDE  [on, hue, sat]   Show this colour instead of the layer
                                   colours (e.g. a status light) until turned
                                   off. Respects idle/lock/off. Not saved.
   0x05 BLINK     [hue, sat, count, on/10ms, off/10ms]
                                   Blink a colour, also when the LEDs are
                                   dark, then return to normal. count 0 =
                                   until the A+ is used or BLINK_STOP.
   0x06 BLINK_STOP
   0x07 CLICK     [mode]           Click lighting: 0 off, 1 click colour,
                                   2 only on click, 3 brighter. Saved.
   0x08 TIMEOUT   [set?, minutes]  Idle timeout, 0 = never. Saved.
   0x09 VERSION   -> [date (4, big-endian), git hash...]
   0x0A BOOTLOADER ["BOOT"]
   0x0B MOVE      [set?, on]       Move lighting on/off. Saved.
   GET also returns [5] = timeout minutes, [6] = move lighting. */
#define ID_APLUS_LED_CMD        0x50
#define APLUS_LED_SET_HOST      0x01
#define APLUS_LED_GET           0x02
#define APLUS_LED_SET_COLOUR    0x03
#define APLUS_LED_OVERRIDE      0x04
#define APLUS_LED_BLINK         0x05
#define APLUS_LED_BLINK_STOP    0x06
#define APLUS_LED_CLICK_MODE    0x07
#define APLUS_LED_IDLE_TIMEOUT  0x08
#define APLUS_LED_VERSION       0x09
#define APLUS_LED_BOOTLOADER    0x0A   /* ["BOOT"]: restart into the RP2040 bootloader. */
#define APLUS_LED_MOVE          0x0B
#define APLUS_LED_SLOT_CURRENT  0xFF

 /* Persistent settings. See eeconfig_init_user() for default values. */
typedef union {
  uint32_t raw;
  struct {
    bool    left_handed :1;                /* 0 = right-handed (default). */
    bool    horizontal_scroll_arrows :1;   /* Native horizontal scroll sends left/right arrows. */
    bool    vertical_scroll_arrows :1;     /* Native vertical scroll sends up/down arrows. */
    bool    drag_scroll_mode :1;
    uint8_t keymap_version: 8;             /* VIAL_KEYMAP_VERSION of the saved Vial keymap. */
    uint8_t config_version: 2;             /* Settings are reset once when this changes. */
    bool    vertical_smooth :1;            /* 0 = notched (default), 1 = smooth hi-res. */
    bool    horizontal_smooth :1;          /* 0 = notched (default), 1 = smooth hi-res. */
    uint8_t scroll_speed_idx :2;           /* Index into scroll_speed_table; 0 = 2x (default). */
    uint32_t led_click_mode :2;            /* LED_CLICK_*. */
    uint32_t led_move :1;                  /* Move lighting. */
    uint32_t leds_off :1;                  /* "All Off" chosen in Vial. */
    uint32_t led_layout_v2 :1;             /* persistent_t has the move colour (see migrate_led_layout). */
  };
} user_config_t;

_Static_assert(sizeof(user_config_t) == 4, "user_config_t must stay 32 bits");

/* Everything saved to EEPROM, kept in QMK's user data block (EECONFIG_USER_DATA_SIZE
   in config.h). With a data block enabled, QMK uses the old 32-bit user
   config slot as the block's version marker, so user_config lives here too. */
typedef struct {
    uint32_t user_config_raw;
    uint8_t  led_brightness;               /* rgblight value, 0-255. */
    uint8_t  led_colour[NUM_LED_SLOTS][2]; /* hue, sat per slot. */
    uint8_t  led_idle_minutes;             /* Idle timeout, 0 = never. */
} persistent_t;
/* The block can't grow: the Vial keymap is stored right after it. */
_Static_assert(sizeof(persistent_t) == 20, "persistent_t must stay 20 bytes");

_Static_assert(sizeof(persistent_t) <= EECONFIG_USER_DATA_SIZE, "Increase EECONFIG_USER_DATA_SIZE");

user_config_t user_config;
static persistent_t persist;
static bool     led_save_pending = false;
static uint32_t led_save_timer   = 0;
#ifdef LED_CYCLE_ON_MOVE
static uint32_t last_mouse_led_change = 0;
static bool     mouse_led_change_started = false;
#endif

/* Temporary reasons for the LEDs to be dark (none of these are saved). */
static bool     led_manual_off = false;    /* LED On/Off key. */
static bool     led_idle_off   = false;    /* Idle timeout reached. */
static bool     led_host_off   = false;    /* Computer is locked (host tool). */
static uint32_t last_activity  = 0;

/* Click lighting (see LED_CLICK_*). */
static uint8_t  led_click_held  = 0;       /* Buttons held down right now. */
static bool     led_click_shown = false;
static uint32_t led_click_timer = 0;       /* Last press. */

/* Move lighting. */
static bool     led_move_shown  = false;
static uint32_t led_move_timer  = 0;       /* Last ball movement. */

/* Host tool colour override and notification blink (not saved). */
static bool     led_override     = false;
static uint8_t  led_override_hs[2];
static bool     led_blinking     = false;
static bool     led_blink_lit    = false;
static uint8_t  led_blink_hs[2];
static uint8_t  led_blink_left   = 0;      /* Blinks still to show; 0 = endless. */
static bool     led_blink_endless = false;
static uint16_t led_blink_on_ms  = 0;
static uint16_t led_blink_off_ms = 0;
static uint32_t led_blink_timer  = 0;

/* Bump to reset the saved A+ settings once on the next flash (1-3; 0 is what
   a blank or foreign EEPROM reads as). 3 = left-handed default builds, 2 =
   this right-handed default. */
#define USER_CONFIG_VERSION 2

/* vial-qmk wipes the Vial keymap and macros on every new build (its EEPROM
   magic is a random build ID). We keep them instead, unless this number
   changes: bump it when the default keymap, encoder map, layer count or
   macro storage changes, so the new defaults load once. */
#define VIAL_KEYMAP_VERSION 1
void via_eeprom_set_valid(bool valid);

/* Save just the user_config part / everything. */
static void save_user_config(void) {
    persist.user_config_raw = user_config.raw;
    eeconfig_update_user_datablock(&persist.user_config_raw, offsetof(persistent_t, user_config_raw), sizeof(persist.user_config_raw));
}
static void save_led_config(void) {
    led_save_pending = false;
    persist.user_config_raw = user_config.raw;   /* Some LED settings live there. */
    eeconfig_update_user_datablock(&persist, 0, sizeof(persist));
}
static void schedule_led_save(void) {
    led_save_pending = true;
    led_save_timer   = timer_read32();
}

/* Push saved colours and brightness to the LEDs. */
static void apply_led_config(void) {
    for (uint8_t i = 0; i < NUM_LED_SLOTS; i++) {
        led_slot_segment[i][0].hue = persist.led_colour[i][0];
        led_slot_segment[i][0].sat = persist.led_colour[i][1];
    }
    /* Layers keep the base value (RGBLIGHT_LAYERS_RETAIN_VAL), so this is the
       brightness of every colour; 0 turns them all off. */
    bool dark = user_config.leds_off || led_manual_off || led_idle_off || led_host_off;
    uint8_t click_mode = user_config.led_click_mode;
    bool clicking = led_click_shown && click_mode != LED_CLICK_OFF;
    bool moving = led_move_shown && user_config.led_move;
    uint8_t val;
    if( dark || (click_mode == LED_CLICK_ONLY && !clicking && !is_drag_scroll && !moving) ) {
        val = 0;
    }
    else if( clicking && click_mode == LED_CLICK_BRIGHT ) {
        val = RGBLIGHT_LIMIT_VAL;
    }
    else {
        val = persist.led_brightness;
    }
    rgblight_set_layer_state(CLICK_LAYER_COLOUR,
                             clicking && (click_mode == LED_CLICK_COLOUR || click_mode == LED_CLICK_ONLY));
    rgblight_set_layer_state(MOVE_LAYER_COLOUR, moving);

    /* The host layer sits on top of the layer colours. A notification blink
       shows even when the LEDs are dark, at a visible brightness. */
    if( led_blinking ) {
        host_layer_colour[0].hue = led_blink_hs[0];
        host_layer_colour[0].sat = led_blink_hs[1];
        val = !led_blink_lit ? 0 : persist.led_brightness ? persist.led_brightness : RGBLIGHT_VAL_STEP * 2;
    }
    else if( led_override ) {
        host_layer_colour[0].hue = led_override_hs[0];
        host_layer_colour[0].sat = led_override_hs[1];
    }
    rgblight_set_layer_state(HOST_LAYER_COLOUR, led_blinking || led_override);

    rgblight_sethsv_noeeprom(0, 0, val);
    /* Re-assert each layer so rgblight redraws with the new colours. */
    for (uint8_t i = 0; i < NUM_RGB_LAYERS; i++) {
        rgblight_set_layer_state(i, rgblight_get_layer_state(i));
    }
}

/* The A+ was used: restart the idle timer and wake the LEDs if they timed out. */
static void led_note_activity(void) {
    last_activity = timer_read32();
    bool changed = false;
    if (led_idle_off) {
        led_idle_off = false;
        changed = true;
    }
    /* An endless notification blink stops once you use the A+. */
    if (led_blinking && led_blink_endless) {
        led_blinking = false;
        changed = true;
    }
    if (changed) {
        apply_led_config();
    }
}

/* Called from housekeeping: step the notification blink. */
static void led_click_event(bool pressed) {
    if (pressed) {
        led_click_held++;
        led_click_timer = timer_read32();
        if (!led_click_shown) {
            led_click_shown = true;
            if (user_config.led_click_mode != LED_CLICK_OFF) {
                apply_led_config();
            }
        }
    }
    else if (led_click_held > 0) {
        led_click_held--;
    }
}

/* Called from housekeeping: end the click lighting once every button is up
   and it has shown for at least LED_CLICK_MIN_MS. */
static void led_click_task(void) {
    if (led_click_shown && led_click_held == 0 && timer_elapsed32(led_click_timer) >= LED_CLICK_MIN_MS) {
        led_click_shown = false;
        if (user_config.led_click_mode != LED_CLICK_OFF) {
            apply_led_config();
        }
    }
}

/* The ball moved: show the move colour. */
static void led_move_event(void) {
    led_move_timer = timer_read32();
    if (!led_move_shown) {
        led_move_shown = true;
        if (user_config.led_move) {
            apply_led_config();
        }
    }
}

/* Called from housekeeping: end the move lighting LED_MOVE_HOLD_MS after the
   ball stops. */
static void led_move_task(void) {
    if (led_move_shown && timer_elapsed32(led_move_timer) >= LED_MOVE_HOLD_MS) {
        led_move_shown = false;
        if (user_config.led_move) {
            apply_led_config();
        }
    }
}

/* Called from housekeeping: show the drag scroll colour while drag scroll is
   on (held, or toggled in toggle mode). */
static void led_drag_task(void) {
    if (rgblight_get_layer_state(DRAG_LAYER_COLOUR) != is_drag_scroll) {
        rgblight_set_layer_state(DRAG_LAYER_COLOUR, is_drag_scroll);
        apply_led_config();
    }
}

/* Bootloader request from the host tool: restart a moment after the reply
   has gone out. */
static bool     bootloader_pending = false;
static uint32_t bootloader_timer   = 0;

static void bootloader_task(void) {
    if (bootloader_pending && timer_elapsed32(bootloader_timer) > 100) {
        reset_keyboard();
    }
}

static void led_blink_task(void) {
    if (!led_blinking ||
        timer_elapsed32(led_blink_timer) < (led_blink_lit ? led_blink_on_ms : led_blink_off_ms)) {
        return;
    }
    led_blink_timer = timer_read32();
    if (led_blink_lit) {
        led_blink_lit = false;
        if (!led_blink_endless && --led_blink_left == 0) {
            led_blinking = false;
        }
    }
    else {
        led_blink_lit = true;
    }
    apply_led_config();
}

/* Called from housekeeping: darken the LEDs once the idle timeout passes. */
static void led_idle_task(void) {
    uint8_t minutes = persist.led_idle_minutes;
    if (!led_idle_off && minutes != 0 && timer_elapsed32(last_activity) > (uint32_t)minutes * 60000UL) {
        led_idle_off = true;
        apply_led_config();
    }
}

#ifdef LED_CYCLE_ON_MOVE
static void cycle_active_led_colour(void) {
    uint8_t layer;
    rgblight_segment_t *segment;

    if (user_config.leds_off ||
        (mouse_led_change_started && timer_elapsed32(last_mouse_led_change) < MOUSE_LED_CHANGE_INTERVAL_MS)) {
        return;
    }

    if (rgblight_get_layer_state(GESTURE_LAYER_COLOUR)) {
        layer = GESTURE_LAYER_COLOUR;
        segment = gesture_layer_colour;
    } else if (rgblight_get_layer_state(CONTROL_LAYER_COLOUR)) {
        layer = CONTROL_LAYER_COLOUR;
        segment = control_layer_colour;
    } else if (rgblight_get_layer_state(RIGHTY_NAV_LAYER_COLOUR)) {
        layer = RIGHTY_NAV_LAYER_COLOUR;
        segment = righty_nav_layer_colour;
    } else if (rgblight_get_layer_state(LEFTY_NAV_LAYER_COLOUR)) {
        layer = LEFTY_NAV_LAYER_COLOUR;
        segment = lefty_nav_layer_colour;
    } else {
        return;
    }

    segment[0].hue += MOUSE_LED_HUE_STEP;
    rgblight_set_layer_state(layer, true);
    last_mouse_led_change = timer_read32();
    mouse_led_change_started = true;
}
#endif

static void led_config_defaults(void) {
    persist.led_brightness = LED_DEFAULT_BRIGHTNESS;
    memcpy(persist.led_colour, led_slot_default, sizeof(persist.led_colour));
    persist.led_idle_minutes = LED_IDLE_DEFAULT_MINUTES;
    user_config.leds_off       = false;
    user_config.led_click_mode = LED_CLICK_ONLY;   /* Dark, lit (orange) only while clicking. */
    user_config.led_move       = false;
    user_config.led_layout_v2  = true;
}

/* Builds before the move colour kept leds_on and the click mode as bytes in
   persistent_t: [4] brightness, [5] leds_on, [6..17] six colours, [18] idle
   minutes, [19] click mode. Move them to user_config, keeping every setting. */
static void migrate_led_layout(void) {
    uint8_t old[sizeof(persist)];
    memcpy(old, &persist, sizeof(old));
    user_config.leds_off       = (old[5] == 0);
    user_config.led_click_mode = old[19] < NUM_LED_CLICK_MODES ? old[19] : LED_CLICK_OFF;
    user_config.led_move       = false;
    user_config.led_layout_v2  = true;
    memmove(persist.led_colour, &old[6], LED_SLOT_MOVE * 2);
    persist.led_colour[LED_SLOT_MOVE][0] = led_slot_default[LED_SLOT_MOVE][0];
    persist.led_colour[LED_SLOT_MOVE][1] = led_slot_default[LED_SLOT_MOVE][1];
    persist.led_idle_minutes = old[18];
    save_led_config();
}

/* Custom keycodes. These start at QK_KB_2 (right after ploopyco.c's DPI_CONFIG
   and DRAG_SCROLL) so that they line up with "customKeycodes" in vial.json and
   show up in Vial's "User" tab in this exact order. */
enum my_keycodes {
  PKC_TGL_MIRROR = QK_KB_2,
  PKC_TGL_VERT_SCRL,
  PKC_TGL_HORIZ_SCRL,
  PKC_TGL_DRAG_SCRL,
  PKC_GESTURE,
  PKC_DRAG_SCROLL,
  PKC_ADJUST_LED_BRIGHTNESS,
  PKC_BLINKY_DPI_CONFIG,
  /* Wheel keycodes, for the encoder slots in Vial. Put one on a wheel to get
     the stock smooth (hi-res) scrolling instead of key taps. In the CW slot it
     scrolls normally; in only the CCW slot it scrolls reversed. */
  PKC_WHEEL_VSCROLL,
  PKC_WHEEL_HSCROLL,
  /* Same, but with a fixed scroll type that ignores the control-layer
     toggles. Choosing one of these on a wheel in Vial is how the scroll type
     is set from Vial (per wheel, per layer). */
  PKC_WHEEL_V_NOTCHED,
  PKC_WHEEL_V_SMOOTH,
  PKC_WHEEL_H_NOTCHED,
  PKC_WHEEL_H_SMOOTH,
  /* Cycle scroll speed 2x -> 3x -> 4x -> 1x (LEDs blink the multiplier). */
  PKC_SCROLL_SPEED,
  /* LEDs off / on until pressed again (not saved). */
  PKC_LED_TOGGLE
  /* The idle timeout and click lighting are set from the computer with
     tools/ploopy-led, not with keys. */
};

/* Scroll speed multipliers, relative to Ploopy's stock speed. Stored as an
   index so that 0 (fresh or older settings) means the 2x default. */
static const uint8_t scroll_speed_table[4] = { 2, 3, 4, 1 };
#define SCROLL_SPEED() (scroll_speed_table[user_config.scroll_speed_idx])

/* Layer names. Layer 0 is the right-handed base (the default, as on Ploopy's
   firmware) and layer 1 the left-handed base. Layer 0 is always on; layer 1
   sits on top of it and is switched on only when left-handed (mirror) mode is
   saved. */
enum {
    LAYER_NAV_RIGHT_HANDED = 0,
    LAYER_NAV_LEFT_HANDED,
    LAYER_CONTROL,
    LAYER_GESTURES      /* Never switched on; used as an editable gesture table. */
};

/* ===================== Vial-editable mouse gestures =====================

   Layer 3 is a lookup table for the 8 gesture directions, so each gesture
   can be changed in Vial like any other key. The table is laid out going
   clockwise around the A+, starting at the top-left button:

       Vial key (matrix)        Gesture direction   Default
       Top Left Left  (0,1)  -> North-West          Undo
       Top Left       (0,2)  -> North               Play/Pause
       Top Right      (0,3)  -> North-East          Redo        (OS-aware)
       Top Right Right(0,4)  -> East                Next desktop (OS-aware)
       Bottom Right   (0,5)  -> South-East          Paste
       Knob Right     (0,7)  -> South               Copy
       Knob Left      (0,6)  -> South-West          Cut
       Bottom Left    (0,0)  -> West                Prev desktop (OS-aware)

   A transparent (▽) or empty key keeps the built-in, OS-aware default.
   A gesture can be any key, modifier combo (e.g. LCtrl+C), media key,
   mouse key, or a Vial macro (M0, M1, ...). Macros let you do anything else.

   The module numbers directions 0-7 starting at East and going clockwise
   (E, SE, S, SW, W, NW, N, NE). This maps each to its matrix column. */
static const uint8_t gesture_direction_to_col[NUM_GESTURE_DIRECTIONS] = {
    4, /* 0 East       -> Top Right Right */
    5, /* 1 South-East -> Bottom Right    */
    7, /* 2 South      -> Knob Right      */
    6, /* 3 South-West -> Knob Left       */
    0, /* 4 West       -> Bottom Left     */
    1, /* 5 North-West -> Top Left Left   */
    2, /* 6 North      -> Top Left        */
    3, /* 7 North-East -> Top Right       */
};

/* Send a user-assigned gesture keycode. Returns false if the keycode can't be
   sent from a gesture, so the caller can fall back to the built-in default. */
static bool send_gesture_keycode(uint16_t keycode) {
    if (keycode == KC_NO || keycode == KC_TRNS) {
        return false;
    }
#ifdef DYNAMIC_KEYMAP_ENABLE
    if (IS_QK_MACRO(keycode)) {
        dynamic_keymap_macro_send(keycode - QK_MACRO);
        return true;
    }
#endif
    /* Plain keys and modifier combos, including media, system and mouse keys. */
    if (IS_QK_BASIC(keycode) || IS_QK_MODS(keycode)) {
        tap_code16(keycode);
        return true;
    }
    return false;
}

/* Override default function in submodule code so that we can blink whenever
   a successful gesture is registered. */
void pointing_device_gestures_trigger(uint8_t direction) {

    if (direction < NUM_GESTURE_DIRECTIONS) {
        uint16_t user_keycode = keymap_key_to_keycode(LAYER_GESTURES,
            (keypos_t){ .row = 0, .col = gesture_direction_to_col[direction] });

        if (send_gesture_keycode(user_keycode)) {
            rgblight_blink_layer(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT*2);
            return;
        }
    }

    /* Built-in defaults. Directions are numbered off 0-7, starting with east. */
    switch( direction ) {
        case 0: /* East, Next Virtual Desktop. */
            /* On Windows, send CTRL + LGUI + RIGHT. */
            if ( detected_host_os() == OS_WINDOWS ) {
                tap_code16( LCG( KC_RIGHT ) );
            }
            /* On Linux, send CTRL + ALT + RIGHT. */
            else if( detected_host_os() == OS_LINUX ) {
                tap_code16( LCA( KC_RIGHT ) );
            }
            /* On MacOs, send Control + RIGHT. */
            else {
                tap_code16( LCTL( KC_RIGHT ) );
            }
            break;
        case 1: /* South-East, Paste. */
            tap_code16( C(KC_V) );
            break;
        case 2: /* South, Copy. */
            tap_code16( C(KC_C) );
            break;
        case 3: /* South-West, Cut. */
            tap_code16( C(KC_X) );
            break;
        case 4: /* West, Previous Virtual Desktop. */
            /* On Windows, send CTRL + LGUI + LEFT. */
            if ( detected_host_os() == OS_WINDOWS ) {
                tap_code16( LCG( KC_LEFT ) );
            }
            /* On Linux, send CTRL + ALT + LEFT. */
            else if( detected_host_os() == OS_LINUX ) {
                tap_code16( LCA( KC_LEFT ) );
            }
            /* On MacOs, send Control + LEFT. */
            else {
                tap_code16( LCTL( KC_LEFT ) );
            }
            break;
        case 5: /* North-West, Undo. */
            tap_code16( C(KC_Z) );
            break;
        case 6: /* North, Play/Pause Audio. */
            tap_code16( KC_MEDIA_PLAY_PAUSE );
            break;
        case 7: /* North-East, Redo. */
            /* On Windows/Linux, send CTRL + Y. */
            if ( detected_host_os() == OS_WINDOWS || detected_host_os() == OS_LINUX ) {
                tap_code16( C(KC_Y) );
            }
            /* On MacOs, send CMD + SHIFT + Z. */
            else {
                register_code(KC_LCMD);
                register_code(KC_LSFT);
                tap_code(KC_Z);
                unregister_code(KC_LCMD);
                unregister_code(KC_LSFT);
            }
            break;
        default:
            break;
    }

    /* Flash light to indicate successful gesture processing. */
    rgblight_blink_layer(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT*2);
}

/* Mouse gestures keymap. Since we cannot use custom keycodes in this array and
   we've overridden the function that uses it, we define this here with
   KC_NO (no action) to prevent a compiler error. See pointing_device_gestures_trigger()
   for what the gestures actually do. */
const uint16_t PROGMEM pointing_device_gestures[NUM_GESTURE_DIRECTIONS] =
    GESTURES_CARDINAL_AND_ORDINAL_DIRECTIONS( KC_NO, KC_NO, KC_NO, KC_NO, KC_NO, KC_NO, KC_NO, KC_NO );

/* Keymap. */
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    // Layer 0: right-handed base, the default at startup.
    //   Top: Drag Scroll (toggle), Back, Middle, Right; bottom: Left, nothing;
    //   wheel presses: nothing, control layer. The gesture key is in Vial's User tab.
    [LAYER_NAV_RIGHT_HANDED] = LAYOUT(  PKC_DRAG_SCROLL, MS_BTN4, MS_BTN3, MS_BTN2,
                                        MS_BTN1, KC_NO,
                                        KC_NO, TG(LAYER_CONTROL) ),
    // Layer 1: left-handed base, the mirror image of layer 0. Active in mirror mode.
    [LAYER_NAV_LEFT_HANDED] = LAYOUT(   MS_BTN2, MS_BTN3, MS_BTN4, PKC_DRAG_SCROLL,
                                        KC_NO, MS_BTN1,
                                        TG(LAYER_CONTROL), KC_NO ),
    // Layer for all of the customization options.
    [LAYER_CONTROL] = LAYOUT(           PKC_BLINKY_DPI_CONFIG, PKC_ADJUST_LED_BRIGHTNESS, PKC_TGL_VERT_SCRL, PKC_TGL_HORIZ_SCRL,
                                        PKC_TGL_MIRROR, PKC_TGL_DRAG_SCRL, 
                                        TG(LAYER_CONTROL), TG(LAYER_CONTROL) ),
    // Mouse gesture table (see gesture_direction_to_col above). Never switched on.
    // Transparent keys use the built-in OS-aware actions.
    //                                  NW: Undo  N: Play/Pause    NE: Redo  E: Next desktop
    [LAYER_GESTURES] = LAYOUT(          C(KC_Z),  KC_MPLY,         _______,  _______,
    //                                  W: Prev desktop  SE: Paste
                                        _______,         C(KC_V),
    //                                  SW: Cut   S: Copy
                                        C(KC_X),  C(KC_C) ),
    [4] = LAYOUT( _______, _______, _______, _______, _______, _______, _______, _______ ),
    [5] = LAYOUT( _______, _______, _______, _______, _______, _______, _______, _______ ),
    [6] = LAYOUT( _______, _______, _______, _______, _______, _______, _______, _______ ),
    [7] = LAYOUT( _______, _______, _______, _______, _______, _______, _______, _______ )
};

/* Wheel map, editable in Vial: { left wheel, right wheel }, each as
   ENCODER_CCW_CW(counter-clockwise keycode, clockwise keycode).
   "Clockwise" is the direction that turns the volume up.
   PKC_WHEEL_VSCROLL / PKC_WHEEL_HSCROLL give the stock smooth scrolling. */
#define WHEEL_VOLUME  ENCODER_CCW_CW(KC_VOLD, KC_VOLU)
#define WHEEL_VSCROLL ENCODER_CCW_CW(PKC_WHEEL_VSCROLL, PKC_WHEEL_VSCROLL)
#define WHEEL_TRNS    ENCODER_CCW_CW(_______, _______)
const uint16_t PROGMEM encoder_map[][NUM_ENCODERS][NUM_DIRECTIONS] = {
    //                                  Left wheel     Right wheel
    [LAYER_NAV_RIGHT_HANDED] =        { WHEEL_VSCROLL, WHEEL_VOLUME  },
    [LAYER_NAV_LEFT_HANDED]  =        { WHEEL_VOLUME,  WHEEL_VSCROLL },
    [LAYER_CONTROL]          =        { WHEEL_VOLUME,  WHEEL_VOLUME  },
    [LAYER_GESTURES]         =        { WHEEL_TRNS,    WHEEL_TRNS    },
    [4]                      =        { WHEEL_TRNS,    WHEEL_TRNS    },
    [5]                      =        { WHEEL_TRNS,    WHEEL_TRNS    },
    [6]                      =        { WHEEL_TRNS,    WHEEL_TRNS    },
    [7]                      =        { WHEEL_TRNS,    WHEEL_TRNS    },
};

/* Custom encoder driver: the wheels are read in pointing_device_task_user(),
   which queues encoder events itself. Nothing to do here. */
void encoder_driver_init(void) {}
void encoder_driver_task(void) {}

/* Called whenever layers are modified. */
layer_state_t layer_state_set_user(layer_state_t state) {
    /* Set layer colours. */
    switch (get_highest_layer(state)) {
        case LAYER_NAV_RIGHT_HANDED:
            rgblight_set_layer_state(RIGHTY_NAV_LAYER_COLOUR, true);
            
            rgblight_set_layer_state(LEFTY_NAV_LAYER_COLOUR, false);
            rgblight_set_layer_state(CONTROL_LAYER_COLOUR, false);            

            dprintf("change layer: right-handed nav\n");
            break;
        case LAYER_NAV_LEFT_HANDED:
            rgblight_set_layer_state(LEFTY_NAV_LAYER_COLOUR, true);

            rgblight_set_layer_state(RIGHTY_NAV_LAYER_COLOUR, false);
            rgblight_set_layer_state(CONTROL_LAYER_COLOUR, false);  

            dprintf("change layer: left-handed nav\n");
            break;
        case LAYER_CONTROL:
            rgblight_set_layer_state(CONTROL_LAYER_COLOUR, true);
            
            rgblight_set_layer_state(RIGHTY_NAV_LAYER_COLOUR, false);
            rgblight_set_layer_state(LEFTY_NAV_LAYER_COLOUR, false); 

            dprintf("change layer: control\n");
            break;
        default:
            rgblight_setrgb(RGB_CYAN);
            dprintf("change layer: oopsie, invalid layer!\n");
            break;
    }
    return state;
}

/* Runs before VIA checks its EEPROM magic. If the saved keymap belongs to this
   VIAL_KEYMAP_VERSION, mark it valid for this build so it isn't wiped. */
void via_init_kb(void) {
    persistent_t saved;
    if( !eeconfig_is_user_datablock_valid() ) {
        return;
    }
    eeconfig_read_user_datablock(&saved, 0, sizeof(saved));
    user_config_t cfg = { .raw = saved.user_config_raw };
    if( cfg.config_version == USER_CONFIG_VERSION && cfg.keymap_version == VIAL_KEYMAP_VERSION ) {
        via_eeprom_set_valid(true);
    }
}

/* Set sane defaults when EEPROM is reset. */
void eeconfig_init_user(void) {

    user_config.raw = 0;

    user_config.left_handed = false;                // Right-handed (layer 0) by default.
    user_config.horizontal_scroll_arrows = false;   // False = Scroll events, True = left/right arrows.
    user_config.vertical_scroll_arrows = false;     // False = Scroll events, True = up/down arrows.
    user_config.vertical_smooth = false;            // Notched scroll: works in games and every app.
    user_config.horizontal_smooth = false;
    user_config.drag_scroll_mode = true;            // Press to toggle on/off.
    user_config.config_version = USER_CONFIG_VERSION;

    led_config_defaults();                          // Stock colours, full brightness.
    persist.user_config_raw = user_config.raw;

    eeconfig_update_user_datablock(&persist, 0, sizeof(persist));
}

void keyboard_pre_init_user(void) {

    /* Set up GPIO for both TMAG sensors. */
    gpio_set_pin_output_push_pull(TMAG5273_D0_PWR_PIN);
    gpio_set_pin_output_push_pull(TMAG5273_D1_PWR_PIN);
    gpio_write_pin_low(TMAG5273_D0_PWR_PIN);
    gpio_write_pin_low(TMAG5273_D1_PWR_PIN);

}

void keyboard_post_init_user(void) {
    /* ============================ Debug Setup ============================ */

    /* If you turn these on, also uncomment CONSOLE_ENABLE = yes in
       post_rules.mk! */
    //debug_enable = true;
    //debug_matrix=true;
    //debug_keyboard=true;
    //debug_mouse=true;

    /* ========================== Scroll Wheel Setup ======================= */

    /* Start up the two wheels. */
    tmag5273_init();

    /* Init TMAG5273 D0 (left wheel) */
    gpio_write_pin_high(TMAG5273_D0_PWR_PIN);
    wait_us(370);  // TMAG tstart_power_up, plus 100us margin
    tmag5273_init_device(TMAG5273_D0_I2C_ADDRESS);
    wait_ms(20);
    leftwheel_current_position = tmag5273_get_angle(TMAG5273_D0_I2C_ADDRESS);
    leftwheel_deadzone_center = leftwheel_current_position;


    /* Init TMAG5273 D1 (right wheel) */
    gpio_write_pin_high(TMAG5273_D1_PWR_PIN);
    wait_us(370);  // TMAG tstart_power_up, plus 100us margin
    tmag5273_init_device(TMAG5273_D1_I2C_ADDRESS);
    wait_ms(20);
    rightwheel_current_position = tmag5273_get_angle(TMAG5273_D1_I2C_ADDRESS);
    rightwheel_deadzone_center = rightwheel_current_position;


    /* =================== Persistent Configuration Setup ================== */

    /* Load up configuration details from the EEPROM. Settings saved by the
       stock firmware or an older build of this one meant different things
       (e.g. which hand is the default), so start fresh from the defaults once. */
    if( eeconfig_is_user_datablock_valid() ) {
        eeconfig_read_user_datablock(&persist, 0, sizeof(persist));
        user_config.raw = persist.user_config_raw;
    }
    else {
        user_config.raw = 0;
    }
    if( user_config.config_version != USER_CONFIG_VERSION ) {
        eeconfig_init_user();
    }
    else if( !user_config.led_layout_v2 ) {
        migrate_led_layout();
    }
    /* The Vial keymap now matches this build (kept, or just reset to the
       defaults by VIA); remember that for the next update. */
    if( user_config.keymap_version != VIAL_KEYMAP_VERSION ) {
        user_config.keymap_version = VIAL_KEYMAP_VERSION;
        save_user_config();
    }

    /* Set the startup layer based on handed-ness. Layer 0 (right-handed) is
       always on and is the default; layer 1 goes on top for left-handed. */
    if( user_config.left_handed ) {
        layer_on(LAYER_NAV_LEFT_HANDED);
    }

    /* Start the LED idle timer. */
    last_activity = timer_read32();


    /* ============================ Lighting Setup ========================= */

    /* Enable the LED layers. */
    rgblight_layers = my_rgb_layers;

    /* Enable RGB lighting for layer indicators. */
    rgblight_enable_noeeprom();
    rgblight_mode_noeeprom(RGBLIGHT_MODE_STATIC_LIGHT);

    /* Load the saved colours and brightness. */
    apply_led_config();
}  

/* Scroll type for the Wheel V-Scrl / H-Scrl wheels, per axis. Cycled with
   the control layer's Toggle Vertical / Horizontal Scroll Type keys:
     notched (3 blinks) -> smooth (2 blinks) -> arrows (1 blink) -> notched.
   Notched sends one full wheel notch at a time like a normal mouse, which
   game menus and other apps that ignore partial scroll steps need. Smooth is
   Ploopy's hi-res scrolling. */
typedef enum { SCROLL_NOTCHED, SCROLL_SMOOTH, SCROLL_ARROWS } scroll_mode_t;

static scroll_mode_t get_scroll_mode(bool vertical) {
    bool arrows = vertical ? user_config.vertical_scroll_arrows : user_config.horizontal_scroll_arrows;
    bool smooth = vertical ? user_config.vertical_smooth        : user_config.horizontal_smooth;
    return arrows ? SCROLL_ARROWS : smooth ? SCROLL_SMOOTH : SCROLL_NOTCHED;
}

static void cycle_scroll_mode(bool vertical) {
    scroll_mode_t next;
    switch( get_scroll_mode(vertical) ) {
        case SCROLL_NOTCHED: next = SCROLL_SMOOTH;  break;
        case SCROLL_SMOOTH:  next = SCROLL_ARROWS;  break;
        default:             next = SCROLL_NOTCHED; break;
    }
    if( vertical ) {
        user_config.vertical_scroll_arrows = (next == SCROLL_ARROWS);
        user_config.vertical_smooth        = (next == SCROLL_SMOOTH);
    }
    else {
        user_config.horizontal_scroll_arrows = (next == SCROLL_ARROWS);
        user_config.horizontal_smooth        = (next == SCROLL_SMOOTH);
    }
    save_user_config();

    /* 1 blink = arrows, 2 = smooth, 3 = notched. */
    uint8_t blinks = (next == SCROLL_ARROWS) ? 1 : (next == SCROLL_SMOOTH) ? 2 : 3;
    rgblight_blink_layer_repeat(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT, blinks);
    dprintf("%s scroll = %s.\n", vertical ? "Vert." : "Horiz.",
            next == SCROLL_ARROWS ? "arrows" : next == SCROLL_SMOOTH ? "smooth" : "notched");
}

bool process_record_user(uint16_t keycode, keyrecord_t* record) {
    /* Any button counts as using the A+ (wakes LEDs from the idle timeout). */
    led_note_activity();
    led_click_event(record->event.pressed);

    switch (keycode) {
        case PKC_TGL_MIRROR:
            if (record->event.pressed) {
                /* Toggle handed-ness, record new state to EEPROM. */
                user_config.left_handed ^= 1;
                save_user_config();

                /* Activate the correct navigation layer and blink the LEDs.
                   1 blink = right-handed, 2 blinks = left-handed. */
                if( !user_config.left_handed ) {
                    dprintf( "Righty nav mode.\n");
                    layer_off(LAYER_NAV_LEFT_HANDED);
                    rgblight_blink_layer(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT*2);
                }
                else {
                    dprintf( "Lefty nav mode.\n");
                    layer_on(LAYER_NAV_LEFT_HANDED);
                    rgblight_blink_layer_repeat(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT, 2);
                }
            }
            return true;
        case PKC_LED_TOGGLE:
            if (record->event.pressed) {
                /* Off -> on also undoes the lock-screen "off", in case the
                   host tool isn't running any more. */
                if( led_manual_off || led_host_off ) {
                    led_manual_off = false;
                    led_host_off   = false;
                }
                else {
                    led_manual_off = true;
                }
                apply_led_config();
            }
            return false;
        case PKC_SCROLL_SPEED:
            if (record->event.pressed) {
                user_config.scroll_speed_idx = (user_config.scroll_speed_idx + 1) % 4;
                save_user_config();
                rgblight_blink_layer_repeat(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT, SCROLL_SPEED());
                dprintf("Scroll speed = %dx\n", SCROLL_SPEED());
            }
            return true;
        case PKC_TGL_VERT_SCRL:
        case PKC_TGL_HORIZ_SCRL:
            if (record->event.pressed) {
                cycle_scroll_mode(keycode == PKC_TGL_VERT_SCRL);
            }
            return true;
        case PKC_TGL_DRAG_SCRL:
            if (record->event.pressed) {
                user_config.drag_scroll_mode ^= 1;
                save_user_config();

                if( user_config.drag_scroll_mode ) {
                    rgblight_blink_layer(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT*2);
                    dprintf("Drag scroll: toggle to activate.\n");
                }
                else {
                    rgblight_blink_layer_repeat(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT, 2);
                    dprintf("Drag scroll: hold to activate.\n");
                }
            }
            return true;
        case PKC_GESTURE:
            if (record->event.pressed) {
                /* Send correct gesture mode activation based on preference. */
                pointing_device_gestures_start();
                rgblight_set_layer_state(GESTURE_LAYER_COLOUR, true);
            }
            /* Switch is released. */
            else {
                pointing_device_gestures_end();
                rgblight_set_layer_state(GESTURE_LAYER_COLOUR, false);
            }
            return true; 
        case PKC_DRAG_SCROLL:
            if( user_config.drag_scroll_mode ) {
                if (record->event.pressed) {
                    toggle_drag_scroll();
                }
            }
            /* Press and hold mode. */
            else {
                is_drag_scroll = record->event.pressed;
            }
            return true;
        case PKC_ADJUST_LED_BRIGHTNESS:
            /* Step through 25/50/75/100% brightness, wrapping to 25%.
               If the LEDs were switched off in Vial, turn them back on. */
            if (record->event.pressed) {
                uint8_t step = persist.led_brightness / RGBLIGHT_VAL_STEP;   /* 0-4 */
                if( user_config.leds_off ) {
                    user_config.leds_off = false;
                    if( step == 0 ) step = 1;
                }
                else {
                    step = (step >= 4) ? 1 : step + 1;
                }
                persist.led_brightness = (step >= 4) ? RGBLIGHT_LIMIT_VAL : step * RGBLIGHT_VAL_STEP;
                led_manual_off = false;
                apply_led_config();
                save_led_config();

                dprintf("Adjusted LED brightness. Current brightness = %d/255\n", persist.led_brightness);
            }
            return true;
        case PKC_BLINKY_DPI_CONFIG:
            if (record->event.pressed) {
                cycle_dpi();

                dprintf("DPI changed. Current DPI = %d\n", dpi_array[keyboard_config.dpi_config]);
                rgblight_blink_layer_repeat(OPTION_CHANGED_LAYER_COLOUR, OPTION_CHANGE_BLINK_TIMEOUT, keyboard_config.dpi_config + 1);
            }
            return true;         
        case PKC_WHEEL_VSCROLL:
        case PKC_WHEEL_HSCROLL:
        case PKC_WHEEL_V_NOTCHED:
        case PKC_WHEEL_V_SMOOTH:
        case PKC_WHEEL_H_NOTCHED:
        case PKC_WHEEL_H_SMOOTH:
            /* Only meaningful on a wheel; handled in pointing_device_task_user(). */
            return false;
        default:
            return true;
    }
}

/* ============================== Scroll wheels ==============================

   Each wheel (0 = left, 1 = right) does whatever its slot in the encoder map
   says for the current layer, so both wheels can be remapped in Vial:

   - PKC_WHEEL_VSCROLL / PKC_WHEEL_HSCROLL: scroll in the type chosen with the
     control layer's toggles (notched, smooth or arrows; default notched).
   - PKC_WHEEL_V_NOTCHED / _V_SMOOTH / _H_NOTCHED / _H_SMOOTH: scroll in that
     fixed type, ignoring the toggles. This is the Vial "setting".
   In the CW slot a scroll keycode scrolls normally; placed in only the CCW
   slot it scrolls reversed.
   - Anything else: every TMAG5273_VOLUME_SCROLL_TICK_SIZE of rotation taps
     the CW or CCW keycode, the same step size as the stock volume wheel.

   Positive wheel delta is "clockwise": the direction that turned the volume
   up and scrolled down on the stock firmware. */

typedef enum {
    WHEEL_ROLE_KEYS = 0,
    WHEEL_ROLE_VSCROLL,
    WHEEL_ROLE_HSCROLL
} wheel_role_t;

#define NUM_WHEELS 2

/* Matrix columns of the wheel buttons; a wheel is ignored while pressed. */
static const uint8_t wheel_button_col[NUM_WHEELS] = { 6, 7 };

static int16_t wheel_key_tick[NUM_WHEELS]    = { 0, 0 };
static int16_t wheel_arrow_tick[NUM_WHEELS]  = { 0, 0 };
static int16_t wheel_lowres_tick[NUM_WHEELS] = { 0, 0 };

uint32_t leftwheel_timeout = 0;
uint32_t rightwheel_timeout = 0;

/* Look up the wheel's keycode on the highest active layer that isn't
   transparent for it, like QMK does for keys. */
static uint16_t wheel_keycode(uint8_t index, bool clockwise) {
    keypos_t pos = { .row = clockwise ? KEYLOC_ENCODER_CW : KEYLOC_ENCODER_CCW, .col = index };
    return keymap_key_to_keycode(layer_switch_get_layer(pos), pos);
}

/* What a scroll keycode means: axis, and a fixed scroll type if it has one. */
static bool scroll_keycode_info(uint16_t kc, wheel_role_t *role, int8_t *fixed_mode) {
    *fixed_mode = -1;   /* -1 = follow the control-layer toggle. */
    switch( kc ) {
        case PKC_WHEEL_VSCROLL:   *role = WHEEL_ROLE_VSCROLL; return true;
        case PKC_WHEEL_HSCROLL:   *role = WHEEL_ROLE_HSCROLL; return true;
        case PKC_WHEEL_V_NOTCHED: *role = WHEEL_ROLE_VSCROLL; *fixed_mode = SCROLL_NOTCHED; return true;
        case PKC_WHEEL_V_SMOOTH:  *role = WHEEL_ROLE_VSCROLL; *fixed_mode = SCROLL_SMOOTH;  return true;
        case PKC_WHEEL_H_NOTCHED: *role = WHEEL_ROLE_HSCROLL; *fixed_mode = SCROLL_NOTCHED; return true;
        case PKC_WHEEL_H_SMOOTH:  *role = WHEEL_ROLE_HSCROLL; *fixed_mode = SCROLL_SMOOTH;  return true;
        default: return false;
    }
}

static wheel_role_t wheel_role(uint8_t index, bool *reversed, int8_t *fixed_mode) {
    wheel_role_t role;

    *reversed = false;
    if( scroll_keycode_info(wheel_keycode(index, true), &role, fixed_mode) ) return role;
    *reversed = true;
    if( scroll_keycode_info(wheel_keycode(index, false), &role, fixed_mode) ) return role;
    *reversed = false;
    *fixed_mode = -1;
    return WHEEL_ROLE_KEYS;
}

/* Turn one wheel's movement into keys or scroll for this report. */
static void process_wheel(uint8_t index, int16_t delta, int16_t deadzone_distance, report_mouse_t *mouse_report) {

    /* Ignore a wheel while its button is held down, like the stock firmware. */
    if( matrix_is_on(0, wheel_button_col[index]) ) {
        wheel_key_tick[index] = 0;
        return;
    }

    bool reversed;
    int8_t fixed_mode;
    wheel_role_t role = wheel_role(index, &reversed, &fixed_mode);

    /* ---- Key mode: tap the encoder-map keycode every tick. ---- */
    if( role == WHEEL_ROLE_KEYS ) {
        wheel_key_tick[index] += delta;
        if( wheel_key_tick[index] > TMAG5273_VOLUME_SCROLL_TICK_SIZE ) {
            encoder_queue_event(index, true);
            wheel_key_tick[index] = 0;
        }
        else if( wheel_key_tick[index] < -TMAG5273_VOLUME_SCROLL_TICK_SIZE ) {
            encoder_queue_event(index, false);
            wheel_key_tick[index] = 0;
        }
        return;
    }

    wheel_key_tick[index] = 0;
    if( reversed ) {
        delta = -delta;
    }
    bool vertical = (role == WHEEL_ROLE_VSCROLL);

    scroll_mode_t mode = (fixed_mode >= 0) ? (scroll_mode_t)fixed_mode : get_scroll_mode(vertical);

    /* ---- Arrow mode (toggled on the control layer). Same on every OS. ---- */
    if( mode == SCROLL_ARROWS ) {
        int16_t tick_size = vertical ? TMAG5273_VERT_SCROLL_TICK_SIZE : TMAG5273_HORIZ_SCROLL_TICK_SIZE;

        wheel_arrow_tick[index] += delta;
        if( wheel_arrow_tick[index] > tick_size ) {
            tap_code(vertical ? KC_DOWN : KC_RIGHT);
            wheel_arrow_tick[index] = 0;
        }
        else if( wheel_arrow_tick[index] < -tick_size ) {
            tap_code(vertical ? KC_UP : KC_LEFT);
            wheel_arrow_tick[index] = 0;
        }
        return;
    }

    bool hires_host = (detected_host_os() == OS_WINDOWS || detected_host_os() == OS_LINUX);

    /* ---- Smooth hi-res scroll events on Windows and Linux. ---- */
    if ( mode == SCROLL_SMOOTH && hires_host ) {
        if ( deadzone_distance > (TMAG5273_WHEEL_DEADZONE - 10) ||
             deadzone_distance < (-TMAG5273_WHEEL_DEADZONE + 10) ) {
            if( vertical ) {
                mouse_report->v += -delta * SCROLL_SPEED() / TMAG5273_VERTICAL_WHEEL_SPEED_DIV;
            }
            else {
                mouse_report->h += delta * SCROLL_SPEED() / TMAG5273_HORIZONAL_WHEEL_SPEED_DIV;
            }
        }
        return;
    }

    /* ---- Notched scroll: one whole wheel notch at a time. ----
       Used in notched mode, and always on other OSes: certain operating
       systems, like MacOS, don't play well with the high-res scrolling
       implementation. For more details, see:
       https://github.com/qmk/qmk_firmware/issues/17585#issuecomment-2325248167
       Windows and Linux turn on the hi-res multiplier, so a whole notch there
       is POINTING_DEVICE_HIRES_SCROLL_MULTIPLIER (120) units, the standard
       WHEEL_DELTA that games expect; elsewhere it is 1. Each notch covers the
       same wheel rotation as 120 units of smooth scrolling. */
    int16_t notch     = hires_host ? (int16_t)pointing_device_get_hires_scroll_resolution() : 1;
    /* Rotation per notch, shrunk by the speed setting (480 at 1x, 240 at 2x). */
    int16_t tick_size = TMAG5273_LOWRES_TICK_SIZE / SCROLL_SPEED();

    /* Send every whole notch in this rotation and keep the remainder, so a
       fast spin isn't capped at one notch per report. */
    wheel_lowres_tick[index] += delta;
    int16_t notches = wheel_lowres_tick[index] / tick_size;
    if( notches != 0 ) {
        wheel_lowres_tick[index] -= notches * tick_size;
        if( vertical ) { mouse_report->v -= notches * notch; } else { mouse_report->h += notches * notch; }
    }
}

report_mouse_t pointing_device_task_user(report_mouse_t mouse_report) {
    // throttle reads
    if (timer_elapsed32(last_scroll_time) > 10) {
        uint16_t leftwheel_rawangle = tmag5273_get_angle(TMAG5273_D0_I2C_ADDRESS);
        uint16_t rightwheel_rawangle = tmag5273_get_angle(TMAG5273_D1_I2C_ADDRESS);

        int16_t leftwheel_deadzone_distance = calculate_deadzone_distance( leftwheel_rawangle, &leftwheel_deadzone_center );
        int16_t rightwheel_deadzone_distance = calculate_deadzone_distance( rightwheel_rawangle, &rightwheel_deadzone_center );

        int16_t leftwheel_delta = calculate_wheel_delta( leftwheel_rawangle, leftwheel_current_position );
        leftwheel_current_position = leftwheel_rawangle;

        int16_t rightwheel_delta = calculate_wheel_delta( rightwheel_rawangle, rightwheel_current_position );
        rightwheel_current_position = rightwheel_rawangle;

        /* If either wheel moved, we reset the timeout counter. Else, we start 
           counting inactivity. */
        if( abs(leftwheel_delta) > 2 ) { 
            leftwheel_timeout = 0;
        }
        else {
            /* Don't increment forever, you'll get rollover. */
            if( leftwheel_timeout < TMAG5273_DEADZONE_PROTECTOR_TIMEOUT ) {
                leftwheel_timeout += timer_elapsed32(last_scroll_time);
            }
        }
        if( abs(rightwheel_delta) > 2 ) { 
            rightwheel_timeout = 0; 
        }
        else {
            /* Don't increment forever, you'll get rollover. */
            if( rightwheel_timeout < TMAG5273_DEADZONE_PROTECTOR_TIMEOUT ) {
                rightwheel_timeout += timer_elapsed32(last_scroll_time);
            }
        }

        /* A clearly turned wheel counts as using the A+. The threshold is well
           above sensor noise, so a resting wheel doesn't keep the LEDs awake. */
        if( abs(leftwheel_delta) > 20 || abs(rightwheel_delta) > 20 ) {
            led_note_activity();
        }

        /* Reset the counter so we know when to next perform all this scroll processing. */
        last_scroll_time = timer_read32();

        /* If either of the wheels times out, we move the deadzone window to
           where the position is. This prevents spurious scroll events. */
        if( leftwheel_timeout >= TMAG5273_DEADZONE_PROTECTOR_TIMEOUT && 
            leftwheel_timeout < TMAG5273_DEADZONE_PROTECTOR_TIMEOUT * 2 ) {

            leftwheel_deadzone_center = leftwheel_current_position;
            dprintf("Left wheel timeout, deadzone moved to: %d\n", leftwheel_deadzone_center);
            
            /* Set the timeout to a large number so that we only shift the window once. */
            leftwheel_timeout = TMAG5273_DEADZONE_PROTECTOR_TIMEOUT * 4;
        }
        if( rightwheel_timeout >= TMAG5273_DEADZONE_PROTECTOR_TIMEOUT && 
            rightwheel_timeout < TMAG5273_DEADZONE_PROTECTOR_TIMEOUT * 2 ) {

            rightwheel_deadzone_center = rightwheel_current_position;
            dprintf("Right wheel timeout, deadzone moved to: %d\n", rightwheel_deadzone_center);
            
            /* Set the timeout to a large number so that we only shift the window once. */
            rightwheel_timeout = TMAG5273_DEADZONE_PROTECTOR_TIMEOUT * 4;
        }

        process_wheel(0, leftwheel_delta,  leftwheel_deadzone_distance,  &mouse_report);
        process_wheel(1, rightwheel_delta, rightwheel_deadzone_distance, &mouse_report);
    }

    if (mouse_report.x != 0 || mouse_report.y != 0) {
        led_note_activity();
        led_move_event();
#ifdef LED_CYCLE_ON_MOVE
        cycle_active_led_colour();
#endif
    }

    return mouse_report;
}

/* ======================= Vial Lighting tab handling =======================

   VIA_CUSTOM_LIGHTING_ENABLE (config.h) routes Vial's rgblight commands here
   instead of QMK's stock handler, so they edit the per-layer colours. */

/* Which colour slot is lit right now, and so edited by Vial's colour picker. */
static uint8_t current_led_slot(void) {
    if( rgblight_get_layer_state(GESTURE_LAYER_COLOUR) ) {
        return LED_SLOT_GESTURE;
    }
    if( rgblight_get_layer_state(DRAG_LAYER_COLOUR) ) {
        return LED_SLOT_DRAG;
    }
    if( layer_state_is(LAYER_CONTROL) ) {
        return LED_SLOT_CONTROL;
    }
    /* Moving the ball to use the colour picker shows the move colour. */
    if( user_config.led_move ) {
        return LED_SLOT_MOVE;
    }
    /* Only the click colour is ever seen in "only on click" mode. */
    if( user_config.led_click_mode == LED_CLICK_ONLY ) {
        return LED_SLOT_CLICK;
    }
    return user_config.left_handed ? LED_SLOT_LEFT : LED_SLOT_RIGHT;
}

void raw_hid_receive_kb(uint8_t *data, uint8_t length) {
    uint8_t *command_id = &data[0];
    uint8_t *value_id   = &data[1];
    uint8_t *value_data = &data[2];

    switch( *command_id ) {
        case id_lighting_get_value:
            switch( *value_id ) {
                case id_qmk_rgblight_brightness:
                    value_data[0] = persist.led_brightness;
                    break;
                case id_qmk_rgblight_effect:
                    value_data[0] = user_config.leds_off ? 0 : RGBLIGHT_MODE_STATIC_LIGHT;
                    break;
                case id_qmk_rgblight_effect_speed:
                    value_data[0] = 0;
                    break;
                case id_qmk_rgblight_color: {
                    uint8_t slot = current_led_slot();
                    value_data[0] = persist.led_colour[slot][0];
                    value_data[1] = persist.led_colour[slot][1];
                    break;
                }
                default:
                    *command_id = id_unhandled;
                    return;
            }
            return;

        case id_lighting_set_value:
            switch( *value_id ) {
                case id_qmk_rgblight_brightness:
                    persist.led_brightness = value_data[0];
                    break;
                case id_qmk_rgblight_effect:
                    /* "All Off" switches the LEDs off; every other effect is solid. */
                    user_config.leds_off = (value_data[0] == 0);
                    break;
                case id_qmk_rgblight_effect_speed:
                    return;   /* No animated effects. */
                case id_qmk_rgblight_color: {
                    uint8_t slot = current_led_slot();
                    persist.led_colour[slot][0] = value_data[0];
                    persist.led_colour[slot][1] = value_data[1];
                    break;
                }
                default:
                    *command_id = id_unhandled;
                    return;
            }
            /* Wake from the idle timeout so the change can be seen. */
            last_activity = timer_read32();
            led_idle_off  = false;
            apply_led_config();
            schedule_led_save();
            return;

        case id_lighting_save:
            save_led_config();
            return;

        case ID_APLUS_LED_CMD:
            /* From the host tool: LEDs off while the computer is locked. */
            switch( *value_id ) {
                case APLUS_LED_SET_HOST: {
                    bool off = (value_data[0] != 0);
                    if( off != led_host_off ) {
                        led_host_off = off;
                        if( !off ) {
                            /* Unlocking means someone is at the computer. */
                            last_activity = timer_read32();
                            led_idle_off  = false;
                        }
                        apply_led_config();
                    }
                    value_data[0] = led_host_off;
                    return;
                }
                case APLUS_LED_GET:
                    value_data[0] = led_host_off;
                    value_data[1] = user_config.leds_off || led_manual_off || led_idle_off || led_host_off;
                    value_data[2] = led_override;
                    value_data[3] = led_blinking;
                    value_data[4] = user_config.led_click_mode;
                    value_data[5] = persist.led_idle_minutes;
                    value_data[6] = user_config.led_move;
                    return;
                case APLUS_LED_SET_COLOUR: {
                    uint8_t slot = value_data[0];
                    if( slot == APLUS_LED_SLOT_CURRENT ) {
                        slot = user_config.left_handed ? LED_SLOT_LEFT : LED_SLOT_RIGHT;
                    }
                    if( slot >= NUM_LED_SLOTS ) {
                        *command_id = id_unhandled;
                        return;
                    }
                    persist.led_colour[slot][0] = value_data[1];
                    persist.led_colour[slot][1] = value_data[2];
                    apply_led_config();
                    schedule_led_save();
                    return;
                }
                case APLUS_LED_OVERRIDE:
                    led_override       = (value_data[0] != 0);
                    led_override_hs[0] = value_data[1];
                    led_override_hs[1] = value_data[2];
                    apply_led_config();
                    return;
                case APLUS_LED_BLINK:
                    led_blink_hs[0]   = value_data[0];
                    led_blink_hs[1]   = value_data[1];
                    led_blink_left    = value_data[2];
                    led_blink_endless = (value_data[2] == 0);
                    led_blink_on_ms   = (value_data[3] ? value_data[3] : 25) * 10;
                    led_blink_off_ms  = (value_data[4] ? value_data[4] : 25) * 10;
                    led_blinking      = true;
                    led_blink_lit     = true;
                    led_blink_timer   = timer_read32();
                    apply_led_config();
                    return;
                case APLUS_LED_CLICK_MODE:
                    if( value_data[0] < NUM_LED_CLICK_MODES ) {
                        user_config.led_click_mode = value_data[0];
                        apply_led_config();
                        schedule_led_save();
                    }
                    value_data[0] = user_config.led_click_mode;
                    return;
                case APLUS_LED_MOVE:
                    /* [set?, on]; replies with the current setting. */
                    if( value_data[0] ) {
                        user_config.led_move = (value_data[1] != 0);
                        apply_led_config();
                        schedule_led_save();
                    }
                    value_data[1] = user_config.led_move;
                    return;
                case APLUS_LED_IDLE_TIMEOUT:
                    /* [set?, minutes]; replies with the current minutes. */
                    if( value_data[0] ) {
                        persist.led_idle_minutes = value_data[1];
                        led_note_activity();
                        schedule_led_save();
                    }
                    value_data[1] = persist.led_idle_minutes;
                    return;
                case APLUS_LED_VERSION: {
                    /* Build date YYYYMMDD (big-endian), then the git hash
                       as a NUL-terminated string. */
                    static const char git[] = APLUS_FW_GIT;
                    uint32_t date = APLUS_FW_DATE;
                    value_data[0] = date >> 24;
                    value_data[1] = date >> 16;
                    value_data[2] = date >> 8;
                    value_data[3] = date;
                    memset(&value_data[4], 0, 26);
                    memcpy(&value_data[4], git, sizeof(git) < 26 ? sizeof(git) : 25);
                    return;
                }
                case APLUS_LED_BOOTLOADER:
                    /* Needs the word "BOOT", so a stray report can't do it. */
                    if( memcmp(value_data, "BOOT", 4) != 0 ) {
                        *command_id = id_unhandled;
                        return;
                    }
                    bootloader_pending = true;
                    bootloader_timer   = timer_read32();
                    return;
                case APLUS_LED_BLINK_STOP:
                    if( led_blinking ) {
                        led_blinking = false;
                        apply_led_config();
                    }
                    return;
                default:
                    *command_id = id_unhandled;
                    return;
            }

        default:
            *command_id = id_unhandled;
            return;
    }
}

/* Save LED changes from Vial a moment after the last one, so dragging the
   brightness slider doesn't write the flash on every step. */
void housekeeping_task_user(void) {
    if( led_save_pending && timer_elapsed32(led_save_timer) > LED_SAVE_DELAY_MS ) {
        save_led_config();
    }
    led_idle_task();
    led_blink_task();
    led_click_task();
    led_move_task();
    led_drag_task();
    bootloader_task();
}
