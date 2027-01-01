#ifndef GIZLET_J2ME_CFG_H
#define GIZLET_J2ME_CFG_H

#include <stddef.h>

#define J2ME_DEFAULT_WIDTH 240
#define J2ME_DEFAULT_HEIGHT 320
#define J2ME_DEFAULT_FPS 60
#define J2ME_DEFAULT_PHONE 0
#define J2ME_DEFAULT_ROTATE 0
#define J2ME_MIN_DIM 64
#define J2ME_MAX_DIM 1024

#define J2ME_DEFAULT_DEADZONE_LEFT_PCT 20
#define J2ME_DEFAULT_DEADZONE_RIGHT_PCT 18
#define J2ME_CFG_POS_MAX 192

enum j2me_gizlet_btn {
    J2ME_BTN_UP = 0,
    J2ME_BTN_DOWN,
    J2ME_BTN_LEFT,
    J2ME_BTN_RIGHT,
    J2ME_BTN_A,
    J2ME_BTN_B,
    J2ME_BTN_X,
    J2ME_BTN_Y,
    J2ME_BTN_L1,
    J2ME_BTN_R1,
    J2ME_BTN_L2,
    J2ME_BTN_R2,
    J2ME_BTN_SELECT,
    J2ME_BTN_START,
    J2ME_BTN_L3,
    J2ME_BTN_R3,
    J2ME_BTN_COUNT
};

struct j2me_input_cfg {
    int swap_ab;
    int deadzone_left_pct;  /* 0..90, default 20 (matches gizlet/device-input 0.2) */
    int deadzone_right_pct; /* 0..90, default 18 (matches gizlet/device-input 0.18) */
    /* Sanitized CSV of canonical physical positions per Gizlet button ("guide" excluded). */
    char gamepad[J2ME_BTN_COUNT][J2ME_CFG_POS_MAX];
};

struct j2me_run_opts {
    int width;
    int height;
    int rotate;    /* 0, 90, 180, 270 */
    int fps;       /* 0 (unlimited) or 10..120 */
    int phone;     /* 0..12 FreeJ2ME-Plus key layout */
    int sound;     /* 1 = on, 0 = off */
    char scale[16]; /* "nearest" or "linear" */
};

/* Returns 1 if pos is one of the 16 bindable canonical gamepad position names
 * (excluding "guide", which is strictly reserved for Gizlet OS), 0 otherwise. */
int j2me_is_valid_gamepad_pos(const char *pos);

/* Initialize run options to defaults. */
void j2me_run_opts_default(struct j2me_run_opts *opts);

/* Parse optional runtime arguments (e.g. --width 240 --height 320 --rotate 90).
 * Returns 0 on success, -1 on invalid option value. Unknown arguments are
 * copied into passthrough (up to max_passthrough) and *n_passthrough is updated. */
int j2me_parse_extra_args(int argc, char *const *argv,
                          struct j2me_run_opts *opts,
                          const char **passthrough, int max_passthrough,
                          int *n_passthrough,
                          char *err_buf, size_t err_cap);

/* Resolve the mounted io.gizlet.runtime-java8 root path.
 * Checks override_env (GIZLET_JAVA8_ROOT) first, then parses runtimes_json
 * (GIZLET_RUNTIMES_JSON) matching id == "io.gizlet.runtime-java8" or a
 * mount_names entry of "jre8.squashfs", "zulu8.squashfs", or
 * "zulu8.86.0.25-ca-jdk8.0.452-linux.squashfs".
 * Returns 0 on success (writing an absolute path into out), -1 if not found or invalid. */
int j2me_resolve_java8_root(const char *override_env,
                            const char *runtimes_json,
                            char *out, size_t out_cap);

/* Parse `gizlet input resolve --sh` output and optional GIZLET_SWAP_AB fallback. */
void j2me_parse_input_sh(const char *input_sh, const char *swap_ab_env,
                         struct j2me_input_cfg *cfg);

/* Safely create isolated directories under save_root (/save/work, /save/config/freej2me,
 * /save/data, /save/cache) refusing symlinks, and write /save/config/freej2me/input.cfg.
 * Returns 0 on success, -1 on failure. */
int j2me_apply_save_config(const char *save_root, const struct j2me_input_cfg *cfg);

#endif /* GIZLET_J2ME_CFG_H */
