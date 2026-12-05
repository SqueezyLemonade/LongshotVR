/* Hookshot VR: The headset camera itself: each frame, the game's gameplay view replaced by the head pose (first person) or turned by
   it (third person). Called from hos_oot_free_view.

   Game-side code, included by host/hos_main.c (its VR HOOK block) in a fixed order: it uses that file's helpers and
   the files included before it. Not compiled on its own. */

/* When first person last drove the live gameplay view (ns; 0: not now): the controllers ask it (controllers_host.c) so the
   right stick's jump and the freed upper button apply only while playing, never in menus, text, cutscenes or third person */
static volatile int64_t oot_vr_first_person_seen;
/* (stale by the game's own frames, not the clock: seen at its last present or the two before. A long frame (a load, a
   hitch: no present meanwhile) is no longer "not first person": the sword was put away, headset 30 Nov "if there is a
   lag spike the items are removed from my hands". 200 ms kept as well, for a game that presents nothing) */
extern volatile LONG64 hos_present_count;   /* (host/display.c, posix/display_sdl.c: the game's presents) */
static volatile int64_t oot_vr_first_person_present, oot_vr_event_view_seen, oot_vr_event_view_present;
#define kVrViewPresents 2
static int oot_vr_view_fresh(int64_t seen, int64_t at_present) {
    return seen && (hos_now_ns() - seen < 200000000LL ||
                    __atomic_load_n(&hos_present_count, __ATOMIC_RELAXED) - at_present <= kVrViewPresents);
}
int hos_oot_vr_first_person(void) {
    return oot_vr_view_fresh(__atomic_load_n(&oot_vr_first_person_seen, __ATOMIC_ACQUIRE),
                             __atomic_load_n(&oot_vr_first_person_present, __ATOMIC_RELAXED));
}
/* first person, but an event has the view now (a door, a talk, an area change: the flat event's view, or the eye
   anchored by it, or no body yet): the hands' controls wait, and what a VR hand holds stays held (the sword: vr_sword) */
int hos_oot_vr_event_view(void) {
    return oot_vr_view_fresh(__atomic_load_n(&oot_vr_event_view_seen, __ATOMIC_ACQUIRE),
                             __atomic_load_n(&oot_vr_event_view_present, __ATOMIC_RELAXED));
}
static void oot_vr_view_seen(int first_person, int event) {
    const int64_t now = hos_now_ns(), present = __atomic_load_n(&hos_present_count, __ATOMIC_RELAXED);
    __atomic_store_n(&oot_vr_first_person_present, present, __ATOMIC_RELAXED);
    __atomic_store_n(&oot_vr_first_person_seen, first_person ? now : 0, __ATOMIC_RELEASE);
    __atomic_store_n(&oot_vr_event_view_present, present, __ATOMIC_RELAXED);
    __atomic_store_n(&oot_vr_event_view_seen, event ? now : 0, __ATOMIC_RELEASE);
}

/* ---- Re-align after events (first person; VR tab "Re-align after events", option 927) ----------------------------------
   The view's heading (oot_vr_base_yaw below) is the mod's own: only the right stick and lock-on turn it, and the game moves
   Link relative to it. The game's events turn Link without either: a talk turns him to the speaker, a door or a chest plays
   its own moves, EventPlayerWarpToTargetActor snaps him to a mark, a map change puts him at the new map's entrance facing
   its own way. The heading stayed where it was, so afterwards Link faced somewhere else than the player (headset 18 Nov:
   "I seem to stay pretty aligned when shielding, but I still get out of alignment during cutscenes"): his first attack,
   jump or roll went his way, and the first push of the stick turned him on the spot.
   The rule: while an event plays (or Link is gone: a map loading), add up how far Link turns by himself (in updates where
   the left stick is not moving him; across a pause in his updates, all of it), then turn the view's heading by as much.
   The view keeps the relation to Link it had before the event, a right-stick turn made while standing included. (Setting
   the heading to Link's facing instead would undo such a turn, and in Headset mode the head's yaw too: Link faces where
   the head looked as he walked.) The turn is made at once where the player sees no turn: when the view comes back after a
   flat stretch (a cinematic), when Link is back after a load (the screen is still dark), or in the update a warp moves
   him (the view jumps with him anyway). Otherwise at the event's end, as a quick turn (kVrRealignSpeed) or a snap, or
   (Follow Link) all through the event, as Link turns. Never while locked on: the lock-on turn owns the heading then.
   Option 927: 0 off (the heading as before: kept through events, taken afresh from the game camera after a flat gap),
   1 a quick turn at the event's end, 2 a snap at the end, 3 follow Link through the event. */
#define kVrRealignMinTurn 0.087f          /* radians (5 degrees): a smaller turn by an event is left alone at its end */
#define kVrRealignSpeed 5.0f              /* radians a second (about 290 degrees): the quick turn's (and following's) speed */
#define kVrRealignWarp 1.0f               /* metres Link moves in one update while an event plays: a warp */
#define kVrRealignGapNs 500000000LL       /* a pause this long in Link's updates (ns): a load, not his own turning (a hitch
                                             is shorter, and the stick may be turning him across it) */
#define kVrRealignFreshNs 150000000LL     /* Link's position this recent (ns) means he is there to be read */
#define kVrLeftStickRecentNs 100000000LL  /* the left stick moved this recently (ns): Link's turn may be the player's own */
enum { kVrRealignOff, kVrRealignQuick, kVrRealignSnap, kVrRealignFollow };
typedef struct {
    int busy;                 /* last update: an event was playing, or Link was gone */
    int have_last;            /* last_*: Link's previous reading */
    int due;                  /* turn the view by `turned`: 1 the event is over; now: 2 a warp moved Link, 3 he is back
                                 after a load */
    int followed;             /* Follow Link has turned the view during this event (logged once) */
    int item_shown;           /* (set by the caller each update) the renderer has an item get's item in front of the headset */
    int item_got;             /* an item get's item was shown in this stretch: all Link's turns in it are the get's */
    int64_t last_at, first_at;   /* (Link's last reading; his first since first person began: 0 none yet) */
    float last_facing, last_pos[3];
    float turned;             /* radians Link has turned by himself since the event began, not yet given to the view */
    float easing;             /* radians of a quick turn still to go */
    char event[64];           /* the event (for the log): its name, or "a load" when Link was only gone */
} OotVrRealign;
static OotVrRealign oot_vr_realign;
/* (vr/input/controllers_host.c: no put-away press while an event plays, a talk among them) */
int hos_vr_event_playing(void) { return __atomic_load_n(&oot_vr_realign.busy, __ATOMIC_RELAXED); }
static float oot_vr_base_yaw;   /* the view's heading: the way its back points (atan2 x, z); it faces this + pi */

/* (VR tab, Item get view, option 982) An item get: Dm_SY_Get (an item picked up, a heart piece, a token), its forms
   Dm_SY_Get_WithoutPlayer, Dm_SY_GetInEvent and Dm_SY_ShopGet, and the chests' Dm_SY_Treasurebox(Small). The game turns
   Link round in it to show the item to its camera (its AS Rotate_GetDemo): headset logs 18 Nov, "Link turned 58.9" and
   "126.4 by it", then the view turned as much at the end: "the VR camera snaps around 180 degrees" (player). The turn is
   for the game's camera, not the player's way, so by default it is not given to the view's heading. Most item gets play
   under other names (a chest's own event, an NPC's talk: vr/items/item_get/item_get_host.c), so the same holds for the
   whole event once the renderer shows an item get's item in front of the headset (item_shown): Link's turns before it
   are dropped too. The game turns him round before he raises the item (headset 21 Nov, the Kokiri Sword's chest: "Link
   turned 173.4 by it", then the view re-aligned from -140.2 to 33.2 degrees: a snap round at the get's end). */
static int oot_vr_event_item_get(const char *event) {
    return !strncmp(event, "Dm_SY_Get", 9) || !strncmp(event, "Dm_SY_Treasurebox", 17) || !strcmp(event, "Dm_SY_ShopGet");
}
/* Every first-person update, flat or not: what the event did to Link. event: the playing event's name ("" none); link_ok:
   Link's facing (radians, atan2 x, z of his forward) and position (metres) were read; stick_moving: the left stick is
   moving him; view_forward: where the view faces now (radians), for the log. */
static void oot_vr_realign_watch(OotVrRealign *s, int64_t now, const char *event, int link_ok, float facing,
                                 const float pos[3], int stick_moving, float view_forward) {
    const float tau = 6.283185307f, deg = 57.2958f;
    const int busy = event[0] || !link_ok;
    if (busy && !s->busy) s->event[0] = 0, s->followed = 0, s->item_got = 0;   /* (a new stretch begins) */
    if (busy && s->item_shown && !s->item_got && rx_option(982, 1))
        s->item_got = 1, s->turned = 0, s->due = s->due == 2 ? 0 : s->due;   /* (the turns so far dropped too) */
    if (event[0] && strcmp(s->event, event)) {
        snprintf(s->event, sizeof s->event, "%s", event);
        if (link_ok) hos_log("vr: event %s begins: Link faces %.1f, the view %.1f degrees", event, facing * deg,
                             remainderf(view_forward, tau) * deg);
    } else if (busy && !s->event[0]) snprintf(s->event, sizeof s->event, "a load");
    if (link_ok) {
        if (s->have_last && (busy || s->busy)) {
            const int gap = now - s->last_at > kVrRealignGapNs;
            /* (Link's turns in an item get are left out of it with Item get view: Keep your view) */
            const int kept = busy && (oot_vr_event_item_get(event) || s->item_got) && rx_option(982, 1);
            if ((gap || !stick_moving) && !kept) s->turned += remainderf(facing - s->last_facing, tau);
            const float moved = hypotf(hypotf(pos[0] - s->last_pos[0], pos[1] - s->last_pos[1]), pos[2] - s->last_pos[2]);
            if (fabsf(s->turned) >= kVrRealignMinTurn && (gap || (busy && moved > kVrRealignWarp))) s->due = gap ? 3 : 2;
        }
        s->last_facing = facing, s->last_at = now, s->have_last = 1;
        if (!s->first_at) s->first_at = now;
        memcpy(s->last_pos, pos, sizeof s->last_pos);
    }
    if (s->busy && !busy) {   /* (the event is over and Link is back) */
        const int load = !strcmp(s->event, "a load");
        if (!load || fabsf(s->turned) >= kVrRealignMinTurn)   /* (not every hitch in Link's updates) */
            hos_log("vr: %s%s over: Link faces %.1f, the view %.1f degrees; Link turned %.1f by it", load ? "" : "event ",
                    s->event, facing * deg, remainderf(view_forward, tau) * deg, s->turned * deg);
        if (!s->due) s->due = 1;   /* (s->event is kept for the re-align's log line) */
    }
    s->busy = busy;
}

/* The turn (radians) to give the view's heading this update. style: option 927; shown: the view was in the headset the
   update before (not after a flat stretch or a load); locked: Link is locked on (the lock-on turn owns the heading);
   base_yaw: the heading now, for the log. */
static float oot_vr_realign_turn(OotVrRealign *s, int style, int shown, int locked, float dt, float base_yaw) {
    if (style <= kVrRealignOff || style > kVrRealignFollow || locked) {   /* (off: still added up for the event's log line) */
        s->easing = 0;
        if (locked || s->due) s->turned = 0, s->due = 0;
        return 0;
    }
    const float deg = 57.2958f, tau = 6.283185307f, pi = 3.141592654f;
    float turn = 0;
    if (style == kVrRealignFollow && shown && s->busy && !s->due && s->turned != 0) {   /* (as Link turns) */
        if (!s->followed && fabsf(s->turned) >= kVrRealignMinTurn * .1f)
            s->followed = 1, hos_log("vr: heading follows Link's turns during %s", s->event);
        s->easing += s->turned, s->turned = 0;
    }
    if (s->due || !shown) {
        if (fabsf(s->turned) >= kVrRealignMinTurn) {
            const int at_once = s->due >= 2 || !shown || style == kVrRealignSnap;
            hos_log("vr: heading re-aligned after %s: from %.1f to %.1f degrees (%s)", s->event[0] ? s->event : "an event",
                    remainderf(base_yaw + pi, tau) * deg, remainderf(base_yaw + s->easing + s->turned + pi, tau) * deg,
                    s->due == 2 ? "at the warp" : s->due == 3 ? "as Link came back" : !shown ? "as the view came back" :
                    at_once ? "snap" : "quick turn");
            if (at_once) turn = s->easing + s->turned, s->easing = 0;
            else s->easing += s->turned;
            s->turned = 0;
        } else if (s->due == 1) s->turned = 0;   /* (the event is over: a smaller turn is left alone) */
        s->due = 0;
    }
    if (s->easing != 0) {
        const float step = copysignf(fminf(fabsf(s->easing), kVrRealignSpeed * dt), s->easing);
        turn += step, s->easing -= step;
        if (fabsf(s->easing) < 1e-4f) s->easing = 0;
    }
    return turn;
}

/* ---- Turning (first person; VR menu Comfort -> Turning: options 1030-1032) -------------------------------------------
   The right stick turns the view's heading. Smooth (option 1030 = 0, as before): as fast as the stick is pushed past a small
   dead zone, a full stick kVrTurnFull radians a second times Smooth turn speed (option 1032: Slow 0.5, Medium 1, the speed
   it always had, Fast 1.5, Very fast 2). Snap (1): a push past kVrSnapPush turns by Snap angle at once (option 1031: 30, 45,
   60, 90 degrees), and the stick must come back under kVrSnapRearm before the next: one push, one turn, so holding it
   never spins. (The right stick's jump counts only a push within 30 degrees of straight up, controllers_host.c: a snap's
   push is sideways.) */
#define kVrTurnDead .15f      /* (a stick under this is at rest: smooth turns) */
#define kVrTurnFull 1.6f      /* radians a second at a full stick, Medium (about 92 degrees) */
#define kVrSnapPush .6f       /* (a snap: the stick pushed this far left or right) */
#define kVrSnapRearm .35f     /* (and back under this before the next) */
typedef struct { int pushed; } OotVrTurning;
static OotVrTurning oot_vr_turning;
/* The turn (radians) taken off the heading's yaw for a right stick at x (-1..1, + right) over dt seconds: + turns right */
static float oot_vr_stick_turn(OotVrTurning *s, int style, int snap_angle, int speed, float x, float dt) {
    if (style == 1) {
        static const float degrees[4] = {30, 45, 60, 90};
        if (fabsf(x) < kVrSnapRearm) s->pushed = 0;
        if (s->pushed || fabsf(x) < kVrSnapPush) return 0;
        s->pushed = 1;
        const float turn = degrees[(unsigned)snap_angle < 4 ? snap_angle : 1] * 0.0174532925f;
        static unsigned told;
        if (told < 40) told++, hos_log("vr: snap turn %s %.0f degrees", x > 0 ? "right" : "left", turn * 57.2958f);
        return x > 0 ? turn : -turn;
    }
    s->pushed = 0;
    static const float factor[4] = {.5f, 1, 1.5f, 2};
    if (fabsf(x) < kVrTurnDead) return 0;
    return x * dt * kVrTurnFull * factor[(unsigned)speed < 4 ? speed : 1];
}
/* (vr/comfort/comfort_host.c, after this file: what moves the view for the Comfort Aids' vignettes) */
static void oot_vr_comfort_frame(Ctx *c, int64_t now, float turned);
static void oot_vr_comfort_vantage(int64_t now, const float eye[3], const float back[3]);

#include "../items/item_get/item_get_host.c"   /* (an item get: the item in front of the headset, the renderer told) */

/* Reads the game for oot_vr_realign_watch: the playing event (vr/input/stick_host.c) and Link's facing (his actor's
   rotation, forward column x +816, z +840: read only; the game turns him through its character controller, so writes are
   lost, headless 16 Nov) and position. First person only. */
static void oot_vr_realign_frame(Ctx *c, const HookshotVrHead *h) {
    if (h->mode != 1) { memset(&oot_vr_realign, 0, sizeof oot_vr_realign); return; }
    const int64_t now = hos_now_ns();
    char event[64] = "";
    const uint64_t events = oot_singleton(c, OOT_EVENTMGR_SLOT);
    if (events && recomp_load64(c, events + 104) && !oot_vr_event_name(c, events, event))
        snprintf(event, sizeof event, "an event");
    oot_vr_realign.item_shown = oot_vr_item_get_frame(event);   /* (vr/items/item_get/item_get_host.c) */
    const uint64_t actor = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    const int64_t seen = __atomic_load_n(&oot_vr_player_seen, __ATOMIC_ACQUIRE);
    float facing = 0, pos[3] = {0, 0, 0};
    int link_ok = seen && now - seen <= kVrRealignFreshNs && actor && hos_guest_range(actor, 844) &&
                  recomp_load64(c, actor) == 0x84b45e18ULL;   /* (the player's actor class, as oot_vr_lock_point checks) */
    if (link_ok) {
        const float fx = vr_load(c, actor + 816), fz = vr_load(c, actor + 840);
        for (int k = 0; k < 3; k++) {
            const uint32_t bits = __atomic_load_n(&oot_vr_player_xyz[k], __ATOMIC_RELAXED);
            memcpy(&pos[k], &bits, sizeof pos[k]);
        }
        link_ok = isfinite(fx) && isfinite(fz) && hypotf(fx, fz) > .5f &&   /* (upright enough to have a heading) */
                  isfinite(pos[0]) && isfinite(pos[1]) && isfinite(pos[2]);
        if (link_ok) facing = atan2f(fx, fz);
    }
    const int64_t stick = __atomic_load_n(&oot_vr_left_stick_seen, __ATOMIC_ACQUIRE);
    oot_vr_realign_watch(&oot_vr_realign, now, event, link_ok, facing, pos, stick && now - stick < kVrLeftStickRecentNs,
                         oot_vr_base_yaw + 3.141592654f);
}

/* (research, headless benchmarks: vr/tools/bench.py) RX_VR_BENCH_FOV=<width>x<height> in degrees, e.g. 109.6x111.6 (what
   the "vr: fov asked" log line says for the player's headset): without a headset, the game's own camera is widened to the
   headset's FOV anyway, so a run without one draws as much of the world as the headset makes it draw (the wide view
   roughly quadruples the draws). Unset or unreadable: the game's own FOV, as before. Read once. */
static void oot_vr_bench_fov(void) {
    static int read;
    static float fov_y, aspect;
    if (!read) {
        read = 1;
        const char *e = vr_research_getenv("RX_VR_BENCH_FOV");
        float w = 0, h = 0;
        if (e && sscanf(e, "%fx%f", &w, &h) == 2 && w > 10 && w < 170 && h > 10 && h < 170) {
            const float tan_x = tanf(w * 0.5f / 57.2958f), tan_y = tanf(h * 0.5f / 57.2958f);
            fov_y = 2.0f * atanf(tan_y), aspect = tan_x / tan_y;
            hos_log("vr: RX_VR_BENCH_FOV: no headset, the game's camera drawn at %.1f x %.1f deg", w, h);
        }
    }
    hos_vr_fov_y = fov_y, hos_vr_aspect = aspect;
    if (fov_y > 0) hos_vr_detail = hos_vr_foliage = 1;   /* (the VR tab's defaults, Switch 2: the headset path sets them from rx_vr_head) */
}

/* (OoT VR, the 3D title: the VR menu's Title Screen row, vr/title3d) the title's map seen from a held viewpoint with the head
   free: no walking, no Link (the map is loaded without him), the title's 2D menu on its panel (vr/title3d/title_panel.inc).
   Only the game's scene camera's view is moved (the menus' own 3D views are not theirs); with none, the title stays flat as
   before. The viewpoints: the user's captures in the headset (1 Dec), three the hub placed, and the two Ganon's Castle night
   ones kept at the user's word. Each title's is the newest save's (Last save: oot_vr_title_save_pick), else the fallback,
   Lost Woods */
/* The presets: a name, the map (a GameBancParam name; the title loads it: vr/title3d/build_title3d.py makes a sequence variant for
   each map named here, host/mods.c serves the chosen one), the age, an eye, a point it looks at (the game's units), the hour,
   the panel's side */
typedef struct { const char *name, *map; int child; float eye[3], at[3]; int hour, side, music; } OotVrTitleView;   /* (music: the
   spot's own, VR menu > Events > Title music's Spot: 0 the title theme, 1 its map's track (else its ambience, else the theme),
   2 its ambience; host/vr_title_theme.c. All 1 since the user's word, 1 Dec: "the map music ... for each map regardless of location") */   /* (side: the panel's, 0 center, 1 left, 2 right) */
static const OotVrTitleView oot_vr_title_views[] = {
    {"Kokiri Forest", "KokiriForest_Child", 1, {-15.16f, 111.16f, 0.39f}, {-24.43f, 111.68f, -3.32f}, 6, 0, 1},   /* (the user's capture 1, 1 Dec, 32 fps) */
    {"Hyrule Field", "HyruleField_Child", 1, {154.76f, 169.93f, 284.77f}, {149.85f, 170.50f, 276.07f}, 9, 2, 1},   /* (the user's capture 2, 1 Dec, 29 fps) */
    {"Lake Hylia", "HyruleField_Child", 1, {-127.15f, 133.90f, 435.68f}, {-134.64f, 135.16f, 442.19f}, 15, 2, 1},   /* (the user's capture 8, 1 Dec, 31 fps) */
    {"Lon Lon Ranch", "HyruleField_Child", 1, {-105.14f, 151.82f, 253.57f}, {-99.44f, 152.88f, 245.42f}, 15, 0, 1},   /* (the user's capture 32, 1 Dec, 32 fps) */
    {"Kakariko", "KakarikoVillage_Child", 1, {-92.65f, 98.60f, 49.07f}, {-83.32f, 99.39f, 45.56f}, 12, 0, 1},   /* (the user's capture 3, 1 Dec, 31 fps) */
    {"Adult Kakariko", "KakarikoVillage_Adult", 0, {-92.65f, 98.95f, 49.07f}, {-83.32f, 99.74f, 45.56f}, 15, 0, 1},   /* (the hub's, 1 Dec: capture 3 at an adult's eye, 1.6 m over the ground its default start stands on (97.35, 2 m off), the look raised as much) */
    {"Graveyard", "Graveyard_Child", 1, {35.26f, 105.75f, 2.65f}, {45.20f, 106.84f, 2.68f}, 15, 0, 1},   /* (the user's capture 9, 1 Dec, 40 fps) */
    {"Market", "Market_Child", 1, {-1.90f, 103.42f, 53.70f}, {-1.78f, 104.44f, 43.76f}, 14, 0, 1},   /* (the user's capture 4, 1 Dec, 40 fps) */
    {"Temple of Time", "Market_Child", 1, {84.52f, 105.34f, -33.99f}, {94.45f, 106.47f, -33.52f}, 15, 0, 1},   /* (the user's capture 31, 1 Dec, 38 fps) */
    {"Ruined Market", "Market_Adult", 0, {-1.90f, 103.70f, 53.70f}, {-1.78f, 104.72f, 43.76f}, 15, 0, 1},   /* (the hub's, 1 Dec: capture 4 at an adult's eye, 1.6 m over the square its default start stands on (102.10), the look raised as much) */
    {"Hyrule Castle", "HyruleCastle", 1, {9.60f, 106.64f, -20.69f}, {12.67f, 108.66f, -29.99f}, 15, 0, 1},   /* (the user's capture 5, 1 Dec, 38 fps) */
    {"Lost Woods", "LostWood_Child", 1, {23.93f, 101.23f, -76.25f}, {23.84f, 102.43f, -66.33f}, 15, 0, 1},   /* (the user's capture 6, 1 Dec, 32 fps) */
    {"Sacred Meadow", "SacredForestMeadow_Child", 1, {-6.80f, 116.05f, -96.22f}, {-6.69f, 117.63f, -106.10f}, 15, 0, 1},   /* (the user's capture 7, 1 Dec, 36 fps) */
    {"Death Mountain", "DeathMountainTrail_Child", 1, {-67.97f, 99.21f, 36.90f}, {-62.09f, 101.59f, 29.16f}, 15, 2, 1},   /* (the user's capture 10, 1 Dec, 23 fps) */
    {"Crater", "DeathMountainCrater_Adult", 0, {0.54f, 113.22f, -8.70f}, {0.72f, 114.67f, -18.59f}, 12, 0, 1},   /* (the user's capture 30, 1 Dec, 43 fps; its panel centred at the user's word, captured right) */
    {"Goron City", "GoronCity_Child", 1, {1.65f, 117.18f, 34.13f}, {1.21f, 117.65f, 24.15f}, 15, 0, 1},   /* (the user's capture 11, 1 Dec, 28 fps) */
    {"Zora's River", "ZoraRiver_Child", 1, {-80.74f, 98.68f, 15.58f}, {-73.27f, 99.69f, 9.01f}, 15, 2, 1},   /* (the user's capture 12, 1 Dec, 20 fps) */
    {"Zora's Domain", "ZoraDomain_Child", 1, {3.68f, 105.12f, -26.07f}, {3.44f, 104.87f, -16.08f}, 15, 2, 1},   /* (the user's capture 13, 1 Dec, 38 fps) */
    {"Zora's Fountain", "ZoraFountain_Child", 1, {9.11f, 104.28f, -24.68f}, {19.08f, 105.02f, -24.42f}, 15, 0, 1},   /* (the user's capture 14, 1 Dec, 43 fps) */
    {"Gerudo Valley", "GerudoValley_Child", 1, {30.71f, 99.97f, -2.50f}, {20.78f, 101.14f, -2.53f}, 15, 2, 1},   /* (the user's capture 15, 1 Dec, 41 fps) */
    {"Gerudo Fortress", "GerudoFortress_Adult", 0, {-26.48f, 108.15f, -23.17f}, {7.84f, 111.94f, 0.05f}, 15, 0, 1},   /* (the hub's, 1 Dec, no capture: 1.6 m over GerudoFortress_FromGerudoValley (the ground Link arrives on), across the yard toward the Training Ground's entrance (EntrancePos, 1.6 m up) and the buildings round it) */
    {"Wasteland", "HountedWasteland_Adult", 0, {102.40f, 93.84f, 45.81f}, {93.78f, 94.78f, 40.83f}, 15, 0, 1},   /* (the user's capture 16, 1 Dec, 48 fps) */
    {"Colossus", "DesertColossus_Adult", 0, {-83.57f, 101.54f, 7.08f}, {-93.34f, 103.62f, 7.51f}, 15, 0, 1},   /* (the user's capture 17, 1 Dec, 37 fps) */
    {"Deku Tree", "InsideTheDekuTree", 0, {0.25f, 102.47f, 13.42f}, {-0.34f, 102.57f, 3.44f}, 15, 0, 1},   /* (the user's capture 18, 1 Dec, 35 fps) */
    {"Dodongo's Cavern", "DodongoCavern", 0, {0.15f, 102.55f, -0.73f}, {0.22f, 103.37f, -10.69f}, 15, 0, 1},   /* (the user's capture 19, 1 Dec, 45 fps) */
    {"Jabu-Jabu", "InsideJabuJabuBelly", 0, {-0.14f, 91.75f, -1.97f}, {-0.18f, 92.39f, -11.95f}, 15, 0, 1},   /* (the user's capture 20, 1 Dec, 54 fps) */
    {"Forest Temple", "ForestTemple", 0, {-0.00f, 101.58f, 6.99f}, {0.01f, 102.73f, -2.94f}, 15, 0, 1},   /* (the user's capture 21, 1 Dec, 45 fps) */
    {"Fire Temple", "FireTemple", 0, {0.03f, 101.49f, 23.57f}, {0.08f, 101.57f, 13.57f}, 15, 0, 1},   /* (the user's capture 22, 1 Dec, 43 fps) */
    {"Water Temple", "WaterTemple", 0, {-4.39f, 121.72f, 17.38f}, {-4.38f, 122.78f, 7.43f}, 15, 0, 1},   /* (the user's capture 23, 1 Dec, 35 fps) */
    {"Shadow Temple", "ShadowTemple", 0, {13.87f, 91.85f, 58.34f}, {13.84f, 92.52f, 48.37f}, 15, 0, 1},   /* (the user's capture 24, 1 Dec, 53 fps) */
    {"Spirit Temple", "SpiritTemple", 0, {-0.16f, 101.83f, -3.46f}, {-0.21f, 101.61f, -13.46f}, 6, 0, 1},   /* (the user's capture 25, 1 Dec, fps not logged; no hour logged: 06:00, its save's) */
    {"Kakariko Well", "BottomOfTheWell", 0, {-0.02f, 103.04f, -48.76f}, {0.02f, 103.84f, -58.73f}, 15, 0, 1},   /* (the user's capture 26, 1 Dec, 48 fps) */
    {"Ice Cavern", "IceCavern", 0, {15.70f, 104.08f, 93.82f}, {17.94f, 104.66f, 84.09f}, 15, 0, 1},   /* (the user's capture 27, 1 Dec, 44 fps) */
    {"Training Ground", "GerudoTrainingGround", 0, {-1.77f, 102.01f, 4.72f}, {-1.68f, 101.97f, -5.28f}, 15, 0, 1},   /* (the user's capture 28, 1 Dec, 54 fps) */
    {"Inner Castle", "InsideGanonCastle", 0, {0.10f, 105.39f, 8.40f}, {0.07f, 105.65f, -1.60f}, 15, 0, 1},   /* (the user's capture 29, 1 Dec, 46 fps) */
    {"Ganon's Castle", "GanonCastle", 0, {61.20f, 84.10f, 367.70f}, {45.0f, 120.0f, 150.0f}, 12, 1, 1},   /* (the bridge's end, up at the castle) */
    {"Rainbow Bridge", "GanonCastle", 0, {61.20f, 100.00f, 420.00f}, {45.0f, 110.0f, 200.0f}, 12, 2, 1},   /* (back of and over the bridge's end, the bridge and castle ahead: the first try was inside the castle's door) */
    {"Kokiri Forest 2", "KokiriForest_Adult", 0, {-15.16f, 111.51f, 0.39f}, {-24.43f, 112.03f, -3.32f}, 6, 0, 1},   /* (the user, 1 Dec: Kokiri Forest copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Lost Woods 2", "LostWood_Adult", 0, {23.93f, 101.58f, -76.25f}, {23.84f, 102.78f, -66.33f}, 15, 0, 1},   /* (the user, 1 Dec: Lost Woods copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Sacred Meadow 2", "SacredForestMeadow_Adult", 0, {-6.80f, 116.40f, -96.22f}, {-6.69f, 117.98f, -106.10f}, 15, 0, 1},   /* (the user, 1 Dec: Sacred Meadow copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Hyrule Field 2", "HyruleField_Adult", 0, {154.76f, 170.28f, 284.77f}, {149.85f, 170.85f, 276.07f}, 9, 2, 1},   /* (the user, 1 Dec: Hyrule Field copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Lake Hylia 2", "HyruleField_Adult", 0, {-127.15f, 134.25f, 435.68f}, {-134.64f, 135.51f, 442.19f}, 15, 2, 1},   /* (the user, 1 Dec: Lake Hylia copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Lon Lon Ranch 2", "HyruleField_Adult", 0, {-105.14f, 152.17f, 253.57f}, {-99.44f, 153.23f, 245.42f}, 15, 0, 1},   /* (the user, 1 Dec: Lon Lon Ranch copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Temple of Time 2", "Market_Adult", 0, {84.52f, 105.69f, -33.99f}, {94.45f, 106.82f, -33.52f}, 15, 0, 1},   /* (the user, 1 Dec: Temple of Time copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Graveyard 2", "Graveyard_Adult", 0, {35.26f, 106.10f, 2.65f}, {45.20f, 107.19f, 2.68f}, 15, 0, 1},   /* (the user, 1 Dec: Graveyard copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Death Mountain 2", "DeathMountainTrail_Adult", 0, {-67.97f, 99.56f, 36.90f}, {-62.09f, 101.94f, 29.16f}, 15, 2, 1},   /* (the user, 1 Dec: Death Mountain copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Goron City 2", "GoronCity_Adult", 0, {1.65f, 117.53f, 34.13f}, {1.21f, 118.00f, 24.15f}, 15, 0, 1},   /* (the user, 1 Dec: Goron City copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Gerudo Valley 2", "GerudoValley_Adult", 0, {30.71f, 100.32f, -2.50f}, {20.78f, 101.49f, -2.53f}, 15, 2, 1},   /* (the user, 1 Dec: Gerudo Valley copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Zora's River 2", "ZoraRiver_Adult", 0, {-80.74f, 99.03f, 15.58f}, {-73.27f, 100.04f, 9.01f}, 15, 2, 1},   /* (the user, 1 Dec: Zora's River copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Zora's Domain 2", "ZoraDomain_Adult", 0, {3.68f, 105.47f, -26.07f}, {3.44f, 105.22f, -16.08f}, 15, 2, 1},   /* (the user, 1 Dec: Zora's Domain copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Zora's Fountain 2", "ZoraFountain_Adult", 0, {9.11f, 104.63f, -24.68f}, {19.08f, 105.37f, -24.42f}, 15, 0, 1},   /* (the user, 1 Dec: Zora's Fountain copied onto the adult map, the eye +0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Crater 2", "DeathMountainCrater_Child", 1, {0.54f, 112.87f, -8.70f}, {0.72f, 114.32f, -18.59f}, 12, 0, 1},   /* (the user, 1 Dec: Crater copied onto the child map, the eye -0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Colossus 2", "DesertColossus_Child", 1, {-83.57f, 101.19f, 7.08f}, {-93.34f, 103.27f, 7.51f}, 15, 0, 1},   /* (the user, 1 Dec: Colossus copied onto the child map, the eye -0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Wasteland 2", "HountedWasteland_Child", 1, {102.40f, 93.49f, 45.81f}, {93.78f, 94.43f, 40.83f}, 15, 0, 1},   /* (the user, 1 Dec: Wasteland copied onto the child map, the eye -0.35 m (the adult and child eyes differ by about that: the Market and Kakariko copies measured 0.28 and 0.35 m), the rest as captured) */
    {"Dream World", "EnemyMuseum", 0, {0.00f, 1.60f, 0.00f}, {5.00f, 1.60f, -8.66f}, 12, 0, 1},   /* (the hub, 1 Dec, no capture and no teleport there: 1.6 m over its one start, EnemyMusuem (0 0 0), looking 10 m along its facing into the room) */
};
enum { kTitleViews = sizeof oot_vr_title_views / sizeof oot_vr_title_views[0] };
/* (the 3D scene row's Last save: a preset of the newest save's AREA, the user's word 1 Dec: "preset environments for each area,
   as long as they save in that area" (its SavePos was where Link stood: a save facing a wall gave a wall). Only its map is read
   (host/vr_title_save.c, read only); the map's area by the first rule its name starts with; one of that area's presets at random;
   an area with none: the fallback) */
static const char *const oot_vr_title_areas[][2] = {
    {"KokiriForest", "Kokiri Forest"}, {"LostWood", "Lost Woods"}, {"SacredForestMeadow", "Lost Woods"},
    {"HyruleField", "Hyrule Field"},   /* (Lake Hylia and its lab are in Hyrule Field's map: its presets Lake Hylia and Lake Shore) */
    {"Market", "Market and Castle"}, {"HyruleCastle", "Market and Castle"},
    {"KakarikoVillage", "Kakariko"}, {"Graveyard", "Kakariko"}, {"BottomOfTheWell", "Bottom of the Well"}, {"DeadHandStage", "Bottom of the Well"},
    {"DeathMountain", "Death Mountain"}, {"GoronCity", "Death Mountain"},
    {"ZoraRiver", "Zora's Domain"}, {"ZoraDomain", "Zora's Domain"}, {"ZoraFountain", "Zora's Domain"},
    {"GerudoTrainingGround", "Gerudo Training Ground"}, {"GerudoValley", "Gerudo Valley"}, {"GerudoFortress", "Gerudo Valley"},
    {"GerudoThiefStage", "Gerudo Valley"},
    {"HountedWasteland", "Desert Colossus"}, {"DesertColossus", "Desert Colossus"},
    {"InsideTheDekuTree", "Deku Tree"}, {"GohmaStage", "Deku Tree"},
    {"DodongoCavern", "Dodongo's Cavern"}, {"DodongoStage", "Dodongo's Cavern"}, {"LizalfosStage", "Dodongo's Cavern"},
    {"InsideJabuJabuBelly", "Jabu-Jabu"}, {"BarinadeStage", "Jabu-Jabu"}, {"BigOctoStage", "Jabu-Jabu"},
    {"ForestTemple", "Forest Temple"}, {"PhantomGanonStage", "Forest Temple"}, {"MegStage", "Forest Temple"},
    {"FireTemple", "Fire Temple"}, {"VolvagiaStage", "Fire Temple"}, {"FlareDancerStage", "Fire Temple"},
    {"WaterTemple", "Water Temple"}, {"MorphaStage", "Water Temple"}, {"DarkLinkStage", "Water Temple"},
    {"ShadowTemple", "Shadow Temple"}, {"BongoBongoStage", "Shadow Temple"},
    {"SpiritTemple", "Spirit Temple"}, {"TwinrovaStage", "Spirit Temple"}, {"NaboruStage", "Spirit Temple"},
    {"IronKnuckle", "Spirit Temple"},
    {"IceCavern", "Ice Cavern"}, {"WolfosWhiteStage", "Ice Cavern"},
    {"GanonCastle", "Ganon's Castle"}, {"InsideGanonCastle", "Ganon's Castle"}, {"CrumblingGanonCastle", "Ganon's Castle"},
    {"Ganon", "Ganon's Castle"}, {"FinalBattleField", "Ganon's Castle"},
    {"StalfosStage", "Mini-boss rooms"}, {"StalfosWeakStage", "Mini-boss rooms"}, {"DinolfosStage", "Mini-boss rooms"},
    {"WolfosStage", "Mini-boss rooms"},   /* (rooms more than one dungeon has a fight in, or not known) */
};
static const char *oot_vr_title_area(const char *map) {
    for (unsigned i = 0; i < sizeof oot_vr_title_areas / sizeof oot_vr_title_areas[0]; i++)
        if (!strncmp(map, oot_vr_title_areas[i][0], strlen(oot_vr_title_areas[i][0]))) return oot_vr_title_areas[i][1];
    return "Other rooms";
}
typedef struct { char map[64]; float pos[3], yaw; int child, minutes, slot, autosave; char place[64]; } VrTitleSave;   /* (vr_title_save.c's) */
/* A preset's place, as a save's caption names it (the game's list: Banc/BancBasedResource/LocationArea.byml, one place a map
   but for Hyrule Field's (HyruleField, LakeHylia, LonLonRanch) and the Market's (Market, TimeTemple)): those by the preset, the
   rest the map's name without its age */
static void oot_vr_title_place_of(int k, char *out, size_t cap) {
    static const char *const kPlaces[][2] = {{"Hyrule Field", "HyruleField"}, {"Lake Hylia", "LakeHylia"}, {"Lon Lon Ranch", "LonLonRanch"},
                                             {"Market", "Market"}, {"Temple of Time", "TimeTemple"}, {"Ruined Market", "Market"},
                                             {"Hyrule Field 2", "HyruleField"}, {"Lake Hylia 2", "LakeHylia"}, {"Lon Lon Ranch 2", "IngoRanch"},
                                             {"Temple of Time 2", "TimeTemple"}, {"Dream World", "DreamWorld"}};
    for (unsigned i = 0; i < sizeof kPlaces / sizeof kPlaces[0]; i++)
        if (!strcmp(oot_vr_title_views[k].name, kPlaces[i][0])) { snprintf(out, cap, "%s", kPlaces[i][1]); return; }
    snprintf(out, cap, "%s", oot_vr_title_views[k].map);
    char *a = strstr(out, "_Adult");
    if (!a) a = strstr(out, "_Child");
    if (a) *a = 0;
}
/* a map's age: 1 child, 0 adult, -1 either (a dungeon's: fits both) */
static int oot_vr_title_map_age(const char *m) {
    const size_t n = strlen(m);
    if (!strcmp(m, "HyruleCastle")) return 1;   /* (no age in their names, one age in play: the castle's grounds a child's, */
    if (!strcmp(m, "GanonCastle") || !strcmp(m, "InsideGanonCastle")) return 0;   /* Ganon's an adult's) */
    return n > 6 && !strcmp(m + n - 6, "_Child") ? 1 : strstr(m, "_Adult") ? 0 : -1;
}
static int oot_vr_title_age_of(int k) { return oot_vr_title_map_age(oot_vr_title_views[k].map); }   /* (a preset's, by its map) */
/* the save's age fits preset k: never an adult place for a child save or the reverse (the user, 1 Dec: no spoilers); a save
   whose age is not known fits only either-age presets (its place's or map's own: oot_vr_title_save_choose) */
static int oot_vr_title_age_fits(int k, int child) {
    const int a = oot_vr_title_age_of(k);
    return a < 0 || (child >= 0 && a == child);
}
int hos_vr_title_fallback(const char *why);   /* (below) */
int hos_vr_title_save_read(VrTitleSave *s, const char **why);
static const OotVrTitleView *oot_vr_tv(int k) { return &oot_vr_title_views[k]; }
/* Last save's preset for a save (the user, 1 Dec): (1) its place's, at its age; (2) else on its map at its age, the one nearest its
   SavePos; (3) else its area's at its age, at random; (4) else the fallback, Lost Woods. keep: kept when it is of the same rule's
   set still (a pick in play, not changed every read); only_map: only presets on that map (a title whose scene was kept). Out:
   the rule (1-4) */
static int oot_vr_title_save_choose(const VrTitleSave *sv, int keep, const char *only_map, int *rule) {
    int hos_vr_title_map_skipped(const char *map);
    const char *area = oot_vr_title_area(sv->map);
    int ok[kTitleViews], n = 0, best = -1;
    float best_d = 1e30f;
    /* (a save whose map names no age (the hub, 1 Dec: "ganon's castle save is loading the lost woods", InsideGanonCastle -> age not
       known -> the fallback, its Inner Castle tagged adult): its map's own age where it has one (Ganon's Castle and its inside an
       adult's, the castle's grounds a child's); else (a dungeon, the Training Ground, the Hall of Fallen Foes' rooms) any spot on
       its place or map fits, whatever its tag, and of its area only the either-age ones) */
    const int child = sv->child >= 0 ? sv->child : oot_vr_title_map_age(sv->map);
    for (int r = 1; r <= 3 && !n && best < 0; r++)
        for (int i = 0; i < kTitleViews; i++) {
            const OotVrTitleView *v = &oot_vr_title_views[i];
            const int fits = child >= 0 ? oot_vr_title_age_fits(i, child) : r <= 2 || oot_vr_title_age_of(i) < 0;
            if (!fits || hos_vr_title_map_skipped(v->map) || (only_map && strcmp(v->map, only_map))) continue;
            char place[64];
            oot_vr_title_place_of(i, place, sizeof place);
            if (r == 1 && sv->place[0] && !strcmp(place, sv->place)) ok[n++] = i;
            else if (r == 2 && !strcmp(v->map, sv->map)) {
                const float dx = v->eye[0] - sv->pos[0], dy = v->eye[1] - sv->pos[1], dz = v->eye[2] - sv->pos[2], d = dx * dx + dy * dy + dz * dz;
                if (d < best_d) best_d = d, best = i;
            } else if (r == 3 && !strcmp(oot_vr_title_area(v->map), area)) ok[n++] = i;
            if (n || best >= 0) *rule = r;
        }
    if (best >= 0) return best;
    if (n) {
        for (int i = 0; i < n; i++) if (ok[i] == keep) return keep;
        return ok[(uint64_t)hos_now_ns() / 1000 % (uint64_t)n];
    }
    *rule = 4;
    return -2;
}
static int oot_vr_title_save_pick(const char *only_map) {
    const char *why = NULL;
    VrTitleSave sv;
    if (!hos_vr_title_save_read(&sv, &why)) return -1;
    int rule = 0;
    const int k = oot_vr_title_save_choose(&sv, -1, only_map, &rule);
    if (k < 0 && !only_map) return hos_vr_title_fallback("Last save: no spot of its place, map or area at its age");
    return k;
}
/* (hos_vr_title_resident_tick, while in play) the same for the next title, keep's kept while it fits */
static int oot_vr_title_save_pick_quiet(int keep) {
    const char *why = NULL;
    VrTitleSave sv;
    if (!hos_vr_title_save_read(&sv, &why)) return -1;
    int rule = 0;
    int k = oot_vr_title_save_choose(&sv, keep, NULL, &rule);
    if (k == keep) return k;
    if (k < 0) k = hos_vr_title_fallback("Last save: no spot of its place, map or area at its age, for the next title");
    return k;
}
static const char kTitleHomeMap[] = "KokiriForest_Child";   /* (the mod's own VrTitleScene: every other map is a variant) */
/* The fallback (the user, 1 Dec: "the existing Lost Woods ... as the new game environment and the fallback environment in case
   of failure"): Last save with no save or an unreadable one, a map that did not show at an earlier start, nothing left to pick,
   a missing scene variant (host/mods.c). An area with no preset stays Random: not a failure. Logged with why */
int hos_vr_title_fallback(const char *why) {
    int k = 0;
    for (int i = 0; i < kTitleViews; i++)
        if (!strcmp(oot_vr_title_views[i].name, "Lost Woods")) { k = i; break; }
    hos_log("vr: title 3D: the fallback: %s (%s)", oot_vr_title_views[k].name, why);
    return k;
}
int hos_vr_title_map_skipped(const char *map);   /* (vr/headset/bridges_host.c: a map that did not show at an earlier start) */
/* The first title's preset, chosen once: the newest save's spot (Last save), else the fallback, and so the map the title loads
   (host/mods.c hos_mods_romfs asks for it when the game opens VrTitleScene) */
static volatile int oot_vr_title_first = -1;
int hos_vr_title_first_preset(void) {
    int k = __atomic_load_n(&oot_vr_title_first, __ATOMIC_ACQUIRE);
    if (k >= 0) return k;
    k = oot_vr_title_save_pick(NULL);   /* (its place's, map's or area's spot at its age, else the fallback) */
    if (k < 0) k = hos_vr_title_fallback("no save to read");   /* (a new player, or a bad read) */
    if (hos_vr_title_map_skipped(oot_vr_title_views[k].map)) {
        char why[160];
        snprintf(why, sizeof why, "%s's map %s did not show at an earlier start", oot_vr_title_views[k].name, oot_vr_title_views[k].map);
        k = hos_vr_title_fallback(why);
    }
    __atomic_store_n(&oot_vr_title_first, k, __ATOMIC_RELEASE);
    return k;
}
/* Each title's preset (the user, 1 Dec: after Return to Title the launch's place stayed, not the newest save's). A title over
   (Link in play: vr/headset/bridges_host.c hos_vr_title_over) forgets the pick, so the game's next open of our VrTitleScene
   (host/mods.c, hos_vr_title_served) picks again, its map with it. The game kept its scene from the first title on the user's
   Return to Title (no open logged, 1 Dec b): the next title's map is then the one served last, and its preset one on that map
   (Last save's there, else the first there) */
static volatile int oot_vr_title_overs, oot_vr_title_served_k = -1, oot_vr_title_served_at = -1;
void hos_vr_title_over(void) {
    __atomic_add_fetch(&oot_vr_title_overs, 1, __ATOMIC_ACQ_REL);
    __atomic_store_n(&oot_vr_title_first, -1, __ATOMIC_RELEASE);
}
void hos_vr_title_served(int k) {
    __atomic_store_n(&oot_vr_title_served_k, k, __ATOMIC_RELEASE);
    __atomic_store_n(&oot_vr_title_served_at, __atomic_load_n(&oot_vr_title_overs, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
}
static int oot_vr_title_on_map(const char *map) {
    int k = oot_vr_title_save_pick(map);
    for (int i = 0; k < 0 && i < kTitleViews; i++) if (!strcmp(oot_vr_title_views[i].map, map)) k = i;
    return k < 0 ? 0 : k;
}
/* (the user, 1 Dec, rtt-well: after a teleport to the Bottom of the Well, Return to Title loaded the launch's Forest Temple, the
   game running its kept VrTitleScene again, not opening the file). Where the game read our scene (host/nn_fs.c, its guest
   address and size) and which preset's it is: while Link is in play, every 2 s, the next title's preset is chosen (Last save,
   read again at a save and every 10 s; the fallback with no save) and, when it changed, that preset's
   variant (all one size: vr/title3d/build_title3d.py) is copied over the kept one, so the next title loads its map. Only while
   the guest memory still holds exactly what we know is there (else it was freed or moved: left alone, logged) */
static volatile uint64_t oot_vr_title_res_addr;
static volatile uint32_t oot_vr_title_res_size;
static volatile int oot_vr_title_res_k = -1, oot_vr_title_res_overs = -1;   /* (res_overs: the title count it was set for) */
static uint8_t *oot_vr_title_res_bytes;
static volatile int oot_vr_title_res_lock;
void hos_vr_title_scene_read(const char *path, uint64_t buf, uint64_t size) {
    /* (the handle's path is the game's own, Sequence/VrTitleScene.module.ainb: the preset is the one host/mods.c served for it,
       the user's rtt-well-1dec-b, where nothing was noted; a served variant's own name also read) */
    const char *p = strstr(path, "VrTitleScene.p");
    int k = -1;
    if (!p || sscanf(p, "VrTitleScene.p%d.module.ainb", &k) != 1) k = strstr(path, "VrTitleScene.module.ainb") ? oot_vr_title_served_k : -1;
    if (k < 0 || k >= kTitleViews || size > (1u << 20) || !hos_guest_range(buf, size)) return;
    while (__atomic_exchange_n(&oot_vr_title_res_lock, 1, __ATOMIC_ACQUIRE)) {}
    uint8_t *copy = (uint8_t *)realloc(oot_vr_title_res_bytes, (size_t)size);
    if (copy) {
        memcpy(copy, GP(buf), (size_t)size);
        oot_vr_title_res_bytes = copy, oot_vr_title_res_addr = buf, oot_vr_title_res_size = (uint32_t)size, oot_vr_title_res_k = k;
    }
    __atomic_store_n(&oot_vr_title_res_lock, 0, __ATOMIC_RELEASE);
}
/* (host/nn_fs.c) a save published: the next title's place chosen again at the next tick, not 10 s later (the user, 1 Dec,
   rtt-icecavern: saved in the Ice Cavern from the pause menu, the title still the Temple of Time's map) */
static volatile int oot_vr_title_saved;
void hos_vr_title_save_published(void) { __atomic_store_n(&oot_vr_title_saved, 1, __ATOMIC_RELEASE); }
/* (host/rx_backend.c, each present) the kept scene set to the next title's preset, while Link is in play or the pause menu is up
   (a save made there: Link does not update while paused, and the tick waited for him before, rtt-icecavern). Not once the
   pause menu has closed with Link not back: the game may be running the scene then */
void hos_vr_title_resident_tick(void) {
    int hos_vr_title_scene_now(void), hos_mods_romfs(const char *rel, char *out, size_t cap), hos_vr_game_menu_now(void);
    int64_t hos_oot_player_seen_ns(void);
    static int64_t last;
    static int fallback_for = -1, fallback_k = -1;
    const int64_t now = hos_now_ns(), link = hos_oot_player_seen_ns();
    const int saved = __atomic_load_n(&oot_vr_title_saved, __ATOMIC_ACQUIRE);
    const int playing = link && now - link < 500000000LL, paused = hos_vr_game_menu_now();
    if (!oot_vr_title_res_addr || hos_vr_title_scene_now() || !(playing || paused) || (!saved && now - last < 2000000000LL)) return;
    last = now;
    __atomic_store_n(&oot_vr_title_saved, 0, __ATOMIC_RELEASE);
    const int overs = __atomic_load_n(&oot_vr_title_overs, __ATOMIC_ACQUIRE);
    if (!overs) return;   /* (the launch's title not over yet) */
    static int64_t save_read_at;
    static int save_k = -1;
    if (save_k < 0 || saved || now - save_read_at > 10000000000LL) {   /* (the save read again at a publish, and every 10 s) */
        const int pick = oot_vr_title_save_pick_quiet(save_k);
        save_read_at = now;
        if (pick >= 0) save_k = pick;
    }
    if (save_k < 0 && fallback_for != overs) fallback_for = overs, fallback_k = hos_vr_title_fallback("no save to read, for the next title");
    const int k = save_k >= 0 ? save_k : fallback_k;
    if (k == oot_vr_title_res_k && oot_vr_title_res_overs == overs) return;
    static int refused_k = -1;   /* (a preset the merge refused: tried again only after a new save) */
    if (k == refused_k && !saved) return;
    refused_k = -1;
    char rel[96], path[1024];
    snprintf(rel, sizeof rel, "Sequence/VrTitleScene.p%d.module.ainb", k);
    if (!hos_mods_romfs(rel, path, sizeof path)) return;
    for (char *ch = path; *ch; ch++) if (*ch == '\\') *ch = '/';
    FILE *f = fopen(path, "rb");
    if (!f) return;
    uint8_t *next = (uint8_t *)malloc(oot_vr_title_res_size);
    const size_t got = next ? fread(next, 1, oot_vr_title_res_size, f) : 0;
    const int longer = fgetc(f) != EOF;
    fclose(f);
    if (!next || got != oot_vr_title_res_size || longer) {
        free(next);
        return;
    }
    /* (merged, not copied whole: the game writes into the file it read (rtt-icecavern: the kept bytes no longer ours at the first
       tick, every rewrite refused). A byte the game left as we put it takes the new preset's; one the game changed stays the
       game's; a byte both changed (the game's and the two variants' differ there) is a conflict: nothing written. Variants on one
       map differ in the 12 bytes of OverrideTraversePos, on another map in its name, the string pool's tail and a few offsets.
       More than a quarter of the file changed by the game: taken for memory used by something else, left alone) */
    while (__atomic_exchange_n(&oot_vr_title_res_lock, 1, __ATOMIC_ACQUIRE)) {}
    const uint64_t addr = oot_vr_title_res_addr;
    const uint32_t size = oot_vr_title_res_size;
    int game_bytes = 0, conflicts = 0, changed = 0, runs = 0, widest = 0;
    const int in = addr && hos_guest_range(addr, size) && oot_vr_title_res_bytes;
    if (in) {
        const uint8_t *g = (const uint8_t *)GP(addr), *old = oot_vr_title_res_bytes;
        int64_t last_diff = -64, run_from = 0;
        for (uint32_t i = 0; i < size; i++) {
            const int game = g[i] != old[i], ours = next[i] != old[i];
            game_bytes += game, changed += ours;
            conflicts += game && ours;
            if (ours) {   /* (regions: differences within 16 bytes of each other are one, two names sharing letters among them) */
                if ((int64_t)i - last_diff > 16) runs++, run_from = i;
                last_diff = i;
                if (i - run_from + 1 > widest) widest = (int)(i - run_from + 1);
            }
        }
    }
    /* (and the two variants alike but for OverrideTraversePos's 12 bytes and the map's name field (build_title3d.py MAP_FIELD):
       at most three regions of at most 64 bytes. More is another layout (offsets moved): merged, it froze the title, the user's
       rtt-shadow-freeze 1 Dec (141 bytes, an older build's variants). Refused: the next title keeps the kept map, a spot on it) */
    const int alike = runs <= 3 && widest <= 64;
    const int ok = in && !conflicts && game_bytes * 4 < (int)size && alike;
    if (ok) {
        uint8_t *g = (uint8_t *)GP(addr);
        const uint8_t *old = oot_vr_title_res_bytes;
        for (uint32_t i = 0; i < size; i++) if (g[i] == old[i]) g[i] = next[i];
        free(oot_vr_title_res_bytes);
        oot_vr_title_res_bytes = next, oot_vr_title_res_k = k, oot_vr_title_res_overs = overs;
    } else {
        free(next), refused_k = k;
        if (!in || game_bytes * 4 >= (int)size) oot_vr_title_res_addr = 0;
    }
    __atomic_store_n(&oot_vr_title_res_lock, 0, __ATOMIC_RELEASE);
}
/* (oot_vr_title_world, each call) the map the world manager was asked for (wm+0x9a8, Work/WorldMgr/WorldParam/<map>.game__wm_...):
   at a title whose kept scene was rewritten, the map the game really loads */
static char oot_vr_title_asked_map[64];
static volatile int64_t oot_vr_title_asked_at;
static int oot_vr_title_current(void) {
    static int cur = -1, cur_overs = -1;
    static volatile int lock;   /* (the game's threads ask: one pick a title) */
    const int overs = __atomic_load_n(&oot_vr_title_overs, __ATOMIC_ACQUIRE);
    while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE)) {}
    if (cur >= 0 && cur_overs == overs) {
        const int k = cur;
        __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
        return k;
    }
    const int served = __atomic_load_n(&oot_vr_title_served_k, __ATOMIC_ACQUIRE);
    cur_overs = overs;
    if (!overs || served < 0 || __atomic_load_n(&oot_vr_title_served_at, __ATOMIC_ACQUIRE) == overs) cur = hos_vr_title_first_preset();
    else if (oot_vr_title_res_addr && oot_vr_title_res_overs == overs && oot_vr_title_res_k >= 0) {
        cur = oot_vr_title_res_k;   /* (the kept scene rewritten for this title: hos_vr_title_resident_tick) */
        /* (the game's own asked map, if it is not the preset's: the name kept from the first run, not read again; the eye must
           stand on the map that loads, so a spot on it) */
        const int64_t asked_at = __atomic_load_n(&oot_vr_title_asked_at, __ATOMIC_ACQUIRE);
        if (asked_at && hos_now_ns() - asked_at < 2000000000LL && oot_vr_title_asked_map[0] &&
            strcmp(oot_vr_title_asked_map, oot_vr_title_views[cur].map)) {
            char loaded[64];
            snprintf(loaded, sizeof loaded, "%s", oot_vr_title_asked_map);
            cur = oot_vr_title_on_map(loaded);
        }
    } else {
        cur = oot_vr_title_on_map(oot_vr_title_views[served].map);   /* (the game kept its title scene, not opened again) */
    }
    const int k = cur;
    __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
    return k;
}
/* (host/mods.c) the title's preset set to k (its own was not built): k */
int hos_vr_title_set_first(int k) {
    __atomic_store_n(&oot_vr_title_first, k, __ATOMIC_RELEASE);
    return k;
}
const char *hos_vr_title_map(void) { return oot_vr_tv(oot_vr_title_current())->map; }
static volatile int64_t oot_vr_title_held_at;
int hos_vr_title_view_held(void) {
    const int64_t at = __atomic_load_n(&oot_vr_title_held_at, __ATOMIC_ACQUIRE);
    return at && hos_now_ns() - at < 150000000LL;
}
/* (host/rx_backend.c, each present) the title left by a load (the file select's start): its held view no longer made while the
   title's phase is still on. The user, 1 Dec: the world shown flat in a window over the load, the theme on under play's music.
   Now held black from then until Link has been in play 0.6 s (15 s at most: a new game's opening), then shown over 0.8 s; the
   theme faded out in 0.4 s and stopped (host/vr_title_theme.c). Returns the black, 0..1 */
float hos_vr_title_leave_black(void) {
    int hos_vr_title_scene_now(void);
    int64_t hos_oot_player_seen_ns(void);
    void hos_vr_title_theme_leave(int on);
    static int64_t held_seen, left, in_play, shown;
    const int64_t now = hos_now_ns(), link = hos_oot_player_seen_ns();
    if (hos_vr_title_view_held()) {
        if (left && !shown) hos_vr_title_theme_leave(0);
        held_seen = now, left = in_play = shown = 0;
        return 0;
    }
    if (!left) {
        if (!held_seen || now - held_seen < 300000000LL || now - held_seen > 2000000000LL || !hos_vr_title_scene_now()) return 0;
        left = now, in_play = shown = 0, held_seen = 0;
        hos_vr_title_theme_leave(1);
    }
    if (!shown) {
        const int playing = link && now - link < 200000000LL;
        if (!playing) in_play = 0;
        else if (!in_play) in_play = now;
        if ((in_play && now - in_play > 600000000LL) || now - left > 15000000000LL) shown = now;
        return 1;
    }
    const float x = (float)(now - shown) / 800000000.0f;
    if (x >= 1) { left = shown = in_play = 0; return 0; }
    return 1 - x * x * (3 - 2 * x);
}
/* (host/oot_menu.c hos_oot_menu_tick, each screen's update, at most every 50 ms) the game loading a map (Sequence_IsLoadingBanc),
   after the launch's title: the sign Return to Title (or a load from the pause menu) has begun, for the black below */
static volatile int64_t oot_vr_title_loading_at;
void hos_vr_title_loading_sample(Ctx *c) {
    int hos_vr_title_3d_on(void);
    static int64_t last;
    if (!__atomic_load_n(&oot_vr_title_overs, __ATOMIC_ACQUIRE) || !hos_vr_title_3d_on()) return;
    const int64_t now = hos_now_ns();
    if (now - last < 50000000LL) return;
    last = now;
    int loading = 0;
    if (oot_gamedata_bool(c, 0xef2b60c2u, &loading) && loading) __atomic_store_n(&oot_vr_title_loading_at, now, __ATOMIC_RELEASE);
}
/* (host/rx_backend.c, each present) Return to Title: from the pause menu's close with Link not back, black until the new title's
   view holds (the user, 1 Dec: "that square in the void with the frozen visual ... then it cuts off to black like its getting
   reset"); the title's own intro then fades it in. Only once the game is on its way: a map loading, or the title's own screen up,
   after the pause menu closed. The user on d04215ea: the pause menu's Save and Load screens went black (the pause menu's own
   screens stop there, Link not back), the game running behind. A pause closed with Link back (play resumed) ends it within
   0.3 s; 30 s at most */
float hos_vr_title_return_black(void) {
    int hos_vr_game_menu_now(void);
    int64_t hos_oot_player_seen_ns(void), hos_vr_title_screen_ns(void);
    static int64_t menu_last, on_at;
    static int on;
    const int64_t now = hos_now_ns(), link = hos_oot_player_seen_ns();
    if (hos_vr_game_menu_now()) menu_last = now;
    if (!on) {
        const int64_t loading = __atomic_load_n(&oot_vr_title_loading_at, __ATOMIC_ACQUIRE), screen = hos_vr_title_screen_ns();
        if (__atomic_load_n(&oot_vr_title_overs, __ATOMIC_ACQUIRE) > 0 && menu_last && now - menu_last > 300000000LL &&
            now - menu_last < 30000000000LL && (!link || link < menu_last + 50000000LL) && !hos_vr_title_view_held() &&
            (loading > menu_last || screen > menu_last))
            on = 1, on_at = now;
        return 0;
    }
    if (hos_vr_title_view_held() || (link && now - link < 200000000LL) || now - on_at > 30000000000LL) {
        on = 0, menu_last = 0;
        return 0;
    }
    return 1;
}
void rx_vr_title_fade(float black);   /* (vr/headset/bridges_host.c) */
void rx_vr_title_side(int side);
/* the viewpoint k's eye and level back vector (from the point it looks at toward the eye) */
static void oot_vr_title_place(const float eye_in[3], const float at[3], float eye[3], float back[3]) {
    memcpy(eye, eye_in, 3 * sizeof(float));
    const float bx = eye[0] - at[0], bz = eye[2] - at[2], bl = hypotf(bx, bz);
    back[0] = bl > 1e-4f ? bx / bl : 0, back[1] = 0, back[2] = bl > 1e-4f ? bz / bl : -1;
}
/* (the title's world fed and its hour held: oot_vr_title_world) the held viewpoint's eye and hour, once the title's view holds */
static float oot_vr_title_eye_now[3];
static int oot_vr_title_eye_set, oot_vr_title_hour_now = -1;
static int oot_vr_title_new;   /* (a new title began: its forward to be anchored again) */
static int oot_vr_title_view(Ctx *c, uint64_t view, const HookshotVrHead *h) {
    int hos_vr_title_scene_now(void);
    static float held_eye[3], held_back[3];
    static int64_t last;
    if (!hos_vr_title_scene_now()) return 0;
    /* (the view moved: the scene camera's; with none, or with its view not this one, the first view the title's map draws, kept
       for this title (the title has no menu 3D of its own: the pause menu's Link is not there). Headless 30 Nov: the map drew
       (150 draws and more a frame) and no view was held, the camera's view not this one, nothing said) */
    static uint64_t title_view;
    const uint64_t camera = oot_gameplay_camera(c), camera_view = camera ? recomp_load64(c, camera + 120) : 0;
    const int64_t now = hos_now_ns();
    if (!last || now - last > 2000000000LL) title_view = 0;   /* (a new title) */
    /* (the view held not made for 250 ms: another camera draws now, the title's event's (the hub's v5 on d8e0210c: once the
       event ran, the hold lapsed and the title was shown flat with its movie). The camera's view, or the next view made, is
       taken instead) */
    static int64_t title_view_at;
    if (title_view && view == title_view) title_view_at = now;
    else if (title_view && title_view_at && now - title_view_at > 250000000LL) title_view = camera_view, title_view_at = now;
    if (camera_view == view) title_view = view;
    else if (!title_view) title_view = view;
    if (view != title_view) return 0;
    static int view_now = -1;
    if (!last || now - last > 2000000000LL) {   /* (a new title: the first frame, or back from the game) */
        oot_vr_title_new = 1;   /* (its forward anchored again: below) */
        view_now = oot_vr_title_current();   /* (this title's preset) */
        oot_vr_title_place(oot_vr_tv(view_now)->eye, oot_vr_tv(view_now)->at, held_eye, held_back);
        hos_log("vr: title 3D: %s on %s, %s", oot_vr_tv(view_now)->name, oot_vr_tv(view_now)->map, oot_vr_tv(view_now)->child ? "child" : "adult");
    }
    /* (the title's time of day: the preset's hour, held from the first view the title makes, oot_vr_title_world) */
    oot_vr_title_hour_now = view_now >= 0 && oot_vr_tv(view_now)->hour >= 0 && oot_vr_tv(view_now)->hour < 24 ? oot_vr_tv(view_now)->hour : -1;
    const float black = 0;   /* (no fade of ours over the world here since the tour went: the intro's is the headset side's) */
    memcpy(oot_vr_title_eye_now, held_eye, sizeof held_eye), oot_vr_title_eye_set = 1;
    rx_vr_title_fade(black);
    rx_vr_title_side(view_now >= 0 ? oot_vr_tv(view_now)->side : 0);   /* (the panel's side: the preset's) */
    last = now;
    /* (the title's forward anchored to the user: the head's yaw taken off, so the preset's or the save's look is straight ahead
       of where the user faces, not of the room's reference (the user, b7e83039: facing the wrong way). Taken when the view
       first holds, again as the world starts to show, and again 0.3 s after the runtime recentres the room's space (the
       Oculus button turned the view further wrong: the mod's head reference is not taken again then, vr/headset/poses.inc)) */
    float hq[4], hp[3];
    {
        float rx_vr_title_intro(void);
        int rx_vr_space_changes(void);
        static float anchor;
        static int anchored, shown_anchored, seen_changes = -1;
        static int64_t due;
        if (oot_vr_title_new) anchored = 0, shown_anchored = 0, oot_vr_title_new = 0;
        const float x = h->q[0], y = h->q[1], z = h->q[2], w = h->q[3];
        const float fx = -(2 * (x * z + y * w)), fz = -(1 - 2 * (x * x + y * y));   /* (the head's forward, -z turned by q) */
        const float yaw = atan2f(-fx, -fz);
        const char *why = NULL;
        const int changes = rx_vr_space_changes();
        if (seen_changes >= 0 && changes != seen_changes) due = now + 300000000LL;
        seen_changes = changes;
        if (!anchored) why = "its view held";
        else if (!shown_anchored && rx_vr_title_intro() < 0.999f) why = "the world showing", shown_anchored = 1;
        else if (due && now >= due) why = "the runtime's recenter", due = 0;
        if (why) {
            void rx_vr_title_anchor(void);
            anchor = yaw, anchored = 1;
            rx_vr_title_anchor();   /* (the panel placed from this forward: vr/title3d/title_panel.inc) */
        }
        const float sa = sinf(-0.5f * anchor), ca = cosf(-0.5f * anchor);   /* (qa: the anchor's yaw taken off, about +y) */
        hq[0] = ca * x + sa * z, hq[1] = ca * y + sa * w, hq[2] = ca * z - sa * x, hq[3] = ca * w - sa * y;
        const float cy = cosf(anchor), sy = sinf(anchor);   /* (and the head's movement turned the same way) */
        hp[0] = cy * h->p[0] - sy * h->p[2], hp[1] = h->p[1], hp[2] = sy * h->p[0] + cy * h->p[2];
    }
    float eye[3], up[3] = {0, 1, 0}, right[3] = {held_back[2], 0, -held_back[0]}, axis[3][3], m[12];
    for (int k = 0; k < 3; k++) eye[k] = held_eye[k] + (right[k] * hp[0] + up[k] * hp[1] + held_back[k] * hp[2]) * h->lean;
    oot_vr_view_matrix(right, up, held_back, hq, eye, axis, m);
    for (int i = 0; i < 12; i++) vr_store(c, view + 8 + 4 * i, m[i]);
    if (isfinite(h->tan_half_x) && isfinite(h->tan_half_y) && h->tan_half_x > 0.2f && h->tan_half_y > 0.2f) {
        hos_vr_fov_y = 2.0f * atanf(h->tan_half_y);
        hos_vr_aspect = h->tan_half_x / h->tan_half_y;
    } else hos_vr_fov_y = hos_vr_aspect = 0;
    oot_vr_guard_reset();   /* (as an event's vantage: no body, hands' controls or movement) */
    __atomic_store_n(&hos_vr_cull_first_person, 0, __ATOMIC_RELEASE);
    oot_vr_view_seen(0, 1);
    __atomic_store_n(&oot_vr_move_seen, 0, __ATOMIC_RELEASE);
    rx_vr_drawn(h->seq, m);
    rx_vr_crawl(h->seq, 0, 0);
    rx_vr_body(h->seq, 0, 1, NULL, NULL, NULL);
    rx_vr_bow_active(0);
    __atomic_store_n(&oot_vr_title_held_at, now, __ATOMIC_RELEASE);
    return 1;
}

static void oot_vr_probe_text(Ctx *c, uint64_t at, char out[48]) {
    out[0] = 0;
    const uint64_t t = at >= 0x80000000ULL && hos_guest_range(at, 8) ? recomp_load64(c, at) : 0;
    if (t < 0x80000000ULL || !hos_guest_range(t, 48)) { snprintf(out, 48, "-"); return; }
    int n = 0;
    for (; n < 47; n++) { const char ch = (char)recomp_load8(c, t + n); if (ch < 32 || ch > 126) break; out[n] = ch; }
    out[n] = 0;
    if (!n) snprintf(out, 48, "\"\"");
}
/* (the 3D title, vr/vr_game_hooks.py: the entry of the view snapshot's builder, 0x8035a8c0(x0 snapshot, x1 view, x2 projection))
   The title's map drew at the game's 45 degrees whatever its camera's projection said (the user's log on f13bcf6b and the hub's
   v3 on c0016543: "drawn 54.7 x 45.0"). Fable's read (research/title-3d.md "where the matrix comes from"): the builder makes
   the matrix again only when the projection's +0x8 is 1; in play the camera update sets it every frame, at the title nothing
   does, so the 45-degree matrix made at the load was kept. While the title scene is up, a perspective projection here
   (vtable 0x84c18c70) at the picture's ratio and not at the headset's FOV gets the headset's four FOV fields and +0x8, +0x9
   set: the builder makes the matrix again in this call, through the hooked sead site, whose lock keeps the headset's tan.
   Once the title is over: the static default projection (0x84ea1bd0)
   gets its own FOV back; a camera's own is written again by play's camera update */
void hos_vr_title_snapshot_projection(Ctx *c, uint64_t view, uint64_t proj) {
    extern volatile int hos_vr_on;
    if (!hos_vr_on || !proj || !hos_guest_range(proj, 0xb8)) return;
    int hos_vr_title_scene_now(void);
    extern volatile float hos_wide_ratio;
    static uint64_t changed[4];
    static float changed_game[4], changed_aspect[4], cam_aspect;   /* (cam_aspect: the scene camera's own, this title) */
    static int any_changed;
    static volatile int lock;
    while (__atomic_exchange_n(&lock, 1, __ATOMIC_ACQUIRE)) {}
    const uint64_t kPerspective = 0x84c18c70ULL;
    const float fov = hos_vr_fov_y;
    (void)view;
    if (hos_vr_title_scene_now()) {
        /* (and the eye's aspect, hos_vr_aspect, as gameplay's camera has: at the picture's 1.25 the title drew 121.1 x 109.6
           for 107.6 x 109.6 asked, the hub's v4; the lock takes that aspect as its own on the rebuild) */
        const float fovy = vr_load(c, proj + 0xa0), aspect = vr_load(c, proj + 0xb0), va = hos_vr_aspect;
        const float want = va > 0.2f && va < 4.0f ? va : aspect;
        /* (the scene camera's own projection, and the snapshot's copies of it (its aspect): after Return to Title it was at 1.3333,
           not the picture's 1.25, and was left at 45 degrees, the user's "viewport window" again (1 Dec b, line 8162). A cube or
           shadow view's 90 degrees, 1.0, is never the camera's) */
        const uint64_t camera = oot_gameplay_camera(c);
        const uint64_t cproj = camera && hos_guest_range(camera + 0x80, 8) ? recomp_load64(c, camera + 0x80) : 0;
        if (cproj == proj && fabsf(aspect - want) > 1e-4f) cam_aspect = aspect;
        /* (the scene camera's own projection, by identity, whatever the picture's shape: at a 16:9 picture hos_wide_ratio is 0
           (host/hos_main.c sets it for a picture of a shape of its own only), so the title kept the game's 45 degrees, a
           72.7 x 45 window in a black void (headset 4 Dec, the monitor's 1920x1080). The ratio's matches, the snapshot's copies
           of it, only for a picture of its own shape: at 16:9 every default camera is 16:9, the menus' too) */
        const int scene = cproj == proj;
        const int camera_like = hos_wide_ratio > 0.2f && cam_aspect > 0.2f && fabsf(aspect - cam_aspect) < 0.01f;
        if (fov > 0.2f && fov < 3.0f && recomp_load64(c, proj) == kPerspective &&
            (scene || (hos_wide_ratio > 0.2f && (fabsf(aspect - hos_wide_ratio) < 0.01f || fabsf(aspect - want) < 0.01f || camera_like))) &&
            (fabsf(fovy - fov) > 1e-4f || fabsf(aspect - want) > 1e-4f)) {
            int k = -1;
            for (int i = 0; i < 4; i++) if (changed[i] == proj) k = i;
            if (k < 0)
                for (int i = 0; i < 4 && k < 0; i++)
                    if (!changed[i]) k = i, changed[i] = proj, changed_game[i] = fovy, changed_aspect[i] = aspect;
            vr_set_fov(c, proj, fov);
            vr_store(c, proj + 0xb0, want);
            recomp_store8(c, proj + 0x8, 1), recomp_store8(c, proj + 0x9, 1);   /* (sead: mDirty, mDeviceDirty) */
            any_changed = 1;
        }
    } else if (any_changed) {   /* (the title over: the default back at its own; the list forgotten) */
        for (int i = 0; i < 4; i++) {
            /* (the game's static ones, the default and a static camera's (after Return to Title the scene camera was one,
               0x84e5eb70): their own FOV back. A heap one is play's to write again, and may be gone) */
            const uint64_t p = changed[i];
            if (p && p < 0x90000000ULL && changed_game[i] > 0.05f && hos_guest_range(p, 0xb8)) {
                vr_set_fov(c, p, changed_game[i]);
                if (changed_aspect[i] > 0.2f) vr_store(c, p + 0xb0, changed_aspect[i]);
                recomp_store8(c, p + 0x8, 1), recomp_store8(c, p + 0x9, 1);
            }
            changed[i] = 0;
        }
        any_changed = 0, cam_aspect = 0;
    }
    __atomic_store_n(&lock, 0, __ATOMIC_RELEASE);
}

/* (the 3D title) the title's world fed as if a player stood at the viewpoint, and its hour held. Fable's read (research/
   title-3d.md "The light does not follow the clock") and the hub's runs on c6201c7f (M: Castle View at 0 a starry night, at 12
   blue sky, Ganon's Castle at 0 dark stone and fires, where without it every hour was the same washed daylight): the world's
   environment step (0x803e9130) works from a position (wm+0xdb8), a second vector (+0xdc4) and flags (+0x4d0) that only the
   player's update (0x832c6e50) writes, and the title has no player. Each view the game makes at the title (the earliest the host
   runs there each frame, so before the view holds too: the first preset's eye), the eye goes to both and 0x80 (the bit that
   update always sets) into +0x4d0; bits 12 and 19 stay clear (outdoors).
   The hour: the clock (wm+0x510) runs at the title (about 2 game minutes a second: Castle View's night grew darker over 40 s).
   The game's own hold (0x803edf70 when 0x8347c020 says the time is held, as Hyrule Field's first night) writes the held time,
   seconds of the day, to clock+0x28 and 0 to +0x30 each frame: the same is written here with the preset's hour.
   Neither once the game leaves the title: the title phase ends when Link is seen; before that, the load into play stops both
   for this title as soon as the save loader's flag 0x100 is in +0x4d0 (it writes the save's position and time) or the world
   asked for is not the title's (so a save's own time is never overwritten) */
/* (the 3D title) the map's sound Scenery set to "無し" (None), as the game's own ways back to the title do (EventToTitle,
   PlusMenuToTitle: SeqOneShotChangeScenery "無し" before BeforeTitle): our VrTitleScene's ChangeBanc sets the map's (OnLoadBancParam
   #21) and CloseLoadingFade and OpenTitle open it, so the map's BGM played over the title theme (the user, 1 Dec; Fable's read,
   research/title-3d.md "title theme instead of the map's BGM"). The ChangeScenery node's own call, 0x80d3fab0(label), with the
   game's own "無し" (0x83e23a16, its bytes checked first), once the title's view holds and again 2 s later (a load step after
   it would set the map's again). Its ambience goes with it. Called only from oot_vr_title_world (title only, stopped on the way
   into play: the game's load sets the next map's Scenery) */
static void oot_vr_title_quiet(Ctx *c, int64_t now) {
    static int64_t held_at, last_seen, last_call;
    static int calls;
    if (!last_seen || now - last_seen > 2000000000LL) held_at = 0, calls = 0;   /* (a new title) */
    last_seen = now;
    if (!oot_vr_title_eye_set) return;
    if (!held_at) held_at = now;
    /* (twice at the start, then every 3 s for the whole title: after Return to Title the map's own Forest Temple music came
       on over ours after the two calls, the user's rtt-well "duplicated music") */
    if (calls == 1 && now - held_at < 2000000000LL) return;
    if (calls >= 2 && now - last_call < 3000000000LL) return;
    calls++, last_call = now;
    static const uint8_t kNone[7] = {0xe7, 0x84, 0xa1, 0xe3, 0x81, 0x97, 0};   /* ("無し", UTF-8, and its end) */
    const uint64_t label = 0x83e23a16ULL;
    int same = hos_guest_range(label, sizeof kNone);
    for (unsigned k = 0; same && k < sizeof kNone; k++) same = recomp_load8(c, label + k) == kNone[k];
    A64Fn change = same ? a64_lookup(0x80d3fab0ULL) : NULL;
    if (!change) {
        calls = 2;
        return;
    }
    const Ctx saved = *c;
    c->x[0] = label;
    change(c);
    *c = saved;
}

/* (the 3D title) the title theme's level, asked each frame (host/vr_title_theme.c plays it): the world's intro black from the
   headset's side (vr/title3d/title_panel.inc: the theme fades in as the world does; none heard of in 30 s, at once), and 0
   once the title starts loading into play (Sequence_IsLoadingBanc, after the world was shown): it fades out then, and when
   the title is gone and nothing asks */
static void oot_vr_title_theme(Ctx *c, int64_t now) {
    void hos_vr_title_theme_want(float level);
    float rx_vr_title_intro(void);
    static int64_t since, last_seen;
    static int shown, idle_seen, asked;
    if (!last_seen || now - last_seen > 2000000000LL) {   /* (a new title: the theme from 0005 and its spot's music asked again) */
        void hos_vr_title_theme_reset(void);
        since = now, shown = 0, idle_seen = 0, asked = 0;
        hos_vr_title_theme_reset();
    }
    last_seen = now;
    const float intro = rx_vr_title_intro();
    float level = intro < 1.0f ? 1.0f - intro : 0.0f;
    if (now - since > 30000000000LL) level = 1.0f;   /* (no intro said: the headset's side not drawing its layers) */
    if (level > 0.5f) shown = 1;
    int loading = 0;
    const int read = shown && oot_gamedata_bool(c, 0xef2b60c2u, &loading);   /* (Sequence_IsLoadingBanc) */
    if (read && !loading) idle_seen = 1;   /* (a load only counts once the title was seen not loading: its own map's) */
    if (read && loading && idle_seen) level = 0;
    {   /* (the spot's own music, once its preset is known) */
        if (!asked && oot_vr_title_eye_set) {   /* (asked each frame until taken: the last title's piece may still be decoding) */
            int hos_vr_title_music(int choice, int spot, const char *map, int child, int hour, const char *place);
            const int cur = oot_vr_title_current();
            const OotVrTitleView *v = oot_vr_tv(cur);
            const int hour = oot_vr_title_hour_now >= 0 ? oot_vr_title_hour_now : v->hour;
            char place[64];
            oot_vr_title_place_of(cur, place, sizeof place);   /* (its place's own music, where it has one: the Temple of Time's) */
            asked = hos_vr_title_music(0, v->music, v->map, v->child, hour, place);
        }
    }
    hos_vr_title_theme_want(level);
}

/* (host/rx_backend.c, each present: the renderer told) the title's map up: oot_vr_title_world ran within 500 ms (from the first
   view the title's map makes, before its view holds), the title scene still up. The world is held black from then */
static volatile int64_t oot_vr_title_map_at, oot_vr_title_load_at;
/* (host/mods.c, when the game opens our VrTitleScene, just before its map's load) the first load of a map drew frames before
   any view came through (the user: a flash of the world building at the first launch on a new map, 5f39767d); 30 s at most */
void hos_vr_title_load_began(void) { __atomic_store_n(&oot_vr_title_load_at, hos_now_ns(), __ATOMIC_RELEASE); }
int hos_vr_title_map_up(void) {
    int hos_vr_title_scene_now(void);
    const int64_t now = hos_now_ns(), at = __atomic_load_n(&oot_vr_title_map_at, __ATOMIC_ACQUIRE),
                  load = __atomic_load_n(&oot_vr_title_load_at, __ATOMIC_ACQUIRE);
    return ((at && now - at < 500000000LL) || (load && now - load < 30000000000LL)) && hos_vr_title_scene_now();
}
/* (Fable's read, research/title-3d.md "The second title after Return to Title", 1 Dec) a title after play: play's BGM, not the
   Scenery's, stopped once by the game's own sound reset (SeqOneShotResetSound's action, 0x837b83c0), before our 無し */
static void oot_vr_title_second_sound(Ctx *c, int64_t now) {
    static int64_t last;
    static int done;
    if (!last || now - last > 2000000000LL) done = 0;   /* (a new title) */
    last = now;
    if (done || !oot_vr_title_eye_set || !__atomic_load_n(&oot_vr_title_overs, __ATOMIC_ACQUIRE)) return;
    done = 1;
    const uint64_t holder = recomp_load64(c, 0x84c9e678ULL), mgr = holder && hos_guest_range(holder, 8) ? recomp_load64(c, holder) : 0;
    A64Fn reset = mgr ? a64_lookup(0x837b83c0ULL) : NULL;
    if (reset) {
        const Ctx saved = *c;
        c->x[0] = mgr;
        reset(c);
        *c = saved;
    }
}
/* (Fable's read, research/title-3d.md "2 Dec: what stops the doors and shutters") The game's Culling manager B (the pointer at
   0x84e41108, "カリング") puts actors outside the rooms its camera cell sees to sleep (0x800c34e0 -> 0x800c6740(actor, 1)), once
   its data for the map is ready (B+0x50 == 5: the ~5 s at a later title, vanish-names-2dec.log: every Forest Temple door and
   A_03 shutter stopped at 5-6 s). It culls only while (B+0x48 & 0x11003) == 0x1003, B+0x4c bit 6, B+0x50 == 5, B+0x1d0 != 0
   and B+0x4c bits 7 and 8 clear; its cell is the one holding B+0xa0, the game camera's position, not our eye. While a title
   shows, from its map's load: B+0x4c bit 8 set (the game's own "culling off", 0x82be0420; its update clears it each frame),
   and B+0x48 bit 12 cleared (the update then returns early and every test falls to all ones, whatever the order of our write
   and its update), each frame; bit 12 put back when the title ends */
static uint64_t oot_vr_title_cull_b;
static int oot_vr_title_cull_bit12;   /* (B+0x48 bit 12 was set when we cleared it: to put back) */
static void oot_vr_title_cull(Ctx *c, int64_t now, int on) {
    const uint64_t b = recomp_load64(c, 0x84e41108ULL);
    const int have = b >= 0x80000000ULL && hos_guest_range(b, 0x1d8);
    (void)now;
    if (!on) {   /* (the title over: bit 12 back as the game had it) */
        if (oot_vr_title_cull_b && have && b == oot_vr_title_cull_b && oot_vr_title_cull_bit12)
            recomp_store32(c, b + 0x48, recomp_load32(c, b + 0x48) | 0x1000);
        oot_vr_title_cull_b = 0, oot_vr_title_cull_bit12 = 0;
        return;
    }
    if (!have) return;
    const uint32_t f48 = recomp_load32(c, b + 0x48);
    if (f48 & 0x1000) {
        if (oot_vr_title_cull_b != b) oot_vr_title_cull_b = b, oot_vr_title_cull_bit12 = 1;
        recomp_store32(c, b + 0x48, f48 & ~0x1000u);
    } else if (oot_vr_title_cull_b != b) oot_vr_title_cull_b = b, oot_vr_title_cull_bit12 = 0;
    recomp_store32(c, b + 0x4c, recomp_load32(c, b + 0x4c) | 0x100);
}
static void oot_vr_title_world(Ctx *c) {
    const uint64_t wm = oot_vr_world_mgr(c);
    if (!wm || !hos_guest_range(wm, 0xdd0)) return;
    static int64_t last;
    static int stopped;
    static char title_world[48];
    const int64_t now = hos_now_ns();
    char asked[48];
    oot_vr_probe_text(c, wm + 0x9a8, asked);
    {   /* (the map asked for, for oot_vr_title_current) */
        const char *p = strstr(asked, "WorldParam/");
        if (p) {
            p += 11;
            size_t n = 0;
            while (p[n] && p[n] != '.' && n < sizeof oot_vr_title_asked_map - 1) n++;
            if (p[n] == '.') memcpy(oot_vr_title_asked_map, p, n), oot_vr_title_asked_map[n] = 0, __atomic_store_n(&oot_vr_title_asked_at, now, __ATOMIC_RELEASE);
        }
    }
    if (!last || now - last > 2000000000LL)   /* (a new title: its view's eye and hour published again when it holds) */
        stopped = 0, title_world[0] = 0, oot_vr_title_eye_set = 0, oot_vr_title_hour_now = -1;
    last = now;
    const uint32_t flags = recomp_load32(c, wm + 0x4d0);
    if (!title_world[0] && oot_vr_title_eye_set && !strncmp(asked, "Work/", 5))   /* (the title's world: once its view holds) */
        snprintf(title_world, sizeof title_world, "%s", asked);
    if (!stopped && ((flags & 0x100) || (title_world[0] && strcmp(asked, title_world)))) {
        stopped = 1;
        oot_vr_title_cull(c, now, 0);   /* (the culling manager's bit back) */
    }
    if (stopped) return;
    if (!strncmp(asked, "Work/", 5))   /* (a world asked for: the title's map, not the boot's logos) */
        __atomic_store_n(&oot_vr_title_map_at, now, __ATOMIC_RELEASE);   /* (the title's map up: hos_vr_title_map_up) */
    oot_vr_title_cull(c, now, 1);   /* (the culling manager held off: above) */
    oot_vr_title_second_sound(c, now);   /* (a title after play: play's BGM stopped, above) */
    oot_vr_title_quiet(c, now);   /* (the map's BGM and ambience off: above) */
    oot_vr_title_theme(c, now);   /* (the title's music, played by the host: above) */
    float eye[3];
    int hour = oot_vr_title_hour_now;
    if (oot_vr_title_eye_set) memcpy(eye, oot_vr_title_eye_now, sizeof eye);
    else {   /* (before the view holds: the preset the title loaded) */
        const OotVrTitleView *v = oot_vr_tv(oot_vr_title_current());
        memcpy(eye, v->eye, sizeof eye);
        if (hour < 0) hour = v->hour;
    }
    for (int k = 0; k < 3; k++) vr_store(c, wm + 0xdb8 + 4 * k, eye[k]), vr_store(c, wm + 0xdc4 + 4 * k, eye[k]);
    recomp_store32(c, wm + 0x4d0, flags | 0x80);
    const uint64_t clock = hour >= 0 && hour < 24 ? recomp_load64(c, wm + 0x510) : 0;
    if (clock && hos_guest_range(clock, 0x34)) recomp_store32(c, clock + 0x28, (uint32_t)hour * 3600u), recomp_store32(c, clock + 0x30, 0);
}

/* (host/hos_main.c hos_oot_free_view, for every view the game's matrix routine makes, before the gameplay view's check) at the
   title scene: the title's view moved (oot_vr_title_view) */
static int hos_oot_vr_title_any_view(Ctx *c, uint64_t view) {
    int hos_vr_title_scene_now(void);
    if (!hos_vr_title_scene_now()) return 0;
    oot_vr_title_world(c);   /* (the title's world fed, its hour held: above) */
    HookshotVrHead h;
    if (!rx_vr_head(&h) || !h.active) return 0;
    /* (headless r4: the only view this routine made at the title was a stand-in at the origin looking along +z; the scene
       camera's own view, which draws the map, is not made again with no Link to follow: it is written here, at each call,
       and holds, and the stand-in is left to the game) */
    const uint64_t camera = oot_gameplay_camera(c), camera_view = camera ? recomp_load64(c, camera + 120) : 0;
    if (camera_view && camera_view != view) {
        oot_vr_title_view(c, camera_view, &h);
        return 0;
    }
    return oot_vr_title_view(c, view, &h);
}


static int hos_oot_vr_view(Ctx *c, uint64_t view) {
    HookshotVrHead h;
    oot_vr_crawl_research(c, view);   /* (RX_VR_CRAWL_TEST: also without a headset, vr/camera/crawl_host.c) */
    oot_vr_event_research(c, view);   /* (RX_VR_EVENT_TEST: also without a headset, vr/camera/events_host.c) */
    if (!rx_vr_head(&h) || !h.active) {
        oot_vr_camera_fade(c, 0);   /* (the headset gone: the game's camera fade on Link handed back, review 18 Nov) */
        oot_vr_guard_reset();
        oot_vr_bench_fov();   /* (0 and 0, the game's own FOV, unless RX_VR_BENCH_FOV) */
        __atomic_store_n(&hos_vr_cull_first_person, 0, __ATOMIC_RELEASE);
        rx_vr_body(0, 0, 1, NULL, NULL, NULL);
        if (oot_vr_ev.palette.touched && oot_vr_event_test() < 4) oot_vr_event_frame(c, view, 0, 0, 0);   /* (a held palette back) */
        return oot_vr_event_research_view(c, view);   /* (RX_VR_EVENT_TEST 2-4: first person's view, headless) */
    }
    hos_vr_detail = h.detail, hos_vr_foliage = h.foliage;
    oot_vr_note_selected_item(c);
    oot_vr_radial_frame(c);   /* (vr/menu/radial_host.c) */
    oot_vr_wrist_frame(c);    /* (the wrist check HUD's values: vr/menu/wrist_host.c) */
    oot_vr_camera_fade(c, h.mode == 1 && rx_option(902, 0));
    oot_vr_realign_frame(c, &h);   /* (before the flat check: events shown flat count too) */
    oot_vr_event_frame(c, view, h.mode == 1, h.height_cm, h.child_height_cm);   /* (how an event is shown: vr/camera/events_host.c) */
    /* (a full-screen menu, the pause menu among them, vr/headset/bridges_host.c hos_vr_menu_now: flat as the quick select is.
       Its 3D (the Equipment page's Link, the Collection's objects) is drawn at the picture's own camera ratio, not with the
       headset's FOV and shape: with them, Link came out wide and short in the headset, 22 Nov) */
    if (oot_vr_title_view(c, view, &h)) return 1;   /* VR HOOK (the 3D title: before the flat menu, which it is not) */
    int hos_vr_menu_now(void);
    if (!oot_vr_player_camera(c, view) || __atomic_load_n(&oot_vr_quick_open, __ATOMIC_ACQUIRE) || hos_vr_menu_now()) {   /* (quick select: flat) */
        oot_vr_guard_reset();
        hos_vr_fov_y = hos_vr_aspect = 0;
        __atomic_store_n(&hos_vr_cull_first_person, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&oot_vr_move_seen, 0, __ATOMIC_RELEASE);
        rx_vr_drawn(0, NULL);   /* the headset presents the untouched scripted shot as a stable cinema view */
        rx_vr_body(0, 0, 1, NULL, NULL, NULL);
        return 0;
    }
    if (h.mode == 1) {   /* (an event shown from the director's camera or a theatre seat: vr/camera/events_host.c) */
        float eye[3], right[3], up[3], back[3], axis[3][3], m[12];
        if (oot_vr_event_vantage(c, view, eye, right, up, back)) {
            for (int k = 0; k < 3; k++) eye[k] += (right[k] * h.p[0] + up[k] * h.p[1] + back[k] * h.p[2]) * h.lean;
            oot_vr_view_matrix(right, up, back, h.q, eye, axis, m);
            for (int i = 0; i < 12; i++) vr_store(c, view + 8 + 4 * i, m[i]);
            if (isfinite(h.tan_half_x) && isfinite(h.tan_half_y) && h.tan_half_x > 0.2f && h.tan_half_y > 0.2f) {
                hos_vr_fov_y = 2.0f * atanf(h.tan_half_y);
                hos_vr_aspect = h.tan_half_x / h.tan_half_y;
            } else hos_vr_fov_y = hos_vr_aspect = 0;
            oot_vr_guard_reset();   /* (as a flat event: no first-person body, hands' controls or movement meanwhile) */
            __atomic_store_n(&hos_vr_cull_first_person, 0, __ATOMIC_RELEASE);
            oot_vr_view_seen(0, h.mode == 1);
            __atomic_store_n(&oot_vr_move_seen, 0, __ATOMIC_RELEASE);
            oot_vr_comfort_vantage(hos_now_ns(), eye, back);   /* (a pan: the Comfort Aids' vignettes) */
            rx_vr_drawn(h.seq, m);
            rx_vr_crawl(h.seq, 0, 0);
            rx_vr_body(h.seq, 0, 1, NULL, NULL, NULL);
            rx_vr_bow_active(0);
            return 1;
        }
    }
    if (h.mode == 0) oot_vr_tp_aim_frame(c, view);   /* (aiming in third person: vr/items/aim/third_person_aim_host.c) */
    float pos[3], look[3], cup[3];
    for (int k = 0; k < 3; k++) {
        pos[k] = vr_load(c, view + 0x38 + 4 * k);
        look[k] = vr_load(c, view + 0x44 + 4 * k);
        cup[k] = vr_load(c, view + 0x50 + 4 * k);
    }
    float back[3] = {pos[0] - look[0], pos[1] - look[1], pos[2] - look[2]};
    const float lb = sqrtf(back[0] * back[0] + back[1] * back[1] + back[2] * back[2]);
    if (!(lb > 1e-6f)) return 0;
    for (int k = 0; k < 3; k++) back[k] /= lb;
    const int guarding = h.mode == 1 && rx_option(903,0) &&
        oot_vr_guard_native(c,__atomic_load_n(&oot_vr_player_actor,__ATOMIC_RELAXED),NULL);
    {
        const int64_t now = hos_now_ns();
        const uint64_t player = __atomic_load_n(&oot_vr_player_object, __ATOMIC_RELAXED);
        const uint32_t state = player ? recomp_load32(c, player + 0x1f60) : 0;
        const uint32_t equipment = oot_vr_equipment_snapshot(c, h.seq, h.mode == 1);
        /* (the hookshot and longshot use the same states: not the bow while one is selected, vr/items/hookshot. Nor the Deku
           Stick's 0x408: taken for the bow, the bow's grip code tapped B on its let-go and showed the bow's hand,
           headset log 18 Nov) */
        const int bow_out = h.mode == 1 && !hos_vr_selected_is_hookshot && !hos_vr_stick_selected() && !hos_vr_selected_is_boomerang &&
                            oot_vr_bow_state_owned(state, equipment);
        const int aiming = bow_out && (state & 0x2000000u) && ((state & 255u) == 0x42u || (state & 255u) == 0x46u);
        __atomic_store_n(&oot_vr_turn_bow_seen, (aiming || guarding) ? now : 0, __ATOMIC_RELEASE);
        /* The bow out in Link's hand, in any of its states (vr-aim-dump.bin: 0 without it, 0x2000041 taking it out, 0x442/0x446
           raising/drawn, 0x40000443 the shot, 0x441 out between shots until put away): its +0x1f60 nibble 0x400, or taking
           it out. The game's reticle is hidden, the headset's shown and the string owns ZR for all of them, not only the
           aim camera's 0x2000000 states (shots in 0x446 were not hand-aimed before). */
        {   /* (research, bounded) every change of Link's action state in first person, with the buttons the game saw: how the
               game takes the bow out and puts it away (a ZR tap, B, a timeout), before a grip may ask for either */
            static uint32_t last_state = 0xffffffffu;
            static unsigned told;
            if (h.mode == 1 && state != last_state && told < 800) {
                told++;
                hos_log("vr: action state %#x -> %#x (buttons the game sees %#llx)", last_state, state,
                        (unsigned long long)__atomic_load_n(&oot_vr_bow_mapped_buttons, __ATOMIC_RELAXED));
            }
            last_state = state;
        }
        __atomic_store_n(&oot_vr_bow_out_seen, bow_out ? now : 0, __ATOMIC_RELEASE);
        /* First person: the view's heading is the mod's own, not the game camera's. The game's camera swings behind Link as
           he runs once its follow mode starts (after bow aiming, lock-on, a landing), and the headset swung with it. Here
           the heading is taken from the game camera when first person starts (and, with Re-align after events off, after
           a gap: a cutscene, a load), then only the right stick turns it, and while Link is locked on (Z-targeting) it turns
           to keep the target ahead: eased, at most kVrLockTurn radians a second, so it never snaps; the head still looks
           around freely. Events that turn Link turn it by as much (oot_vr_realign_turn, above). Movement follows it:
           the game moves Link relative to the view written below (and the game itself faces Link to his target). */
        static int64_t base_at;
        static int locked;
        float base_yaw = oot_vr_base_yaw;
        const float game_yaw = atan2f(back[0], back[2]);
        oot_vr_turn_yaw = 0;   /* (the old bow/guard turn offset: unused while the heading is owned) */
        if (h.mode != 1) {
            base_at = 0;
            __atomic_store_n(&oot_vr_turn_input_seen, 0, __ATOMIC_RELEASE);
        } else {
            /* (a gap: the view was not shown for a while, a flat cinematic, a load, the quick select. With Re-align after
               events on, the heading is kept and turned by what the event did to Link; off, it is taken afresh from the game
               camera, as before: that camera's yaw after an event is the event's, not the player's) */
            const int realign = rx_option(927, 0);
            const int gap = !base_at || now - base_at > 500000000LL;
            const float dt = gap ? 0 : fmaxf(0, fminf(.05f, (now - base_at) * 1e-9f));
            /* (kept only if Link was read while the view was last shown: else, as on the title screen before a save
               loads, there is no relation to keep) */
            const int related = oot_vr_realign.first_at && oot_vr_realign.first_at <= base_at;
            if (!base_at || (gap && (!realign || !related))) {
                base_yaw = game_yaw;
                oot_vr_realign.turned = oot_vr_realign.easing = 0, oot_vr_realign.due = 0;   /* (a fresh heading) */
                hos_log("vr: first-person heading taken from the game camera (%.1f degrees)", base_yaw * 57.2958f);
            } else {
                if (gap)
                    hos_log("vr: first-person heading kept through a %.1f s gap (%.1f degrees; the game camera's %.1f)",
                            (now - base_at) * 1e-9f, base_yaw * 57.2958f, game_yaw * 57.2958f);
                const int64_t input = __atomic_load_n(&oot_vr_turn_input_seen, __ATOMIC_ACQUIRE);
                float x = __atomic_load_n(&oot_vr_turn_stick, __ATOMIC_RELAXED) / 32767.0f;
                if (!input || now - input > 100000000LL) x = 0;
                base_yaw -= oot_vr_stick_turn(&oot_vr_turning, rx_option(1030, 0), rx_option(1031, 1), rx_option(1032, 1), x, dt);
                const uint64_t actor = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
                float aim[3];
                const int target = oot_vr_lock_point(c, actor, aim);
                if (oot_vr_ev.style != kVrViewAnchored)   /* (Link's spot in a cinematic: his warps turn the view at its end) */
                    base_yaw += oot_vr_realign_turn(&oot_vr_realign, realign, !gap, target == 1, dt, base_yaw);
                if (target == 1) {
                    const float dx = aim[0] - vr_load(c, actor + 796), dz = aim[2] - vr_load(c, actor + 804);
                    if (dx * dx + dz * dz > .09f) {   /* (not straight above or below Link: no heading there) */
                        const float kVrLockTurn = 2.0f;   /* (radians a second, about 115 degrees) */
                        const float turn = remainderf(atan2f(-dx, -dz) - base_yaw, 6.283185307f) * fminf(1, dt * 6);
                        base_yaw += fmaxf(-kVrLockTurn * dt, fminf(kVrLockTurn * dt, turn));
                    }
                }
                if ((target == 1) != locked) {
                    locked = target == 1;
                    hos_log("vr: lock-on target %s", locked ? "acquired: the view turns to it" : "released: the view stays");
                }
            }
            base_yaw = remainderf(base_yaw, 6.283185307f);
            /* (Comfort Aids: the turn the view made without the head, for Vignette while turning; none at a fresh heading) */
            const int fresh = !base_at || (gap && (!realign || !related));
            oot_vr_comfort_frame(c, now, fresh ? 0 : remainderf(base_yaw - oot_vr_base_yaw, 6.283185307f));
            oot_vr_base_yaw = base_yaw;
            base_at = now;
            const float flat = hypotf(back[0], back[2]);
            back[0] = sinf(base_yaw) * flat, back[2] = cosf(base_yaw) * flat;
        }
        oot_vr_turn_at = now;
    }
    {   /* (the untargeted guard's facing: published from the view's heading and Link's torso; the view itself is not changed) */
        float guard_back[3] = {back[0], back[1], back[2]};
        oot_vr_guard_camera(c, &h, guarding, guard_back);
    }
    const float world_up[3] = {0, 1, 0};
    const float *u = cup;
    /* Third person keeps the game's downward orbit pitch so Link stays in frame. First person may level its body heading. */
    if (h.mode == 1 && h.level) {
        const float flat = sqrtf(back[0] * back[0] + back[2] * back[2]);
        if (flat > 1e-3f) back[0] /= flat, back[1] = 0, back[2] /= flat, u = world_up;
    }
    float right[3] = {u[1] * back[2] - u[2] * back[1], u[2] * back[0] - u[0] * back[2], u[0] * back[1] - u[1] * back[0]};
    const float lr = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    if (!(lr > 1e-6f)) return 0;
    for (int k = 0; k < 3; k++) right[k] /= lr;
    const float up[3] = {back[1] * right[2] - back[2] * right[1], back[2] * right[0] - back[0] * right[2],
                         back[0] * right[1] - back[1] * right[0]};
    const float x = h.q[0], y = h.q[1], z = h.q[2], w = h.q[3];
    float eye[3] = {pos[0], pos[1], pos[2]}, body_root[3] = {};
    float crawl = 0, lowered = 0;   /* (how far into a crawl Link is, and how far the eye came down for it: crawl_host.c) */
    int body_child = 1, body_ok = 0;
    if (h.mode == 1) {
        body_ok = oot_vr_player_root(c, body_root, &body_child);
        if (!oot_vr_player_eye(c, h.height_cm, h.child_height_cm, eye, &body_child)) {
            static int64_t last_missing;
            const int64_t now = hos_now_ns();
            if (now - last_missing > 5000000000LL)
                hos_log("vr: first-person waiting for Link's position"), last_missing = now;
        } else if (body_ok) {   /* (crawling: the eye comes down into the tunnel, vr/camera/crawl_host.c) */
            lowered = oot_vr_crawl_drop(c, eye[1] - body_root[1], &crawl);
            eye[1] -= lowered;
        }
        for (int k = 0; k < 3; k++) eye[k] += back[k] * h.body_depth_cm * 0.01f;
        /* (Link's spot in a cinematic: where he stood when it began, without the VR body; the event's own Link model is the
           one in the shots, and the real Link may be warped away: vr/camera/events_host.c) */
        if (oot_vr_event_anchor(eye)) body_ok = 0, crawl = lowered = 0;
    }
    for (int k = 0; k < 3; k++) eye[k] += (right[k] * h.p[0] + up[k] * h.p[1] + back[k] * h.p[2]) * h.lean;
    float axis[3][3], m[12];
    oot_vr_view_matrix(right, up, back, h.q, eye, axis, m);
    for (int i = 0; i < 12; i++) {
        uint32_t bits;
        memcpy(&bits, &m[i], sizeof bits);
        recomp_store32(c, view + 8 + 4 * i, bits);
    }
    /* The engine's own perspective update consumes these next frame. Updating its FOV and aspect together keeps CPU culling,
       shadows and the GPU projection consistent; writing only the finished matrix made area loading crash. */
    if (isfinite(h.tan_half_x) && isfinite(h.tan_half_y) && h.tan_half_x > 0.2f && h.tan_half_y > 0.2f) {
        hos_vr_fov_y = 2.0f * atanf(h.tan_half_y);
        hos_vr_aspect = h.tan_half_x / h.tan_half_y;
    } else hos_vr_fov_y = hos_vr_aspect = 0;
    /* The game derives movement from the view matrix, which already includes head yaw. Counter-rotate when movement should
       stay with the game camera: always in third person, and for first-person Camera mode. */
    if (h.mode == 0 || !h.move_head) {
        const float yaw = atan2f(2 * (w * y + x * z), 1 - 2 * (y * y + z * z));
        uint32_t bits;
        memcpy(&bits, &yaw, sizeof bits);
        __atomic_store_n(&oot_vr_move_yaw_bits, bits, __ATOMIC_RELAXED);
        __atomic_store_n(&oot_vr_move_seen, hos_now_ns(), __ATOMIC_RELEASE);
    } else {
        __atomic_store_n(&oot_vr_move_seen, 0, __ATOMIC_RELEASE);
    }
    /* Hand-line aiming is visual until the projectile launch is hooked. Do not steer the gameplay camera from the hands. */
    for (int k = 0; k < 3; k++) hos_vr_cull_eye[k] = eye[k];
    __atomic_store_n(&hos_vr_cull_first_person, h.mode == 1 && body_ok, __ATOMIC_RELEASE);   /* (hos_vr_cull_snapshot) */
    oot_vr_view_seen(h.mode == 1 && body_ok, h.mode == 1 && !body_ok);
    rx_vr_drawn(h.seq, m);
    if (h.mode == 1 && body_ok) oot_vr_boom_note_view(eye, axis[2]);   /* (the Boomerang's eyes' line: vr/items/boomerang) */
    rx_vr_crawl(h.seq, crawl, lowered);   /* (before the body it goes with: the renderer pairs them by h.seq) */
    rx_vr_body(h.seq, h.mode == 1 && body_ok, body_child, body_root, right, back);
    /* (2: the bow that is out is the slingshot, drawn and aimed as one: vr/items/slingshot) */
    rx_vr_bow_active(h.mode == 1 && body_ok && __atomic_load_n(&oot_vr_bow_out_seen, __ATOMIC_ACQUIRE) != 0 ?
                     (hos_vr_selected_is_slingshot ? 2 : 1) : 0);
    static int last_mode = -1;
    if (last_mode != h.mode) hos_log("vr: %s camera", h.mode ? "first-person" : "third-person"), last_mode = h.mode;
    return 1;
}
