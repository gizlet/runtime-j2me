#include "j2me_input.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void assert_only_key_pressed(const uint8_t keys[J2ME_PHONE_KEYS], enum j2me_phone_key expected) {
    for (int k = 0; k < J2ME_PHONE_KEYS; k++) {
        assert(keys[k] == (k == (int)expected ? 1 : 0));
    }
}

static void test_default_xpad_positions(void) {
    struct j2me_input_map map;
    j2me_input_map_default(&map);
    assert(map.deadzone_left == (20 * 32767) / 100);

    const struct {
        enum j2me_phys_pos pos;
        enum j2me_phone_key pk;
    } cases[] = {
        {J2ME_POS_EAST,           PK_FIRE},
        {J2ME_POS_SOUTH,          PK_NUM0},
        {J2ME_POS_NORTH,          PK_NUM9},
        {J2ME_POS_WEST,           PK_NUM7},
        {J2ME_POS_DPAD_UP,        PK_UP},
        {J2ME_POS_DPAD_DOWN,      PK_DOWN},
        {J2ME_POS_DPAD_LEFT,      PK_LEFT},
        {J2ME_POS_DPAD_RIGHT,     PK_RIGHT},
        {J2ME_POS_BACK,           PK_LSOFT},
        {J2ME_POS_START,          PK_RSOFT},
        {J2ME_POS_LEFT_SHOULDER,  PK_NUM1},
        {J2ME_POS_RIGHT_SHOULDER, PK_NUM3},
        {J2ME_POS_LEFT_TRIGGER,   PK_STAR},
        {J2ME_POS_RIGHT_TRIGGER,  PK_POUND},
        {J2ME_POS_LEFT_STICK,     PK_NUM5},
        {J2ME_POS_RIGHT_STICK,    PK_CLR},
    };

    uint8_t kb[J2ME_PHONE_KEYS] = {0};
    uint8_t stick[4] = {0};
    uint8_t out[J2ME_PHONE_KEYS];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        j2me_input_resolve_frame(&map, kb, (uint16_t)(1u << cases[i].pos), stick, out);
        assert_only_key_pressed(out, cases[i].pk);
    }

    assert(j2me_phys_pos_from_name("guide") == -1);
    assert(j2me_phys_pos_from_name("unknown") == -1);
    assert(j2me_phys_pos_from_name(NULL) == -1);
}

static void test_swap_ab_no_double_swap(void) {
    /* input.cfg emitted by bin/launch when GIZLET_SWAP_AB=1:
     * swap_ab=1 is informational; btn_a=south & btn_b=east are already resolved.
     * Frontend must NOT swap A/B a second time and must keep X=north / Y=west. */
    const char *cfg_txt =
        "swap_ab=1\n"
        "deadzone_left_pct=20\n"
        "deadzone_right_pct=18\n"
        "btn_up=dpad_up\n"
        "btn_down=dpad_down\n"
        "btn_left=dpad_left\n"
        "btn_right=dpad_right\n"
        "btn_a=south\n"
        "btn_b=east\n"
        "btn_x=north\n"
        "btn_y=west\n"
        "btn_l1=left_shoulder\n"
        "btn_r1=right_shoulder\n"
        "btn_l2=left_trigger\n"
        "btn_r2=right_trigger\n"
        "btn_select=back\n"
        "btn_start=start\n"
        "btn_l3=left_stick\n"
        "btn_r3=right_stick\n";

    struct j2me_input_map map;
    j2me_input_map_parse(cfg_txt, &map);

    uint8_t out[J2ME_PHONE_KEYS];
    j2me_input_resolve_frame(&map, NULL, (uint16_t)(1u << J2ME_POS_SOUTH), NULL, out);
    assert_only_key_pressed(out, PK_FIRE);

    j2me_input_resolve_frame(&map, NULL, (uint16_t)(1u << J2ME_POS_EAST), NULL, out);
    assert_only_key_pressed(out, PK_NUM0);

    j2me_input_resolve_frame(&map, NULL, (uint16_t)(1u << J2ME_POS_NORTH), NULL, out);
    assert_only_key_pressed(out, PK_NUM9);

    j2me_input_resolve_frame(&map, NULL, (uint16_t)(1u << J2ME_POS_WEST), NULL, out);
    assert_only_key_pressed(out, PK_NUM7);
}

static void test_custom_csv_triggers_unbind_and_guide_rejection(void) {
    const char *cfg_txt =
        "swap_ab=0\n"
        "deadzone_left_pct=0\n"
        "btn_a=east, left_trigger\n"
        "btn_b=east\n"
        "btn_x=guide\n"
        "btn_l2=left_trigger,guide\n"
        "btn_select=start\n"
        "btn_start=back\n"
        "btn_l3=\n";

    struct j2me_input_map map;
    j2me_input_map_parse(cfg_txt, &map);
    assert(map.deadzone_left == 0);
    assert(map.phone_pos_mask[PK_NUM9] == 0); /* guide rejected -> unbound */
    assert(map.phone_pos_mask[PK_NUM5] == 0); /* explicit empty -> unbound */

    uint8_t out[J2ME_PHONE_KEYS];

    /* Physical east is bound to both A (PK_FIRE) and B (PK_NUM0): both activate. */
    j2me_input_resolve_frame(&map, NULL, (uint16_t)(1u << J2ME_POS_EAST), NULL, out);
    assert(out[PK_FIRE] == 1 && out[PK_NUM0] == 1);
    assert(out[PK_STAR] == 0);

    /* Left trigger activates both A (PK_FIRE) and L2 (PK_STAR). */
    j2me_input_resolve_frame(&map, NULL, (uint16_t)(1u << J2ME_POS_LEFT_TRIGGER), NULL, out);
    assert(out[PK_FIRE] == 1 && out[PK_STAR] == 1);

    /* Swapped Select/Start softkeys respected. */
    j2me_input_resolve_frame(&map, NULL, (uint16_t)(1u << J2ME_POS_START), NULL, out);
    assert_only_key_pressed(out, PK_LSOFT);
    j2me_input_resolve_frame(&map, NULL, (uint16_t)(1u << J2ME_POS_BACK), NULL, out);
    assert_only_key_pressed(out, PK_RSOFT);
}

static void test_frame_aggregation_unplug_and_stick_deadzone(void) {
    struct j2me_input_map map;
    j2me_input_map_default(&map);

    uint8_t kb[J2ME_PHONE_KEYS] = {0};
    uint8_t stick[4] = {0};
    uint8_t out[J2ME_PHONE_KEYS];

    /* Keyboard Enter + Gamepad East both holding PK_FIRE; releasing gamepad keeps PK_FIRE held. */
    kb[PK_FIRE] = 1;
    j2me_input_resolve_frame(&map, kb, (uint16_t)(1u << J2ME_POS_EAST), stick, out);
    assert(out[PK_FIRE] == 1);
    j2me_input_resolve_frame(&map, kb, 0, stick, out);
    assert(out[PK_FIRE] == 1);

    /* Releasing keyboard and unplugging controller (pad_pos_mask=0) clears PK_FIRE cleanly. */
    kb[PK_FIRE] = 0;
    j2me_input_resolve_frame(&map, kb, 0, stick, out);
    assert(out[PK_FIRE] == 0);

    /* Left stick deadzone boundary check (20% => 6553). */
    j2me_input_stick_to_dir(6553, -6553, map.deadzone_left, stick);
    assert(stick[0] == 0 && stick[1] == 0 && stick[2] == 0 && stick[3] == 0);

    j2me_input_stick_to_dir(-6554, 6554, map.deadzone_left, stick);
    assert(stick[0] == 0 && stick[1] == 1 && stick[2] == 1 && stick[3] == 0);

    j2me_input_resolve_frame(&map, kb, 0, stick, out);
    assert(out[PK_NUM8] == 1 && out[PK_NUM4] == 1 && out[PK_NUM2] == 0 && out[PK_NUM6] == 0);
}

static void test_load_file_and_missing_fallback(void) {
    struct j2me_input_map map;
    assert(j2me_input_map_load_file("/nonexistent/path/input.cfg", &map) != 0);
    assert(map.phone_pos_mask[PK_FIRE] == (1u << J2ME_POS_EAST));

    char tmpl[] = "/tmp/j2me-input-test-XXXXXX";
    int fd = mkstemp(tmpl);
    assert(fd >= 0);
    const char *body = "deadzone_left_pct=35\nbtn_a=south\nbtn_b=east\n";
    assert(write(fd, body, strlen(body)) == (ssize_t)strlen(body));
    close(fd);

    assert(j2me_input_map_load_file(tmpl, &map) == 0);
    assert(map.deadzone_left == (35 * 32767) / 100);
    assert(map.phone_pos_mask[PK_FIRE] == (1u << J2ME_POS_SOUTH));
    assert(map.phone_pos_mask[PK_NUM0] == (1u << J2ME_POS_EAST));
    unlink(tmpl);
}

int main(void) {
    test_default_xpad_positions();
    test_swap_ab_no_double_swap();
    test_custom_csv_triggers_unbind_and_guide_rejection();
    test_frame_aggregation_unplug_and_stick_deadzone();
    test_load_file_and_missing_fallback();
    printf("j2me_input_test: ALL PASSED\n");
    return 0;
}
