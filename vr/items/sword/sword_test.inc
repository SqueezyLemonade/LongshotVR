/* Hookshot VR: a headless research test of the sword's real hits (RX_VR_SWORD_TEST), and what sits on Link.
   Does a hit land where the mod places the sword actor, or does the game put the actor back on Link's hand before its attack
   sensor is tested? With no headset (a headless run) there is no VR hand, so the test makes the blade itself:
   - RX_VR_SWORD_TEST=1: while the game has Link's sword out, every update of the sword actor places it (vr_bomb_place, as
     hos_vr_sword_actor_update does) on a blade swept up and down through the nearest enemy, from beside it, where Link's own
     slash does not reach when the enemy is behind him (the layout puts it there). The input script presses Y (the attack).
   - RX_VR_SWORD_TEST=2: the control. The same enemies watched, the same Y presses, the sword never placed.
   - RX_VR_SWORD_TEST=3: as 1, and placed again in Link's own update (in case the game binds the sword back to his hand
     between the sword's update and its sensor test).
   - RX_VR_SWORD_TEST=4 (VR tab Sword hits: Blade, blade_hits.inc; no attack button): the sword drawn by the game's own draw
     (hos_vr_sword_draw), then a scripted blade swung level through the nearest enemy's stalk (kVrSwordTestStalk above its
     origin) at kVrSwordTestFast, once every kVrSwordTestEvery, back and forth, kVrSwordTestStrokes times, at rest between,
     through the same swing and contact checks as a VR hand's (vr_blade_weapon_update). =5: the same at the head's height
     (kVrSwordTestHead). =6: the control, the stalk's path at kVrSwordTestSlow (a slow wave: no stroke, no hit).
   RX_VR_SWORD_TEST=7 (New re-hit, blade_hits.inc vr_rehit_step): a pattern of the blade beside the nearest target,
     RX_VR_SWORD_PATTERN = waggle (the hand fixed, 90 degree sweeps at 4 m/s at the tip, one every 0.5 s, 6), slide (60 cm
     across, no turn, 4 m/s, one every 0.5 s, 6), long (one 2 m slide at 3 m/s), stab (30 cm in and out along the blade at
     4 m/s, one every 0.5 s, 4), fast (60 cm slides back to back for 1.2 s) or wide (1.8 m slides back to back at 4 m/s for
     3.6 s: out of a target's own box at each end, the leave-the-box route; with RX_VR_SWORD_TEST_RADIUS=0). RX_VR_SWORD_TEST_RADIUS (m, 1.5 by default)
     makes that target's capsule this wide, so the leave-the-box re-arm never applies; RX_VR_SWORD_TEST_EVERY=<n> checks the
     blade at every nth of the weapon's updates only (a lower rate; the last pose placed between). Its hits are counted in
     the log ("vr: sword test: hit N on the test's target"). New re-hit and its rows are the options file's.
   RX_VR_SWORD_TEST_HELD=1 (4-7): the strokes begin once a VR hand holds the sword (at each take), not when a target is first
   seen. The enemies (actors named Enemy_*, or RX_VR_SWORD_TEST_TARGET's prefix: Obj_AttentionRock, Kokiri Forest's dummy) are watched in their own updates: where each is, and when one stops updating (killed, or
   gone), logged as "vr: sword test: <name> gone". Every kVrSwordTestLogNs: Link's action state, whether the sword is out, the
   nearest enemy, where the blade was put and where the actor was found at its next update.
   Also logged once (any test): Link's EquipmentUser slots by name, and each actor that sits on Link
   (within kVrBesideNear of him), by name: where the worn Goron Bracelet is to be found.
   A piece of vr/items/sword/sword_host.c (its helpers). Not compiled on its own. */
#define kVrSwordTestLogNs 250000000LL
#define kVrSwordTestGoneNs 1000000000LL   /* (an enemy not updated this long: gone) */
#define kVrSwordTestEnemies 8
#define kVrSwordTestStalk 0.35f       /* (m above the enemy's origin) */
#define kVrSwordTestHead 0.9f
#define kVrSwordTestFast 5.0f         /* (m/s) */
#define kVrSwordTestSlow 0.6f
#define kVrSwordTestSpan 1.4f         /* (m: the grip's path, across the line from Link to the enemy) */
#define kVrSwordTestEvery 4000000000LL
#define kVrSwordTestStrokes 3
typedef struct { uint64_t actor; int64_t seen; float at[3]; char name[48]; } VrSwordTestEnemy;
static VrSwordTestEnemy vr_sword_test_enemies[kVrSwordTestEnemies];
static SRWLOCK vr_sword_test_lock = SRWLOCK_INIT;

static int vr_sword_test(void) {
    static int t = -1;
    if (t < 0) {
        t = vr_research_int("RX_VR_SWORD_TEST", 0);
        if (t) hos_log("vr: sword test %d: %s", t, t == 1 ? "the sword actor swept through the nearest enemy" :
                       t == 3 ? "swept through the nearest enemy, placed in Link's update too" :
                       t == 4 ? "Sword hits Blade: a fast stroke through the nearest enemy's stalk, no attack button" :
                       t == 5 ? "Sword hits Blade: a fast stroke through the nearest enemy's head, no attack button" :
                       t == 6 ? "Sword hits Blade, the control: a slow wave along the stalk's path" :
                       t == 7 ? "New re-hit: a pattern of the blade beside the nearest target" : "the control: never placed");
    }
    return t;
}

/* Link's sword actor (EquipmentUser slot 0: the Kokiri Sword, headless 18 Nov) and whether the game has it out (its Equipment
   component enabled, state 1, as vr/items/gear/equipment_host.c reads it); the slots' names logged once */
static uint64_t vr_sword_test_sword(Ctx *c, int *out) {
    *out = 0;
    const uint64_t player = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    if (!oot_vr_equipment_ptr(player, 0x278)) return 0;
    const uint64_t components = recomp_load64(c, player + 0x270);
    const uint64_t user = oot_vr_equipment_ptr(components, 0x208) ? recomp_load64(c, components + 0x200) : 0;
    if (!oot_vr_equipment_ptr(user, 0x20 + 0x18 * 8)) return 0;
    static int listed;
    uint64_t sword = 0;
    for (int slot = 0; slot < 8; slot++) {
        const uint64_t handle = user + 0x20 + 0x18 * (uint64_t)slot;
        const uint32_t generation = recomp_load32(c, handle + 0x10);
        const uint64_t entry = recomp_load64(c, handle + 8);
        if (generation == UINT32_MAX || !oot_vr_equipment_ptr(entry, 0x50) || recomp_load32(c, entry + 0x48) != generation) continue;
        const uint64_t actor = recomp_load64(c, entry + 0x40);
        if (!oot_vr_equipment_ptr(actor, 0x278)) continue;
        char name[64];
        oot_vr_equipment_name(c, actor, 0x260, name);
        if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
        if (!listed) hos_log("vr: sword test: Link's EquipmentUser slot %d: %s %#llx", slot, name[0] ? name : "?", (unsigned long long)actor);
        if (sword || strncmp(name, "Weapon_Sword_", 13)) continue;
        sword = actor;
        const uint64_t parts = recomp_load64(c, actor + 0x270);
        const uint64_t equipment = oot_vr_equipment_ptr(parts, 0x1e0) ? recomp_load64(c, parts + 0x1d8) : 0;
        *out = oot_vr_equipment_ptr(equipment, 0xa0) && (recomp_load8(c, equipment + 0x98) & 1) && recomp_load32(c, equipment + 0x9c) == 1;
    }
    listed = 1;
    return sword;
}

/* (every actor's update) an enemy noted: where it is, when last seen */
static void vr_sword_test_note(Ctx *c, uint64_t actor) {
    char name[64];
    oot_vr_equipment_name(c, actor, 0x260, name);
    if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
    static char want[48];   /* (RX_VR_SWORD_TEST_TARGET: the targets' name prefix, Enemy_ by default; e.g. Obj_AttentionRock) */
    if (!want[0]) {
        const char *e = vr_research_getenv("RX_VR_SWORD_TEST_TARGET");
        snprintf(want, sizeof want, "%s", e && e[0] ? e : "Enemy_");
    }
    if (strncmp(name, want, strlen(want)) || !hos_guest_range(actor + 796, 12)) return;
    AcquireSRWLockExclusive(&vr_sword_test_lock);
    VrSwordTestEnemy *e = NULL;
    for (int i = 0; i < kVrSwordTestEnemies && !e; i++) if (vr_sword_test_enemies[i].actor == actor) e = &vr_sword_test_enemies[i];
    for (int i = 0; i < kVrSwordTestEnemies && !e; i++)
        if (!vr_sword_test_enemies[i].actor) {
            e = &vr_sword_test_enemies[i], e->actor = actor;
            snprintf(e->name, sizeof e->name, "%s", name);
            hos_log("vr: sword test: enemy %s %#llx seen", name, (unsigned long long)actor);
        }
    if (e) {
        e->seen = hos_now_ns();
        for (int k = 0; k < 3; k++) e->at[k] = vr_bomb_f(c, actor + 796 + 4 * k);
    }
    ReleaseSRWLockExclusive(&vr_sword_test_lock);
}

/* (Link's update) the enemies not seen lately logged as gone; the nearest one still here (its position, the distance; its
   actor in vr_sword_test_near) */
static volatile uint64_t vr_sword_test_near;
static int vr_sword_test_nearest(float at[3], float *dist, char name[48]) {
    const int64_t now = hos_now_ns();
    int found = 0;
    *dist = 1e9f;
    AcquireSRWLockExclusive(&vr_sword_test_lock);
    for (int i = 0; i < kVrSwordTestEnemies; i++) {
        VrSwordTestEnemy *e = &vr_sword_test_enemies[i];
        if (!e->actor) continue;
        if (now - e->seen > kVrSwordTestGoneNs) {
            hos_log("vr: sword test: %s %#llx gone (not updated for %d ms; last at %.2f %.2f %.2f)", e->name,
                    (unsigned long long)e->actor, (int)((now - e->seen) / 1000000), e->at[0], e->at[1], e->at[2]);
            memset(e, 0, sizeof *e);
            continue;
        }
        float d[3];
        for (int k = 0; k < 3; k++) d[k] = e->at[k] - vr_link_pos[k];
        const float n = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (n < *dist) *dist = n, memcpy(at, e->at, 3 * sizeof *at), snprintf(name, 48, "%s", e->name), found = 1,
                       vr_sword_test_near = e->actor;
    }
    ReleaseSRWLockExclusive(&vr_sword_test_lock);
    return found;
}

/* the test's blade through an enemy at e: from kSide beside it (across the line from Link), pointing through it level, its
   height swept from 0.2 to 1.2 m above the enemy's origin twice a second */
static void vr_sword_test_blade(const float e[3], int64_t now, float origin[3], float rot[9]) {
    const float kSide = 0.5f;
    float s[3] = {-(e[2] - vr_link_pos[2]), 0, e[0] - vr_link_pos[0]};   /* (level, across Link -> enemy) */
    const float n = sqrtf(s[0] * s[0] + s[2] * s[2]);
    if (n < 1e-3f) s[0] = 1, s[2] = 0; else s[0] /= n, s[2] /= n;
    const float h = 0.7f + 0.5f * sinf((float)(now % 1000000000LL) * 1e-9f * 6.283185f * 2);
    const float x[3] = {0, 1, 0}, z[3] = {-s[0], 0, -s[2]};
    const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    for (int k = 0; k < 3; k++) {
        origin[k] = e[k] + s[k] * kSide + x[k] * h;
        rot[3 * k + 0] = x[k], rot[3 * k + 1] = y[k], rot[3 * k + 2] = z[k];
    }
}

/* (tests 4-6) the scripted blade at this moment: level, pointing through the enemy at e from kSide on Link's side, its grip
   moved across, back and forth: at rest, then one stroke every kVrSwordTestEvery (at most kVrSwordTestStrokes), at rest
   again. Returns the stroke under way (1..), 0 at rest */
static int vr_sword_test_stroke(const float e[3], int64_t t, int test, float origin[3], float rot[9]) {
    const float kSide = 0.45f, speed = test == 6 ? kVrSwordTestSlow : kVrSwordTestFast;
    const float h = test == 5 ? kVrSwordTestHead : kVrSwordTestStalk;
    float n[3] = {e[0] - vr_link_pos[0], 0, e[2] - vr_link_pos[2]};   /* (level, Link -> enemy) */
    const float len = sqrtf(n[0] * n[0] + n[2] * n[2]);
    if (len < 1e-3f) n[0] = 0, n[2] = 1; else n[0] /= len, n[2] /= len;
    const float s[3] = {-n[2], 0, n[0]};
    const int64_t stroke_ns = (int64_t)(kVrSwordTestSpan / speed * 1e9f);
    int k = (int)(t / kVrSwordTestEvery);   /* (stroke k from t = k * every + 1 s) */
    int64_t into = t - (int64_t)k * kVrSwordTestEvery - 1000000000LL;
    if (k >= kVrSwordTestStrokes) k = kVrSwordTestStrokes - 1, into = stroke_ns;
    float f = into <= 0 ? 0 : into >= stroke_ns ? 1 : (float)into / (float)stroke_ns;   /* (along this stroke) */
    if (into <= 0 && k > 0) f = 1, k--;   /* (at rest before stroke k: where stroke k - 1 ended) */
    const float x = (k % 2 ? 1 - f : f) * kVrSwordTestSpan - kVrSwordTestSpan / 2;
    const float up[3] = {0, 1, 0}, z[3] = {n[0], 0, n[2]};
    const float y[3] = {z[1] * up[2] - z[2] * up[1], z[2] * up[0] - z[0] * up[2], z[0] * up[1] - z[1] * up[0]};
    for (int j = 0; j < 3; j++) {
        origin[j] = e[j] - n[j] * kSide + s[j] * x + up[j] * h;
        rot[3 * j + 0] = up[j], rot[3 * j + 1] = y[j], rot[3 * j + 2] = z[j];
    }
    return into > 0 && into < stroke_ns ? k + 1 : 0;
}

/* (test 7) the pattern's blade at t ns from its start, beside the target at e (as test 4's: the grip kVrSwordTestSide
   before it, across the line from Link, kVrSwordTestStalk up, the blade pointing at it): 1 while it runs, 0 after (held at
   its last pose). The tip speeds are the Kokiri Sword's (its tip 0.53 m from the grip) */
#define kVrSwordTestSide 0.45f
static const char *const kVrSwordTestPatterns[] = {"waggle", "slide", "long", "stab", "fast", "wide"};
/* (RX_VR_SWORD_PATTERN: one name, or several with commas, the next at each take: take counts from 1) */
static int vr_sword_test_which(int take) {
    static char list[128];
    static int read;
    if (!read) {
        read = 1;
        const char *p = vr_research_getenv("RX_VR_SWORD_PATTERN");
        snprintf(list, sizeof list, "%s", p && p[0] ? p : "waggle");
    }
    int count = 1;
    for (const char *q = list; *q; q++) count += *q == ',';
    int k = (take - 1) % count;
    const char *q = list;
    while (k-- > 0) q = strchr(q, ',') + 1;
    for (int i = 0; i < 6; i++) {
        const size_t n = strlen(kVrSwordTestPatterns[i]);
        if (!strncmp(q, kVrSwordTestPatterns[i], n) && (q[n] == ',' || !q[n])) return i;
    }
    return 0;
}
static int vr_sword_test_pattern(const float e[3], int64_t t, int which, float origin[3], float rot[9]) {
    float n[3] = {e[0] - vr_link_pos[0], 0, e[2] - vr_link_pos[2]};
    const float len = sqrtf(n[0] * n[0] + n[2] * n[2]);
    if (len < 1e-3f) n[0] = 0, n[2] = 1; else n[0] /= len, n[2] /= len;
    const float side[3] = {-n[2], 0, n[0]}, up[3] = {0, 1, 0};
    const double s = (double)t * 1e-9 - 1.0;   /* (a second at rest first) */
    double across = 0, ahead = 0, turn = 0;   /* (m across, m toward the target, radians about up) */
    int running = s < 0;
    if (which == 0) {   /* (waggle: +-45 degrees, each sweep 0.785 rad * 0.53 m / 4 m/s) */
        const double sweep = 1.5708 * 0.53 / 4.0;
        int k = s < 0 ? 0 : (int)(s / 0.5);
        double f = s < 0 ? 0 : (s - k * 0.5) / sweep;
        if (k >= 6) k = 5, f = 1;
        else running = 1;
        f = f > 1 ? 1 : f;
        turn = (k % 2 ? 0.7854 - 1.5708 * f : -0.7854 + 1.5708 * f);
    } else if (which == 1 || which == 4 || which == 5) {   /* (slides: 0.6 m at 4 m/s, every 0.5 s, 6; fast: back to back for
                                                        1.2 s; wide: 1.8 m back to back at 4 m/s for 3.6 s, out of a pot's
                                                        own box at each end: the leave-the-box route) */
        const double span = which == 5 ? 1.8 : 0.6, each = span / 4.0, period = which == 1 ? 0.5 : each;
        const int count = which == 1 ? 6 : which == 4 ? (int)(1.2 / each) : (int)(3.6 / each + 0.5);
        int k = s < 0 ? 0 : (int)(s / period);
        double f = s < 0 ? 0 : (s - k * period) / each;
        if (k >= count) k = count - 1, f = 1;
        else running = 1;
        f = f > 1 ? 1 : f;
        across = (k % 2 ? span / 2 - span * f : -span / 2 + span * f);
    } else if (which == 2) {   /* (long: one 2 m slide at 3 m/s) */
        double f = s < 0 ? 0 : s / (2.0 / 3.0);
        if (f < 1) running = 1;
        f = f > 1 ? 1 : f;
        across = -1.0 + 2.0 * f;
    } else {   /* (stab: 0.3 m in at 4 m/s, out again, every 0.5 s, 4; withdrawn between) */
        const double each = 0.3 / 4.0;
        int k = s < 0 ? 0 : (int)(s / 0.5);
        double u = s < 0 ? 1e9 : s - k * 0.5;
        if (k >= 4) u = 1e9;
        else running = 1;
        ahead = u < each ? 0.3 * u / each : u < 2 * each ? 0.3 - 0.3 * (u - each) / each : 0;
        ahead -= 0.3;
    }
    const float c = (float)cos(turn), sn = (float)sin(turn);
    const float z[3] = {n[0] * c + side[0] * sn, 0, n[2] * c + side[2] * sn};
    const float y[3] = {z[1] * up[2] - z[2] * up[1], z[2] * up[0] - z[0] * up[2], z[0] * up[1] - z[1] * up[0]};
    for (int j = 0; j < 3; j++) {
        origin[j] = e[j] - n[j] * kVrSwordTestSide + side[j] * (float)across + n[j] * (float)ahead + up[j] * kVrSwordTestStalk;
        rot[3 * j + 0] = up[j], rot[3 * j + 1] = y[j], rot[3 * j + 2] = z[j];
    }
    return running;
}

/* the sword actor placed on the test's blade through the nearest enemy; 0 none placed */
static int vr_sword_test_place(Ctx *c, uint64_t sword, int64_t now, float origin[3]) {
    float at[3], dist, rot[9];
    char name[48];
    if (!vr_sword_test_nearest(at, &dist, name)) return 0;
    vr_sword_test_blade(at, now, origin, rot);
    vr_bomb_place(c, sword, origin, rot);
    return 1;
}

/* (hos_vr_sword_actor_update, every actor's update) the test's part: 1 when it handled this actor */
static int vr_sword_test_update(Ctx *c, uint64_t actor) {
    const int test = vr_sword_test();
    if (!test || !actor) return 0;
    if (actor == __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED)) {
        static int64_t logged;
        const int64_t now = hos_now_ns();
        int out;
        const uint64_t sword = vr_sword_test_sword(c, &out);
        float placed[3];
        if (test == 3 && out && sword) vr_sword_test_place(c, sword, now, placed);
        if (test >= 4 && sword && !out) {   /* (the game's own draw, no attack button: as a VR take asks it) */
            static int64_t drew_at;
            static int draws;
            if (draws < 8 && now - drew_at > 1000000000LL) draws++, drew_at = now, hos_vr_sword_draw();
        }
        if (now - logged < kVrSwordTestLogNs) return 0;
        logged = now;
        float at[3], dist;
        char name[48] = "none";
        const int enemy = vr_sword_test_nearest(at, &dist, name);
        const uint64_t object = __atomic_load_n(&oot_vr_player_object, __ATOMIC_RELAXED);
        /* (the game's guard query bit, as vr/items/shield/guard_host.c reads it: Link's guard component +0x34 bit 8) */
        const uint64_t table = oot_vr_guard_ptr(c, actor + 0x270), guard = table ? oot_vr_guard_ptr(c, table + 0x248) : 0;
        const int guarding = guard && hos_guest_range(guard, 0x36) ? (recomp_load16(c, guard + 0x34) & 0x100) != 0 : -1;
        hos_log("vr: sword test: Link at %.2f %.2f %.2f, action %#x, sword %s, guarding %d, locked on %d; nearest enemy %s%s",
                vr_link_pos[0], vr_link_pos[1], vr_link_pos[2], object ? recomp_load32(c, object + 0x1f60) : 0,
                out ? "out" : "away", guarding, oot_vr_lock_point(c, actor, NULL), name, enemy ? "" : " (none)");
        if (enemy) hos_log("vr: sword test:   %s at %.2f %.2f %.2f, %.2f m from Link", name, at[0], at[1], at[2], dist);
        return 0;
    }
    vr_sword_test_note(c, actor);
    int out;
    if (actor != vr_sword_test_sword(c, &out)) return 0;
    static float set_at[3];
    static int have_set;
    static int64_t logged;
    const int64_t now = hos_now_ns();
    if (have_set && now - logged > kVrSwordTestLogNs) {
        logged = now;
        float p[3];
        for (int k = 0; k < 3; k++) p[k] = vr_bomb_f(c, actor + 796 + 4 * k);
        hos_log("vr: sword test: blade placed at %.2f %.2f %.2f, the sword actor found at %.2f %.2f %.2f next update", set_at[0],
                set_at[1], set_at[2], p[0], p[1], p[2]);
    }
    float origin[3];
    if (test >= 4) {   /* (the scripted stroke, through the checks a VR hand's blade goes through) */
        static int64_t out_at;
        static int stroke_was;
        float at[3], dist, rot[9];
        char name[48];
        if (!vr_sword_test_nearest(at, &dist, name)) { have_set = 0, out_at = 0; return 1; }   /* (drawn or not, as a VR hand's) */
        /* (RX_VR_SWORD_TEST_HELD=1: the strokes begin once a VR hand holds the sword, again at each take: a run walks Link
           to the target first, then takes it) */
        static int held_only = -1;
        if (held_only < 0) held_only = vr_research_int("RX_VR_SWORD_TEST_HELD", 0);
        if (held_only && hos_vr_sword_holder() < 0) { have_set = 0, out_at = 0; return 1; }
        if (!out_at) out_at = now;
        if (test == 7) {   /* (New re-hit's patterns: the target made wide; the blade checked every nth update) */
            static int every = -1, n;
            static float held_o[3], held_r[9];
            static int have_held, done;
            if (every < 0) {
                every = vr_research_int("RX_VR_SWORD_TEST_EVERY", 1);
                if (every < 1) every = 1;
                const char *r = vr_research_getenv("RX_VR_SWORD_TEST_RADIUS");
                vr_rehit_test_radius = r && r[0] ? (float)atof(r) : 1.5f;
                hos_log("vr: sword test 7: the target's capsule %.2f m wide, the blade checked every %d update(s); New re-hit %s, "
                        "Hit point %d, Reset %d cm, Register %d cm, Hit timer %d0 ms", vr_rehit_test_radius, every,
                        rx_option(1090, 1) ? "on" : "off", rx_option(1091, 2), rx_option(1092, 40), rx_option(1093, 10),
                        rx_option(1094, kVrRehitWait));
            }
            static int take, which;
            static int64_t began;
            if (began != out_at) {   /* (a new take: the next pattern) */
                began = out_at, done = 0, which = vr_sword_test_which(++take);
                hos_log("vr: sword test 7: take %d, pattern %s, through %s (%.2f m from Link)", take, kVrSwordTestPatterns[which],
                        name, dist);
            }
            vr_rehit_test_actor = vr_sword_test_near;
            const int running = vr_sword_test_pattern(at, now - out_at, which, origin, rot);
            if (!running && !done) done = 1, hos_log("vr: sword test 7: take %d, the pattern %s is over", take, kVrSwordTestPatterns[which]);
            if (n++ % every == 0 || !have_held) {
                vr_blade_weapon_update(c, actor, -1, origin, rot);
                memcpy(held_o, origin, sizeof held_o), memcpy(held_r, rot, sizeof held_r), have_held = 1;
            } else memcpy(origin, held_o, sizeof held_o), memcpy(rot, held_r, sizeof held_r);
            vr_bomb_place(c, actor, origin, rot);
            memcpy(set_at, origin, sizeof set_at), have_set = 1;
            return 1;
        }
        const int stroke = vr_sword_test_stroke(at, now - out_at, test, origin, rot);
        if (stroke && stroke != stroke_was)
            hos_log("vr: sword test: stroke %d of %d through %s at %.1f m/s, %.2f m above its origin", stroke, kVrSwordTestStrokes,
                    name, test == 6 ? kVrSwordTestSlow : kVrSwordTestFast, test == 5 ? kVrSwordTestHead : kVrSwordTestStalk);
        stroke_was = stroke;
        vr_blade_weapon_update(c, actor, -1, origin, rot);   /* (-1: the stroke from the world blade, as scripted) */
        vr_bomb_place(c, actor, origin, rot);
        memcpy(set_at, origin, sizeof set_at), have_set = 1;
        return 1;
    }
    if (test == 2 || !out || !vr_sword_test_place(c, actor, now, origin)) { have_set = 0; return 1; }
    memcpy(set_at, origin, sizeof set_at), have_set = 1;
    return 1;
}

/* (any test) an actor that sits on Link, by name, once each (bounded) */
static void vr_on_link_trace(Ctx *c, uint64_t actor, float dist) {
    static int on = -1;
    if (on < 0) on = vr_sword_test() != 0;
    static uint64_t told[24];
    static unsigned n;
    if (!on || n >= 24) return;
    for (unsigned i = 0; i < n; i++) if (told[i] == actor) return;
    char name[64];
    oot_vr_equipment_name(c, actor, 0x260, name);
    if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
    told[n++] = actor;
    hos_log("vr: on Link (%.2f m): %s %#llx", dist, name[0] ? name : "?", (unsigned long long)actor);
}
