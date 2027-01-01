#ifndef GIZLET_J2ME_INPUT_H
#define GIZLET_J2ME_INPUT_H

#include <stdint.h>

#define J2ME_PHONE_KEYS 20
#define J2ME_DEFAULT_DEADZONE_LEFT_PCT 20
#define J2ME_TRIGGER_THRESHOLD 16384

/* FreeJ2ME-Plus Libretro key indices (0..19):
 * 0:Up, 1:Down, 2:Left, 3:Right, 4:Num9, 5:Num7, 6:Num0, 7:Fire,
 * 8:RightSoft, 9:LeftSoft, 10:Num1, 11:Num3, 12:Star(*), 13:Pound(#),
 * 14:Num2, 15:Num4, 16:Num6, 17:Num8, 18:Num5, 19:CLR
 */
enum j2me_phone_key {
    PK_UP = 0,
    PK_DOWN = 1,
    PK_LEFT = 2,
    PK_RIGHT = 3,
    PK_NUM9 = 4,
    PK_NUM7 = 5,
    PK_NUM0 = 6,
    PK_FIRE = 7,
    PK_RSOFT = 8,
    PK_LSOFT = 9,
    PK_NUM1 = 10,
    PK_NUM3 = 11,
    PK_STAR = 12,
    PK_POUND = 13,
    PK_NUM2 = 14,
    PK_NUM4 = 15,
    PK_NUM6 = 16,
    PK_NUM8 = 17,
    PK_NUM5 = 18,
    PK_CLR = 19,
};

/* Canonical bindable physical positions on Gizlet OS's Xbox 360 virtual gamepad
 * (Microsoft X-Box 360 pad, 045e:028e v0x0110, standard Linux xpad wire codes).
 * GUIDE (BTN_MODE / b8 / Fn) is strictly excluded and reserved for Gizlet OS. */
enum j2me_phys_pos {
    J2ME_POS_SOUTH = 0,      /* SDL_CONTROLLER_BUTTON_A (BTN_SOUTH, b0) */
    J2ME_POS_EAST,           /* SDL_CONTROLLER_BUTTON_B (BTN_EAST,  b1) */
    J2ME_POS_WEST,           /* SDL_CONTROLLER_BUTTON_X (BTN_NORTH, b2) */
    J2ME_POS_NORTH,          /* SDL_CONTROLLER_BUTTON_Y (BTN_WEST,  b3) */
    J2ME_POS_BACK,           /* SDL_CONTROLLER_BUTTON_BACK          b6  */
    J2ME_POS_START,          /* SDL_CONTROLLER_BUTTON_START         b7  */
    J2ME_POS_LEFT_STICK,     /* SDL_CONTROLLER_BUTTON_LEFTSTICK     b9  */
    J2ME_POS_RIGHT_STICK,    /* SDL_CONTROLLER_BUTTON_RIGHTSTICK    b10 */
    J2ME_POS_LEFT_SHOULDER,  /* SDL_CONTROLLER_BUTTON_LEFTSHOULDER  b4  */
    J2ME_POS_RIGHT_SHOULDER, /* SDL_CONTROLLER_BUTTON_RIGHTSHOULDER b5  */
    J2ME_POS_DPAD_UP,        /* SDL_CONTROLLER_BUTTON_DPAD_UP      h0.1 */
    J2ME_POS_DPAD_DOWN,      /* SDL_CONTROLLER_BUTTON_DPAD_DOWN    h0.4 */
    J2ME_POS_DPAD_LEFT,      /* SDL_CONTROLLER_BUTTON_DPAD_LEFT    h0.8 */
    J2ME_POS_DPAD_RIGHT,     /* SDL_CONTROLLER_BUTTON_DPAD_RIGHT   h0.2 */
    J2ME_POS_LEFT_TRIGGER,   /* SDL_CONTROLLER_AXIS_TRIGGERLEFT     a2  */
    J2ME_POS_RIGHT_TRIGGER,  /* SDL_CONTROLLER_AXIS_TRIGGERRIGHT    a5  */
    J2ME_POS_COUNT
};

struct j2me_input_map {
    uint16_t phone_pos_mask[J2ME_PHONE_KEYS];
    int deadzone_left; /* 0..29490 (0..90% of 32767), default 6553 (20%) */
};

/* Initializes map to Gizlet default Nintendo-diamond positions and 20% left deadzone. */
void j2me_input_map_default(struct j2me_input_map *map);

/* Maps a canonical gizlet/device-input physical position name to enum j2me_phys_pos,
 * or returns -1 for unknown names and "guide" (Fn). */
int j2me_phys_pos_from_name(const char *name);

/* Parses /save/config/freej2me/input.cfg text into map (starting from defaults).
 * Reads deadzone_left_pct and all 16 resolved btn_* bindings without re-applying swap_ab. */
void j2me_input_map_parse(const char *cfg_text, struct j2me_input_map *map);

/* Loads input.cfg from path into map (initializing defaults first).
 * Returns 0 on success, -1 if path is empty or unreadable (defaults preserved). */
int j2me_input_map_load_file(const char *path, struct j2me_input_map *map);

/* Converts left analog stick (lx, ly) with deadzone to 4-way J2ME numeric pad flags:
 * out_dir[0]=Num2(up), out_dir[1]=Num8(down), out_dir[2]=Num4(left), out_dir[3]=Num6(right). */
void j2me_input_stick_to_dir(int16_t lx, int16_t ly, int deadzone, uint8_t out_dir[4]);

/* Resolves one frame's combined keyboard, gamepad position bitmask, and left-stick
 * directions into FreeJ2ME phone key states (0 or 1 for keys 0..19). */
void j2me_input_resolve_frame(const struct j2me_input_map *map,
                              const uint8_t kb_active[J2ME_PHONE_KEYS],
                              uint16_t pad_pos_mask,
                              const uint8_t stick_active[4],
                              uint8_t out_keys[J2ME_PHONE_KEYS]);

#endif /* GIZLET_J2ME_INPUT_H */
