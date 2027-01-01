#define _GNU_SOURCE

#include "j2me_cfg.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void j2me_run_opts_default(struct j2me_run_opts *opts) {
    memset(opts, 0, sizeof(*opts));
    opts->width = J2ME_DEFAULT_WIDTH;
    opts->height = J2ME_DEFAULT_HEIGHT;
    opts->rotate = J2ME_DEFAULT_ROTATE;
    opts->fps = J2ME_DEFAULT_FPS;
    opts->phone = J2ME_DEFAULT_PHONE;
    opts->sound = 1;
    snprintf(opts->scale, sizeof(opts->scale), "nearest");
}

static int parse_int_range(const char *s, int lo, int hi, int *out) {
    if (!s || !s[0]) {
        return -1;
    }
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < lo || v > hi) {
        return -1;
    }
    *out = (int)v;
    return 0;
}

int j2me_parse_extra_args(int argc, char *const *argv,
                          struct j2me_run_opts *opts,
                          const char **passthrough, int max_passthrough,
                          int *n_passthrough,
                          char *err_buf, size_t err_cap) {
    int np = 0;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        const char *val = NULL;
        int parsed = 0;

        if (strncmp(a, "--width=", 8) == 0) {
            val = a + 8;
            parsed = 1;
        } else if (strcmp(a, "--width") == 0) {
            if (i + 1 >= argc) {
                snprintf(err_buf, err_cap, "--width requires a value");
                return -1;
            }
            val = argv[++i];
            parsed = 1;
        }
        if (parsed) {
            if (parse_int_range(val, J2ME_MIN_DIM, J2ME_MAX_DIM, &opts->width) != 0) {
                snprintf(err_buf, err_cap, "invalid --width '%s' (expected %d..%d)",
                         val, J2ME_MIN_DIM, J2ME_MAX_DIM);
                return -1;
            }
            continue;
        }

        if (strncmp(a, "--height=", 9) == 0) {
            val = a + 9;
            parsed = 1;
        } else if (strcmp(a, "--height") == 0) {
            if (i + 1 >= argc) {
                snprintf(err_buf, err_cap, "--height requires a value");
                return -1;
            }
            val = argv[++i];
            parsed = 1;
        }
        if (parsed) {
            if (parse_int_range(val, J2ME_MIN_DIM, J2ME_MAX_DIM, &opts->height) != 0) {
                snprintf(err_buf, err_cap, "invalid --height '%s' (expected %d..%d)",
                         val, J2ME_MIN_DIM, J2ME_MAX_DIM);
                return -1;
            }
            continue;
        }

        if (strncmp(a, "--rotate=", 9) == 0) {
            val = a + 9;
            parsed = 1;
        } else if (strcmp(a, "--rotate") == 0) {
            if (i + 1 >= argc) {
                snprintf(err_buf, err_cap, "--rotate requires a value");
                return -1;
            }
            val = argv[++i];
            parsed = 1;
        }
        if (parsed) {
            int rot = 0;
            if (parse_int_range(val, 0, 270, &rot) != 0 ||
                (rot != 0 && rot != 90 && rot != 180 && rot != 270)) {
                snprintf(err_buf, err_cap, "invalid --rotate '%s' (expected 0, 90, 180, or 270)", val);
                return -1;
            }
            opts->rotate = rot;
            continue;
        }

        if (strncmp(a, "--fps=", 6) == 0) {
            val = a + 6;
            parsed = 1;
        } else if (strcmp(a, "--fps") == 0) {
            if (i + 1 >= argc) {
                snprintf(err_buf, err_cap, "--fps requires a value");
                return -1;
            }
            val = argv[++i];
            parsed = 1;
        }
        if (parsed) {
            if (parse_int_range(val, 0, 120, &opts->fps) != 0) {
                snprintf(err_buf, err_cap, "invalid --fps '%s' (expected 0..120)", val);
                return -1;
            }
            continue;
        }

        if (strncmp(a, "--phone=", 8) == 0) {
            val = a + 8;
            parsed = 1;
        } else if (strcmp(a, "--phone") == 0) {
            if (i + 1 >= argc) {
                snprintf(err_buf, err_cap, "--phone requires a value");
                return -1;
            }
            val = argv[++i];
            parsed = 1;
        }
        if (parsed) {
            if (parse_int_range(val, 0, 12, &opts->phone) != 0) {
                snprintf(err_buf, err_cap, "invalid --phone '%s' (expected 0..12)", val);
                return -1;
            }
            continue;
        }

        if (strncmp(a, "--sound=", 8) == 0) {
            val = a + 8;
            parsed = 1;
        } else if (strcmp(a, "--sound") == 0) {
            if (i + 1 >= argc) {
                snprintf(err_buf, err_cap, "--sound requires a value");
                return -1;
            }
            val = argv[++i];
            parsed = 1;
        }
        if (parsed) {
            if (strcmp(val, "on") == 0 || strcmp(val, "1") == 0 || strcmp(val, "true") == 0) {
                opts->sound = 1;
            } else if (strcmp(val, "off") == 0 || strcmp(val, "0") == 0 || strcmp(val, "false") == 0) {
                opts->sound = 0;
            } else {
                snprintf(err_buf, err_cap, "invalid --sound '%s' (expected on|off|1|0)", val);
                return -1;
            }
            continue;
        }

        if (strncmp(a, "--scale=", 8) == 0) {
            val = a + 8;
            parsed = 1;
        } else if (strcmp(a, "--scale") == 0) {
            if (i + 1 >= argc) {
                snprintf(err_buf, err_cap, "--scale requires a value");
                return -1;
            }
            val = argv[++i];
            parsed = 1;
        }
        if (parsed) {
            if (strcmp(val, "nearest") != 0 && strcmp(val, "linear") != 0) {
                snprintf(err_buf, err_cap, "invalid --scale '%s' (expected nearest or linear)", val);
                return -1;
            }
            snprintf(opts->scale, sizeof(opts->scale), "%s", val);
            continue;
        }

        if (passthrough && np < max_passthrough) {
            passthrough[np++] = a;
        }
    }
    if (n_passthrough) {
        *n_passthrough = np;
    }
    return 0;
}

/* ---------------- Strict JSON parser for GIZLET_RUNTIMES_JSON ---------------- */

struct json_cursor {
    const char *p;
    int depth;
};

static void json_skip_ws(struct json_cursor *c) {
    while (*c->p == ' ' || *c->p == '\t' || *c->p == '\r' || *c->p == '\n') {
        c->p++;
    }
}

static int hex_val(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static int append_utf8(char *out, size_t *oi, size_t cap, unsigned int cp) {
    if (cp < 0x80) {
        if (*oi + 1 >= cap) return -1;
        out[(*oi)++] = (char)cp;
    } else if (cp < 0x800) {
        if (*oi + 2 >= cap) return -1;
        out[(*oi)++] = (char)(0xC0 | (cp >> 6));
        out[(*oi)++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        if (*oi + 3 >= cap) return -1;
        out[(*oi)++] = (char)(0xE0 | (cp >> 12));
        out[(*oi)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[(*oi)++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp <= 0x10FFFF) {
        if (*oi + 4 >= cap) return -1;
        out[(*oi)++] = (char)(0xF0 | (cp >> 18));
        out[(*oi)++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[(*oi)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[(*oi)++] = (char)(0x80 | (cp & 0x3F));
    } else {
        return -1;
    }
    return 0;
}

static int json_parse_string(struct json_cursor *c, char *out, size_t out_cap) {
    json_skip_ws(c);
    if (*c->p != '"') {
        return -1;
    }
    c->p++;
    size_t oi = 0;
    while (*c->p && *c->p != '"') {
        unsigned char ch = (unsigned char)*c->p++;
        if (ch < 0x20) {
            return -1;
        }
        if (ch == '\\') {
            char esc = *c->p++;
            unsigned int cp = 0;
            switch (esc) {
                case '"': cp = '"'; break;
                case '\\': cp = '\\'; break;
                case '/': cp = '/'; break;
                case 'b': cp = '\b'; break;
                case 'f': cp = '\f'; break;
                case 'n': cp = '\n'; break;
                case 'r': cp = '\r'; break;
                case 't': cp = '\t'; break;
                case 'u': {
                    int h0 = hex_val(c->p[0]);
                    int h1 = h0 >= 0 ? hex_val(c->p[1]) : -1;
                    int h2 = h1 >= 0 ? hex_val(c->p[2]) : -1;
                    int h3 = h2 >= 0 ? hex_val(c->p[3]) : -1;
                    if (h3 < 0) return -1;
                    c->p += 4;
                    cp = (unsigned int)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                    if (cp >= 0xD800 && cp <= 0xDBFF && c->p[0] == '\\' && c->p[1] == 'u') {
                        int l0 = hex_val(c->p[2]);
                        int l1 = l0 >= 0 ? hex_val(c->p[3]) : -1;
                        int l2 = l1 >= 0 ? hex_val(c->p[4]) : -1;
                        int l3 = l2 >= 0 ? hex_val(c->p[5]) : -1;
                        if (l3 >= 0) {
                            unsigned int low = (unsigned int)((l0 << 12) | (l1 << 8) | (l2 << 4) | l3);
                            if (low >= 0xDC00 && low <= 0xDFFF) {
                                c->p += 6;
                                cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
                            }
                        }
                    }
                    break;
                }
                default:
                    return -1;
            }
            if (out && out_cap > 0) {
                if (append_utf8(out, &oi, out_cap, cp) != 0) {
                    return -1;
                }
            }
        } else {
            if (out && out_cap > 0) {
                if (oi + 1 >= out_cap) {
                    return -1;
                }
                out[oi++] = (char)ch;
            }
        }
    }
    if (*c->p != '"') {
        return -1;
    }
    c->p++;
    if (out && out_cap > 0) {
        out[oi] = '\0';
    }
    return 0;
}

static int json_skip_value(struct json_cursor *c);

static int json_skip_array(struct json_cursor *c) {
    if (*c->p != '[') return -1;
    if (++c->depth > 64) return -1;
    c->p++;
    json_skip_ws(c);
    if (*c->p == ']') {
        c->p++;
        c->depth--;
        return 0;
    }
    for (;;) {
        if (json_skip_value(c) != 0) return -1;
        json_skip_ws(c);
        if (*c->p == ',') {
            c->p++;
            continue;
        }
        if (*c->p == ']') {
            c->p++;
            c->depth--;
            return 0;
        }
        return -1;
    }
}

static int json_skip_object(struct json_cursor *c) {
    if (*c->p != '{') return -1;
    if (++c->depth > 64) return -1;
    c->p++;
    json_skip_ws(c);
    if (*c->p == '}') {
        c->p++;
        c->depth--;
        return 0;
    }
    for (;;) {
        if (json_parse_string(c, NULL, 0) != 0) return -1;
        json_skip_ws(c);
        if (*c->p != ':') return -1;
        c->p++;
        if (json_skip_value(c) != 0) return -1;
        json_skip_ws(c);
        if (*c->p == ',') {
            c->p++;
            continue;
        }
        if (*c->p == '}') {
            c->p++;
            c->depth--;
            return 0;
        }
        return -1;
    }
}

static int json_skip_value(struct json_cursor *c) {
    json_skip_ws(c);
    char ch = *c->p;
    if (ch == '"') {
        return json_parse_string(c, NULL, 0);
    }
    if (ch == '{') {
        return json_skip_object(c);
    }
    if (ch == '[') {
        return json_skip_array(c);
    }
    if (strncmp(c->p, "true", 4) == 0) {
        c->p += 4;
        return 0;
    }
    if (strncmp(c->p, "false", 5) == 0) {
        c->p += 5;
        return 0;
    }
    if (strncmp(c->p, "null", 4) == 0) {
        c->p += 4;
        return 0;
    }
    if (ch == '-' || (ch >= '0' && ch <= '9')) {
        if (*c->p == '-') c->p++;
        if (*c->p < '0' || *c->p > '9') return -1;
        while (*c->p >= '0' && *c->p <= '9') c->p++;
        if (*c->p == '.') {
            c->p++;
            if (*c->p < '0' || *c->p > '9') return -1;
            while (*c->p >= '0' && *c->p <= '9') c->p++;
        }
        if (*c->p == 'e' || *c->p == 'E') {
            c->p++;
            if (*c->p == '+' || *c->p == '-') c->p++;
            if (*c->p < '0' || *c->p > '9') return -1;
            while (*c->p >= '0' && *c->p <= '9') c->p++;
        }
        return 0;
    }
    return -1;
}

static int is_java8_mount_name(const char *name) {
    return strcmp(name, "jre8.squashfs") == 0 ||
           strcmp(name, "zulu8.squashfs") == 0 ||
           strcmp(name, "zulu8.86.0.25-ca-jdk8.0.452-linux.squashfs") == 0;
}

static int parse_mount_names_array(struct json_cursor *c, int *matched_java8) {
    json_skip_ws(c);
    if (*c->p != '[') {
        return json_skip_value(c);
    }
    c->p++;
    json_skip_ws(c);
    if (*c->p == ']') {
        c->p++;
        return 0;
    }
    for (;;) {
        json_skip_ws(c);
        if (*c->p == '"') {
            char mname[256];
            if (json_parse_string(c, mname, sizeof(mname)) != 0) return -1;
            if (is_java8_mount_name(mname)) {
                *matched_java8 = 1;
            }
        } else {
            if (json_skip_value(c) != 0) return -1;
        }
        json_skip_ws(c);
        if (*c->p == ',') {
            c->p++;
            continue;
        }
        if (*c->p == ']') {
            c->p++;
            return 0;
        }
        return -1;
    }
}

int j2me_resolve_java8_root(const char *override_env,
                            const char *runtimes_json,
                            char *out, size_t out_cap) {
    if (!out || out_cap < 2) {
        return -1;
    }
    out[0] = '\0';

    if (override_env && override_env[0]) {
        if (override_env[0] != '/' || strlen(override_env) >= out_cap) {
            return -1;
        }
        snprintf(out, out_cap, "%s", override_env);
        return 0;
    }

    if (!runtimes_json || !runtimes_json[0]) {
        return -1;
    }

    struct json_cursor c = { runtimes_json, 0 };
    json_skip_ws(&c);
    if (*c.p != '[') {
        return -1;
    }
    c.p++;
    json_skip_ws(&c);
    if (*c.p == ']') {
        return -1;
    }

    char fallback_mount_match[PATH_MAX] = "";

    for (;;) {
        json_skip_ws(&c);
        if (*c.p == '{') {
            c.p++;
            json_skip_ws(&c);
            int id_match = 0;
            int mount_match = 0;
            char path_val[PATH_MAX] = "";

            if (*c.p != '}') {
                for (;;) {
                    char key[128];
                    if (json_parse_string(&c, key, sizeof(key)) != 0) return -1;
                    json_skip_ws(&c);
                    if (*c.p != ':') return -1;
                    c.p++;
                    json_skip_ws(&c);

                    if (strcmp(key, "id") == 0 && *c.p == '"') {
                        char id_val[256];
                        if (json_parse_string(&c, id_val, sizeof(id_val)) != 0) return -1;
                        if (strcmp(id_val, "io.gizlet.runtime-java8") == 0) {
                            id_match = 1;
                        }
                    } else if (strcmp(key, "path") == 0 && *c.p == '"') {
                        if (json_parse_string(&c, path_val, sizeof(path_val)) != 0) return -1;
                    } else if (strcmp(key, "mount_names") == 0) {
                        if (parse_mount_names_array(&c, &mount_match) != 0) return -1;
                    } else {
                        if (json_skip_value(&c) != 0) return -1;
                    }

                    json_skip_ws(&c);
                    if (*c.p == ',') {
                        c.p++;
                        continue;
                    }
                    if (*c.p == '}') {
                        c.p++;
                        break;
                    }
                    return -1;
                }
            } else {
                c.p++;
            }

            if (path_val[0] == '/' && strlen(path_val) < out_cap) {
                if (id_match) {
                    snprintf(out, out_cap, "%s", path_val);
                    return 0;
                }
                if (mount_match && !fallback_mount_match[0]) {
                    snprintf(fallback_mount_match, sizeof(fallback_mount_match), "%s", path_val);
                }
            }
        } else {
            if (json_skip_value(&c) != 0) return -1;
        }

        json_skip_ws(&c);
        if (*c.p == ',') {
            c.p++;
            continue;
        }
        if (*c.p == ']') {
            c.p++;
            break;
        }
        return -1;
    }

    if (fallback_mount_match[0] && strlen(fallback_mount_match) < out_cap) {
        snprintf(out, out_cap, "%s", fallback_mount_match);
        return 0;
    }
    return -1;
}

/* ---------------- gizlet input resolve --sh parser ---------------- */

static const char *const k_valid_gamepad_positions[16] = {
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

static int gamepad_pos_index(const char *pos) {
    if (!pos || !pos[0]) {
        return -1;
    }
    for (int i = 0; i < 16; i++) {
        if (strcmp(pos, k_valid_gamepad_positions[i]) == 0) {
            return i;
        }
    }
    return -1;
}

int j2me_is_valid_gamepad_pos(const char *pos) {
    return gamepad_pos_index(pos) >= 0 ? 1 : 0;
}

struct gizlet_btn_meta {
    const char *env_suffix;
    const char *cfg_key;
    const char *default_pos;
};

static const struct gizlet_btn_meta k_gizlet_btn_meta[J2ME_BTN_COUNT] = {
    {"UP",     "btn_up",     "dpad_up"},
    {"DOWN",   "btn_down",   "dpad_down"},
    {"LEFT",   "btn_left",   "dpad_left"},
    {"RIGHT",  "btn_right",  "dpad_right"},
    {"A",      "btn_a",      "east"},
    {"B",      "btn_b",      "south"},
    {"X",      "btn_x",      "north"},
    {"Y",      "btn_y",      "west"},
    {"L1",     "btn_l1",     "left_shoulder"},
    {"R1",     "btn_r1",     "right_shoulder"},
    {"L2",     "btn_l2",     "left_trigger"},
    {"R2",     "btn_r2",     "right_trigger"},
    {"SELECT", "btn_select", "back"},
    {"START",  "btn_start",  "start"},
    {"L3",     "btn_l3",     "left_stick"},
    {"R3",     "btn_r3",     "right_stick"},
};

static void trim_shell_val(const char *raw, char *out, size_t cap) {
    if (!out || cap == 0) {
        return;
    }
    while (*raw == ' ' || *raw == '\t') raw++;
    size_t len = strlen(raw);
    while (len > 0 && (raw[len - 1] == '\n' || raw[len - 1] == '\r' ||
                       raw[len - 1] == ' ' || raw[len - 1] == '\t')) {
        len--;
    }
    if (len >= 2 && raw[0] == '\'' && raw[len - 1] == '\'') {
        size_t j = 0;
        for (size_t i = 1; i + 1 < len && j + 1 < cap; i++) {
            if (raw[i] == '\'' && i + 4 <= len - 1 &&
                raw[i + 1] == '\\' && raw[i + 2] == '\'' && raw[i + 3] == '\'') {
                out[j++] = '\'';
                i += 3;
            } else {
                out[j++] = raw[i];
            }
        }
        out[j] = '\0';
        return;
    }
    if (len >= 2 && raw[0] == '"' && raw[len - 1] == '"') {
        raw++;
        len -= 2;
    }
    if (len >= cap) len = cap - 1;
    memcpy(out, raw, len);
    out[len] = '\0';
}

static void sanitize_gamepad_csv(const char *raw, char *out, size_t out_cap) {
    if (!out || out_cap == 0) {
        return;
    }
    out[0] = '\0';
    if (!raw || !raw[0]) {
        return;
    }

    unsigned int seen_mask = 0;
    size_t pos = 0;
    const char *p = raw;
    while (*p) {
        const char *comma = strchr(p, ',');
        const char *seg_start = p;
        const char *seg_end = comma ? comma : (p + strlen(p));
        while (seg_start < seg_end && (*seg_start == ' ' || *seg_start == '\t')) {
            seg_start++;
        }
        while (seg_end > seg_start && (seg_end[-1] == ' ' || seg_end[-1] == '\t')) {
            seg_end--;
        }
        size_t seg_len = (size_t)(seg_end - seg_start);
        if (seg_len > 0 && seg_len < 32) {
            char tok[32];
            memcpy(tok, seg_start, seg_len);
            tok[seg_len] = '\0';
            int idx = gamepad_pos_index(tok);
            if (idx >= 0 && (seen_mask & (1u << idx)) == 0) {
                const char *canon = k_valid_gamepad_positions[idx];
                size_t clen = strlen(canon);
                size_t need = (pos > 0 ? 1u : 0u) + clen;
                if (pos + need < out_cap) {
                    if (pos > 0) {
                        out[pos++] = ',';
                    }
                    memcpy(out + pos, canon, clen);
                    pos += clen;
                    out[pos] = '\0';
                    seen_mask |= (1u << idx);
                }
            }
        }
        if (!comma) {
            break;
        }
        p = comma + 1;
    }
}

static int parse_deadzone_pct(const char *val, int fallback) {
    if (!val || !val[0]) {
        return fallback;
    }
    int saw_digit = 0;
    int saw_dot = 0;
    for (const char *p = val; *p; p++) {
        if (isdigit((unsigned char)*p)) {
            saw_digit = 1;
        } else if (*p == '.' && !saw_dot) {
            saw_dot = 1;
        } else {
            return fallback;
        }
    }
    if (!saw_digit) {
        return fallback;
    }
    char *end = NULL;
    errno = 0;
    double d = strtod(val, &end);
    if (errno != 0 || end == val || *end != '\0' || !(d >= 0.0)) {
        return fallback;
    }
    if (d >= 0.9) {
        return 90;
    }
    int pct = (int)(d * 100.0 + 0.5);
    if (pct < 0) pct = 0;
    if (pct > 90) pct = 90;
    return pct;
}

void j2me_parse_input_sh(const char *input_sh, const char *swap_ab_env,
                         struct j2me_input_cfg *cfg) {
    memset(cfg, 0, sizeof(*cfg));
    cfg->swap_ab = 0;
    cfg->deadzone_left_pct = J2ME_DEFAULT_DEADZONE_LEFT_PCT;
    cfg->deadzone_right_pct = J2ME_DEFAULT_DEADZONE_RIGHT_PCT;
    for (int i = 0; i < J2ME_BTN_COUNT; i++) {
        snprintf(cfg->gamepad[i], sizeof(cfg->gamepad[i]), "%s", k_gizlet_btn_meta[i].default_pos);
    }

    if (!input_sh || !input_sh[0]) {
        if (swap_ab_env && strcmp(swap_ab_env, "1") == 0) {
            cfg->swap_ab = 1;
            snprintf(cfg->gamepad[J2ME_BTN_A], sizeof(cfg->gamepad[J2ME_BTN_A]), "south");
            snprintf(cfg->gamepad[J2ME_BTN_B], sizeof(cfg->gamepad[J2ME_BTN_B]), "east");
        }
        return;
    }

    int seen_swap_resolved = 0;
    int swap_resolved = 0;
    int seen_a = 0;
    int seen_b = 0;

    const char *p = input_sh;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t line_len = nl ? (size_t)(nl - p) : strlen(p);
        char line[512];
        if (line_len >= sizeof(line)) line_len = sizeof(line) - 1;
        memcpy(line, p, line_len);
        line[line_len] = '\0';
        p = nl ? (nl + 1) : (p + line_len);

        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (strncmp(s, "export ", 7) == 0) s += 7;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char val[256];
        trim_shell_val(eq + 1, val, sizeof(val));

        if (strcmp(s, "GIZLET_SWAP_AB_RESOLVED") == 0) {
            seen_swap_resolved = 1;
            swap_resolved = (strcmp(val, "1") == 0) ? 1 : 0;
        } else if (strcmp(s, "GIZLET_DEADZONE_LEFT") == 0) {
            cfg->deadzone_left_pct = parse_deadzone_pct(val, cfg->deadzone_left_pct);
        } else if (strcmp(s, "GIZLET_DEADZONE_RIGHT") == 0) {
            cfg->deadzone_right_pct = parse_deadzone_pct(val, cfg->deadzone_right_pct);
        } else if (strncmp(s, "GIZLET_GAMEPAD_", 15) == 0) {
            const char *sfx = s + 15;
            for (int i = 0; i < J2ME_BTN_COUNT; i++) {
                if (strcmp(sfx, k_gizlet_btn_meta[i].env_suffix) == 0) {
                    sanitize_gamepad_csv(val, cfg->gamepad[i], sizeof(cfg->gamepad[i]));
                    if (i == J2ME_BTN_A) seen_a = 1;
                    if (i == J2ME_BTN_B) seen_b = 1;
                    break;
                }
            }
        }
    }

    if (seen_swap_resolved) {
        cfg->swap_ab = swap_resolved;
        if (swap_resolved && !seen_a && !seen_b) {
            snprintf(cfg->gamepad[J2ME_BTN_A], sizeof(cfg->gamepad[J2ME_BTN_A]), "south");
            snprintf(cfg->gamepad[J2ME_BTN_B], sizeof(cfg->gamepad[J2ME_BTN_B]), "east");
        }
    } else if (!seen_a && !seen_b) {
        if (swap_ab_env && strcmp(swap_ab_env, "1") == 0) {
            cfg->swap_ab = 1;
            snprintf(cfg->gamepad[J2ME_BTN_A], sizeof(cfg->gamepad[J2ME_BTN_A]), "south");
            snprintf(cfg->gamepad[J2ME_BTN_B], sizeof(cfg->gamepad[J2ME_BTN_B]), "east");
        }
    } else {
        cfg->swap_ab = (strcmp(cfg->gamepad[J2ME_BTN_A], "south") == 0 &&
                        strcmp(cfg->gamepad[J2ME_BTN_B], "east") == 0) ? 1 : 0;
    }
}

/* ---------------- Safe symlink-proof save config writer ---------------- */

static int open_subdir_nofollow(int parent_fd, const char *name) {
    if (mkdirat(parent_fd, name, 0755) != 0 && errno != EEXIST) {
        return -1;
    }
    int fd = openat(parent_fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        return -1;
    }
    return fd;
}

static int write_all_fd(int fd, const char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, buf + off, len - off);
        if (w <= 0) {
            if (w < 0 && errno == EINTR) continue;
            return -1;
        }
        off += (size_t)w;
    }
    return 0;
}

int j2me_apply_save_config(const char *save_root, const struct j2me_input_cfg *cfg) {
    int save_fd = open(save_root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (save_fd < 0) {
        return -1;
    }

    int work_fd = open_subdir_nofollow(save_fd, "work");
    if (work_fd >= 0) close(work_fd);
    int data_fd = open_subdir_nofollow(save_fd, "data");
    if (data_fd >= 0) close(data_fd);
    int cache_fd = open_subdir_nofollow(save_fd, "cache");
    if (cache_fd >= 0) close(cache_fd);
    int cfg_dir_fd = open_subdir_nofollow(save_fd, "config");
    if (work_fd < 0 || data_fd < 0 || cache_fd < 0 || cfg_dir_fd < 0) {
        if (cfg_dir_fd >= 0) close(cfg_dir_fd);
        close(save_fd);
        return -1;
    }

    int j2me_cfg_fd = open_subdir_nofollow(cfg_dir_fd, "freej2me");
    close(cfg_dir_fd);
    close(save_fd);
    if (j2me_cfg_fd < 0) {
        return -1;
    }

    struct stat existing_st;
    if (fstatat(j2me_cfg_fd, "input.cfg", &existing_st, AT_SYMLINK_NOFOLLOW) == 0) {
        if (!S_ISREG(existing_st.st_mode)) {
            close(j2me_cfg_fd);
            errno = EPERM;
            return -1;
        }
    } else if (errno != ENOENT) {
        close(j2me_cfg_fd);
        return -1;
    }

    char tmp_name[64];
    snprintf(tmp_name, sizeof(tmp_name), ".input.cfg.tmp.%ld", (long)getpid());
    unlinkat(j2me_cfg_fd, tmp_name, 0);
    int fd = openat(j2me_cfg_fd, tmp_name,
                    O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
    if (fd < 0) {
        close(j2me_cfg_fd);
        return -1;
    }

    char body[4096];
    int n = snprintf(body, sizeof(body),
                     "swap_ab=%d\n"
                     "deadzone_left_pct=%d\n"
                     "deadzone_right_pct=%d\n",
                     cfg->swap_ab ? 1 : 0,
                     cfg->deadzone_left_pct,
                     cfg->deadzone_right_pct);
    int ok = (n > 0 && (size_t)n < sizeof(body));
    size_t pos = ok ? (size_t)n : 0;
    for (int i = 0; ok && i < J2ME_BTN_COUNT; i++) {
        char clean[J2ME_CFG_POS_MAX];
        sanitize_gamepad_csv(cfg->gamepad[i], clean, sizeof(clean));
        int w = snprintf(body + pos, sizeof(body) - pos, "%s=%s\n",
                         k_gizlet_btn_meta[i].cfg_key, clean);
        if (w <= 0 || pos + (size_t)w >= sizeof(body)) {
            ok = 0;
            break;
        }
        pos += (size_t)w;
    }
    int rc = (ok && write_all_fd(fd, body, pos) == 0) ? 0 : -1;
    close(fd);
    if (rc == 0) {
        if (renameat(j2me_cfg_fd, tmp_name, j2me_cfg_fd, "input.cfg") != 0) {
            rc = -1;
        }
    }
    if (rc != 0) {
        unlinkat(j2me_cfg_fd, tmp_name, 0);
    }
    close(j2me_cfg_fd);
    return rc;
}
