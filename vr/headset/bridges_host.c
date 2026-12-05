/* Hookshot VR: The game side's calls into the renderer's VR code (gpu side, vr/headset/vk_vr.cpp): the head pose, the
   hands, the bow, rumble, the drawn camera and the equipment state.

   A piece of host/rx_backend.c, included there at its VR HOOK (it uses that file's helpers). Not compiled on its own. */
/* (OoT VR) the back end's headset (vr/headset/vk_vr.cpp), when it has one: the head's pose, and which one a camera was built with */
typedef struct { uint32_t seq; int active, mode, move_head, level, height_cm, body_depth_cm; float q[4], p[3]; float lean, tan_half_x, tan_half_y; int detail, foliage, child_height_cm; } HookshotVrHead;
int rx_vr_head(HookshotVrHead *out) {
    static int (*fn)(HookshotVrHead *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(HookshotVrHead *))(void *)GetProcAddress(vk_module, "hookshot_vr_head"), looked = 1;
    return fn ? fn(out) : 0;
}
/* (OoT VR) the headset shows the game: the player is in the headset, not at the desktop, so the controllers count even with
   the game's window behind other windows (host/nn_hid.c, gpu/vk/vk_menu.cpp). The keyboard and mouse stay with the window */
int rx_vr_presenting(void) {
    HookshotVrHead h;
    return rx_vr_head(&h) && h.active;
}
/* (OoT VR) the Quest/OpenXR controllers, in the headset's recentred frame */
typedef struct {
    int valid;
    float grip_q[4], grip_p[3], aim_q[4], aim_p[3], lin_vel[3], ang_vel[3];
    float trigger, squeeze, stick[2];
    uint32_t buttons;
} HookshotVrHand;
typedef struct { uint32_t seq; HookshotVrHand hand[2]; } HookshotVrHands;
int rx_vr_hands(HookshotVrHands *out) {
    static int (*fn)(HookshotVrHands *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(HookshotVrHands *))(void *)GetProcAddress(vk_module, "hookshot_vr_hands"), looked = 1;
    return fn ? fn(out) : 0;
}
/* (OoT VR) the VR menu (vr/menu/vr_menu.inc): toggle 1 opens or closes it, 0 only asks; open now, 1, or not, 0 */
int rx_vr_menu(int toggle) {
    static int (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_menu"), looked = 1;
    return fn ? fn(toggle) : 0;
}
/* (OoT VR) the game's full-screen menus, by their screens' updates (host/oot_menu.c hos_oot_menu_tick sees every menu
   screen's update, by its class): UICommonScreen, the menus' common screen (the title, the file select and the pause menu
   update it, play does not: headless 22 Nov), the pause menu's (UIPlusMenuScreen, UIMenuOverlayScreen over it) and the quick
   select's. Up
   while one of them updated within 150 ms. Each other class is logged once, with the second it was first seen, to tell the title's and the
   file select's apart (research, bounded) */
/* (and the item quick select's: its row, vtable 0x84c0d430, and its background, UIShortCutBGScreen
   (nx2/oot_wide.py KEEP_VTABLES 0). Opened from the pad it was a gameplay frame the game had stopped drawing a camera for,
   shown centred on the head, and its background, now in the band, short of the picture's bottom; headset 22 Nov) */
static const uint64_t vr_menu_screens[] = {0x84c04fb0ULL, 0x84c0baa8ULL, 0x84c08aa0ULL, 0x84c0d430ULL, 0x84c0d098ULL};
static volatile int64_t vr_menu_at;
static volatile int64_t vr_common_at, vr_game_menu_at;   /* (the title's: UICommonScreen alone; the pause menu's and the quick select's own) */
static volatile int64_t vr_pause_menu_at;   /* (the pause menu's alone: UIPlusMenuScreen, UIMenuOverlayScreen over it) */
/* (the 3D title) the title's own screen, 0x84c106e8: updated at the title (5.1 s into the user's log, f13bcf6b) and never in
   6 minutes of play with pauses and saves there, where 0x84c04680 (the save dialog's too) was */
static volatile int64_t vr_title_screen_at;
int64_t hos_vr_title_screen_ns(void) { return __atomic_load_n(&vr_title_screen_at, __ATOMIC_ACQUIRE); }
void hos_vr_menu_screen_seen(uint64_t vt) {
    if (vt == 0x84c106e8ULL) __atomic_store_n(&vr_title_screen_at, hos_now_ns(), __ATOMIC_RELEASE);
    for (unsigned i = 0; i < sizeof vr_menu_screens / sizeof vr_menu_screens[0]; i++)
        if (vt == vr_menu_screens[i]) {
            __atomic_store_n(&vr_menu_at, hos_now_ns(), __ATOMIC_RELEASE);
            __atomic_store_n(i == 0 ? &vr_common_at : &vr_game_menu_at, hos_now_ns(), __ATOMIC_RELEASE);
            if (i == 1 || i == 2) __atomic_store_n(&vr_pause_menu_at, hos_now_ns(), __ATOMIC_RELEASE);
            /* (the headset's FOV and shape off the menu's 3D cameras at once: the view hook, which also says so
               (vr/camera/view_host.c), may not run while the game is paused) */
            extern volatile float hos_vr_fov_y, hos_vr_aspect;
            hos_vr_fov_y = hos_vr_aspect = 0;
        }
    static uint64_t seen[48];
    static int64_t last[48];
    static volatile int n_seen, lock, told;
    if (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE)) return;
    static int64_t t0;
    const int64_t now = hos_now_ns();
    if (!t0) t0 = now;
    int k = -1;
    for (int i = 0; i < n_seen && k < 0; i++) if (seen[i] == vt) k = i;
    if (k < 0 && n_seen < 48) k = n_seen++, seen[k] = vt, last[k] = 0;
    if (k >= 0) {
        if ((!last[k] || now - last[k] > 1000000000LL) && told < 60)
            told++, hos_log("vr: menu screen %#llx updates %s at %.1f s", (unsigned long long)vt, last[k] ? "again" : "first",
                            (double)(now - t0) / 1e9);
        last[k] = now;
    }
    __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
}
/* (vr/camera/view_host.c) the pause menu or the quick select updated in the last 300 ms */
int hos_vr_game_menu_now(void) {
    const int64_t at = __atomic_load_n(&vr_game_menu_at, __ATOMIC_ACQUIRE);
    return at && hos_now_ns() - at < 300000000LL;
}
/* (vr/input/controllers_host.c) the game's pause menu itself updated in the last 300 ms: a tap of Y closes it as it opened it
   (Link is not updated meanwhile, so the first person test reads off there) */
int hos_vr_pause_menu_now(void) {
    const int64_t at = __atomic_load_n(&vr_pause_menu_at, __ATOMIC_ACQUIRE);
    return at && hos_now_ns() - at < 300000000LL;
}
int hos_vr_menu_now(void) {
    const int64_t at = __atomic_load_n(&vr_menu_at, __ATOMIC_ACQUIRE);
    return at && hos_now_ns() - at < 150000000LL;
}
/* (OoT VR, the 3D title: vr/title3d) the title or its file select is up over a map: the title's phase (from the
   start, and from the pause menu when Link does not come back, until Link is in play), Link not updated for a second (the title's
   map is loaded without him: vr/title3d/build_title3d.py) and neither the pause menu's nor the quick select's screens. Not the
   menus' common screen: headless 30 Nov (r2), the title updated four other screens (0x84c0ffb0, 0x84c061c8, 0x84c106e8, then
   0x84c04680 with its buttons) and never it, so the title scene was never entered */
int hos_vr_title_3d_on(void) {   /* (the VR menu's Title Screen row, title= in the options file, 3D unless 0: read once, at the start) */
    static int on = -1;
    if (on >= 0) return on;
    int title = 1;
    FILE *o = hos_options_file()[0] ? fopen(hos_options_file(), "r") : NULL;
    if (o) {
        char line[80];
        while (fgets(line, sizeof line, o))
            if (!strncmp(line, "title=", 6)) title = atoi(line + 6) == 1;
        fclose(o);
    }
    return on = title && rx_vr_asked();
}
static volatile int vr_title_phase = 1;   /* (from the start, and from the pause menu to the title, until Link is in play again) */
static volatile int vr_title_entered = 1;   /* (the 3D title itself: from the start; after a pause, once the title's screen is up) */
static int64_t vr_title_phase_at;
int hos_vr_title_scene_now(void) {
    if (!hos_vr_title_3d_on()) return 0;
    int64_t hos_oot_player_seen_ns(void);
    const int64_t now = hos_now_ns(), game = __atomic_load_n(&vr_game_menu_at, __ATOMIC_ACQUIRE), link = hos_oot_player_seen_ns();
    return vr_title_phase && vr_title_entered && (!game || now - game > 500000000LL) &&
           (!link || now - link > 1000000000LL);
}
/* (OoT VR) each present: a full-screen menu is up (hos_vr_menu_now), its frame shown flat as the picture's middle 16:9
   (vr/headset/frame_capture.inc menu_tick) */
void rx_vr_menu_screen(int menu) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_menu_screen"), looked = 1;
    if (fn) fn(menu);
}
/* (OoT VR, the 3D title) the save guard's window: our title map's arrival only. It opens when the title's own screen first
   updates in this title's phase (VrTitleScene's OpenTitle, after its ChangeBanc and AfterChangeBanc's autosave request, before
   BeforeTitle turns autosave on) and closes 4 s after the title's view first holds, or 10 s after it opened if the view never
   holds. The user, 1 Dec (rtt-dmt-1dec.log): a save made in the pause menu at Death Mountain Trail committed 2 s after the menu
   closed, Link not back yet: the old guard (the whole phase from the pause's close) left it out and the slot stayed at Zora's
   River. Every save before the title's screen (the pause menu's, Return to Title's own) and the file select's (logo 7.7 s or
   more after the view holds) passes. In ten title runs of 1 Dec no commit came inside this window at all */
#include "title_save_guard.h"
static volatile int64_t vr_title_guard_open, vr_title_guard_view;
static void vr_title_guard_tick(int64_t now) {
    int hos_vr_title_view_held(void);
    const int64_t screen = __atomic_load_n(&vr_title_screen_at, __ATOMIC_ACQUIRE);
    if (!vr_title_phase || !vr_title_entered) return;
    if (!__atomic_load_n(&vr_title_guard_open, __ATOMIC_ACQUIRE) && screen > vr_title_phase_at)
        __atomic_store_n(&vr_title_guard_open, screen, __ATOMIC_RELEASE);
    if (__atomic_load_n(&vr_title_guard_open, __ATOMIC_ACQUIRE) && !__atomic_load_n(&vr_title_guard_view, __ATOMIC_ACQUIRE) &&
        hos_vr_title_view_held())
        __atomic_store_n(&vr_title_guard_view, now, __ATOMIC_RELEASE);
}
/* (OoT VR, the 3D title: vr/title3d) whether a commit of the game's save slots is refused now (host/nn_fs.c Commit): the switch
   on, the title's phase, Link not in play for 2 s, no pause menu for 2 s, and inside the guard's window above (our title map's
   arrival). The map behind the title arrives with AfterChangeBanc's autosave request (Sequence/AfterChangeBanc #79, after its
   IsSkipBootEvent branches); autosave is off then (VrTitleScene) but BeforeTitle turns it on once the title is up, so a request
   the game keeps could save the empty title world over the player's slot. why: the reason, held or passed (empty in play) */
static void vr_title_phase_tick(void) {   /* (each present: rx_vr_title_scene) */
    int64_t hos_oot_player_seen_ns(void);
    const int64_t now = hos_now_ns(), link = hos_oot_player_seen_ns(), game = __atomic_load_n(&vr_game_menu_at, __ATOMIC_ACQUIRE);
    if (link && now - link < 500000000LL) {   /* (Link in play: the title over, its pick forgotten) */
        void hos_vr_title_over(void);
        if (vr_title_phase) hos_vr_title_over();
        vr_title_phase = 0;
    }
    else if (!vr_title_phase && game && now - game > 2000000000LL && now - game < 30000000000LL && link < game) {
        vr_title_phase = 1, vr_title_entered = 0, vr_title_phase_at = now;
        __atomic_store_n(&vr_title_guard_open, 0, __ATOMIC_RELEASE), __atomic_store_n(&vr_title_guard_view, 0, __ATOMIC_RELEASE);
    }
    /* (the 3D title itself only once the title's own screen updates after that: a save from the pause menu also closes it with
       Link not updated, and the 3D title took over the Spirit Temple, fed its world Dark Link's viewpoint and held its clock,
       the user's log on f13bcf6b. The saves stay held from the pause's close, as before: the title map's autosave request) */
    if (vr_title_phase && !vr_title_entered && __atomic_load_n(&vr_title_screen_at, __ATOMIC_ACQUIRE) > vr_title_phase_at)
        vr_title_entered = 1;
    vr_title_guard_tick(now);
}
int hos_vr_title_save_guard(char *why, size_t cap) {
    why[0] = 0;
    if (!hos_vr_title_3d_on()) return 0;
    int64_t hos_oot_player_seen_ns(void);
    return vr_title_guard_decide(vr_title_phase, vr_title_entered, hos_now_ns(), hos_oot_player_seen_ns(),
                                 __atomic_load_n(&vr_game_menu_at, __ATOMIC_ACQUIRE), __atomic_load_n(&vr_title_guard_open, __ATOMIC_ACQUIRE),
                                 __atomic_load_n(&vr_title_guard_view, __ATOMIC_ACQUIRE), why, cap);
}
/* (OoT VR, the 3D title) the maps whose title did not show at an earlier start (its view never held: a map that needs Link,
   say), one a line in title3d_skipped.txt in the user folder: the title's preset is then a Kokiri Forest one
   (vr/camera/view_host.c hos_vr_title_first_preset). Delete the file to try them again */
static void vr_title_skip_path(char *out, size_t cap) {
    extern const char *hos_user_dir;   /* (host/nn_fs.c) */
    snprintf(out, cap, "%s/title3d_skipped.txt", hos_user_dir ? hos_user_dir : ".");
}
int hos_vr_title_map_skipped(const char *map) {
    static char list[2048];
    static int read_once;
    if (!read_once) {
        read_once = 1;
        char path[1024];
        vr_title_skip_path(path, sizeof path);
        FILE *f = fopen(path, "r");
        if (f) {
            const size_t n = fread(list, 1, sizeof list - 1, f);
            list[n] = 0;
            fclose(f);
        }
    }
    const size_t len = strlen(map);
    for (const char *p = strstr(list, map); p; p = strstr(p + 1, map))
        if ((p == list || p[-1] == '\n') && (p[len] == '\n' || p[len] == '\r' || !p[len])) return 1;
    return 0;
}
static void vr_title_skip_map(const char *map) {
    char path[1024];
    vr_title_skip_path(path, sizeof path);
    FILE *f = fopen(path, "a");
    if (f) fprintf(f, "%s\n", map), fclose(f);
    hos_log("vr: title 3D: the title's map %s did not show in 45 s (it may need Link): left out from the next start (%s)", map, path);
}
/* (OoT VR, the 3D title: vr/title3d) each present: whether the title's view is held, so its 2D layer goes on the panel */
void rx_vr_title_scene(int on) {
    static void (*fn)(int);
    static int looked;
    if (hos_vr_title_3d_on()) vr_title_phase_tick();
    {   /* (the fallback said: the title up for 3 s without its viewpoint held is shown flat, as without the 3D title; for 20 s,
           on a map other than Kokiri Forest's, that map is left out from the next start) */
        static int64_t since, ever_held;
        static int skipped;
        const int64_t now = hos_now_ns();
        if (on) since = 0, ever_held = now;
        else if (hos_vr_title_scene_now()) {
            if (!since) since = now;
            const char *hos_vr_title_map(void);
            if (!skipped && !ever_held && now - since > 45000000000LL) {   /* (45 s: the title's fast load holds the view later) */
                const char *map = hos_vr_title_map();
                if (map && strcmp(map, "KokiriForest_Child")) skipped = 1, vr_title_skip_map(map);
            }
        } else since = 0;
    }
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_title_scene"), looked = 1;
    if (fn) fn(on);
}
/* (vr/camera/view_host.c) the runtime's recenters of the room's space, counted by the headset side: the title re-anchors */
int rx_vr_space_changes(void) {
    static int (*fn)(void);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(void))(void *)GetProcAddress(vk_module, "hookshot_vr_space_changes"), looked = 1;
    return fn ? fn() : 0;
}
/* (vr/camera/view_host.c) the title's forward anchored again: the renderer places the panel from the head's yaw now */
void rx_vr_title_anchor(void) {
    static void (*fn)(void);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(void))(void *)GetProcAddress(vk_module, "hookshot_vr_title_anchor"), looked = 1;
    if (fn) fn();
}
/* (host/rx_backend.c, each present) the title's map up before its view holds: the renderer keeps the world black */
void rx_vr_title_map(int up) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_title_map"), looked = 1;
    if (fn) fn(up);
}
/* (vr/camera/view_host.c) the world's intro black at the title, 0..1 (1 before the headset's side says): the theme follows it */
float rx_vr_title_intro(void) {
    static float (*fn)(void);
    static int looked;
    if (!looked && vk_module) fn = (float (*)(void))(void *)GetProcAddress(vk_module, "hookshot_vr_title_intro"), looked = 1;
    return fn ? fn() : 1.0f;
}
/* (vr/camera/view_host.c) the title's preset's panel side: 0 center, 1 left, 2 right */
void rx_vr_title_side(int side) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_title_side"), looked = 1;
    if (fn) fn(side);
}
/* (vr/camera/view_host.c) the title's world faded to black by that much (0 none, 1 black): the 3D scene's tour between viewpoints */
void rx_vr_title_fade(float black) {
    static void (*fn)(float);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(float))(void *)GetProcAddress(vk_module, "hookshot_vr_title_fade"), looked = 1;
    if (fn) fn(black);
}
/* (and host/display.c hos_mouse_game_pointer) where a hand points on the panel, 0..1 (v down), and its trigger; 0: none */
int rx_vr_title_pointer(float *u, float *v, int *pressed) {
    static int (*fn)(float *, float *, int *);
    static int looked;
    if (!hos_vr_title_3d_on()) return 0;
    if (!looked && vk_module) fn = (int (*)(float *, float *, int *))(void *)GetProcAddress(vk_module, "hookshot_vr_title_pointer"), looked = 1;
    return fn ? fn(u, v, pressed) : 0;
}
/* (OoT VR) VR was asked for at start (the headset's instance made): host_wide_menus has the game draw every menu in the
   picture's middle 16:9 */
int rx_vr_wanted(void) {
    static int (*fn)(void);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(void))(void *)GetProcAddress(vk_module, "hookshot_vr_wanted"), looked = 1;
    return fn ? fn() : 0;
}
/* VR was asked for this run: HOOKSHOT_VR, else vr= in the options file (as vr/headset/runtime_loader.inc asked has it) */
int rx_vr_asked(void) {
    static int asked = -1;
    if (asked >= 0) return asked;
    const char *v = getenv("HOOKSHOT_VR");
    int vr = v ? atoi(v) != 0 : 0;
    FILE *o = v || !hos_options_file()[0] ? NULL : fopen(hos_options_file(), "r");
    if (o) {
        char line[80];
        while (fgets(line, sizeof line, o))
            if (!strncmp(line, "vr=", 3)) vr = atoi(line + 3) != 0;
        fclose(o);
    }
    return asked = vr;
}
/* VR's game side runs: asked for at the start and, from the first present on, the runtime answered. With VR off every hook in
   the game's code (vr/vr_game_hooks.py), Link's update, the view's and the menu screens' is this one read */
volatile int hos_vr_on;
void rx_vr_on_boot(void) {
    hos_vr_on = rx_vr_asked();
#ifdef HOOKSHOT_VR_RESEARCH   /* (the headless switches that use VR's code without the headset) */
    hos_vr_on = 1;
#endif
}
void rx_vr_on_tick(void) {   /* (each present, from the first: the Vulkan instance is made) */
#ifndef HOOKSHOT_VR_RESEARCH
    hos_vr_on = hos_vr_on && rx_vr_wanted();
#endif
}
/* (OoT VR) Link's first-person root and age, associated with the camera pose above. */
void rx_vr_body(uint32_t seq, int active, int child, const float root[3], const float right[3], const float back[3]) {
    static void (*fn)(uint32_t, int, int, const float *, const float *, const float *);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(uint32_t, int, int, const float *, const float *, const float *))(void *)GetProcAddress(vk_module, "hookshot_vr_body"), looked = 1;
    if (fn) fn(seq, active, child, root, right, back);
}
/* (OoT VR) a crawl, told just before the body of the same pose (vr/camera/crawl_host.c): how far into it, how far the
   view came down (m) */
void rx_vr_crawl(uint32_t seq, float amount, float lowered) {
    static void (*fn)(uint32_t, float, float);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(uint32_t, float, float))(void *)GetProcAddress(vk_module, "hookshot_vr_crawl"), looked = 1;
    if (fn) fn(seq, amount, lowered);
}
/* (OoT VR) a buzz in one controller (0 left, 1 right): the recorders' start and end */
void rx_vr_rumble(int hand, float amplitude, float seconds) {
    static void (*fn)(int, float, float);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int, float, float))(void *)GetProcAddress(vk_module, "hookshot_vr_rumble"), looked = 1;
    if (fn) fn(hand, amplitude, seconds);
}
/* (OoT VR) the way Link's first-person torso faces (world yaw), while the renderer poses his tracked body */
int rx_vr_body_heading(float *yaw) {
    static int (*fn)(float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(float *))(void *)GetProcAddress(vk_module, "hookshot_vr_body_heading"), looked = 1;
    return fn ? fn(yaw) : 0;
}
/* (OoT VR) both hands in the game world (per hand: valid, position, velocity, trigger, grip, the grip's axes, angular
   velocity), while the tracked body is posed */
int rx_vr_hands_world(float out[42]) {
    static int (*fn)(float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(float *))(void *)GetProcAddress(vk_module, "hookshot_vr_hands_world"), looked = 1;
    return fn ? fn(out) : 0;
}
/* (OoT VR) a bomb of this radius (m, as drawn) is in this VR hand (0 left, 1 right), or 0, and where the game has its
   centre (world, m; may be NULL): the hand's grip and the drawn bomb's lock (every game frame) */
void rx_vr_hand_holds(int hand, float radius, const float centre[3]) {
    static void (*fn)(int, float, const float *);
    static int looked;
    if (!looked && vk_module)
        fn = (void (*)(int, float, const float *))(void *)GetProcAddress(vk_module, "hookshot_vr_hand_holds"), looked = 1;
    if (fn) fn(hand, radius, centre);
}
/* (OoT VR) a hand's pointing line as the drawn hand points (the wrist calibration in it): the Boomerang's aim */
int rx_vr_hand_ray_drawn(int hand, float out[6]) {
    static int (*fn)(int, float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(int, float *))(void *)GetProcAddress(vk_module, "hookshot_vr_hand_ray_drawn"), looked = 1;
    return fn ? fn(hand, out) : 0;
}
/* (OoT VR) a hand's pointing line in the game world (origin xyz, unit direction xyz: the controller's aim pose), whatever it
   holds: the bombs' throw arc and gravity pull (vr/items/bomb/bomb_host.c) */
int rx_vr_hand_ray(int hand, float out[6]) {
    static int (*fn)(int, float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(int, float *))(void *)GetProcAddress(vk_module, "hookshot_vr_hand_ray"), looked = 1;
    return fn ? fn(hand, out) : 0;
}
/* (OoT VR) the bombs' marks in the headset (vr/items/bomb/bomb_marks.inc), every game frame: n marks of 8 floats (kind, x, y,
   z, size, the surface's normal x, y, z; kind 1 the throw arc's dots, 2 where it lands: Bomb aim Arc) */
void rx_vr_bomb_marks(const float *marks, int n) {
    static void (*fn)(const float *, int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(const float *, int))(void *)GetProcAddress(vk_module, "hookshot_vr_bomb_marks"), looked = 1;
    if (fn) fn(marks, n);
}
/* (OoT VR) the Comfort Aids' causes now (vr/comfort/comfort_host.c -> vr/comfort/vignette_layer.inc), every game frame in first
   person: moving, turning, in the air, the game moving Link, each 0 or 1 */
void rx_vr_comfort(const float cause[4]) {
    static void (*fn)(const float *);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(const float *))(void *)GetProcAddress(vk_module, "hookshot_vr_comfort"), looked = 1;
    if (fn) fn(cause);
}
/* (OoT VR) the bombs' state for the renderer, every game frame (vr/items/bomb/bomb_host.c): per hand what it holds (0
   none, 1 a bomb, 2 a Bomb Flower), per hand whether Link's lift has it, the bomb the pull would take (its kind, 0 none,
   and its centre: world, m) */
void rx_vr_bomb_state(const float state[8]) {
    static void (*fn)(const float *);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(const float *))(void *)GetProcAddress(vk_module, "hookshot_vr_bomb_state"), looked = 1;
    if (fn) fn(state);
}
/* (OoT VR) a Bomb Flower fruit's body, from your game's model (vr/tools/generate/bomb_flower.py): its centre above the
   actor's origin (x y z) and its radius, m: how a VR hand holds one (vr/items/bomb/bomb_host.c) */
int rx_vr_flower_shape(float out[4]) {
    static int (*fn)(float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(float *))(void *)GetProcAddress(vk_module, "hookshot_vr_flower_shape"), looked = 1;
    return fn ? fn(out) : 0;
}
/* (OoT VR) the hand holding the sword taken from the back (0 left, 1 right, -1 none: vr/input/controllers_host.c), every
   input read */
void rx_vr_sword_hand(int hand) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_sword_hand"), looked = 1;
    if (fn) fn(hand);
}
/* (OoT VR) whether the game guards (its ZL held), every input read: vr/input/controllers_host.c; the held shield faces
   forward then (vr/items/gear/held_gear.inc) */
void rx_vr_shield_guard(int guarding) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_shield_guard"), looked = 1;
    if (fn) fn(guarding);
}
/* (OoT VR) the held shield as drawn lately: hand, origin, rotation (row major; column 1 its face), or 0 (vr/items/shield) */
int rx_vr_shield_pose(float out[13]) {
    static int (*fn)(float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(float *))(void *)GetProcAddress(vk_module, "hookshot_vr_shield_pose"), looked = 1;
    return fn ? fn(out) : 0;
}
/* (OoT VR) one model bound to Link, by the game's own bind (vr/items/gear/gear_bind_host.c): its two palette buffers, their
   bytes, Link's palette slot it hangs from, his age, its first palette matrix against that slot's (3x4 rows), and each of its
   n palette matrices' slot (-1 none) and attachment (12 floats each) */
void rx_vr_gear_bind(uint64_t addr0, uint64_t addr1, uint32_t bytes, int slot, int adult, const float a[12], const char *name,
                     int n, const int16_t *slots, const float *k) {
    typedef void (*Fn)(uint64_t, uint64_t, uint32_t, int, int, const float *, const char *, int, const int16_t *, const float *);
    static Fn fn;
    static int looked;
    if (!looked && vk_module) fn = (Fn)(void *)GetProcAddress(vk_module, "hookshot_vr_gear_bind"), looked = 1;
    if (fn) fn(addr0, addr1, bytes, slot, adult, a, name, n, slots, k);
}
/* (OoT VR) whether Link wears a mask now (the save's EquipHeadArmor, vr/menu/radial_host.c), twice a second */
void rx_vr_head_mask(int worn) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_head_mask"), looked = 1;
    if (fn) fn(worn);
}
/* (OoT VR) Link's place the held shield was drawn about (world), with rx_vr_shield_pose's, or 0 (vr/items/shield) */
int rx_vr_shield_root(float out[3]) {
    static int (*fn)(float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(float *))(void *)GetProcAddress(vk_module, "hookshot_vr_shield_root"), looked = 1;
    return fn ? fn(out) : 0;
}
/* (OoT VR) the hand holding the Deku Stick (0 left, 1 right, -1 none, -2 let go and being put away:
   vr/input/controllers_host.c vr_stick), when it changes and every 0.1 s */
void rx_vr_stick_hand(int hand) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_stick_hand"), looked = 1;
    if (fn) fn(hand);
}
/* (OoT VR) the hand holding the Megaton Hammer (as the Deku Stick's: vr/input/controllers_host.c vr_hammer) */
void rx_vr_hammer_hand(int hand) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_hammer_hand"), looked = 1;
    if (fn) fn(hand);
}
/* (OoT VR) the hand holding a bottle (0 left, 1 right, -1 none, -2 let go and being put away: vr/items/bottle/bottle_host.c),
   when it changes and every 0.1 s */
void rx_vr_bottle_hand(int hand) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_bottle_hand"), looked = 1;
    if (fn) fn(hand);
}
/* (OoT VR) the hand holding a trade item and which (0 left, 1 right, -1 none, -2 let go and being put away; the item 31 to
   44, 0 none: vr/items/trade/trade_host.c), when it changes and every 0.1 s */
void rx_vr_trade_hand(int hand, int item) {
    static void (*fn)(int, int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int, int))(void *)GetProcAddress(vk_module, "hookshot_vr_trade_hand"), looked = 1;
    if (fn) fn(hand, item);
}
/* (OoT VR) the held bottle corked (1) or open (0): vr/items/bottle/bottle_host.c, every game frame while a hand holds it */
void rx_vr_bottle_cork(int corked) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_bottle_cork"), looked = 1;
    if (fn) fn(corked);
}
/* (OoT VR) the headset's position in the game world (vr/items/bottle/bottle_host.c: a bottle held to the mouth), 0 without */
int rx_vr_eye_world(float out[3]) {
    static int (*fn)(float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(float *))(void *)GetProcAddress(vk_module, "hookshot_vr_eye_world"), looked = 1;
    return fn ? fn(out) : 0;
}
/* (OoT VR) coherent first-person bow solution, supplied by the replay backend. */
int rx_vr_bow(float out[12]) {
    static int (*fn)(float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(float *))(void *)GetProcAddress(vk_module, "hookshot_vr_bow"), looked = 1;
    return fn ? fn(out) : 0;
}
void rx_vr_bow_active(int active) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_bow_active"), looked = 1;
    if (fn) fn(active);
}
/* (OoT VR) the hookshot: the controller's line in the game world (origin xyz, unit direction xyz), and whether a VR hand
   holds it (the game's flat reticle hidden): vr/items/hookshot/hookshot_host.c */
int rx_vr_hook_ray(int hand, float out[6]) {
    static int (*fn)(int, float *);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(int, float *))(void *)GetProcAddress(vk_module, "hookshot_vr_hook_ray"), looked = 1;
    return fn ? fn(hand, out) : 0;
}
void rx_vr_hook_active(int active) {
    static void (*fn)(int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int))(void *)GetProcAddress(vk_module, "hookshot_vr_hook_active"), looked = 1;
    if (fn) fn(active);
}
/* (OoT VR) the boomerang (vr/items/boomerang/boomerang_host.c): the hand that holds its model (0 left, 1 right, -1 none, -2
   hidden: being put away), and its reticle's place in the game world while it aims */
void rx_vr_boomerang(int hand, int reticle, const float at[3]) {
    static void (*fn)(int, int, const float *);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int, int, const float *))(void *)GetProcAddress(vk_module, "hookshot_vr_boomerang"), looked = 1;
    if (fn) fn(hand, reticle, at);
}
/* (OoT VR) the third-person aim (vr/items/aim/third_person_aim_host.c): where the shot will land in the game world, every game
   frame while an item aims in third person (kind 1 shown there, 0 not aiming) */
void rx_vr_aim_mark(int kind, const float at[3]) {
    static void (*fn)(int, const float *);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(int, const float *))(void *)GetProcAddress(vk_module, "hookshot_vr_aim_mark"), looked = 1;
    if (fn) fn(kind, at);
}
/* (OoT VR) the radial menu's state (vr/menu/radial_host.c -> vr/menu/radial_draw.inc): open side (-1 closed), count, highlighted
   slot, current slot, then the shown items (vr/menu/radial_items.h indexes) */
int rx_vr_radial(const int32_t *data, int n) {
    static void (*fn)(const int32_t *, int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(const int32_t *, int))(void *)GetProcAddress(vk_module, "hookshot_vr_radial"), looked = 1;
    if (fn) fn(data, n);
    return fn != 0;
}
/* (OoT VR) the wrist check HUD's values and why it may not show (vr/menu/wrist_host.c -> vr/menu/wrist_draw.inc) */
int rx_vr_wrist(const int32_t *data, int n) {
    static void (*fn)(const int32_t *, int);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(const int32_t *, int))(void *)GetProcAddress(vk_module, "hookshot_vr_wrist"), looked = 1;
    if (fn) fn(data, n);
    return fn != 0;
}
/* (OoT VR) the Bool flags (their MurmurHash3s) the wrist HUD's map pictures are shown by, at most max: how many */
int rx_vr_wrist_flags(uint32_t *hashes, int max) {
    static int (*fn)(uint32_t *, int);
    static int looked;
    if (!looked && vk_module) fn = (int (*)(uint32_t *, int))(void *)GetProcAddress(vk_module, "hookshot_vr_wrist_flags"), looked = 1;
    return fn ? fn(hashes, max) : 0;
}
/* (OoT VR) owned sword/shield state, captured on the game thread, not guessed from rendering. */
void rx_vr_equipment(uint32_t seq, uint32_t known, uint32_t drawn, const uint64_t owners[2]) {
    static void (*fn)(uint32_t, uint32_t, uint32_t, const uint64_t *);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(uint32_t, uint32_t, uint32_t, const uint64_t *))(void *)GetProcAddress(vk_module, "hookshot_vr_equipment"), looked = 1;
    if (fn) fn(seq, known, drawn, owners);
}
/* (OoT VR) the view the game built a gameplay camera with, for the pose it was built from (seq) */
void rx_vr_drawn(uint32_t seq, const float view[12]) {
    static void (*fn)(uint32_t, const float *);
    static int looked;
    if (!looked && vk_module) fn = (void (*)(uint32_t, const float *))(void *)GetProcAddress(vk_module, "hookshot_vr_drawn"), looked = 1;
    if (fn) fn(seq, view);
}
#include "../items/ocarina/ocarina_bridges_host.c"   /* (the ocarina: its holding hand and its place on the VR belt) */
#include "../items/item_get/item_get_bridges_host.c"   /* (an item get plays: the item in front of the headset) */
