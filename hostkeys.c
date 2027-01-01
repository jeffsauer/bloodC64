// Host keyboard state for held keys.
//
// pkg/ui on Linux never delivers key releases (its Wayland/X11 shells only
// stop auto-repeat on release), and printable keys arrive only as text.
// To track held keys, bloodC64 links this file, which defines
// wl_proxy_add_listener itself (the executable's definition wins over
// libwayland-client's) and wraps the wl_keyboard listener the UI installs.
// Every press/release is recorded with the keysym the key produces, and
// the original listener still runs, so pkg/ui keeps working unchanged.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-client-protocol.h>
#include <xkbcommon/xkbcommon.h>

#define HK_QUEUE 256
#define HK_KEYS 256

// Event word: keycode | sym << 8 | base << 32 | pressed << 63
static uint64_t hk_queue[HK_QUEUE];
static unsigned hk_head, hk_tail;
static uint8_t hk_down[HK_KEYS];
static uint32_t hk_mods;
static int hk_seen;

static struct xkb_context *hk_ctx;
static struct xkb_keymap *hk_keymap;
static struct xkb_state *hk_state;

struct hk_wrap {
    struct wl_keyboard *kbd;
    struct wl_keyboard_listener orig;
    void *data;
};
static struct hk_wrap hk_wraps[4];

static void hk_push(uint32_t code, uint32_t sym, uint32_t base, int pressed) {
    unsigned next = (hk_tail + 1) % HK_QUEUE;
    if (next == hk_head) return;
    hk_queue[hk_tail] = (uint64_t)(code & 0xff) | ((uint64_t)sym << 8) |
                       ((uint64_t)base << 32) | ((uint64_t)(pressed ? 1 : 0) << 63);
    hk_tail = next;
}

static void hk_keymap_cb(void *data, struct wl_keyboard *kbd, uint32_t format, int32_t fd, uint32_t size) {
    struct hk_wrap *w = data;
    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && fd >= 0) {
        char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            if (!hk_ctx) hk_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
            struct xkb_keymap *km = hk_ctx ? xkb_keymap_new_from_string(hk_ctx, map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
            munmap(map, size);
            if (km) {
                struct xkb_state *st = xkb_state_new(km);
                if (st) {
                    if (hk_state) xkb_state_unref(hk_state);
                    if (hk_keymap) xkb_keymap_unref(hk_keymap);
                    hk_keymap = km;
                    hk_state = st;
                } else {
                    xkb_keymap_unref(km);
                }
            }
        }
    }
    if (w->orig.keymap) w->orig.keymap(w->data, kbd, format, fd, size);
    else if (fd >= 0) close(fd);
}

static void hk_enter_cb(void *data, struct wl_keyboard *kbd, uint32_t serial, struct wl_surface *surface, struct wl_array *keys) {
    struct hk_wrap *w = data;
    if (w->orig.enter) w->orig.enter(w->data, kbd, serial, surface, keys);
}

static void hk_leave_cb(void *data, struct wl_keyboard *kbd, uint32_t serial, struct wl_surface *surface) {
    struct hk_wrap *w = data;
    for (uint32_t k = 0; k < HK_KEYS; k++) {
        if (hk_down[k]) {
            hk_down[k] = 0;
            hk_push(k, 0, 0, 0);
        }
    }
    if (w->orig.leave) w->orig.leave(w->data, kbd, serial, surface);
}

static void hk_key_cb(void *data, struct wl_keyboard *kbd, uint32_t serial, uint32_t time, uint32_t key, uint32_t state) {
    struct hk_wrap *w = data;
    hk_seen = 1;
    if (key < HK_KEYS) {
        int pressed = state == WL_KEYBOARD_KEY_STATE_PRESSED;
        uint32_t sym = 0, base = 0;
        if (hk_state) {
            sym = xkb_state_key_get_one_sym(hk_state, key + 8);
            const xkb_keysym_t *syms = NULL;
            xkb_layout_index_t layout = xkb_state_key_get_layout(hk_state, key + 8);
            int n = xkb_keymap_key_get_syms_by_level(hk_keymap, key + 8, layout, 0, &syms);
            if (n > 0) base = syms[0];
        }
        if (pressed && hk_down[key]) {
            // compositor repeat: already held
        } else {
            hk_down[key] = pressed ? 1 : 0;
            hk_push(key, sym, base, pressed);
        }
    }
    if (w->orig.key) w->orig.key(w->data, kbd, serial, time, key, state);
}

static void hk_mods_cb(void *data, struct wl_keyboard *kbd, uint32_t serial, uint32_t dep, uint32_t lat, uint32_t locked, uint32_t group) {
    struct hk_wrap *w = data;
    if (hk_state) xkb_state_update_mask(hk_state, dep, lat, locked, 0, 0, group);
    hk_mods = dep | lat;
    if (w->orig.modifiers) w->orig.modifiers(w->data, kbd, serial, dep, lat, locked, group);
}

static void hk_repeat_cb(void *data, struct wl_keyboard *kbd, int32_t rate, int32_t delay) {
    struct hk_wrap *w = data;
    if (w->orig.repeat_info) w->orig.repeat_info(w->data, kbd, rate, delay);
}

static const struct wl_keyboard_listener hk_listener = {
    .keymap = hk_keymap_cb,
    .enter = hk_enter_cb,
    .leave = hk_leave_cb,
    .key = hk_key_cb,
    .modifiers = hk_mods_cb,
    .repeat_info = hk_repeat_cb,
};

int wl_proxy_add_listener(struct wl_proxy *proxy, void (**implementation)(void), void *data) {
    static int (*real)(struct wl_proxy *, void (**)(void), void *);
    if (!real) real = dlsym(RTLD_NEXT, "wl_proxy_add_listener");
    if (proxy && implementation && strcmp(wl_proxy_get_class(proxy), "wl_keyboard") == 0) {
        for (int i = 0; i < 4; i++) {
            if (hk_wraps[i].kbd == NULL || hk_wraps[i].kbd == (struct wl_keyboard *)proxy) {
                hk_wraps[i].kbd = (struct wl_keyboard *)proxy;
                memcpy(&hk_wraps[i].orig, implementation, sizeof(struct wl_keyboard_listener));
                hk_wraps[i].data = data;
                return real(proxy, (void (**)(void))&hk_listener, &hk_wraps[i]);
            }
        }
    }
    return real(proxy, implementation, data);
}

// Next queued event, or 0 when empty (events are never 0: a key event has a keycode or release marker...
// keycode 0 does not exist, so 0 means empty).
uint64_t blood_hk_next(void) {
    if (hk_head == hk_tail) return 0;
    uint64_t e = hk_queue[hk_head];
    hk_head = (hk_head + 1) % HK_QUEUE;
    return e ? e : 1;
}

// Shift modifier active.
uint32_t blood_hk_shift(void) {
    if (!hk_state) return 0;
    return xkb_state_mod_name_is_active(hk_state, XKB_MOD_NAME_SHIFT, XKB_STATE_MODS_EFFECTIVE) > 0 ? 1 : 0;
}

uint32_t blood_hk_mods(void) { return hk_mods; }
uint32_t blood_hk_seen(void) { return (uint32_t)hk_seen; }

// Alt modifier active (xkb Mod1 index 3 typically; check Mod1 name).
uint32_t blood_hk_ctrl(void) {
    if (!hk_state) return 0;
    return xkb_state_mod_name_is_active(hk_state, XKB_MOD_NAME_CTRL, XKB_STATE_MODS_EFFECTIVE) > 0 ? 1 : 0;
}

uint32_t blood_hk_alt(void) {
    if (!hk_state) return 0;
    return xkb_state_mod_name_is_active(hk_state, XKB_MOD_NAME_ALT, XKB_STATE_MODS_EFFECTIVE) > 0 ? 1 : 0;
}


// Audio output to pw-cat through sid.fifo.
//
// The FIFO fd stays open for the whole session: pw-cat exits on EOF once
// every writer has closed, and the GUI used to open and close the FIFO on
// every frame. Writes are non-blocking so a stalled pw-cat never freezes
// the UI. Before each write, audio queued in the FIFO beyond the latency
// target is discarded (oldest first), like VICE keeping its sound buffer
// near the target fill, so latency cannot grow when emulation runs ahead
// or catches up after a stall.
#include <fcntl.h>
#include <sys/ioctl.h>

// 40 ms of 48 kHz mono s16.
#define HK_AUDIO_TARGET_BYTES (48000 * 2 * 40 / 1000)

#include <stdio.h>
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>

static int hk_audio_fd = -1;
static char hk_audio_path[512];

// The audio FIFO lives outside the working directory, so sound works
// even when bloodC64 runs from a read-only directory:
// $XDG_RUNTIME_DIR/bloodC64-<pid>.fifo, or /tmp if that is unset.
static void hk_audio_remove(void) {
    if (hk_audio_path[0]) unlink(hk_audio_path);
}


// Remove bloodC64-<pid>.fifo files left behind by processes that died
// without running atexit (killed, crashed).
static void hk_audio_cleanup_stale(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        int pid = 0;
        char tail = 0;
        if (sscanf(e->d_name, "bloodC64-%d.fifo%c", &pid, &tail) != 1 || pid <= 0) continue;
        if (pid == (int)getpid()) continue;
        if (kill((pid_t)pid, 0) == 0 || errno == EPERM) continue;
        char path[600];
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        unlink(path);
    }
    closedir(d);
}

// mode: 0 = GUI (pw-cat --latency 20ms), otherwise console defaults.
void blood_hk_audio_start(uint32_t mode) {
    if (hk_audio_path[0]) return;
    const char *dir = getenv("XDG_RUNTIME_DIR");
    struct stat st;
    if (!dir || !dir[0] || stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) dir = "/tmp";
    hk_audio_cleanup_stale(dir);
    snprintf(hk_audio_path, sizeof hk_audio_path, "%s/bloodC64-%d.fifo", dir, (int)getpid());
    unlink(hk_audio_path);
    if (mkfifo(hk_audio_path, 0600) != 0) { hk_audio_path[0] = 0; return; }
    atexit(hk_audio_remove);
    char cmd[1200];
    snprintf(cmd, sizeof cmd,
             "nohup pw-cat %s--rate 48000 --channels 1 --format s16 --raw -p '%s' >/dev/null 2>&1 &",
             mode == 0 ? "--latency 20ms " : "", hk_audio_path);
    int rc = system(cmd);
    (void)rc;
}

static void hk_audio_open(void) {
    if (hk_audio_fd >= 0) return;
    if (!hk_audio_path[0]) blood_hk_audio_start(0);
    if (!hk_audio_path[0]) return;
    hk_audio_fd = open(hk_audio_path, O_RDWR | O_NONBLOCK);
}

static uint64_t hk_audio_queued(void) {
    hk_audio_open();
    int n = 0;
    if (hk_audio_fd < 0 || ioctl(hk_audio_fd, FIONREAD, &n) < 0) return 0;
    return (uint64_t)n;
}

void blood_hk_audio_write(const uint8_t *p, size_t n) {
    hk_audio_open();
    if (hk_audio_fd < 0 || n == 0) return;
    int q = (int)hk_audio_queued();
    int drop = q - HK_AUDIO_TARGET_BYTES;
    char buf[4096];
    while (drop > 0) {
        size_t want = drop > (int)sizeof buf ? sizeof buf : (size_t)drop;
        ssize_t r = read(hk_audio_fd, buf, want);
        if (r <= 0) break;
        drop -= (int)r;
    }
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(hk_audio_fd, p + off, n - off);
        if (w <= 0) break;
        off += (size_t)w;
    }
}
