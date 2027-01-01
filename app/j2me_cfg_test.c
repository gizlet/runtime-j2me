#include "j2me_cfg.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void test_resolve_java8_root(void) {
    char out[512];

    /* 1. Explicit override wins */
    assert(j2me_resolve_java8_root("/custom/java8", "[]", out, sizeof(out)) == 0);
    assert(strcmp(out, "/custom/java8") == 0);

    /* 2. Relative override rejected */
    assert(j2me_resolve_java8_root("relative/java8", NULL, out, sizeof(out)) != 0);

    /* 3. Match by id == io.gizlet.runtime-java8 */
    const char *json1 =
        "["
        "  {\"id\":\"io.gizlet.runtime-westonpack\",\"mount_names\":[\"weston.squashfs\"],\"path\":\"/run/gizlet/mnt/weston\"},"
        "  {\"id\":\"io.gizlet.runtime-java8\",\"mount_names\":[\"jre8.squashfs\",\"zulu8.squashfs\"],\"path\":\"/run/gizlet/mnt/io.gizlet.runtime-java8\"}"
        "]";
    assert(j2me_resolve_java8_root(NULL, json1, out, sizeof(out)) == 0);
    assert(strcmp(out, "/run/gizlet/mnt/io.gizlet.runtime-java8") == 0);

    /* 4. Match by mount_names when id differs, plus escaped path characters */
    const char *json2 =
        "["
        "  {\"mount_names\":[\"foo.sqfs\",\"jre8.squashfs\"],\"extra\":{\"nested\":[1,true,null,\"x\"]},\"path\":\"/run\\/gizlet\\/mnt\\/jre8\"}"
        "]";
    assert(j2me_resolve_java8_root(NULL, json2, out, sizeof(out)) == 0);
    assert(strcmp(out, "/run/gizlet/mnt/jre8") == 0);

    /* 5. Prefer exact id match over earlier mount_names fallback */
    const char *json3 =
        "["
        "  {\"id\":\"com.other.jre\",\"mount_names\":[\"jre8.squashfs\"],\"path\":\"/run/other\"},"
        "  {\"id\":\"io.gizlet.runtime-java8\",\"mount_names\":[\"zulu8.squashfs\"],\"path\":\"/run/exact\"}"
        "]";
    assert(j2me_resolve_java8_root(NULL, json3, out, sizeof(out)) == 0);
    assert(strcmp(out, "/run/exact") == 0);

    /* 6. Unrelated runtimes or malformed JSON fail */
    const char *json4 = "[{\"id\":\"io.gizlet.runtime-java\",\"mount_names\":[\"jre17.squashfs\"],\"path\":\"/run/java21\"}]";
    assert(j2me_resolve_java8_root(NULL, json4, out, sizeof(out)) != 0);
    assert(j2me_resolve_java8_root(NULL, "{bad", out, sizeof(out)) != 0);
    assert(j2me_resolve_java8_root(NULL, "", out, sizeof(out)) != 0);
}

static void test_parse_extra_args(void) {
    struct j2me_run_opts opts;
    j2me_run_opts_default(&opts);
    assert(opts.width == 240 && opts.height == 320 && opts.rotate == 0 && opts.fps == 60 && opts.sound == 1);

    char *argv1[] = {
        "--width", "176", "--height=220", "--rotate", "90",
        "--fps=30", "--phone", "7", "--sound=off", "--scale", "linear", "--custom-arg"
    };
    const char *pass[8];
    int np = 0;
    char err[128];
    assert(j2me_parse_extra_args(12, argv1, &opts, pass, 8, &np, err, sizeof(err)) == 0);
    assert(opts.width == 176);
    assert(opts.height == 220);
    assert(opts.rotate == 90);
    assert(opts.fps == 30);
    assert(opts.phone == 7);
    assert(opts.sound == 0);
    assert(strcmp(opts.scale, "linear") == 0);
    assert(np == 1 && strcmp(pass[0], "--custom-arg") == 0);

    char *bad_rot[] = {"--rotate", "45"};
    assert(j2me_parse_extra_args(2, bad_rot, &opts, pass, 8, &np, err, sizeof(err)) != 0);

    char *bad_w[] = {"--width", "10"};
    assert(j2me_parse_extra_args(2, bad_w, &opts, pass, 8, &np, err, sizeof(err)) != 0);
}

static void test_position_allowlist(void) {
    assert(j2me_is_valid_gamepad_pos("south") == 1);
    assert(j2me_is_valid_gamepad_pos("east") == 1);
    assert(j2me_is_valid_gamepad_pos("west") == 1);
    assert(j2me_is_valid_gamepad_pos("north") == 1);
    assert(j2me_is_valid_gamepad_pos("back") == 1);
    assert(j2me_is_valid_gamepad_pos("start") == 1);
    assert(j2me_is_valid_gamepad_pos("left_stick") == 1);
    assert(j2me_is_valid_gamepad_pos("right_stick") == 1);
    assert(j2me_is_valid_gamepad_pos("left_shoulder") == 1);
    assert(j2me_is_valid_gamepad_pos("right_shoulder") == 1);
    assert(j2me_is_valid_gamepad_pos("dpad_up") == 1);
    assert(j2me_is_valid_gamepad_pos("dpad_down") == 1);
    assert(j2me_is_valid_gamepad_pos("dpad_left") == 1);
    assert(j2me_is_valid_gamepad_pos("dpad_right") == 1);
    assert(j2me_is_valid_gamepad_pos("left_trigger") == 1);
    assert(j2me_is_valid_gamepad_pos("right_trigger") == 1);

    /* Guide / Fn and bogus tokens must never be accepted. */
    assert(j2me_is_valid_gamepad_pos("guide") == 0);
    assert(j2me_is_valid_gamepad_pos("") == 0);
    assert(j2me_is_valid_gamepad_pos(NULL) == 0);
    assert(j2me_is_valid_gamepad_pos("button_a") == 0);
}

static void test_input_defaults_and_fallbacks(void) {
    struct j2me_input_cfg cfg;

    /* 1. Default Nintendo layout (input_sh=NULL, GIZLET_SWAP_AB=0) */
    j2me_parse_input_sh(NULL, "0", &cfg);
    assert(cfg.swap_ab == 0);
    assert(cfg.deadzone_left_pct == 20);
    assert(cfg.deadzone_right_pct == 18);
    assert(strcmp(cfg.gamepad[J2ME_BTN_UP], "dpad_up") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_DOWN], "dpad_down") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_LEFT], "dpad_left") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_RIGHT], "dpad_right") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_A], "east") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_B], "south") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_X], "north") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_Y], "west") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_L1], "left_shoulder") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_R1], "right_shoulder") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_L2], "left_trigger") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_R2], "right_trigger") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_SELECT], "back") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_START], "start") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_L3], "left_stick") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_R3], "right_stick") == 0);

    /* 2. Fallback swap (input_sh=NULL, GIZLET_SWAP_AB=1): only A/B trade */
    j2me_parse_input_sh(NULL, "1", &cfg);
    assert(cfg.swap_ab == 1);
    assert(strcmp(cfg.gamepad[J2ME_BTN_A], "south") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_B], "east") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_X], "north") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_Y], "west") == 0);

    /* 3. Partial input_sh with GIZLET_SWAP_AB_RESOLVED=1 and no A/B lines stays consistent */
    j2me_parse_input_sh("GIZLET_SWAP_AB_RESOLVED=1\n", "0", &cfg);
    assert(cfg.swap_ab == 1);
    assert(strcmp(cfg.gamepad[J2ME_BTN_A], "south") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_B], "east") == 0);

    /* 4. Custom GIZLET_INPUT_CONFIG overrides GIZLET_SWAP_AB=1 without double-swap */
    const char *sh_file_override =
        "GIZLET_INPUT_VERSION=1\n"
        "GIZLET_INPUT_FROM_FILE=1\n"
        "GIZLET_SWAP_AB_RESOLVED=0\n"
        "GIZLET_GAMEPAD_A=east\n"
        "GIZLET_GAMEPAD_B=south\n"
        "GIZLET_GAMEPAD_X=north\n"
        "GIZLET_GAMEPAD_Y=west\n"
        "GIZLET_DEADZONE_LEFT=0\n"
        "GIZLET_DEADZONE_RIGHT=1.5\n";
    j2me_parse_input_sh(sh_file_override, "1", &cfg);
    assert(cfg.swap_ab == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_A], "east") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_B], "south") == 0);
    assert(cfg.deadzone_left_pct == 0);
    assert(cfg.deadzone_right_pct == 90);

    /* 5. Invalid deadzone strings keep defaults */
    j2me_parse_input_sh("GIZLET_DEADZONE_LEFT=-0.2\nGIZLET_DEADZONE_RIGHT=nan\n", "0", &cfg);
    assert(cfg.deadzone_left_pct == 20);
    assert(cfg.deadzone_right_pct == 18);
}

static void test_input_and_save_config(void) {
    struct j2me_input_cfg cfg;
    const char *sh =
        "GIZLET_INPUT_VERSION=1\n"
        "GIZLET_INPUT_FROM_FILE=1\n"
        "GIZLET_SWAP_AB_RESOLVED=1\n"
        "GIZLET_GAMEPAD_UP=dpad_up\n"
        "GIZLET_GAMEPAD_DOWN=dpad_down\n"
        "GIZLET_GAMEPAD_LEFT=dpad_left\n"
        "GIZLET_GAMEPAD_RIGHT=dpad_right\n"
        "GIZLET_GAMEPAD_A=south,west,south\n"
        "GIZLET_GAMEPAD_B=east\n"
        "GIZLET_GAMEPAD_X=guide\n"
        "GIZLET_GAMEPAD_Y='west'\n"
        "GIZLET_GAMEPAD_L1=right_shoulder\n"
        "GIZLET_GAMEPAD_R1=left_shoulder\n"
        "GIZLET_GAMEPAD_L2=left_trigger,guide\n"
        "GIZLET_GAMEPAD_R2=right_trigger\n"
        "GIZLET_GAMEPAD_SELECT=\"back\"\n"
        "GIZLET_GAMEPAD_START=start\n"
        "GIZLET_GAMEPAD_L3=\n"
        "GIZLET_GAMEPAD_R3=right_stick,bogus_token\n"
        "GIZLET_DEADZONE_LEFT=0.33\n"
        "GIZLET_DEADZONE_RIGHT=0.2\n";
    j2me_parse_input_sh(sh, "0", &cfg);
    assert(cfg.swap_ab == 1);
    assert(cfg.deadzone_left_pct == 33);
    assert(cfg.deadzone_right_pct == 20);
    assert(strcmp(cfg.gamepad[J2ME_BTN_A], "south,west") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_B], "east") == 0);
    /* Guide-only binding becomes explicitly unbound ("") and never leaks guide. */
    assert(strcmp(cfg.gamepad[J2ME_BTN_X], "") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_Y], "west") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_L1], "right_shoulder") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_R1], "left_shoulder") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_L2], "left_trigger") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_R2], "right_trigger") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_SELECT], "back") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_START], "start") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_L3], "") == 0);
    assert(strcmp(cfg.gamepad[J2ME_BTN_R3], "right_stick") == 0);

    char tmpl[] = "/tmp/j2me-cfg-test-XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);
    assert(j2me_apply_save_config(dir, &cfg) == 0);

    char cfg_path[512];
    snprintf(cfg_path, sizeof(cfg_path), "%s/config/freej2me/input.cfg", dir);
    FILE *f = fopen(cfg_path, "r");
    assert(f != NULL);
    char buf[4096];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = '\0';
    fclose(f);
    assert(strstr(buf, "swap_ab=1\n") != NULL);
    assert(strstr(buf, "deadzone_left_pct=33\n") != NULL);
    assert(strstr(buf, "deadzone_right_pct=20\n") != NULL);
    assert(strstr(buf, "btn_a=south,west\n") != NULL);
    assert(strstr(buf, "btn_b=east\n") != NULL);
    assert(strstr(buf, "btn_x=\n") != NULL);
    assert(strstr(buf, "btn_l1=right_shoulder\n") != NULL);
    assert(strstr(buf, "btn_l2=left_trigger\n") != NULL);
    assert(strstr(buf, "btn_select=back\n") != NULL);
    assert(strstr(buf, "btn_start=start\n") != NULL);
    assert(strstr(buf, "btn_l3=\n") != NULL);
    assert(strstr(buf, "btn_r3=right_stick\n") != NULL);
    assert(strstr(buf, "guide") == NULL);

    /* Symlink attack defense on input.cfg */
    assert(unlink(cfg_path) == 0);
    assert(symlink("/etc/passwd", cfg_path) == 0);
    assert(j2me_apply_save_config(dir, &cfg) != 0);
    unlink(cfg_path);

    /* Hard-link replacement defense on unprivileged path: must replace via rename, never truncate target */
    char ext_path[512];
    snprintf(ext_path, sizeof(ext_path), "%s/external-victim.txt", dir);
    FILE *vf = fopen(ext_path, "w");
    assert(vf != NULL);
    fputs("EXTERNAL_UNCHANGED", vf);
    fclose(vf);
    assert(link(ext_path, cfg_path) == 0);
    assert(j2me_apply_save_config(dir, &cfg) == 0);
    FILE *vcheck = fopen(ext_path, "r");
    assert(vcheck != NULL);
    char vbuf[64] = "";
    size_t vn = fread(vbuf, 1, sizeof(vbuf) - 1, vcheck);
    vbuf[vn] = '\0';
    fclose(vcheck);
    assert(strcmp(vbuf, "EXTERNAL_UNCHANGED") == 0);
    unlink(ext_path);
    unlink(cfg_path);
}

int main(void) {
    test_resolve_java8_root();
    test_parse_extra_args();
    test_position_allowlist();
    test_input_defaults_and_fallbacks();
    test_input_and_save_config();
    printf("j2me_cfg_test: ALL PASSED\n");
    return 0;
}
