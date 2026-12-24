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

static void test_input_and_save_config(void) {
    struct j2me_input_cfg cfg;
    const char *sh =
        "GIZLET_SWAP_AB_RESOLVED=1\n"
        "GIZLET_GAMEPAD_A=south\n"
        "GIZLET_GAMEPAD_B=east\n"
        "GIZLET_GAMEPAD_X=guide\n"
        "GIZLET_DEADZONE_LEFT=0.33\n";
    j2me_parse_input_sh(sh, "0", &cfg);
    assert(cfg.swap_ab == 1);
    assert(cfg.deadzone_left_pct == 33);
    assert(strcmp(cfg.btn_a, "south") == 0);
    assert(strcmp(cfg.btn_b, "east") == 0);
    /* Guide must never be bound to btn_x */
    assert(strcmp(cfg.btn_x, "north") == 0);

    char tmpl[] = "/tmp/j2me-cfg-test-XXXXXX";
    char *dir = mkdtemp(tmpl);
    assert(dir != NULL);
    assert(j2me_apply_save_config(dir, &cfg) == 0);

    char cfg_path[512];
    snprintf(cfg_path, sizeof(cfg_path), "%s/config/freej2me/input.cfg", dir);
    FILE *f = fopen(cfg_path, "r");
    assert(f != NULL);
    char buf[512];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = '\0';
    fclose(f);
    assert(strstr(buf, "swap_ab=1\n") != NULL);
    assert(strstr(buf, "deadzone_left_pct=33\n") != NULL);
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
    test_input_and_save_config();
    printf("j2me_cfg_test: ALL PASSED\n");
    return 0;
}
