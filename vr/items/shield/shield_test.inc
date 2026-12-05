/* Hookshot VR: the headless probe of the guard's levers (RX_VR_SHIELD_TEST=1, research builds only).
   Which memory write gives Link a real guard (a hit blocked) while he walks as usual, without ZL? The route script writes a
   mode into the file RX_VR_SHIELD_TEST_FILE (read every kVrShieldTestReadNs) and walks Link to the nearest enemy:
   - 0 nothing written (the control); ZL pressed by the route is the game's own guard;
   - 2 the BSA's word +0x40 held at 1 or more (the guard update's own condition, f_8060da20), in Link's update;
   - 3 the BSA's word +0x24 bit 0x20 (ExecuteBSASetIsRequestedGuard's request), in Link's update;
   - 4 the guard's halfword +0x34 bit 8 (QueryTargetIsGuarding's), in Link's update;
   - 5 as 4, and again at the entry of every SensorHit's calc (just before contacts are tested);
   - 6 the damage test's guard word (vr_shield_guard_state +0x13a0) bit 7, in Link's update;
   - 7 as 6, and its direction +0x1368 set to Link's own forward (0, 0, 1); 8 the same with (1, 0, 0), his side;
   - 9 as 7, and both again at the entry of every SensorHit's calc;
   - 10 the word |= 0xa0 (bits 7 and 5, as the game's own ZL guard sets it) and the direction toward the nearest enemy in
     Link's frame, in his update and at every SensorHit's calc; 11 the same pointing away from it (the control); 12 as 10
     with mode 2's BSA +0x40 too; 13 (the shield's actor put before Link) went with that placement for v1.0.0;
   - 14 (the game's own guard held by the route) and 15 (at rest): Link's EquipmentUser, combat, guard and BSA components
     and the shield actor's first bytes and Equipment component snapshotted twice in each; then the words steady within
     each phase but different between them are logged (what the game's own guard sets);
   - 16 as 12, and the other words the game's own guard changed (mode 14's diff, 26 Nov): EquipmentUser +0x3d0 0x108,
     +0x3f0 4, +0x12a4 1, and the combat component's +0x1c08 the enemy's place;
   - 100 + m: Link put 1.2 m from the nearest enemy, on his side of it, as the mode starts (oot_put_link), then mode m.
   Logged: Link's action, guard bit, BSA words, lock-on bit on every change; once a second his place, speed, life, the
   mode, the nearest enemy (Enemy_*: the route walks to it) and the drawn VR shield's pose against the hands; and every hit
   that lowers his life (host/oot_damage.c), with the state at that moment.
   A piece of vr/items/shield/shield_host.c. Not compiled on its own. */
#define kVrShieldTestReadNs 200000000LL
#define kVrShieldTestEnemies 256
static int vr_shield_test(void) {
    static int t = -1;
    if (t < 0) {
        t = vr_research_int("RX_VR_SHIELD_TEST", 0);
        if (t) hos_log("vr: shield test %d: the guard's levers (mode from RX_VR_SHIELD_TEST_FILE)", t);
    }
    return t;
}
static volatile int vr_shield_test_mode_now;
static volatile unsigned vr_shield_test_epoch;   /* (each mode change: the bounded logs below start again) */
static int vr_shield_test_mode(void) {
    static int64_t read_at;
    const int64_t now = hos_now_ns();
    if (now - read_at < kVrShieldTestReadNs) return __atomic_load_n(&vr_shield_test_mode_now, __ATOMIC_RELAXED);
    read_at = now;
    const char *path = vr_research_getenv("RX_VR_SHIELD_TEST_FILE");
    int mode = 0;
    FILE *f = path ? fopen(path, "r") : NULL;
    if (f) { if (fscanf(f, "%d", &mode) != 1) mode = 0; fclose(f); }
    const int was = __atomic_exchange_n(&vr_shield_test_mode_now, mode, __ATOMIC_RELAXED);
    if (was != mode) hos_log("vr: shield test: mode %d -> %d", was, mode), __atomic_fetch_add(&vr_shield_test_epoch, 1, __ATOMIC_RELAXED);
    return mode;
}

typedef struct { uint64_t actor; int64_t seen; float at[3]; int enemy; char name[48]; } VrShieldTestActor;
static volatile int64_t vr_shield_test_verdict_at;   /* (the last verdict of Link's: nuts logged 1.5 s after it) */
static VrShieldTestActor vr_shield_test_actors[kVrShieldTestEnemies];
static SRWLOCK vr_shield_test_lock = SRWLOCK_INIT;
static void vr_shield_test_actor(Ctx *c, uint64_t actor) {
    if (!vr_shield_test() || !hos_guest_range(actor + 796, 12)) return;
    const int64_t now = hos_now_ns();
    AcquireSRWLockExclusive(&vr_shield_test_lock);
    VrShieldTestActor *slot = NULL, *oldest = &vr_shield_test_actors[0];
    for (int i = 0; i < kVrShieldTestEnemies; i++) {
        VrShieldTestActor *e = &vr_shield_test_actors[i];
        if (e->actor == actor) { slot = e; break; }
        if ((oldest->enemy && !e->enemy) || (e->enemy == oldest->enemy && e->seen < oldest->seen)) oldest = e;   /* (enemies kept) */
    }
    if (!slot) {
        slot = oldest;
        memset(slot, 0, sizeof *slot);
        slot->actor = actor;
        char name[64];
        oot_vr_equipment_name(c, actor, 0x260, name);
        if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
        snprintf(slot->name, sizeof slot->name, "%s", name);
        const char *want = vr_research_getenv("RX_VR_SHIELD_TEST_ENEMY");   /* (a name prefix: Enemy_ by default) */
        slot->enemy = !strncmp(name, want ? want : "Enemy_", strlen(want ? want : "Enemy_")) && !strstr(name, "Skulltula_Gold") &&
                      !strstr(name, "_Leaf") &&
                      !strstr(name, "_Withered");
        static unsigned told, told_sun;
        if (slot->enemy && told++ < 40) hos_log("vr: shield test: enemy %s %#llx", name, (unsigned long long)actor);
        if ((strstr(name, "Sun") || strstr(name, "Light") || strstr(name, "Mirror")) && told_sun++ < 60)
            hos_log("vr: shield test: lit %s %#llx at %.2f %.2f %.2f", name, (unsigned long long)actor, vr_bomb_f(c, actor + 796),
                    vr_bomb_f(c, actor + 800), vr_bomb_f(c, actor + 804));
    }
    slot->seen = now;
    for (int k = 0; k < 3; k++) slot->at[k] = vr_bomb_f(c, actor + 796 + 4 * k);
    if (strstr(slot->name, "Reflect") || strstr(slot->name, "MirrorShield_") || strstr(slot->name, "BeamosBeam")) {
        static unsigned told_beam, beam_epoch;   /* (a beam, or one the Mirror Shield shot back: where it goes) */
        if (beam_epoch != vr_shield_test_epoch) beam_epoch = vr_shield_test_epoch, told_beam = 0;
        if (told_beam++ < 400)
            hos_log("vr: shield test: BEAM %s %#llx at %.2f %.2f %.2f x %.2f %.2f %.2f y %.2f %.2f %.2f z %.2f %.2f %.2f", slot->name,
                    (unsigned long long)actor, slot->at[0], slot->at[1], slot->at[2],
                    vr_bomb_f(c, actor + 0x328), vr_bomb_f(c, actor + 0x334), vr_bomb_f(c, actor + 0x340),
                    vr_bomb_f(c, actor + 0x32c), vr_bomb_f(c, actor + 0x338), vr_bomb_f(c, actor + 0x344),
                    vr_bomb_f(c, actor + 0x330), vr_bomb_f(c, actor + 0x33c), vr_bomb_f(c, actor + 0x348));
    }
    if (strstr(slot->name, "DekuNut")) {   /* (a Deku nut's flight: toward Link, or back after a block) */
        static unsigned told_nut;
        static int64_t t0;
        if (!t0) t0 = now;
        if (now - __atomic_load_n(&vr_shield_test_verdict_at, __ATOMIC_RELAXED) < 1500000000LL && told_nut++ < 1500)
            hos_log("vr: shield test: NUT %#llx t %lld at %.2f %.2f %.2f", (unsigned long long)actor, (long long)((now - t0) / 1000000),
                    slot->at[0], slot->at[1], slot->at[2]);
    }
    ReleaseSRWLockExclusive(&vr_shield_test_lock);
}

static volatile uint64_t vr_shield_test_guard;   /* (Link's guard component, for mode 5's SensorHit write) */
static volatile uint64_t vr_shield_test_gs;   /* (the damage test's guard state, vr_shield_guard_state) */
static VrShieldLink vr_shield_test_state;
static float vr_shield_test_pos[3], vr_shield_test_speed;
static uint32_t vr_shield_test_set40;   /* (mode 2: the BSA +0x40 we raised from 0, to put back) */

static float vr_shield_test_link_at[3], vr_shield_test_world_aim[3];   /* (Link, and toward the enemy, world) */
static float vr_shield_test_aim[3] = {0, 0, 1};   /* (modes 10, 11: toward the nearest enemy, Link's frame) */
static void vr_shield_test_snap(Ctx *c, uint64_t actor, const VrShieldLink *s, int mode, int64_t since);
static void vr_shield_test_write_gs(Ctx *c, uint64_t gs, int mode) {
    recomp_store64(c, gs + 0x13a0, recomp_load64(c, gs + 0x13a0) | (mode >= 10 ? 0xa0 : 0x80));
    if (mode == 6) return;
    float d[3] = {mode == 8 ? 1.0f : 0.0f, 0.0f, mode == 8 ? 0.0f : 1.0f};
    if (mode >= 10) for (int k = 0; k < 3; k++) d[k] = vr_shield_test_aim[k] * (mode == 11 ? -1.0f : 1.0f);
    for (int k = 0; k < 3; k++) { uint32_t u; memcpy(&u, &d[k], 4); recomp_store32(c, gs + 0x1368 + 4 * k, u); }
}
static void vr_shield_test_items(Ctx *c);
static void vr_shield_test_link(Ctx *c, uint64_t actor) {
    if (!vr_shield_test()) return;
    vr_shield_test_items(c);
    const int64_t now = hos_now_ns();
    int mode = vr_shield_test_mode();
    VrShieldLink s;
    if (!vr_shield_link(c, actor, &s)) return;
    static int put_done, put_mode = -1;
    if (mode != put_mode) put_done = 0, put_mode = mode;
    if (mode >= 100) {
        if (!put_done) {
            put_done = 1;
            float p[3], best = 1e9f, at[3] = {0, 0, 0};
            for (int k = 0; k < 3; k++) p[k] = vr_bomb_f(c, actor + 796 + 4 * k);
            AcquireSRWLockShared(&vr_shield_test_lock);
            for (int i = 0; i < kVrShieldTestEnemies; i++) {
                const VrShieldTestActor *e = &vr_shield_test_actors[i];
                if (!e->enemy || now - e->seen > 30000000000LL) continue;
                const float d = hypotf(e->at[0] - p[0], e->at[2] - p[2]);
                if (d < best) best = d, memcpy(at, e->at, sizeof at);
            }
            ReleaseSRWLockShared(&vr_shield_test_lock);
            if (best < 1e8f && best > 0.01f) {
                static float put_m = -1;   /* (RX_VR_SHIELD_TEST_PUT: how far, m; 1.2) */
                if (put_m < 0) { const char *e = vr_research_getenv("RX_VR_SHIELD_TEST_PUT"); put_m = e ? (float)atof(e) : 1.2f; }
                const float to[3] = {at[0] + (p[0] - at[0]) / best * put_m, at[1] + 0.05f, at[2] + (p[2] - at[2]) / best * put_m};
                const int ok = oot_put_link(c, recomp_load64(c, actor + 0x270), to);
                hos_log("vr: shield test: Link put at %.2f %.2f %.2f, from the enemy at %.2f %.2f %.2f (%s)", to[0], to[1],
                        to[2], at[0], at[1], at[2], ok ? "done" : "refused");
            }
        }
        mode -= 100;
    }
    /* what the game left since our last update: did the last write hold? */
    const VrShieldLink *o = &vr_shield_test_state;
    static unsigned told;
    if ((s.action != o->action || s.guarding != o->guarding || (s.bsa24 & 0x20) != (o->bsa24 & 0x20) || s.bsa40 != o->bsa40 ||
         s.lock != o->lock) && told++ < 600)
        hos_log("vr: shield test: action %#x guard %d bsa24 %#x bsa40 %u lock %u (mode %d)", s.action, s.guarding, s.bsa24,
                s.bsa40, s.lock, mode);
    vr_shield_test_state = s;
    {   /* (modes 14, 15: how long this mode has run, for its snapshots) */
        static int snap_mode = -1;
        static int64_t snap_since;
        if (mode != snap_mode) snap_mode = mode, snap_since = now;
        vr_shield_test_snap(c, actor, &s, mode, now - snap_since);
    }
    __atomic_store_n(&vr_shield_test_guard, s.guard, __ATOMIC_RELAXED);
    if (mode == 2 || mode == 12 || mode == 16) {
        if (!s.bsa40) recomp_store32(c, s.bsa + 0x40, 1), vr_shield_test_set40 = 1;
    } else if (vr_shield_test_set40) {
        if (recomp_load32(c, s.bsa + 0x40) == 1) recomp_store32(c, s.bsa + 0x40, 0);
        vr_shield_test_set40 = 0;
    }
    if (mode == 3) recomp_store32(c, s.bsa + 0x24, s.bsa24 | 0x20);
    if (mode == 4 || mode == 5) recomp_store16(c, s.guard + 0x34, recomp_load16(c, s.guard + 0x34) | 0x100);
    const uint64_t gs = vr_shield_guard_state(c, actor);
    __atomic_store_n(&vr_shield_test_gs, gs, __ATOMIC_RELAXED);
    {   /* what the damage test reads, as the game left it */
        static uint64_t was_word = 1, was_gs;
        static uint32_t was_dir[4];
        uint32_t dir[4] = {0, 0, 0, 0};
        const uint64_t word = gs ? recomp_load64(c, gs + 0x13a0) : 0;
        if (gs) for (int k = 0; k < 4; k++) dir[k] = recomp_load32(c, gs + 0x1364 + 4 * k);
        static unsigned told_gs;
        if ((gs != was_gs || ((word ^ was_word) & 0xff) || memcmp(dir, was_dir, sizeof dir)) && told_gs++ < 400) {
            float d[3];
            memcpy(d, dir + 1, sizeof d);
            hos_log("vr: shield test: guard state %#llx (EquipmentUser %#llx) word %#llx kind %u dir %.2f %.2f %.2f "
                    "(action %#x guard %d mode %d)", (unsigned long long)gs,
                    (unsigned long long)oot_vr_guard_ptr(c, oot_vr_guard_ptr(c, actor + 0x270) + 0x200), (unsigned long long)word,
                    dir[0], d[0], d[1], d[2], s.action, s.guarding, mode);
        }
        was_gs = gs, was_word = word;
        memcpy(was_dir, dir, sizeof dir);
    }
    if (mode >= 10) {   /* (the aim: toward the nearest enemy seen lately, flat, in Link's frame) */
        float p[3], best = 1e9f, at[3] = {0, 0, 0};
        for (int k = 0; k < 3; k++) p[k] = vr_bomb_f(c, actor + 796 + 4 * k);
        AcquireSRWLockShared(&vr_shield_test_lock);
        for (int i = 0; i < kVrShieldTestEnemies; i++) {
            const VrShieldTestActor *e = &vr_shield_test_actors[i];
            if (!e->enemy || now - e->seen > 30000000000LL) continue;
            const float d = hypotf(e->at[0] - p[0], e->at[2] - p[2]);
            if (d < best) best = d, memcpy(at, e->at, sizeof at);
        }
        ReleaseSRWLockShared(&vr_shield_test_lock);
        if (best > 0.01f && best < 1e8f) {
            const float w[3] = {(at[0] - p[0]) / best, 0, (at[2] - p[2]) / best};
            memcpy(vr_shield_test_world_aim, w, sizeof w), memcpy(vr_shield_test_link_at, p, sizeof p);
            for (int j = 0; j < 3; j++) {
                vr_shield_test_aim[j] = 0;
                for (int k = 0; k < 3; k++) vr_shield_test_aim[j] += vr_bomb_f(c, actor + 0x328 + 4 * (3 * k + j)) * w[k];
            }
        }
    }
    if (gs && mode == 16) {
        recomp_store32(c, gs + 0x3d0, 0x108), recomp_store32(c, gs + 0x3f0, 4), recomp_store32(c, gs + 0x12a4, 1);
        for (int k = 0; k < 3; k++) {
            float v = vr_shield_test_link_at[k] + vr_shield_test_world_aim[k] * 1.2f;
            uint32_t u; memcpy(&u, &v, 4); recomp_store32(c, s.combat + 0x1c08 + 4 * k, u);
        }
    }
    if (gs && ((mode >= 6 && mode <= 12) || mode == 16)) vr_shield_test_write_gs(c, gs, mode >= 12 ? 10 : mode);

    /* his place and speed */
    static int64_t then, said;
    float p[3];
    for (int k = 0; k < 3; k++) p[k] = vr_bomb_f(c, actor + 796 + 4 * k);
    const float dt = (float)(now - then) * 1e-9f;
    if (then && dt > 0.001f && dt < 0.25f) {
        const float v = hypotf(p[0] - vr_shield_test_pos[0], p[2] - vr_shield_test_pos[2]) / dt;
        vr_shield_test_speed += (v - vr_shield_test_speed) * fminf(1, dt / 0.1f);
    }
    if (!then || dt > 0.001f) memcpy(vr_shield_test_pos, p, sizeof p), then = now;
    if (now - said < 1000000000LL) return;
    said = now;
    int64_t life = -1;
    hos_oot_gamedata_int(0x31ab5580u, &life);
    /* the nearest enemy updated lately */
    VrShieldTestActor near = {0};
    float best = 1e9f;
    AcquireSRWLockShared(&vr_shield_test_lock);
    for (int i = 0; i < kVrShieldTestEnemies; i++) {
        const VrShieldTestActor *e = &vr_shield_test_actors[i];
        if (!e->enemy || now - e->seen > 30000000000LL) continue;
        const float d = sqrtf((e->at[0] - p[0]) * (e->at[0] - p[0]) + (e->at[1] - p[1]) * (e->at[1] - p[1]) +
                              (e->at[2] - p[2]) * (e->at[2] - p[2]));
        if (d < best) best = d, near = *e;
    }
    ReleaseSRWLockShared(&vr_shield_test_lock);
    const float yaw = atan2f(vr_bomb_f(c, actor + 0x328 + 8), vr_bomb_f(c, actor + 0x328 + 32)) * 57.2958f;
    hos_log("vr: shield test: at %.2f %.2f %.2f facing %.0f speed %.2f life %lld mode %d action %#x guard %d lock %u%s%s",
            p[0], p[1], p[2], yaw, vr_shield_test_speed, (long long)life, mode, s.action, s.guarding, s.lock,
            near.actor ? "; nearest " : "", near.actor ? near.name : "");
    if (near.actor)
        hos_log("vr: shield test: enemy at %.2f %.2f %.2f (%.2f m) %s", near.at[0], near.at[1], near.at[2], best, near.name);
    int hand;
    float o3[3], face[3], w[42];
    if (vr_shield_drawn(&hand, o3, face)) {
        const int have = rx_vr_hands_world(w) && w[21 * hand] > .5f;
        hos_log("vr: shield test: drawn shield in the %s hand at %.2f %.2f %.2f face %.2f %.2f %.2f; that hand at %.2f %.2f %.2f",
                hand ? "right" : "left", o3[0], o3[1], o3[2], face[0], face[1], face[2], have ? w[21 * hand + 1] : NAN,
                have ? w[21 * hand + 2] : NAN, have ? w[21 * hand + 3] : NAN);
    }
}

static void vr_shield_test_sensor(Ctx *c) {
    if (!vr_shield_test()) return;
    const int mode = __atomic_load_n(&vr_shield_test_mode_now, __ATOMIC_RELAXED) % 100;
    const uint64_t gs = __atomic_load_n(&vr_shield_test_gs, __ATOMIC_RELAXED);
    if ((mode == 9 || mode == 10 || mode == 11 || mode == 12 || mode == 16) && gs && hos_guest_range(gs, 0x1378)) vr_shield_test_write_gs(c, gs, mode == 9 ? 7 : mode >= 12 ? 10 : mode);
    if (mode != 5) return;
    const uint64_t g = __atomic_load_n(&vr_shield_test_guard, __ATOMIC_RELAXED);
    if (g && hos_guest_range(g, 0x36) && recomp_load64(c, g) == 0x84b6a258ULL)
        recomp_store16(c, g + 0x34, recomp_load16(c, g + 0x34) | 0x100);
}

static void vr_shield_test_hurt(uint32_t old, uint32_t next, uint32_t hit) {
    if (!vr_shield_test()) return;
    static unsigned told;
    const VrShieldLink s = vr_shield_test_state;
    if (told++ < 300)
        hos_log("vr: shield test: HURT %u -> %u (hit %u) mode %d action %#x guard %d lock %u", old, next, hit,
                __atomic_load_n(&vr_shield_test_mode_now, __ATOMIC_RELAXED) % 100, s.action, s.guarding, s.lock);
}

/* modes 14 and 15: what the game's own guard changes (vr_shield_test_link) */
enum { kVrSnapRegions = 6, kVrSnapBytes = 0x1c40 };
static uint8_t vr_snap[2][2][kVrSnapRegions][kVrSnapBytes];   /* (phase 14/15, early/late, region) */
static int vr_snap_have[2][2], vr_snap_told;
static void vr_shield_test_snap(Ctx *c, uint64_t actor, const VrShieldLink *s, int mode, int64_t since) {
    if ((mode != 14 && mode != 15) || vr_snap_told) return;
    const int ph = mode - 14, k = since > 10000000000LL ? 1 : since > 3000000000LL ? 0 : -1;
    if (k < 0 || vr_snap_have[ph][k]) return;
    const uint64_t table = oot_vr_guard_ptr(c, actor + 0x270);
    const uint64_t shield = __atomic_load_n(&oot_vr_shield_actor_seen, __ATOMIC_RELAXED);
    const uint64_t sparts = shield ? oot_vr_guard_ptr(c, shield + 0x270) : 0;
    const uint64_t base[kVrSnapRegions] = {table ? oot_vr_guard_ptr(c, table + 0x200) : 0, s->combat, s->guard, s->bsa, shield,
                                           sparts ? oot_vr_guard_ptr(c, sparts + 0x1d8) : 0};
    const uint64_t size[kVrSnapRegions] = {0x13c8, 0x1c40, 0x40, 0x50, 0x400, 0xa0};
    for (int r = 0; r < kVrSnapRegions; r++) {
        memset(vr_snap[ph][k][r], 0, kVrSnapBytes);
        if (base[r] && hos_guest_range(base[r], size[r])) for (uint64_t i = 0; i < size[r]; i += 4) {
            const uint32_t w = recomp_load32(c, base[r] + i);
            memcpy(vr_snap[ph][k][r] + i, &w, 4);
        }
    }
    vr_snap_have[ph][k] = 1;
    hos_log("vr: shield test: snapshot %s %s", ph ? "rest" : "guard", k ? "late" : "early");
    if (!(vr_snap_have[0][0] && vr_snap_have[0][1] && vr_snap_have[1][0] && vr_snap_have[1][1])) return;
    vr_snap_told = 1;
    static const char *names[kVrSnapRegions] = {"EquipmentUser", "combat", "guard", "BSA", "shield actor", "shield Equipment"};
    unsigned lines = 0;
    for (int r = 0; r < kVrSnapRegions; r++)
        for (int i = 0; i + 4 <= (int)size[r] && lines < 300; i += 4) {
            uint32_t g0, g1, r0, r1;
            memcpy(&g0, vr_snap[0][0][r] + i, 4), memcpy(&g1, vr_snap[0][1][r] + i, 4);
            memcpy(&r0, vr_snap[1][0][r] + i, 4), memcpy(&r1, vr_snap[1][1][r] + i, 4);
            if (g0 == g1 && r0 == r1 && g0 != r0) {
                float gf, rf;
                memcpy(&gf, &g0, 4), memcpy(&rf, &r0, 4);
                hos_log("vr: shield test: guard-only %s +%#x: guard %#x (%g) rest %#x (%g)", names[r], i, g0, gf, r0, rf);
                lines++;
            }
        }
    hos_log("vr: shield test: %u words differ", lines);
}

/* ---- the guard verdict's probe (shield-block-chain.md section 6, A-D) ---------------------------------------------------
   Each of Link's verdicts logged (bounded): which caller, the attacker, type, attribute bits, the attack position, the
   verdict before and after ours, the cone test; f_80adceb0's hit-list entry +0x78 handle (the shield, for the Mirror's
   query?); the damage resolve's outcome code; and the order of Link's EquipmentUser update (E), SensorHit calcs (S) and
   his verdicts (V) before each of the first verdicts. Mode 17 (RX_VR_SHIELD_TEST_FILE) ORs bit 0 into every verdict of
   Link's that has neither bit, whatever the shield (probe D). */
static int vr_shield_test_force(void) {
    return vr_shield_test() && __atomic_load_n(&vr_shield_test_mode_now, __ATOMIC_RELAXED) % 100 == 17;
}
#define kVrOrderRing 24
static char vr_order_ring[kVrOrderRing];
static volatile unsigned vr_order_n;
static void vr_shield_test_order(char k) {
    if (!vr_shield_test()) return;
    const unsigned i = __atomic_fetch_add(&vr_order_n, 1, __ATOMIC_RELAXED);
    vr_order_ring[i % kVrOrderRing] = k;
    static volatile unsigned told;
    if (k != 'V' || __atomic_fetch_add(&told, 1, __ATOMIC_RELAXED) >= 12) return;
    char line[3 * kVrOrderRing + 1];
    int n = 0, run = 0;
    char last = 0;
    for (unsigned j = i + 1; j <= i + kVrOrderRing; j++) {   /* (the ring, oldest first, runs of S counted) */
        const char e = vr_order_ring[j % kVrOrderRing];
        if (!e) continue;
        if (e == last && e == 'S') { run++; continue; }
        if (run) n += snprintf(line + n, sizeof line - n, "%d", run + 1), run = 0;
        if (n < (int)sizeof line - 2) line[n++] = e, line[n] = 0;
        last = e;
    }
    if (run) snprintf(line + n, sizeof line - n, "%d", run + 1);
    hos_log("vr: shield test: order before a verdict of Link's: %s", line);
}
static void vr_shield_test_verdict(Ctx *c, int site, const VrVerdict *v, uint32_t was, uint32_t now_v, int covers, float cs) {
    if (!vr_shield_test()) return;
    __atomic_store_n(&vr_shield_test_verdict_at, hos_now_ns(), __ATOMIC_RELAXED);
    static volatile unsigned told, told_epoch;
    if (told_epoch != vr_shield_test_epoch) told_epoch = vr_shield_test_epoch, told = 0;
    if (__atomic_fetch_add(&told, 1, __ATOMIC_RELAXED) >= 400) return;
    char name[64] = "?", held[64] = "-";
    if (v->attacker) {
        oot_vr_equipment_name(c, v->attacker, 0x260, name);
        if (!name[0]) oot_vr_equipment_name(c, v->attacker, 0x20, name);
    }
    if (site == 1) {   /* (x20 the hit-list entry: +0x78 the handle K2's query reads) */
        const uint64_t a = vr_verdict_actor(c, c->x[20] + 0x78);
        if (a) { oot_vr_equipment_name(c, a, 0x260, held); if (!held[0]) oot_vr_equipment_name(c, a, 0x20, held); }
    }
    const uint64_t table = oot_vr_guard_ptr(c, v->defender + 0x270);
    const uint64_t eu = table ? oot_vr_guard_ptr(c, table + 0x200) : 0, c2b8 = table ? oot_vr_guard_ptr(c, table + 0x2b8) : 0;
    hos_log("vr: shield test: VERDICT site %d %s type %u attr %#llx id %#x at %.2f %.2f %.2f from %.2f %.2f %.2f: %#x -> %#x (cone %s, cos %.2f) "
            "+0x13a0 %#llx +0x1bc8 %#llx entry+0x78 %s mode %d", site, name[0] ? name : "?", v->type,
            (unsigned long long)v->attr, v->id, v->at[0], v->at[1], v->at[2], v->from[0], v->from[1], v->from[2], was, now_v,
            covers < 0 ? "no shield" : covers ? "in" : "out", cs, eu ? (unsigned long long)recomp_load64(c, eu + 0x13a0) : 0ULL,
            c2b8 && hos_guest_range(c2b8 + 0x1bc8, 8) ? (unsigned long long)recomp_load64(c, c2b8 + 0x1bc8) : 0ULL, held,
            __atomic_load_n(&vr_shield_test_mode_now, __ATOMIC_RELAXED) % 100);
}
static void vr_shield_test_outcome(uint32_t code) {
    if (!vr_shield_test()) return;
    static volatile unsigned told;
    if (__atomic_fetch_add(&told, 1, __ATOMIC_RELAXED) < 300)
        hos_log("vr: shield test: OUTCOME %u (%s)", code, code == 0 ? "hit" : code == 2 ? "ignored" : code == 3 ? "guarded" :
                code == 5 ? "guard break" : "other");
}
static void vr_shield_test_equip(Ctx *c) {
    const uint64_t player = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    if (!player || !vr_shield_test()) return;
    const uint64_t table = oot_vr_guard_ptr(c, player + 0x270);
    if (table && c->x[0] == oot_vr_guard_ptr(c, table + 0x200)) vr_shield_test_order('E');
}

/* ---- the Mirror Shield's probe: each gate passed and each aim written, counted and logged (bounded) ------------------- */
static void vr_shield_test_mirror(int gate) {
    if (!vr_shield_test()) return;
    static volatile unsigned n[10];
    static const char *names[10] = {"reflect +0xf4", "reflect action", "shot start", "absorb +0xf4", "absorb action", "light",
                                    "beam aim", "light aim", "guard front", "light radiates"};
    if (gate < 0 || gate > 9) return;
    const unsigned k = __atomic_fetch_add(&n[gate], 1, __ATOMIC_RELAXED);
    if (k < 4 || k % 600 == 0) hos_log("vr: shield test: MIRROR %s passed for Link (%u)", names[gate], k + 1);
}

/* RX_VR_SHIELD_TEST=2 (a COPIED save): once adult Link's save has settled, the Mirror Shield given if missing (the debug
   tools' pouch edit) and equipped through the pause menu's own equip call (as the VR radial equips) */
#if defined(_WIN32) || defined(__linux__)
static void vr_shield_test_items(Ctx *c) {
    static int given, equipped;
    static int64_t loaded_at;
    if (vr_shield_test() != 2 || equipped) return;
    const int64_t now = hos_now_ns();
    int child = 1;
    if (!oot_gamedata_bool(c, 0xcea220d3u, &child) || child) { loaded_at = 0; return; }   /* (adult only) */
    const int have = oot_pouch_count(c, "Weapon_Shield_Mirror");
    if (have < 0) return;
    if (!loaded_at) loaded_at = now;
    if (!given && now - loaded_at > 5000000000LL) {
        given = 1;
        if (have == 0) hos_log("vr: shield test: Mirror Shield given (status %d)", oot_pouch_change(c, "Weapon_Shield_Mirror", 1));
        else hos_log("vr: shield test: Mirror Shield owned already (%d)", have);
        if (oot_pouch_count(c, "Weapon_Sword_Master") == 0)   /* (adult Link's VR sword: the shield is drawn beside it) */
            hos_log("vr: shield test: Master Sword given (status %d)", oot_pouch_change(c, "Weapon_Sword_Master", 1));
        if (oot_pouch_count(c, "Item_Hookshot") == 0)   /* (selected below: the headset's case, 27 Nov) */
            hos_log("vr: shield test: hookshot given (status %d)", oot_pouch_change(c, "Item_Hookshot", 1));
        if (oot_pouch_count(c, "Weapon_Shield_Hylian") == 0)
            hos_log("vr: shield test: Hylian Shield given (status %d)", oot_pouch_change(c, "Weapon_Shield_Hylian", 1));
    }
    if (given && now - loaded_at > 7000000000LL) {
        equipped = 1;
        const uint64_t manager = recomp_load64(c, 0x84e98e28ULL);
        A64Fn equip = a64_lookup(0x80a9acd0ULL);
        if (manager < HOS_HEAP_BASE || !equip) { hos_log("vr: shield test: no equip call"); return; }
        const char *pick = vr_research_getenv("RX_VR_SHIELD_TEST_SHIELD");   /* (Hylian: that one equipped instead) */
        const char *const names[2] = {pick && !strcmp(pick, "Hylian") ? "Weapon_Shield_Hylian" : "Weapon_Shield_Mirror",
                                      "Weapon_Sword_Master"};
        for (int i = 0; i < 2; i++) {
            const Ctx saved = *c;
            const uint64_t frame = (c->x[31] - 0x100) & ~0xfULL;
            memcpy(A64_PTR(frame + 0x40), names[i], strlen(names[i]) + 1);
            recomp_store64_sp(c, frame + 0x20, frame + 0x40);
            c->x[31] = frame;
            c->x[0] = manager, c->x[1] = frame + 0x20, c->x[2] = 3, c->x[3] = 0;
            equip(c);
            *c = saved;
            hos_log("vr: shield test: %s equipped", names[i]);
        }
        const uint64_t slot = recomp_load64(c, 0x84c9e0d0ULL);   /* (the hookshot selected, as the VR radial selects) */
        const uint64_t pouch = slot >= 0x80000000ULL && !(slot & 7) && hos_guest_range(slot, 8) ? recomp_load64(c, slot) : 0;
        A64Fn change = a64_lookup(0x81231c00ULL);
        if (pouch >= HOS_HEAP_BASE && change) {
            const Ctx saved = *c;
            c->x[31] = (c->x[31] - 0x100) & ~0xfULL;
            c->x[0] = pouch, c->x[1] = 0, c->x[2] = 5, c->x[3] = 0, c->x[4] = 1;   /* (adult, item 5: the Hookshot) */
            change(c);
            *c = saved;
            hos_log("vr: shield test: hookshot selected");
        }
    }
}
#else
static void vr_shield_test_items(Ctx *c) { (void)c; }
#endif
