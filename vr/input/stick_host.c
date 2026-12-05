/* Hookshot VR: The sticks in first person: the gameplay-camera check, the left stick turned to the headset's heading, and the bow's
   aim pitch made from the line between the hands.

   Game-side code, included by host/hos_main.c (its VR HOOK block) in a fixed order: it uses that file's helpers and
   the files included before it. Not compiled on its own. */
/* The caller already selected the live gameplay view. An active EventMgr entry is the reliable cutscene boundary.
   Do not gate this on the player camera's internal state: ordinary traversal can use more states than mouse-look does.
   (VR menu, Cutscene view: during an event the headset may keep the view (the event moves the same camera, camera zero, the
   player camera's view: headless 17 Nov, a chest's event; 19 Nov, a talk, an arrival and a story cinematic). How each kind
   of event is shown is decided in vr/camera/events_host.c.) */
int rx_option(int id, int otherwise);
/* The playing event's name into name[64] ("" when it cannot be read): EventMgr +0x68, its +0x8 (headless 17 Nov:
   Dm_SY_BancChangeArrive on arriving, a chest's BottomOfTheWell_GetGlassTruth). Each new name is logged once. Also read by
   the heading's re-align after events (vr/camera/view_host.c). */
static int oot_vr_event_name(Ctx *c, uint64_t events, char name[64]) {
    name[0] = 0;
    const uint64_t holder = recomp_load64(c, events + 0x68);
    if (holder < 0x80000000ULL || !hos_guest_range(holder, 16)) return 0;
    const uint64_t text = recomp_load64(c, holder + 8);
    if (text < 0x80000000ULL || !hos_guest_range(text, 64)) return 0;
    int n = 0;
    for (; n < 63; n++) { const char ch = (char)recomp_load8(c, text + n); if (ch < 32 || ch > 126) break; name[n] = ch; }
    name[n] = 0;
    static char told[64];
    if (n && strcmp(told, name)) snprintf(told, sizeof told, "%s", name), hos_log("vr: event %s", name);
    return n > 0;
}
/* A story cinematic's name: Dm_ (or DmF_), an area, then a number (Dm_Kokiri_0030). The item get's test
   (vr/items/item_get/item_get_host.c). */
static int oot_vr_cinematic_name(const char *name) {
    const char *p = !strncmp(name, "Dm_", 3) ? name + 3 : !strncmp(name, "DmF_", 4) ? name + 4 : NULL;
    if (!p) return 0;
    const char *u = strchr(p, '_');
    return u && u[1] >= '0' && u[1] <= '9';
}
/* (vr/camera/events_host.c) the playing event's update is shown as a flat screen (the world screen): Cutscene view, the kind
   of event and its camera decide it there (oot_vr_event_frame, each update before this check) */
static int oot_vr_event_flat(void);
static int oot_vr_player_camera(Ctx *c, uint64_t view) {
    const uint64_t camera = oot_gameplay_camera(c);
    if (!camera || recomp_load64(c, camera + 120) != view) return 0;
    return !oot_vr_event_flat();
}

/* Called after the ordinary pad merge. It changes only left-stick direction, never the right-stick camera. */
int hos_vr_radial_open(void);   /* (vr/menu/radial_host.c: 0 closed, 1 the item menu, 2 the equipment menu) */
/* When the left stick last asked Link to move (ns; 0 never): the heading's re-align after events counts only the turns Link
   makes without it (vr/camera/view_host.c). A push past kVrLeftStickMoving of full counts. */
#define kVrLeftStickMoving (0.2f * 32767.0f)
static volatile int64_t oot_vr_left_stick_seen;
void hos_oot_vr_input(int32_t stick[4]) {
    const int64_t now = hos_now_ns();
    const int radial = hos_vr_radial_open();
    if (radial == 1) stick[0] = stick[1] = 0;   /* (the item menu is open: the left stick picks, Link stands) */
    if (radial == 2) stick[2] = stick[3] = 0;   /* (the equipment menu: the right stick picks, the view does not turn) */
    if (hypotf((float)stick[0], (float)stick[1]) > kVrLeftStickMoving)
        __atomic_store_n(&oot_vr_left_stick_seen, now, __ATOMIC_RELEASE);
    const int64_t bow = __atomic_load_n(&oot_vr_turn_bow_seen, __ATOMIC_ACQUIRE);
    HookshotVrHead head;
    if (rx_vr_head(&head) && head.active && head.mode == 1) {   /* (first person: the right stick turns the view's heading) */
        __atomic_store_n(&oot_vr_turn_stick, stick[2], __ATOMIC_RELAXED);
        __atomic_store_n(&oot_vr_turn_input_seen, now, __ATOMIC_RELEASE);
        if (bow && now-bow < 100000000LL) stick[2] = 0; // (aiming or guarding: not the game's legacy bow yaw either)
        /* (the game never gets the right stick's up and down: the headset is the view's pitch. It tilted the game camera,
           most of all with Jump on right stick up, each jump tilting it further until the game culled the VR body, 17 Nov) */
        stick[3] = 0;
    }
    const int64_t seen = __atomic_load_n(&oot_vr_move_seen, __ATOMIC_ACQUIRE);
    if (!seen || hos_now_ns() - seen > 200000000LL) return;
    const uint32_t bits = __atomic_load_n(&oot_vr_move_yaw_bits, __ATOMIC_RELAXED);
    float yaw;
    memcpy(&yaw, &bits, sizeof yaw);
    const float co = cosf(yaw), si = sinf(yaw);
    const float x = co * stick[0] + si * stick[1];
    const float y = -si * stick[0] + co * stick[1];
    stick[0] = (int32_t)fmaxf(-32767.0f, fminf(32767.0f, x));
    stick[1] = (int32_t)fmaxf(-32767.0f, fminf(32767.0f, y));
}
