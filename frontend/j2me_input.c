#include "j2me_input.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_pos_names[J2ME_POS_COUNT] = {
    "south",
    "east",
    "west",
    "north",
    "back",
    "start",
    "left_stick",
    "right_stick",
    "left_shoulder",
    "right_shoulder",
    "dpad_up",
    "dpad_down",
    "dpad_left",
    "dpad_right",
    "left_trigger",
    "right_trigger",
};

struct cfg_key_binding {
    const char *cfg_key;
    enum j2me_phone_key phone_key;
    enum j2me_phys_pos default_pos;
};

static const struct cfg_key_binding k_cfg_bindings[] = {
    {"btn_up",     PK_UP,    J2ME_POS_DPAD_UP},
    {"btn_down",   PK_DOWN,  J2ME_POS_DPAD_DOWN},
    {"btn_left",   PK_LEFT,  J2ME_POS_DPAD_LEFT},
    {"btn_right",  PK_RIGHT, J2ME_POS_DPAD_RIGHT},
    {"btn_a",      PK_FIRE,  J2ME_POS_EAST},
    {"btn_b",      PK_NUM0,  J2ME_POS_SOUTH},
    {"btn_x",      PK_NUM9,  J2ME_POS_NORTH},
    {"btn_y",      PK_NUM7,  J2ME_POS_WEST},
    {"btn_l1",     PK_NUM1,  J2ME_POS_LEFT_SHOULDER},
    {"btn_r1",     PK_NUM3,  J2ME_POS_RIGHT_SHOULDER},
    {"btn_l2",     PK_STAR,  J2ME_POS_LEFT_TRIGGER},
    {"btn_r2",     PK_POUND, J2ME_POS_RIGHT_TRIGGER},
    {"btn_select", PK_LSOFT, J2ME_POS_BACK},
    {"btn_start",  PK_RSOFT, J2ME_POS_START},
    {"btn_l3",     PK_NUM5,  J2ME_POS_LEFT_STICK},
    {"btn_r3",     PK_CLR,   J2ME_POS_RIGHT_STICK},
};

static int deadzone_from_pct(int pct) {
    if (pct < 0) pct = 0;
    if (pct > 90) pct = 90;
    return (pct * 32767) / 100;
}

int j2me_phys_pos_from_name(const char *name) {
    if (!name || !name[0]) {
        return -1;
    }
    for (int i = 0; i < J2ME_POS_COUNT; i++) {
        if (strcmp(name, k_pos_names[i]) == 0) {
            return i;
        }
    }
    return -1;
}

void j2me_input_map_default(struct j2me_input_map *map) {
    memset(map, 0, sizeof(*map));
    map->deadzone_left = deadzone_from_pct(J2ME_DEFAULT_DEADZONE_LEFT_PCT);
    for (size_t i = 0; i < sizeof(k_cfg_bindings) / sizeof(k_cfg_bindings[0]); i++) {
        map->phone_pos_mask[k_cfg_bindings[i].phone_key] =
            (uint16_t)(1u << k_cfg_bindings[i].default_pos);
    }
}

static uint16_t parse_pos_csv_mask(const char *csv) {
    if (!csv || !csv[0]) {
        return 0;
    }
    uint16_t mask = 0;
    const char *p = csv;
    while (*p) {
        const char *comma = strchr(p, ',');
        const char *start = p;
        const char *end = comma ? comma : (p + strlen(p));
        while (start < end && (*start == ' ' || *start == '\t')) {
            start++;
        }
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) {
            end--;
        }
        size_t len = (size_t)(end - start);
        if (len > 0 && len < 32) {
            char tok[32];
            memcpy(tok, start, len);
            tok[len] = '\0';
            int pos = j2me_phys_pos_from_name(tok);
            if (pos >= 0) {
                mask |= (uint16_t)(1u << pos);
            }
        }
        if (!comma) {
            break;
        }
        p = comma + 1;
    }
    return mask;
}

static int parse_pct_strict(const char *s, int *out_pct) {
    if (!s || !s[0]) {
        return -1;
    }
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < 0 || v > 90) {
        return -1;
    }
    *out_pct = (int)v;
    return 0;
}

void j2me_input_map_parse(const char *cfg_text, struct j2me_input_map *map) {
    j2me_input_map_default(map);
    if (!cfg_text || !cfg_text[0]) {
        return;
    }

    const char *p = cfg_text;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t len = nl ? (size_t)(nl - p) : strlen(p);
        char line[512];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        p = nl ? (nl + 1) : (p + len);

        while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == ' ' || line[len - 1] == '\t')) {
            line[--len] = '\0';
        }
        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        const char *key = line;
        const char *val = eq + 1;

        if (strcmp(key, "deadzone_left_pct") == 0) {
            int pct = 0;
            if (parse_pct_strict(val, &pct) == 0) {
                map->deadzone_left = deadzone_from_pct(pct);
            }
            continue;
        }

        for (size_t i = 0; i < sizeof(k_cfg_bindings) / sizeof(k_cfg_bindings[0]); i++) {
            if (strcmp(key, k_cfg_bindings[i].cfg_key) == 0) {
                map->phone_pos_mask[k_cfg_bindings[i].phone_key] = parse_pos_csv_mask(val);
                break;
            }
        }
    }
}

int j2me_input_map_load_file(const char *path, struct j2me_input_map *map) {
    j2me_input_map_default(map);
    if (!path || !path[0]) {
        return -1;
    }
    FILE *f = fopen(path, "r");
    if (!f) {
        return -1;
    }
    char buf[16384];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    int ferr = ferror(f);
    fclose(f);
    if (ferr) {
        return -1;
    }
    buf[n] = '\0';
    j2me_input_map_parse(buf, map);
    return 0;
}

void j2me_input_stick_to_dir(int16_t lx, int16_t ly, int deadzone, uint8_t out_dir[4]) {
    out_dir[0] = (ly < -deadzone) ? 1 : 0; /* Num 2 (up) */
    out_dir[1] = (ly > deadzone) ? 1 : 0;  /* Num 8 (down) */
    out_dir[2] = (lx < -deadzone) ? 1 : 0; /* Num 4 (left) */
    out_dir[3] = (lx > deadzone) ? 1 : 0;  /* Num 6 (right) */
}

void j2me_input_resolve_frame(const struct j2me_input_map *map,
                              const uint8_t kb_active[J2ME_PHONE_KEYS],
                              uint16_t pad_pos_mask,
                              const uint8_t stick_active[4],
                              uint8_t out_keys[J2ME_PHONE_KEYS]) {
    for (int k = 0; k < J2ME_PHONE_KEYS; k++) {
        uint8_t v = (kb_active && kb_active[k]) ? 1 : 0;
        if (!v && (pad_pos_mask & map->phone_pos_mask[k]) != 0) {
            v = 1;
        }
        out_keys[k] = v;
    }
    if (stick_active) {
        if (stick_active[0]) out_keys[PK_NUM2] = 1;
        if (stick_active[1]) out_keys[PK_NUM8] = 1;
        if (stick_active[2]) out_keys[PK_NUM4] = 1;
        if (stick_active[3]) out_keys[PK_NUM6] = 1;
    }
}
