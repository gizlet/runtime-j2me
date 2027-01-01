#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <SDL2/SDL.h>

#include "j2me_input.h"

#define MAX_LCD_DIM 1024

static volatile sig_atomic_t g_quit = 0;

static void on_signal(int sig) {
    (void)sig;
    g_quit = 1;
}

static void install_signals(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);
}

static long long now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (long long)ts.tv_sec * 1000LL + (long long)(ts.tv_nsec / 1000000L);
}

/* Map SDL2 GameController buttons from Gizlet OS's canonical Linux xpad Xbox 360
 * virtual gamepad (045e:028e, Microsoft X-Box 360 pad) to physical position indices.
 * SDL_CONTROLLER_BUTTON_GUIDE (Fn) is strictly rejected (-1) and reserved for Gizlet OS. */
static int sdl_button_to_phys_pos(SDL_GameControllerButton btn) {
    switch (btn) {
        case SDL_CONTROLLER_BUTTON_A: return J2ME_POS_SOUTH;
        case SDL_CONTROLLER_BUTTON_B: return J2ME_POS_EAST;
        case SDL_CONTROLLER_BUTTON_X: return J2ME_POS_WEST;
        case SDL_CONTROLLER_BUTTON_Y: return J2ME_POS_NORTH;
        case SDL_CONTROLLER_BUTTON_BACK: return J2ME_POS_BACK;
        case SDL_CONTROLLER_BUTTON_START: return J2ME_POS_START;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return J2ME_POS_LEFT_STICK;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return J2ME_POS_RIGHT_STICK;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return J2ME_POS_LEFT_SHOULDER;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return J2ME_POS_RIGHT_SHOULDER;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return J2ME_POS_DPAD_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return J2ME_POS_DPAD_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return J2ME_POS_DPAD_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return J2ME_POS_DPAD_RIGHT;
        case SDL_CONTROLLER_BUTTON_GUIDE:
        default:
            return -1;
    }
}

static void open_controller_if_new(SDL_GameController **controllers, int *n_controllers,
                                   int max_controllers, int device_index) {
    if (*n_controllers >= max_controllers || !SDL_IsGameController(device_index)) {
        return;
    }
    SDL_JoystickID jid = SDL_JoystickGetDeviceInstanceID(device_index);
    if (jid >= 0) {
        for (int i = 0; i < *n_controllers; i++) {
            SDL_Joystick *joy = SDL_GameControllerGetJoystick(controllers[i]);
            if (joy && SDL_JoystickInstanceID(joy) == jid) {
                return;
            }
        }
    }
    SDL_GameController *gc = SDL_GameControllerOpen(device_index);
    if (gc) {
        controllers[(*n_controllers)++] = gc;
    }
}

static void sample_controllers(SDL_GameController *const *controllers, int n_controllers,
                               int deadzone_left, uint16_t *out_pos_mask, uint8_t out_stick[4]) {
    static const SDL_GameControllerButton k_buttons[14] = {
        SDL_CONTROLLER_BUTTON_A,
        SDL_CONTROLLER_BUTTON_B,
        SDL_CONTROLLER_BUTTON_X,
        SDL_CONTROLLER_BUTTON_Y,
        SDL_CONTROLLER_BUTTON_BACK,
        SDL_CONTROLLER_BUTTON_START,
        SDL_CONTROLLER_BUTTON_LEFTSTICK,
        SDL_CONTROLLER_BUTTON_RIGHTSTICK,
        SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
        SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
        SDL_CONTROLLER_BUTTON_DPAD_UP,
        SDL_CONTROLLER_BUTTON_DPAD_DOWN,
        SDL_CONTROLLER_BUTTON_DPAD_LEFT,
        SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
    };
    uint16_t mask = 0;
    uint8_t stick[4] = { 0, 0, 0, 0 };
    for (int ci = 0; ci < n_controllers; ci++) {
        SDL_GameController *gc = controllers[ci];
        if (!gc) continue;
        for (size_t bi = 0; bi < sizeof(k_buttons) / sizeof(k_buttons[0]); bi++) {
            if (SDL_GameControllerGetButton(gc, k_buttons[bi])) {
                int pos = sdl_button_to_phys_pos(k_buttons[bi]);
                if (pos >= 0) {
                    mask |= (uint16_t)(1u << pos);
                }
            }
        }
        if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > J2ME_TRIGGER_THRESHOLD) {
            mask |= (uint16_t)(1u << J2ME_POS_LEFT_TRIGGER);
        }
        if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > J2ME_TRIGGER_THRESHOLD) {
            mask |= (uint16_t)(1u << J2ME_POS_RIGHT_TRIGGER);
        }
        int16_t lx = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
        int16_t ly = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
        uint8_t c_stick[4];
        j2me_input_stick_to_dir(lx, ly, deadzone_left, c_stick);
        for (int d = 0; d < 4; d++) {
            stick[d] |= c_stick[d];
        }
    }
    *out_pos_mask = mask;
    memcpy(out_stick, stick, sizeof(stick));
}

static int write_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t off = 0;
    while (off < len) {
        if (g_quit) return -1;
        ssize_t w = write(fd, p + off, len - off);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (w == 0) return -1;
        off += (size_t)w;
    }
    return 0;
}

static int read_all_timeout(int fd, void *buf, size_t len, int timeout_ms) {
    uint8_t *p = (uint8_t *)buf;
    size_t off = 0;
    long long deadline = (timeout_ms >= 0) ? (now_ms() + timeout_ms) : 0;

    while (off < len) {
        if (g_quit) return -1;
        int wait_ms = -1;
        if (timeout_ms >= 0) {
            long long rem = deadline - now_ms();
            if (rem <= 0) {
                errno = ETIMEDOUT;
                return -1;
            }
            wait_ms = (rem > 200) ? 200 : (int)rem;
        } else {
            wait_ms = 200;
        }
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, wait_ms);
        if (pr < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (pr == 0) {
            continue;
        }
        ssize_t r = read(fd, p + off, len - off);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) {
            return -1;
        }
        off += (size_t)r;
    }
    return 0;
}

static int wait_for_ready(int fd, int timeout_ms) {
    char line[512];
    size_t len = 0;
    long long deadline = now_ms() + timeout_ms;
    int total_read = 0;

    while (!g_quit && total_read < 32768) {
        long long rem = deadline - now_ms();
        if (rem <= 0) {
            return -1;
        }
        struct pollfd pfd;
        pfd.fd = fd;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, (rem > 200) ? 200 : (int)rem);
        if (pr < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (pr == 0) continue;
        char ch = 0;
        ssize_t r = read(fd, &ch, 1);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            return -1;
        }
        total_read++;
        if (ch == '\n') {
            line[len] = '\0';
            if (len > 0 && line[len - 1] == '\r') {
                line[--len] = '\0';
            }
            if (strcmp(line, "+READY") == 0) {
                return 0;
            }
            len = 0;
        } else if (len + 1 < sizeof(line)) {
            line[len++] = ch;
        }
    }
    return -1;
}

struct java_proc {
    pid_t pid;
    int to_java;   /* write fd -> Java stdin */
    int from_java; /* read fd <- Java stdout */
};

/* Stops and reaps the Java subprocess.
 * Returns Java's exit code (0..255) if it exited on its own or after signal, or -1 if unknown. */
static int java_stop(struct java_proc *jp, int graceful_wait_ms) {
    if (jp->to_java >= 0) {
        close(jp->to_java);
        jp->to_java = -1;
    }
    if (jp->from_java >= 0) {
        close(jp->from_java);
        jp->from_java = -1;
    }
    int child_rc = -1;
    if (jp->pid > 0) {
        int status = 0;
        pid_t wp = waitpid(jp->pid, &status, WNOHANG);
        if (wp != jp->pid) {
            if (graceful_wait_ms > 0) {
                long long g_deadline = now_ms() + graceful_wait_ms;
                while (now_ms() < g_deadline) {
                    wp = waitpid(jp->pid, &status, WNOHANG);
                    if (wp == jp->pid || (wp < 0 && errno != EINTR)) {
                        break;
                    }
                    struct timespec ts = { 0, 20000000L };
                    nanosleep(&ts, NULL);
                }
            }
            if (wp != jp->pid && !(wp < 0 && errno != EINTR)) {
                kill(jp->pid, SIGTERM);
                long long deadline = now_ms() + 1500;
                for (;;) {
                    wp = waitpid(jp->pid, &status, WNOHANG);
                    if (wp == jp->pid || (wp < 0 && errno != EINTR)) {
                        break;
                    }
                    if (now_ms() >= deadline) {
                        kill(jp->pid, SIGKILL);
                        while ((wp = waitpid(jp->pid, &status, 0)) < 0 && errno == EINTR) {}
                        break;
                    }
                    struct timespec ts = { 0, 20000000L };
                    nanosleep(&ts, NULL);
                }
            }
        }
        if (wp == jp->pid) {
            if (WIFEXITED(status)) {
                child_rc = WEXITSTATUS(status);
            } else if (WIFSIGNALED(status)) {
                child_rc = 128 + WTERMSIG(status);
            }
        }
        jp->pid = -1;
    }
    return child_rc;
}

static int java_start(struct java_proc *jp,
                      const char *java_bin,
                      const char *jar_path,
                      const char *save_dir,
                      const char *encoding,
                      int width, int height) {
    jp->pid = -1;
    jp->to_java = -1;
    jp->from_java = -1;

    int in_pipe[2] = { -1, -1 };
    int out_pipe[2] = { -1, -1 };
    if (pipe2(in_pipe, O_CLOEXEC) != 0) {
        perror("freej2me-sdl: pipe in");
        return -1;
    }
    if (pipe2(out_pipe, O_CLOEXEC) != 0) {
        perror("freej2me-sdl: pipe out");
        close(in_pipe[0]);
        close(in_pipe[1]);
        return -1;
    }

    pid_t parent_pid = getpid();
    pid_t pid = fork();
    if (pid < 0) {
        perror("freej2me-sdl: fork java");
        close(in_pipe[0]); close(in_pipe[1]);
        close(out_pipe[0]); close(out_pipe[1]);
        return -1;
    }
    if (pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        signal(SIGHUP, SIG_DFL);
        (void)prctl(PR_SET_PDEATHSIG, SIGTERM);
        if (getppid() != parent_pid) {
            _exit(127);
        }
        if (save_dir && save_dir[0] && chdir(save_dir) != 0) {
            perror("freej2me-sdl: chdir save_dir");
            _exit(127);
        }
        dup2(in_pipe[0], STDIN_FILENO);
        dup2(out_pipe[1], STDOUT_FILENO);
        close(in_pipe[0]); close(in_pipe[1]);
        close(out_pipe[0]); close(out_pipe[1]);

        char enc_arg[64], w_arg[16], h_arg[16];
        snprintf(enc_arg, sizeof(enc_arg), "-Dfile.encoding=%s", encoding);
        snprintf(w_arg, sizeof(w_arg), "%d", width);
        snprintf(h_arg, sizeof(h_arg), "%d", height);

        char *argv[] = {
            (char *)java_bin,
            "-Djava.awt.headless=true",
            enc_arg,
            "-Xms32m",
            "-Xmx256m",
            "-jar",
            (char *)jar_path,
            w_arg,
            h_arg,
            NULL
        };
        execv(java_bin, argv);
        perror("freej2me-sdl: execv java");
        _exit(127);
    }

    close(in_pipe[0]);
    close(out_pipe[1]);
    jp->pid = pid;
    jp->to_java = in_pipe[1];
    jp->from_java = out_pipe[0];
    return 0;
}

static int send_cmd_payload(int fd, uint8_t op, const char *payload, size_t len) {
    uint8_t hdr[5];
    hdr[0] = op;
    hdr[1] = (uint8_t)((len >> 24) & 0xFF);
    hdr[2] = (uint8_t)((len >> 16) & 0xFF);
    hdr[3] = (uint8_t)((len >> 8) & 0xFF);
    hdr[4] = (uint8_t)(len & 0xFF);
    if (write_all(fd, hdr, sizeof(hdr)) != 0) return -1;
    if (len > 0 && write_all(fd, payload, len) != 0) return -1;
    return 0;
}

static int send_key_event(int fd, int key_idx, int pressed) {
    uint8_t pkt[5];
    pkt[0] = pressed ? 3 : 2;
    pkt[1] = (uint8_t)((key_idx >> 24) & 0xFF);
    pkt[2] = (uint8_t)((key_idx >> 16) & 0xFF);
    pkt[3] = (uint8_t)((key_idx >> 8) & 0xFF);
    pkt[4] = (uint8_t)(key_idx & 0xFF);
    return write_all(fd, pkt, sizeof(pkt));
}

static int send_initial_handshake(int fd,
                                  const char *save_dir,
                                  const char *game_path,
                                  int width, int height,
                                  int rotate, int phone,
                                  int fps, int sound) {
    /* 1. 0x0B: set save path (with trailing slash as expected by FreeJ2ME-Plus) */
    char save_slash[4096];
    size_t slen = strlen(save_dir);
    if (slen > 0 && save_dir[slen - 1] == '/') {
        snprintf(save_slash, sizeof(save_slash), "%s", save_dir);
    } else {
        snprintf(save_slash, sizeof(save_slash), "%s/", save_dir);
    }
    if (send_cmd_payload(fd, 0x0B, save_slash, strlen(save_slash)) != 0) {
        return -1;
    }

    /* 2. 0x0A: load game (.jar/.jad/.kjx/.msd) */
    if (send_cmd_payload(fd, 0x0A, game_path, strlen(game_path)) != 0) {
        return -1;
    }

    /* 3. 0x0C: options string (47 fields, matching Libretro.java cfgtokens[0..46]) */
    int rot_idx = (rotate / 90) & 3;
    char opts[512];
    int on = snprintf(
        opts, sizeof(opts),
        "FJ2ME_LR_OPTS:|%dx%d|%d|%d|%d|%d|0|0|2|0|0|0|0|0|0|0|1|0|0|0|0|1|0|0|200|0|0|0|0|0|0|1|1|1|1|7|1|0|0|0|0|2|0|1|0|1",
        width, height, rot_idx, phone, fps, sound ? 1 : 0);
    if (on <= 0 || (size_t)on >= sizeof(opts)) {
        return -1;
    }
    if (send_cmd_payload(fd, 0x0C, opts, (size_t)on) != 0) {
        return -1;
    }

    /* 4. 0x0D: run jar */
    if (send_cmd_payload(fd, 0x0D, NULL, 0) != 0) {
        return -1;
    }
    return 0;
}

static int map_keyboard_key(SDL_Keycode sym) {
    switch (sym) {
        case SDLK_UP: return PK_UP;
        case SDLK_DOWN: return PK_DOWN;
        case SDLK_LEFT: return PK_LEFT;
        case SDLK_RIGHT: return PK_RIGHT;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE: return PK_FIRE;
        case SDLK_q:
        case SDLK_F1: return PK_LSOFT;
        case SDLK_w:
        case SDLK_F2: return PK_RSOFT;
        case SDLK_0:
        case SDLK_KP_0: return PK_NUM0;
        case SDLK_1:
        case SDLK_KP_1: return PK_NUM1;
        case SDLK_2:
        case SDLK_KP_2: return PK_NUM2;
        case SDLK_3:
        case SDLK_KP_3: return PK_NUM3;
        case SDLK_4:
        case SDLK_KP_4: return PK_NUM4;
        case SDLK_5:
        case SDLK_KP_5: return PK_NUM5;
        case SDLK_6:
        case SDLK_KP_6: return PK_NUM6;
        case SDLK_7:
        case SDLK_KP_7: return PK_NUM7;
        case SDLK_8:
        case SDLK_KP_8: return PK_NUM8;
        case SDLK_9:
        case SDLK_KP_9: return PK_NUM9;
        case SDLK_e:
        case SDLK_ASTERISK:
        case SDLK_KP_MULTIPLY: return PK_STAR;
        case SDLK_r:
        case SDLK_HASH:
        case SDLK_KP_DIVIDE: return PK_POUND;
        case SDLK_BACKSPACE:
        case SDLK_DELETE: return PK_CLR;
        default: return -1;
    }
}

static SDL_Rect compute_dest_rect(int disp_w, int disp_h, int src_w, int src_h, int angle) {
    double eff_w = (angle == 90 || angle == 270) ? (double)src_h : (double)src_w;
    double eff_h = (angle == 90 || angle == 270) ? (double)src_w : (double)src_h;
    double sx = (double)disp_w / eff_w;
    double sy = (double)disp_h / eff_h;
    double scale = (sx < sy) ? sx : sy;
    int dst_w = (int)floor((double)src_w * scale);
    int dst_h = (int)floor((double)src_h * scale);
    if (dst_w < 1) dst_w = 1;
    if (dst_h < 1) dst_h = 1;
    SDL_Rect r;
    r.w = dst_w;
    r.h = dst_h;
    r.x = (disp_w - dst_w) / 2;
    r.y = (disp_h - dst_h) / 2;
    return r;
}

static void usage(FILE *out) {
    fprintf(out,
        "Usage: freej2me-sdl --java=<path> --jar=<path> --game=<path> --save=<dir>\n"
        "                    [--width=240] [--height=320] [--rotate=0|90|180|270]\n"
        "                    [--fps=60] [--phone=0] [--sound=1|0] [--scale=nearest|linear]\n"
        "                    [--input-cfg=<path>] [--headless-frames=N] [--no-sdl]\n");
}

int main(int argc, char **argv) {
    const char *java_bin = "/opt/java8/bin/java";
    const char *jar_path = "/usr/share/freej2me/freej2me-sdl.jar";
    const char *game_path = NULL;
    const char *save_dir = "/save/work";
    const char *input_cfg_path = NULL;
    const char *scale_mode = "nearest";
    int width = 240;
    int height = 320;
    int rotate = 0;
    int fps = 60;
    int phone = 0;
    int sound = 1;
    int no_sdl = 0;
    int headless_frames = 0;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0) {
            usage(stdout);
            return 0;
        } else if (strncmp(a, "--java=", 7) == 0) {
            java_bin = a + 7;
        } else if (strncmp(a, "--jar=", 6) == 0) {
            jar_path = a + 6;
        } else if (strncmp(a, "--game=", 7) == 0) {
            game_path = a + 7;
        } else if (strncmp(a, "--save=", 7) == 0) {
            save_dir = a + 7;
        } else if (strncmp(a, "--input-cfg=", 12) == 0) {
            input_cfg_path = a + 12;
        } else if (strncmp(a, "--width=", 8) == 0) {
            width = atoi(a + 8);
        } else if (strncmp(a, "--height=", 9) == 0) {
            height = atoi(a + 9);
        } else if (strncmp(a, "--rotate=", 9) == 0) {
            rotate = atoi(a + 9);
        } else if (strncmp(a, "--fps=", 6) == 0) {
            fps = atoi(a + 6);
        } else if (strncmp(a, "--phone=", 8) == 0) {
            phone = atoi(a + 8);
        } else if (strncmp(a, "--sound=", 8) == 0) {
            sound = (strcmp(a + 8, "0") != 0 && strcmp(a + 8, "off") != 0) ? 1 : 0;
        } else if (strncmp(a, "--scale=", 8) == 0) {
            scale_mode = a + 8;
        } else if (strcmp(a, "--no-sdl") == 0) {
            no_sdl = 1;
        } else if (strncmp(a, "--headless-frames=", 18) == 0) {
            headless_frames = atoi(a + 18);
        }
    }

    if (!game_path || !game_path[0]) {
        fprintf(stderr, "freej2me-sdl: --game is required\n");
        usage(stderr);
        return 2;
    }
    if (width < 64 || width > MAX_LCD_DIM || height < 64 || height > MAX_LCD_DIM) {
        fprintf(stderr, "freej2me-sdl: invalid dimensions %dx%d\n", width, height);
        return 2;
    }
    if (rotate != 0 && rotate != 90 && rotate != 180 && rotate != 270) {
        rotate = 0;
    }
    if (fps < 0 || fps > 120) fps = 60;

    install_signals();

    struct j2me_input_map icfg;
    (void)j2me_input_map_load_file(input_cfg_path, &icfg);

    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Texture *texture = NULL;
    SDL_GameController *controllers[8];
    memset(controllers, 0, sizeof(controllers));
    int n_controllers = 0;
    int disp_w = width;
    int disp_h = height;

    if (!no_sdl) {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, scale_mode);
        if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) < 0) {
            fprintf(stderr, "freej2me-sdl: SDL_Init failed: %s\n", SDL_GetError());
            return 1;
        }
        SDL_ShowCursor(SDL_DISABLE);

        Uint32 win_flags = SDL_WINDOW_FULLSCREEN_DESKTOP;
        const char *vdrv = SDL_GetCurrentVideoDriver();
        if (vdrv && strcmp(vdrv, "dummy") == 0) {
            win_flags = 0;
        }
        window = SDL_CreateWindow("FreeJ2ME-Plus",
                                  SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  width, height, win_flags);
        if (!window) {
            fprintf(stderr, "freej2me-sdl: SDL_CreateWindow failed: %s\n", SDL_GetError());
            SDL_Quit();
            return 1;
        }
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!renderer) {
            renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        }
        if (!renderer) {
            fprintf(stderr, "freej2me-sdl: SDL_CreateRenderer failed: %s\n", SDL_GetError());
            SDL_DestroyWindow(window);
            SDL_Quit();
            return 1;
        }
        SDL_GetRendererOutputSize(renderer, &disp_w, &disp_h);
        if (disp_w <= 0 || disp_h <= 0) {
            disp_w = width;
            disp_h = height;
        }

        int n_joys = SDL_NumJoysticks();
        for (int i = 0; i < n_joys && n_controllers < 8; i++) {
            open_controller_if_new(controllers, &n_controllers, 8, i);
        }
    }

    const char *encodings[3] = { "ISO_8859_1", "Shift_JIS", "EUC_KR" };
    int enc_idx = 0;
    int restarts = 0;
    int exit_code = 0;

    size_t fb_cap = (size_t)MAX_LCD_DIM * (size_t)MAX_LCD_DIM * 3;
    uint8_t *fb = malloc(fb_cap);
    if (!fb) {
        fprintf(stderr, "freej2me-sdl: out of memory\n");
        exit_code = 1;
        goto cleanup_sdl;
    }

    int tex_w = 0, tex_h = 0;
    int frames_received = 0;

    while (!g_quit && restarts <= 2) {
        struct java_proc jp;
        if (java_start(&jp, java_bin, jar_path, save_dir, encodings[enc_idx], width, height) != 0) {
            exit_code = 1;
            break;
        }
        if (wait_for_ready(jp.from_java, 30000) != 0) {
            fprintf(stderr, "freej2me-sdl: failed or timed out waiting for +READY from FreeJ2ME-Plus\n");
            int jrc = java_stop(&jp, 200);
            exit_code = (jrc > 0) ? jrc : 1;
            break;
        }
        if (send_initial_handshake(jp.to_java, save_dir, game_path,
                                   width, height, rotate, phone, fps, sound) != 0) {
            fprintf(stderr, "freej2me-sdl: failed initial handshake with FreeJ2ME-Plus\n");
            int jrc = java_stop(&jp, 200);
            exit_code = (jrc > 0) ? jrc : 1;
            break;
        }

        uint8_t key_state[J2ME_PHONE_KEYS];
        uint8_t key_prev[J2ME_PHONE_KEYS];
        uint8_t kb_held[J2ME_PHONE_KEYS];
        memset(key_state, 0, sizeof(key_state));
        memset(key_prev, 0, sizeof(key_prev));
        memset(kb_held, 0, sizeof(kb_held));

        int want_restart = 0;
        int io_error = 0;
        int timed_out = 0;
        int frame_ms = (fps > 0) ? (1000 / fps) : 16;
        if (frame_ms < 4) frame_ms = 4;

        while (!g_quit) {
            long long t0 = now_ms();

            if (!no_sdl) {
                uint8_t kb_tap[J2ME_PHONE_KEYS];
                uint8_t kb_active[J2ME_PHONE_KEYS];
                uint16_t pad_tap_mask = 0;
                uint16_t pad_held_mask = 0;
                uint8_t stick_tap[4] = { 0, 0, 0, 0 };
                uint8_t stick_held[4] = { 0, 0, 0, 0 };
                uint8_t stick_active[4];
                memset(kb_tap, 0, sizeof(kb_tap));

                SDL_Event ev;
                while (SDL_PollEvent(&ev)) {
                    switch (ev.type) {
                        case SDL_QUIT:
                            g_quit = 1;
                            break;
                        case SDL_KEYDOWN:
                        case SDL_KEYUP: {
                            int down = (ev.type == SDL_KEYDOWN) ? 1 : 0;
                            if (down && ev.key.keysym.sym == SDLK_ESCAPE) {
                                g_quit = 1;
                                break;
                            }
                            int pk = map_keyboard_key(ev.key.keysym.sym);
                            if (pk >= 0 && pk < J2ME_PHONE_KEYS) {
                                kb_held[pk] = (uint8_t)down;
                                if (down) kb_tap[pk] = 1;
                            }
                            break;
                        }
                        case SDL_CONTROLLERBUTTONDOWN: {
                            int pos = sdl_button_to_phys_pos((SDL_GameControllerButton)ev.cbutton.button);
                            if (pos >= 0) {
                                pad_tap_mask |= (uint16_t)(1u << pos);
                            }
                            break;
                        }
                        case SDL_CONTROLLERAXISMOTION: {
                            int dz = icfg.deadzone_left;
                            if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                                if (ev.caxis.value < -dz) stick_tap[2] = 1;
                                if (ev.caxis.value > dz) stick_tap[3] = 1;
                            } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
                                if (ev.caxis.value < -dz) stick_tap[0] = 1;
                                if (ev.caxis.value > dz) stick_tap[1] = 1;
                            } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) {
                                if (ev.caxis.value > J2ME_TRIGGER_THRESHOLD) {
                                    pad_tap_mask |= (uint16_t)(1u << J2ME_POS_LEFT_TRIGGER);
                                }
                            } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
                                if (ev.caxis.value > J2ME_TRIGGER_THRESHOLD) {
                                    pad_tap_mask |= (uint16_t)(1u << J2ME_POS_RIGHT_TRIGGER);
                                }
                            }
                            break;
                        }
                        case SDL_CONTROLLERDEVICEADDED: {
                            open_controller_if_new(controllers, &n_controllers, 8, ev.cdevice.which);
                            break;
                        }
                        case SDL_CONTROLLERDEVICEREMOVED: {
                            for (int ci = 0; ci < n_controllers; ci++) {
                                SDL_Joystick *joy = SDL_GameControllerGetJoystick(controllers[ci]);
                                if (joy && SDL_JoystickInstanceID(joy) == ev.cdevice.which) {
                                    SDL_GameControllerClose(controllers[ci]);
                                    controllers[ci] = controllers[--n_controllers];
                                    controllers[n_controllers] = NULL;
                                    break;
                                }
                            }
                            break;
                        }
                        default:
                            break;
                    }
                }

                sample_controllers(controllers, n_controllers, icfg.deadzone_left,
                                   &pad_held_mask, stick_held);
                for (int k = 0; k < J2ME_PHONE_KEYS; k++) {
                    kb_active[k] = (uint8_t)(kb_held[k] | kb_tap[k]);
                }
                for (int d = 0; d < 4; d++) {
                    stick_active[d] = (uint8_t)(stick_held[d] | stick_tap[d]);
                }
                j2me_input_resolve_frame(&icfg, kb_active,
                                         (uint16_t)(pad_held_mask | pad_tap_mask),
                                         stick_active, key_state);
            }

            if (g_quit) break;

            for (int k = 0; k < J2ME_PHONE_KEYS; k++) {
                if (key_state[k] != key_prev[k]) {
                    if (send_key_event(jp.to_java, k, key_state[k]) != 0) {
                        if (!g_quit) io_error = 1;
                        break;
                    }
                    key_prev[k] = key_state[k];
                }
            }
            if (g_quit || io_error) break;

            /* Request a frame (0x0F) */
            uint8_t req[5] = { 0x0F, 0, 0, 0, 0 };
            if (write_all(jp.to_java, req, sizeof(req)) != 0) {
                if (!g_quit) io_error = 1;
                break;
            }

            /* Scan for frame start marker 0xFE (skipping stray MIDlet stdout noise) */
            uint8_t hdr[16];
            int found_sync = 0;
            for (int skip = 0; skip < 4096; skip++) {
                errno = 0;
                if (read_all_timeout(jp.from_java, &hdr[0], 1, 15000) != 0) {
                    if (!g_quit) {
                        if (errno == ETIMEDOUT) timed_out = 1;
                        io_error = 1;
                        fprintf(stderr, "freej2me-sdl: Java backend closed or timed out reading frame marker\n");
                    }
                    found_sync = -1;
                    break;
                }
                if (hdr[0] == 0xFE) {
                    found_sync = 1;
                    break;
                }
            }
            if (found_sync <= 0) {
                if (found_sync == 0) {
                    fprintf(stderr, "freej2me-sdl: protocol desync (no 0xFE marker within 4096 bytes)\n");
                    exit_code = 1;
                    g_quit = 1;
                }
                break;
            }
            errno = 0;
            if (read_all_timeout(jp.from_java, &hdr[1], 15, 15000) != 0) {
                if (!g_quit) {
                    if (errno == ETIMEDOUT) timed_out = 1;
                    io_error = 1;
                    fprintf(stderr, "freej2me-sdl: Java backend closed or timed out reading frame header\n");
                }
                break;
            }

            int fw = ((int)hdr[1] << 8) | (int)hdr[2];
            int fh = ((int)hdr[3] << 8) | (int)hdr[4];
            int frot = ((int)hdr[5] & 3) * 90;
            int restart_req = hdr[14];
            int enc_req = hdr[15];

            if (fw < 1 || fw > MAX_LCD_DIM || fh < 1 || fh > MAX_LCD_DIM) {
                fprintf(stderr, "freej2me-sdl: invalid frame size %dx%d\n", fw, fh);
                exit_code = 1;
                g_quit = 1;
                break;
            }

            size_t fbytes = (size_t)fw * (size_t)fh * 3;
            errno = 0;
            if (read_all_timeout(jp.from_java, fb, fbytes, 15000) != 0) {
                if (!g_quit) {
                    if (errno == ETIMEDOUT) timed_out = 1;
                    io_error = 1;
                    fprintf(stderr, "freej2me-sdl: Java backend closed or timed out reading frame pixels\n");
                }
                break;
            }

            if (restart_req == 1) {
                if (enc_req >= 0 && enc_req < 3) {
                    enc_idx = enc_req;
                }
                want_restart = 1;
                break;
            }

            frames_received++;

            if (!no_sdl && renderer) {
                if (!texture || tex_w != fw || tex_h != fh) {
                    if (texture) SDL_DestroyTexture(texture);
                    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB24,
                                                SDL_TEXTUREACCESS_STREAMING, fw, fh);
                    tex_w = fw;
                    tex_h = fh;
                }
                if (texture) {
                    SDL_UpdateTexture(texture, NULL, fb, fw * 3);
                    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
                    SDL_RenderClear(renderer);
                    int eff_angle = frot ? frot : rotate;
                    SDL_Rect dst = compute_dest_rect(disp_w, disp_h, fw, fh, eff_angle);
                    SDL_RenderCopyEx(renderer, texture, NULL, &dst, (double)eff_angle, NULL, SDL_FLIP_NONE);
                    SDL_RenderPresent(renderer);
                }
            }

            if (headless_frames > 0 && frames_received >= headless_frames) {
                printf("FRAMES_OK count=%d width=%d height=%d\n", frames_received, fw, fh);
                fflush(stdout);
                g_quit = 1;
                break;
            }

            long long elapsed = now_ms() - t0;
            if (elapsed < frame_ms) {
                long long sleep_ms = frame_ms - elapsed;
                struct timespec ts;
                ts.tv_sec = sleep_ms / 1000;
                ts.tv_nsec = (sleep_ms % 1000) * 1000000L;
                nanosleep(&ts, NULL);
            }
        }

        int jrc = java_stop(&jp, (io_error && !timed_out) ? 500 : 0);
        if (want_restart) {
            restarts++;
            continue;
        }
        if (io_error && !g_quit && exit_code == 0) {
            if (timed_out) {
                exit_code = 1;
            } else if (jrc != 0) {
                exit_code = (jrc > 0) ? jrc : 1;
            }
        }
        break;
    }

    if (headless_frames > 0 && frames_received < headless_frames) {
        fprintf(stderr, "freej2me-sdl: expected %d frames, received %d\n",
                headless_frames, frames_received);
        exit_code = 1;
    }

    free(fb);

cleanup_sdl:
    if (!no_sdl) {
        for (int i = 0; i < n_controllers; i++) {
            if (controllers[i]) SDL_GameControllerClose(controllers[i]);
        }
        if (texture) SDL_DestroyTexture(texture);
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    }
    return exit_code;
}
