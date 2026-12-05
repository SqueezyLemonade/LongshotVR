/* Hookshot VR: dynamic shielding (game side). VR tab Shield guard (option 1070): 0 Trigger, as before (the shield hand's
   grip or trigger is the game's ZL: the guard, the lock-on and the strafe together); 1 Always (the default): with the drawn
   shield in a VR hand, an attack coming from within kVrShieldCone of where the shield's face points (the renderer's own
   placement of it on the VR arm, vr/items/gear/held_gear.inc, not the controller's pose) is guarded, with no button and no
   guard stance, so Link walks as usual; only the shield hand's trigger is the game's ZL (the lock-on and its strafe, side
   hops and back flips), and while locked on the guard is the game's own.
   How: the guard verdict f_803a4a40 is wrapped by game hooks (vr/vr_game_hooks.py); for Link, Always and an attack inside
   the cone its bit 0 (guarded) is ORed in (docs/vr-knowledge/research/shield-block-chain.md option 1; true-shield.md for
   what was measured). Writing the guard's state in memory never blocked: the EquipmentUser's update rebuilds it every frame
   from the guard animation (dynamic-shield-build.md).
   Research and plan: docs/vr-knowledge/research/dynamic-shield.md, shield-guard-calls.md.

   Game-side code, included by host/hos_main.c (its VR HOOK block) after vr/items/sword/sword_host.c (its helpers, and
   guard_host.c's). Not compiled on its own. */
int rx_vr_shield_pose(float out[13]);   /* (vr/headset/bridges_host.c: the drawn shield, hookshot_vr_shield_pose) */
int rx_vr_shield_root(float out[3]);    /* (the same: Link's place it was drawn about) */
int rx_vr_eye_world(float out[3]);      /* (the same: the headset's place, world) */
int hos_oot_vr_first_person(void);      /* (vr/camera/view_host.c) */

/* The drawn VR shield: which hand (0 left, 1 right), its origin (the grip) and its face's normal (its model +y), in the
   game world, as the renderer drew it lately. False when no VR hand holds a drawn shield. */
static int vr_shield_drawn(int *hand, float origin[3], float face[3]) {
    float p[13];
    if (!rx_vr_shield_pose(p)) return 0;
    const float n = sqrtf(p[5] * p[5] + p[8] * p[8] + p[11] * p[11]);   /* (its rotation's column 1, row major) */
    if (!(n > 1e-4f) || !isfinite(p[1] + p[2] + p[3])) return 0;
    if (hand) *hand = (int)p[0];
    if (origin) memcpy(origin, p + 1, 3 * sizeof *origin);
    if (face) face[0] = p[5] / n, face[1] = p[8] / n, face[2] = p[11] / n;
    return 1;
}
/* The same pose about Link's place for THIS game frame: the renderer drew it about his place of its frame (body.root), and
   by the next game frame he has walked on, so a world pose trailed a frame behind (headset 2 Dec on af919a48: Twinrova's
   charge-up glow on the Mirror Shield lagged and caught up). Moved by the change of the very value the renderer anchors his
   body to, oot_vr_player_xyz (host/hos_main.c oot_vr_note_player: his place as his update begins, before he moves), never
   his actor's place after the move: with that one (81505025) the glow ran a frame ahead of the shield while walking,
   headset 2 Dec. Moves under 2 m only. False as rx_vr_shield_pose. */
static int vr_shield_pose_now(Ctx *c, float p[13]) {
    if (!rx_vr_shield_pose(p)) return 0;
    float root[3], at[3];
    if (!rx_vr_shield_root(root) || !oot_vr_player_root(c, at, NULL)) return 1;
    if (!isfinite(at[0] + at[1] + at[2] + root[0] + root[1] + root[2])) return 1;
    for (int k = 0; k < 3; k++) {
        const float d = at[k] - root[k];
        if (fabsf(d) < 2.0f) p[1 + k] += d;   /* (more is a warp or a new Link: the renderer's next frame has it) */
    }
    return 1;
}
/* ---- Link's guard as the game keeps it ---------------------------------------------------------------------------------
   Link's components (actor +0x270): +0x248 the guard (halfword +0x34 bit 8 is what QueryTargetIsGuarding reads, f_82d2b170),
   +0x188 the BSA (the AI's requests: word +0x24 bit 0x20 is ExecuteBSASetIsRequestedGuard's), +0x358 the combat component
   (+0x20 the action word, +0x1c38 bit 0 the lock-on). The guard's update (f_8060d720 -> f_8060da20) rewrites bit 8 every
   frame: set while the BSA's word +0x40 is 1 or more, or an animation state asks for it (components +0x40 ... +0x58: byte
   +0x45 bit 2, or word +0x40 bit 0; bit 31 vetoes) [read, main+0x5eda20]. */
typedef struct {
    uint64_t guard, bsa, combat;
    uint32_t action, bsa24, bsa40, lock;
    int guarding;
} VrShieldLink;
static int vr_shield_link(Ctx *c, uint64_t actor, VrShieldLink *s) {
    memset(s, 0, sizeof *s);
    if (!actor || !hos_guest_range(actor, 0x278) || recomp_load64(c, actor) != 0x84b45e18ULL) return 0;
    const uint64_t table = oot_vr_guard_ptr(c, actor + 0x270);
    if (!table) return 0;
    s->guard = oot_vr_guard_ptr(c, table + 0x248), s->bsa = oot_vr_guard_ptr(c, table + 0x188);
    s->combat = oot_vr_guard_ptr(c, table + 0x358);
    if (!s->guard || !s->bsa || !s->combat || !hos_guest_range(s->guard, 0x36) || !hos_guest_range(s->bsa, 0x44) ||
        !hos_guest_range(s->combat, 0x1c40) || recomp_load64(c, s->guard) != 0x84b6a258ULL ||
        recomp_load64(c, s->guard + 0x18) != actor || recomp_load64(c, s->combat + 0x18) != actor) return 0;
    s->action = recomp_load32(c, s->combat + 0x20);
    s->bsa24 = recomp_load32(c, s->bsa + 0x24), s->bsa40 = recomp_load32(c, s->bsa + 0x40);
    s->lock = recomp_load32(c, s->combat + 0x1c38) & 1;
    s->guarding = (recomp_load16(c, s->guard + 0x34) & 0x100) != 0;
    return 1;
}

/* Link's guard as the damage test reads it: f_803a4a40 (the guard-angle test) asks f_80f791a0 for the defender's guard
   direction. It casts the defender's EquipmentUser (components +0x200) to the type 0x84ca3a68 names (its vtable's first
   function, the query) and reads: 64-bit word +0x13a0 bit 7, guarding (clear: NaN, no guard, no block); then a direction in the
   defender's own frame: +0x1368/+0x136c/+0x1370 when +0x1368 is not NaN, else preset +0x1364 (1..5, tables 0x83f14ad8 ..),
   else (0, 0, 1) [read, main+0xf591a0]. 0 when not found. */
static uint64_t vr_shield_guard_state(Ctx *c, uint64_t actor) {
    const uint64_t table = oot_vr_guard_ptr(c, actor + 0x270);
    const uint64_t obj = table ? oot_vr_guard_ptr(c, table + 0x200) : 0;
    const uint64_t vt = obj ? recomp_load64(c, obj) : 0;   /* (a vtable: in the image, below the heap) */
    const uint64_t query = vt && hos_guest_range(vt, 8) ? recomp_load64(c, vt) : 0;
    uint64_t type = recomp_load64(c, 0x84ca3a68ULL);   /* (filled at the first damage test: until then, as its init makes it) */
    if (!type && recomp_load64(c, 0x84c9ef98ULL)) type = recomp_load64(c, 0x84c9ef98ULL) + 0x10;
    A64Fn f = query ? a64_lookup(query) : NULL;
    if (!f || !type) return 0;
    const Ctx saved = *c;
    c->x[31] = (c->x[31] - 0x200) & ~0xfULL;
    c->x[0] = obj, c->x[1] = type;
    f(c);
    const uint64_t got = c->x[0];
    *c = saved;
    static unsigned told;
    if (told < 6 && (!got || got != obj)) told++, hos_log("vr: shield: guard state: EquipmentUser %#llx query %#llx type %#llx -> %#llx",
                                (unsigned long long)obj, (unsigned long long)query, (unsigned long long)type, (unsigned long long)got);
    return got >= HOS_HEAP_BASE && !(got & 7) && hos_guest_range(got, 0x13a8) ? got : 0;
}


/* ---- the guard verdict (vr/vr_game_hooks.py: f_803a4a40's entry and its three callers) -------------------------------
   f_803a4a40(x0 attack position (3 floats), x1 -> attack id, x2 -> defender actor, x3 -> attacker actor, w4 type, x5 ->
   attribute bits, ...) returns the verdict: bit 0 guarded, bit 2 ignored (shield-block-chain.md section 1). Its callers keep
   it (a hit record +0x9c, the damage resolve's info +0x44 then f_803a4600's outcome, a SensorHit hit-list entry +0xb).
   Shield guard Always (vr_shield_always_now: the drawn shield in a VR hand, first person, not locked on): after the
   original, for Link only and a verdict with neither bit 0 nor bit 2, bit 0 is ORed in when the attacker (its actor's
   place; x0, the contact point on Link, when there is none) lies in a cone of kVrShieldCone degrees about the drawn shield's
   face, from the shield's grip, in 3D: above, behind, anywhere.
   Guard breaks and unguardable attacks stay the game's: f_803a4600 decides them after the verdict. Everyone else's
   verdicts (enemies with shields) are never touched, nor is any verdict under Trigger. */
#define kVrShieldCone 70.0f   /* (degrees from the face; the game's own GuardableAngleMaxDeg 120 is the whole cone, but a
                                 blocked bite pushes Link back and the next came in at 64 degrees to a shield held still: headless 26 Nov) */
typedef struct { int live, from_ok; uint64_t defender, attacker; float at[3], from[3], chest[3]; uint32_t id, type; uint64_t attr; } VrVerdict;
static _Thread_local VrVerdict vr_verdict;
static volatile int64_t vr_shield_guarded_at;   /* (Link's last guarded verdict, ours or the game's: the Mirror reflects only then) */
static _Thread_local int vr_verdict_last_link;   /* (the last verdict this thread left was Link's: the outcome's probe) */

static uint64_t vr_verdict_actor(Ctx *c, uint64_t handle) {
    if (handle < HOS_HEAP_BASE || !hos_guest_range(handle, 8)) return 0;
    const uint64_t a = recomp_load64(c, handle);
    return a >= HOS_HEAP_BASE && hos_guest_range(a, 0x330) ? a : 0;
}

#ifdef HOOKSHOT_VR_RESEARCH
#include "shield_test.inc"   /* (RX_VR_SHIELD_TEST: the headless probe of the guard's levers; research builds) */
#else
static void vr_shield_test_link(Ctx *c, uint64_t actor) { (void)c, (void)actor; }
static void vr_shield_test_actor(Ctx *c, uint64_t actor) { (void)c, (void)actor; }
static void vr_shield_test_sensor(Ctx *c) { (void)c; }
static void vr_shield_test_hurt(uint32_t old, uint32_t next, uint32_t hit) { (void)old, (void)next, (void)hit; }
static int vr_shield_test_force(void) { return 0; }
static void vr_shield_test_order(char k) { (void)k; }
static void vr_shield_test_verdict(Ctx *c, int site, const VrVerdict *v, uint32_t was, uint32_t now_v, int covers,
                                   float cs) { (void)c, (void)site, (void)v, (void)was, (void)now_v, (void)covers, (void)cs; }
static void vr_shield_test_outcome(uint32_t code) { (void)code; }
static void vr_shield_test_equip(Ctx *c) { (void)c; }
static void vr_shield_test_mirror(int gate) { (void)gate; }
#endif

/* ---- Shield guard: Always ----------------------------------------------------------------------------------------------
   While a VR hand holds the drawn shield (first person, the row on Always) and Link is not locked on (the shield hand's
   trigger, the game's ZL: then everything is the game's own, its guard facing the target), the guard is ours: every guard
   verdict of Link's (hos_vr_verdict_leave below) is guarded when the attack comes from inside the cone about the drawn
   shield's face. No guard action, animation or memory state is asked, so Link walks, runs, climbs and uses items as usual.
   (The shield's own actor put on the drawn shield every update, as the sword's, was taken out for v1.0.0: moving an equipment
   actor every update was the likeliest cause of the adult sword and shield losing their state, headset 26 Nov.) (Writing the guard's state, 26 Nov, never blocked: the EquipmentUser's update clears it every frame and
   rebuilds it from the guard animation, shield-block-chain.md.) */
static volatile int vr_shield_always_now;   /* (the guard is ours now) */
static void vr_shield_guard_update(Ctx *c, uint64_t actor) {
    static int on;
    int hand = -1;
    float origin[3], face[3];
    VrShieldLink s;
    const int link = vr_shield_link(c, actor, &s);
    const int want = rx_option(1070, 0) && hos_oot_vr_first_person() && link && !s.lock &&
                     vr_shield_drawn(&hand, origin, face);
    if (want != on) {
        on = want;
        __atomic_store_n(&vr_shield_always_now, want, __ATOMIC_RELEASE);
        if (want) hos_log("vr: shield: guard on (the %s hand's shield)", hand ? "right" : "left");
        else hos_log("vr: shield: guard let go%s", link && s.lock ? " (locked on: the game's own guard)" : "");
    }
    static int64_t said;
    static unsigned facing_told;   /* (20 in a player build, release audit L8; guard on and let go above are each said) */
    const int64_t now = hos_now_ns();
    if (want && now - said > 2000000000LL && facing_told < vr_log_cap(20)) {
        said = now, facing_told++;
        hos_log("vr: shield: guard facing %.2f %.2f %.2f", face[0], face[1], face[2]);
    }
}
int hos_vr_shield_always(void) { return __atomic_load_n(&vr_shield_always_now, __ATOMIC_ACQUIRE); }

/* every actor's update (host/hos_main.c hos_oot_lift_player) */
static void vr_mirror_unit_update(Ctx *c, uint64_t actor);   /* (below: the Mirror Shield's bones on the VR shield) */
void hos_vr_gear_bind_actor(Ctx *c, uint64_t actor);   /* (vr/items/gear/gear_bind_host.c: what hangs on Link, by the game's bind) */
void hos_vr_shield_actor_update(Ctx *c, uint64_t actor) {
    if (!actor) return;
    hos_vr_gear_bind_actor(c, actor);
    if (actor != __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED)) {
        vr_shield_test_actor(c, actor);
        if (actor == __atomic_load_n(&oot_vr_shield_actor_seen, __ATOMIC_RELAXED)) vr_mirror_unit_update(c, actor);
        return;
    }
    vr_shield_test_link(c, actor);   /* (headless research only: its modes write before ours, ours wins) */
    vr_shield_guard_update(c, actor);
}

/* (vr/items/sword/blade_hits.inc hos_vr_sensor_calc) the entry of a SensorHit's calc, before it tests its contacts */
void hos_vr_shield_sensor_calc(Ctx *c) { vr_shield_test_sensor(c); vr_shield_test_order('S'); }

/* (host/oot_damage.c, Link's life written lower) */
void hos_vr_shield_hurt(uint32_t old, uint32_t next, uint32_t hit) { vr_shield_test_hurt(old, next, hit); }

/* the cone test: 1 inside, 0 outside, -1 no shield drawn; *cos_out the cosine from the face. Measured from Link's chest
   (from: NULL, the shield's grip): a projectile's own place, where the verdict is made, is at his body, behind the shield
   held out before it, so from the grip a rock or a nut always came from behind (headset 2 Dec, Jabu-Jabu's Octoroks: hit
   unless locked on; the verdict's attacker is the projectile itself, "BeamosBeam" in the 26 Nov logs) */
static int vr_shield_covers(const float at[3], const float *from, float *cos_out) {
    float origin[3], face[3];
    if (!vr_shield_drawn(NULL, origin, face)) return -1;
    if (from) memcpy(origin, from, sizeof origin);
    const float d[3] = {at[0] - origin[0], at[1] - origin[1], at[2] - origin[2]};
    const float n = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(n > 1e-3f) || !isfinite(n)) { if (cos_out) *cos_out = 1; return 1; }   /* (at the shield itself) */
    const float cs = (d[0] * face[0] + d[1] * face[1] + d[2] * face[2]) / n;
    if (cos_out) *cos_out = cs;
    float cone = kVrShieldCone;
#ifdef HOOKSHOT_VR_RESEARCH
    static float env_cone = -1;
    if (env_cone < 0) { const char *e = vr_research_getenv("RX_VR_SHIELD_CONE"); env_cone = e ? (float)atof(e) : 0; }
    if (env_cone > 0) cone = env_cone;
#endif
    return cs >= cosf(cone * 0.0174533f);
}

void hos_vr_verdict_enter(Ctx *c) {
    VrVerdict *v = &vr_verdict;
    v->live = 0;
    const uint64_t player = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    if (!player || vr_verdict_actor(c, c->x[2]) != player) return;
    v->defender = player, v->attacker = vr_verdict_actor(c, c->x[3]);
    if (!hos_guest_range(c->x[0], 12)) return;
    for (int k = 0; k < 3; k++) v->at[k] = vr_bomb_f(c, c->x[0] + 4 * k);
    /* (where it comes from: the attacker's own place; x0 is the contact on Link, headless 26 Nov: 0.8 m above his feet) */
    v->from_ok = 0;
    if (v->attacker && v->attacker != player) {
        for (int k = 0; k < 3; k++) v->from[k] = vr_bomb_f(c, v->attacker + 796 + 4 * k);
        v->from_ok = isfinite(v->from[0] + v->from[1] + v->from[2]);
    }
    /* (and Link's chest, the cone's apex: his place now, raised by 0.7 of the headset's height above the place the renderer
       drew about, 0.6 m when not known) */
    float eye[3], root[3], h = 0.6f;
    if (rx_vr_eye_world(eye) && rx_vr_shield_root(root) && isfinite(eye[1] - root[1])) {
        h = 0.7f * (eye[1] - root[1]);
        h = h < 0.3f ? 0.3f : h > 1.3f ? 1.3f : h;
    }
    for (int k = 0; k < 3; k++) v->chest[k] = vr_bomb_f(c, player + 796 + 4 * k) + (k == 1 ? h : 0.0f);
    v->id = hos_guest_range(c->x[1], 4) ? recomp_load32(c, c->x[1]) : 0;
    v->type = (uint32_t)c->x[4];
    v->attr = hos_guest_range(c->x[5], 8) ? recomp_load64(c, c->x[5]) : 0;
    v->live = 1;
    vr_shield_test_order('V');
}

void hos_vr_verdict_leave(Ctx *c, int site) {
    VrVerdict *v = &vr_verdict;
    vr_verdict_last_link = v->live && site == 0;
    if (!v->live) return;
    v->live = 0;
    const uint32_t was = (uint32_t)c->x[0] & 0xff;
    uint32_t verdict = was;
    float cs = 0;
    const int always = __atomic_load_n(&vr_shield_always_now, __ATOMIC_ACQUIRE);
    const int covers = always ? vr_shield_covers(v->from_ok ? v->from : v->at, v->chest, &cs) : -1;
    if (!(was & 5) && (covers == 1 || vr_shield_test_force())) verdict |= 1;
    /* (the reflect: f_80adc800, the caller of f_80adceb0, then puts the guarding shield in the hit-list entry (+0x78) only
       when the EquipmentUser's +0x13a0 bit 5 is set, which only the guard animation sets (shield-reflect-chain.md section
       1): set here, for this verdict, only with the shield drawn; the EquipmentUser's next update clears it) */
    if (verdict != was && covers == 1) {
        const uint64_t table = oot_vr_guard_ptr(c, v->defender + 0x270);
        const uint64_t eu = table ? oot_vr_guard_ptr(c, table + 0x200) : 0;
        if (eu && hos_guest_range(eu + 0x13a0, 8)) recomp_store64(c, eu + 0x13a0, recomp_load64(c, eu + 0x13a0) | 0x20);
    }
    if (verdict & 1) __atomic_store_n(&vr_shield_guarded_at, hos_now_ns(), __ATOMIC_RELEASE);   /* (the Mirror's gates) */
    if (verdict != was) {
        c->x[0] = (c->x[0] & ~0xffULL) | verdict;
        if (site == 1) c->x[8] = verdict;   /* (f_80adceb0's caller copied it to w8 already) */
    }
    vr_shield_test_verdict(c, site, v, was, verdict, covers, cs);
}

/* the damage resolve's outcome, f_803a4600's (sp+0x68 +0x58): 0 hit, 2 ignored, 3 guarded, 5 guard break */
void hos_vr_guard_outcome(Ctx *c) {
    if (!vr_verdict_last_link) return;
    vr_verdict_last_link = 0;
    vr_shield_test_outcome(recomp_load32(c, c->x[31] + 0xc0));
}

/* the EquipmentUser's update f_8022ec80 (x0 the EquipmentUser): Link's, for the probe's frame order */
void hos_vr_equip_update(Ctx *c) { vr_shield_test_equip(c); }

/* ---- the Mirror Shield's reflection and absorb (vr/vr_game_hooks.py, shield-reflect-chain.md section 2) ----------------
   Its own AI reflects a Beamos's beam and Twinrova's magic only while Link guards: his guard component's +0xf4 in {1, 3, 4},
   his action 0x3f (0x103 or 0x8e to absorb), his combat +0xe5a bit 6 to start the shot. With Shield guard Always and the
   shield drawn in a VR hand, those gates are passed for Link (the shield's damage is still the verdict's: the cone). The
   light's direction is on (combat +0x2d bit 6) and both it and the reflected beam aim where the drawn shield's face points
   (combat +0x17c0, read by f_82e98b90 when the shield's own AI asks). gate: 0 reflect +0xf4, 1 reflect action, 2 the
   shot's start, 3 absorb +0xf4, 4 absorb action, 5 the light's direction, 8 the guard front (combat +0x32 bit 4:
   QueryDynamicEquipmentIsPlayerGuardFront, the Mirror's IsGuardFront), 9 the light's radiating (combat +0x32 bit 5:
   QueryMirrorShieldCheckNoLightRadiate in its PostUpdateMatrix AI; clear, no light). Both bits are set by the trigger's
   real guard only. */
static uint64_t vr_mirror_link_combat(Ctx *c) {
    const uint64_t player = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    const uint64_t table = player ? oot_vr_guard_ptr(c, player + 0x270) : 0;
    return table ? oot_vr_guard_ptr(c, table + 0x358) : 0;
}
void hos_vr_mirror_gate(Ctx *c, int gate) {
    if (!__atomic_load_n(&vr_shield_always_now, __ATOMIC_ACQUIRE)) return;
    const uint64_t player = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    if (!player) return;
    if (gate == 2 || gate == 5 || gate == 8 || gate == 9) {   /* (x0 the owner's combat component) */
        if (!c->x[0] || c->x[0] != vr_mirror_link_combat(c)) return;
    } else if (c->x[20] != player) return;   /* (x20 the owner, the shield's holder) */
    if (gate != 5 && gate != 8 && gate != 9) {   /* (reflect and absorb only an attack the drawn shield guarded: never one
                                                    from behind) */
        const int64_t at = __atomic_load_n(&vr_shield_guarded_at, __ATOMIC_ACQUIRE);
        if (!at || hos_now_ns() - at > 500000000LL) return;
    }
    if (gate == 8) {   /* (the guard front: never while an attack meets the shield. An attack beam (a Beamos's,
                          Twinrova's) is a guarded verdict of Link's every frame it touches; light is none. Held through an
                          attack beam, the guard front made the game push Link back again every frame of it, a front guard's
                          beam knockback (GuardBeamInitSpeed), where without it one small push and he stands: headset 2 Dec) */
        const int64_t at = __atomic_load_n(&vr_shield_guarded_at, __ATOMIC_ACQUIRE);
        if (at && hos_now_ns() - at < 400000000LL) return;
    }
    if (gate == 8) c->x[8] |= 0x10;   /* (+0x32 bit 4: the guard up in front) */
    else if (gate == 9) c->x[8] |= 0x20;   /* (+0x32 bit 5: the light radiates) */
    else if (gate == 2 || gate == 5) c->x[8] |= 0x40;   /* (+0xe5a bit 6, or +0x2d bit 6) */
    else if (gate == 0 || gate == 3) c->x[8] = 1;   /* (+0xf4: in the set) */
    else c->z = 1;                                   /* (the action compare: equal) */
    vr_shield_test_mirror(gate);
}
static int vr_mirror_actor_put(Ctx *c, const float p[13], float was[3]);   /* (below: the shield actor on the VR shield) */
/* the Mirror's own aim calls only (their return addresses), the old aim kept per thread and put back after the call */
static int vr_mirror_aim_caller(uint64_t r) { return r == 0x82753b24ULL || r == 0x82754068ULL || r == 0x827526b8ULL; }
static _Thread_local struct { uint64_t combat; uint32_t was[3]; int live; } vr_mirror_aim_saved;
void hos_vr_mirror_aim(Ctx *c) {
    const uint64_t r = c->x[30];
    if (!vr_mirror_aim_caller(r)) return;
    if (!__atomic_load_n(&vr_shield_always_now, __ATOMIC_ACQUIRE) || !c->x[0] || c->x[0] != vr_mirror_link_combat(c)) return;
    float face[3];
    if (!vr_shield_drawn(NULL, NULL, face) || !hos_guest_range(c->x[0] + 0x17c0, 12)) return;
    vr_mirror_aim_saved.combat = c->x[0], vr_mirror_aim_saved.live = 1;
    for (int k = 0; k < 3; k++) {
        vr_mirror_aim_saved.was[k] = recomp_load32(c, c->x[0] + 0x17c0 + 4 * k);
        uint32_t u; memcpy(&u, &face[k], 4); recomp_store32(c, c->x[0] + 0x17c0 + 4 * k, u);
    }
    /* (and the shield actor on the VR shield right before its reader: the light's direction is turned into that actor's
       frame after this call, f_82754030; the same at the beam's aim and the charged shot. Whatever the game set it to since
       the calc, the Mirror sees one pose: vr_mirror_unit_update, hos_vr_mirror_bones) */
    float p[13];
    if (vr_shield_pose_now(c, p)) vr_mirror_actor_put(c, p, NULL);
    vr_shield_test_mirror(r == 0x82754068ULL ? 7 : 6);
}
/* (the instruction after each of those calls) the aim as the game had it */
void hos_vr_mirror_aim_done(Ctx *c) {
    (void)c;
    if (!vr_mirror_aim_saved.live) return;
    static int keep = -1;   /* (RX_VR_MIRROR_AIM_KEEP=1, research: the aim left written, as 7534585e did, for an A/B) */
    if (keep < 0) keep = vr_research_int("RX_VR_MIRROR_AIM_KEEP", 0);
    if (keep) { vr_mirror_aim_saved.live = 0; return; }
    vr_mirror_aim_saved.live = 0;
    for (int k = 0; k < 3; k++) recomp_store32(c, vr_mirror_aim_saved.combat + 0x17c0 + 4 * k, vr_mirror_aim_saved.was[k]);
}

/* ---- the Mirror Shield's own bones on the VR shield (vr/vr_game_hooks.py: after each call of the skeleton's world calc) ---
   The Mirror's reflections start on its own model: a reflected beam is made on the shield's bone Skl_Root (f_82753250) and
   aimed each frame from there (f_82753ab0), and the light and the glints are the shield's own effects. In first person the
   game has that model at game Link's hand, so the beam and the spot where it ends came out of his middle; the renderer
   used to move every effect within 0.6 m of that shield onto the VR one, which kept the beam on it but left its end
   behind, sliding as game Link turned (true-shield.md "Beam-end decal"). Now, while a VR hand holds the drawn Mirror
   Shield, its model's world matrices are put where the VR shield is drawn, right after the game calculates them, so the
   game itself casts from the VR shield and places the beam and its end together. Found by identity: the equipped shield
   actor is the Mirror (its name), its model's unit is the one being calculated, the bone is Skl_Root by name.
   Every bone of the model gets the same change (Skl_Root's world from the renderer's placement and its bind, the strap
   with it); absolute values every calc, nothing read back from the frame before (bones-study.md section 5). The world
   array's layout and the setter's flags are bones-study.md section 1's, as vr/body/bone_arm_host.c writes Link's arm.
   The shield ACTOR's own transform (+0x31c place, +0x328 rotation) is put there too, in the same write: the Mirror's AI
   turns its light's direction into that actor's frame (f_82754030: the aim against [owner +0x328], the owner f_80d8b5e0 =
   the AI's own, the shield actor) and its effects apply it in the model's, so with the model on the VR shield and the actor
   at game Link's hand the reflection pointed by the difference of the two: it worked at one facing of game Link only and
   its end moved with his walking direction (headset 2 Dec, 47fa0cdc). Natively the two are one pose; now they are again.
   RX_VR_MIRROR_BONES=0 (research builds): the game's own place, for an A/B. */
static volatile uint64_t vr_mirror_unit;     /* (the drawn Mirror Shield's model unit while a VR hand holds it, else 0) */
static volatile uint64_t vr_mirror_actor;    /* (its actor, the unit's owner) */
static volatile int64_t vr_mirror_unit_at;
static volatile int64_t vr_mirror_written, vr_mirror_sites[3];
typedef struct { float m[12]; } VrMirrorMat;   /* (3x4 row-major) */
static float vr_mirror_f(Ctx *c, uint64_t a) { const uint32_t b = recomp_load32(c, a); float f; memcpy(&f, &b, 4); return f; }
static uint16_t vr_mirror_u16(Ctx *c, uint64_t a) { return (uint16_t)(recomp_load32(c, a & ~3ULL) >> ((a & 3) * 8)); }
static VrMirrorMat vr_mirror_mul(const VrMirrorMat *a, const VrMirrorMat *b) {
    VrMirrorMat r;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++)
            r.m[i * 4 + j] = a->m[i * 4] * b->m[j] + a->m[i * 4 + 1] * b->m[4 + j] + a->m[i * 4 + 2] * b->m[8 + j];
        r.m[i * 4 + 3] += a->m[i * 4 + 3];
    }
    return r;
}
static int vr_mirror_inv(const VrMirrorMat *a, VrMirrorMat *out) {   /* (affine: the 3x3 may carry scale) */
    const float *m = a->m;
    const float c00 = m[5] * m[10] - m[6] * m[9], c01 = m[6] * m[8] - m[4] * m[10], c02 = m[4] * m[9] - m[5] * m[8];
    const float d = m[0] * c00 + m[1] * c01 + m[2] * c02;
    if (!isfinite(d) || fabsf(d) < 1e-9f) return 0;
    const float k = 1.0f / d;
    float *o = out->m;
    o[0] = c00 * k, o[1] = (m[2] * m[9] - m[1] * m[10]) * k, o[2] = (m[1] * m[6] - m[2] * m[5]) * k;
    o[4] = c01 * k, o[5] = (m[0] * m[10] - m[2] * m[8]) * k, o[6] = (m[2] * m[4] - m[0] * m[6]) * k;
    o[8] = c02 * k, o[9] = (m[1] * m[8] - m[0] * m[9]) * k, o[10] = (m[0] * m[5] - m[1] * m[4]) * k;
    for (int i = 0; i < 3; i++) o[i * 4 + 3] = -(o[i * 4] * m[3] + o[i * 4 + 1] * m[7] + o[i * 4 + 2] * m[11]);
    return 1;
}
static VrMirrorMat vr_mirror_read(Ctx *c, uint64_t w) {   /* (a world matrix: four columns of four floats) */
    VrMirrorMat r;
    for (int col = 0; col < 4; col++)
        for (int row = 0; row < 3; row++) r.m[row * 4 + col] = vr_mirror_f(c, w + 16ULL * col + 4ULL * row);
    return r;
}
static void vr_mirror_write(Ctx *c, uint64_t w, const VrMirrorMat *m) {   /* (each column's fourth float left: 0) */
    for (int col = 0; col < 4; col++)
        for (int row = 0; row < 3; row++) {
            uint32_t b;
            memcpy(&b, &m->m[row * 4 + col], 4);
            recomp_store32(c, w + 16ULL * col + 4ULL * row, b);
        }
}
static int vr_mirror_bone_is(Ctx *c, uint64_t bone, const char *want) {   /* (its name: u16 length, then the text) */
    const uint64_t s = recomp_load64(c, bone);
    const size_t n = strlen(want);
    if (s < HOS_HEAP_BASE || !hos_guest_range(s, 2 + n) || vr_mirror_u16(c, s) != n) return 0;
    for (size_t k = 0; k < n; k++)
        if ((char)(recomp_load32(c, (s + 2 + k) & ~3ULL) >> (((s + 2 + k) & 3) * 8)) != want[k]) return 0;
    return 1;
}

/* the shield actor's update (hos_vr_shield_actor_update): its unit published while a VR hand holds it as the renderer
   draws it there (first person, drawn by the game or beside the VR sword: vr/items/gear/held_gear.inc's test) */
static void vr_mirror_unit_update(Ctx *c, uint64_t actor) {
    static uint64_t named;   /* (the last actor named, and whether it is the Mirror) */
    static int mirror;
    if (actor != named) {
        char name[64];
        oot_vr_equipment_name(c, actor, 0x260, name);
        if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
        named = actor, mirror = !strcmp(name, "Weapon_Shield_Mirror");
    }
    static int on = -1;
    if (on < 0) on = vr_research_int("RX_VR_MIRROR_BONES", 1);
    const int held = (__atomic_load_n(&oot_vr_equipment_drawn_now, __ATOMIC_RELAXED) & 2) || hos_vr_sword_holder() >= 0;
    const uint64_t unit = on && mirror && held && hos_oot_vr_first_person() && vr_shield_drawn(NULL, NULL, NULL)
                              ? oot_vr_gear_resolve(c, actor) : 0;
    if (unit) hos_vr_held_keep(c, actor);   /* (its model is at the VR hand now, maybe nearer the eye than the near plane) */
    __atomic_store_n(&vr_mirror_actor, unit ? actor : 0, __ATOMIC_RELEASE);
    __atomic_store_n(&vr_mirror_unit_at, hos_now_ns(), __ATOMIC_RELEASE);
    if (__atomic_exchange_n(&vr_mirror_unit, unit, __ATOMIC_ACQ_REL) != unit) {
        static unsigned told;
        if (told++ < 24) {
            if (unit) hos_log("vr: Mirror Shield: its model %#llx follows the VR shield (the game casts from there)", (unsigned long long)unit);
            else hos_log("vr: Mirror Shield: its model left to the game");
        }
    }
}

/* the shield actor on the VR shield: its place the grip (world), its rotation the placement's axes with the scale taken out
   (row major, as the actor keeps it at +0x328); was: its face (rotation column 1) before the write. 0: not written */
static int vr_mirror_actor_put(Ctx *c, const float p[13], float was[3]) {
    const uint64_t actor = __atomic_load_n(&vr_mirror_actor, __ATOMIC_ACQUIRE);
    if (!actor || !hos_guest_range(actor + 0x31c, 0x30)) return 0;
    if (hos_now_ns() - __atomic_load_n(&vr_mirror_unit_at, __ATOMIC_ACQUIRE) > 150000000LL) return 0;
    float rot[9];
    for (int j = 0; j < 3; j++) {
        const float n = sqrtf(p[4 + j] * p[4 + j] + p[7 + j] * p[7 + j] + p[10 + j] * p[10 + j]);
        if (!(n > 1e-4f) || !isfinite(n)) return 0;
        for (int k = 0; k < 3; k++) rot[3 * k + j] = p[4 + 3 * k + j] / n;
    }
    if (!isfinite(p[1] + p[2] + p[3])) return 0;
    if (was) for (int k = 0; k < 3; k++) was[k] = vr_mirror_f(c, actor + 0x328 + 4ULL * (3 * k + 1));
    for (int k = 0; k < 3; k++) { uint32_t b; memcpy(&b, &p[1 + k], 4); recomp_store32(c, actor + 0x31c + 4ULL * k, b); }
    for (int k = 0; k < 9; k++) { uint32_t b; memcpy(&b, &rot[k], 4); recomp_store32(c, actor + 0x328 + 4ULL * k, b); }
    return 1;
}

/* after each call of the skeleton's world calc f_802cd9a0 (site 0 f_802cf7f0, the model calc; 1 f_802ce300; 2 f_802ca820),
   the unit just calculated: for the drawn Mirror Shield's, its bones put on the VR shield */
void hos_vr_gear_bind_calc(Ctx *c, uint64_t U);   /* (vr/items/gear/gear_bind_host.c: a gear model's attachment, fresh) */
void hos_vr_mirror_bones(Ctx *c, uint64_t U, int site) {
    hos_vr_gear_bind_calc(c, U);   /* (first: the game's own attachment, before the Mirror's bones are put on the VR shield) */
    if (!U || U != __atomic_load_n(&vr_mirror_unit, __ATOMIC_ACQUIRE)) return;
    if (hos_now_ns() - __atomic_load_n(&vr_mirror_unit_at, __ATOMIC_ACQUIRE) > 150000000LL) return;
    float p[13];
    if (!vr_shield_pose_now(c, p)) return;
    const uint64_t S = recomp_load64(c, U + 0xf8), res = S >= HOS_HEAP_BASE ? recomp_load64(c, S) : 0;
    const uint64_t w = S >= HOS_HEAP_BASE ? recomp_load64(c, S + 0x20) : 0;
    if (res < HOS_HEAP_BASE || w < HOS_HEAP_BASE || !hos_guest_range(res, 0x40)) return;
    const int nb = vr_mirror_u16(c, res + 0x38), ns = vr_mirror_u16(c, res + 0x3a), nr = vr_mirror_u16(c, res + 0x3c);
    const uint64_t bones = recomp_load64(c, res + 0x10), m2b = recomp_load64(c, res + 0x18), ib = recomp_load64(c, res + 0x20);
    if (nb <= 0 || nb > 16 || bones < HOS_HEAP_BASE || m2b < HOS_HEAP_BASE || !hos_guest_range(w, 64ULL * nb)) return;
    int root = -1, slot = -1;
    for (int i = 0; i < nb && root < 0; i++) if (vr_mirror_bone_is(c, bones + 0x58ULL * i, "Skl_Root")) root = i;
    for (int s = 0; s < ns + nr && s < 64 && root >= 0 && slot < 0; s++) if (vr_mirror_u16(c, m2b + 2ULL * s) == root) slot = s;
    if (root < 0 || slot < 0) {
        static unsigned told;
        if (told++ < 4) hos_log("vr: Mirror Shield: no Skl_Root with a palette slot in its model (%d bones): left to the game", nb);
        return;
    }
    /* Skl_Root's world: the renderer's placement (its palette entry, world x inverse bind) x the bind; a rigid slot's palette
       entry is the world itself. In the world array's space: relative to U+0x2d0 when U+0x2fc bit 8 */
    VrMirrorMat placed, bind, want;
    for (int r = 0; r < 3; r++) {
        for (int k = 0; k < 3; k++) placed.m[r * 4 + k] = p[4 + 3 * r + k];
        placed.m[r * 4 + 3] = p[1 + r];
    }
    if ((recomp_load32(c, U + 0x2fc) & 0x100u) != 0)
        for (int r = 0; r < 3; r++) placed.m[r * 4 + 3] -= vr_mirror_f(c, U + 0x2d0 + 4ULL * r);
    if (slot < ns) {
        VrMirrorMat inv;
        if (ib < HOS_HEAP_BASE) return;
        for (int j = 0; j < 12; j++) inv.m[j] = vr_mirror_f(c, ib + 48ULL * slot + 4ULL * j);
        if (!vr_mirror_inv(&inv, &bind)) return;
        want = vr_mirror_mul(&placed, &bind);
    } else want = placed;
    for (int j = 0; j < 12; j++) if (!isfinite(want.m[j])) return;
    /* the same change for every bone (the strap with the plate) */
    const VrMirrorMat was = vr_mirror_read(c, w + 64ULL * root);
    VrMirrorMat inv_was, change;
    if (!vr_mirror_inv(&was, &inv_was)) return;
    change = vr_mirror_mul(&want, &inv_was);
    for (int i = 0; i < nb; i++) {
        if (i == root) { vr_mirror_write(c, w + 64ULL * i, &want); continue; }
        const VrMirrorMat b = vr_mirror_read(c, w + 64ULL * i), moved = vr_mirror_mul(&change, &b);
        vr_mirror_write(c, w + 64ULL * i, &moved);
    }
    const uint32_t flags = recomp_load32(c, U + 0x10);   /* (U+0x12 |= 0x280: world changed, bounds stale, as the setter) */
    recomp_store32(c, U + 0x10, flags | (0x280u << 16));
    /* the actor with it (vr_mirror_actor_put) */
    float actor_face_was[3] = {0, 0, 0};
    vr_mirror_actor_put(c, p, actor_face_was);
    __atomic_fetch_add(&vr_mirror_written, 1, __ATOMIC_RELAXED);
    if (site >= 0 && site < 3) __atomic_fetch_add(&vr_mirror_sites[site], 1, __ATOMIC_RELAXED);
    static volatile int64_t said;
    const int64_t now = hos_now_ns();
    if (now - __atomic_load_n(&said, __ATOMIC_RELAXED) > 10000000000LL) {
        __atomic_store_n(&said, now, __ATOMIC_RELAXED);
        static volatile unsigned lines;
        const float dx = want.m[3] - was.m[3], dy = want.m[7] - was.m[7], dz = want.m[11] - was.m[11];
        const float fn = sqrtf(p[5] * p[5] + p[8] * p[8] + p[11] * p[11]);
        const float agree = fn > 1e-4f ? (actor_face_was[0] * p[5] + actor_face_was[1] * p[8] + actor_face_was[2] * p[11]) / fn : 0;
        if (__atomic_fetch_add(&lines, 1, __ATOMIC_RELAXED) < (vr_log_cap(3) > 3 ? 60u : 3u))   /* (3 in a player build: L9) */
            hos_log("vr: Mirror Shield: its %d bones and its actor on the VR shield (%lld writes; calc sites %lld %lld %lld); Skl_Root "
                    "bone %d slot %d%s moved %.2f m; the actor's face before the write against the VR face: cos %.2f", nb,
                    (long long)vr_mirror_written, (long long)vr_mirror_sites[0], (long long)vr_mirror_sites[1],
                    (long long)vr_mirror_sites[2], root, slot, slot < ns ? " (smooth)" : " (rigid)", sqrtf(dx * dx + dy * dy + dz * dz),
                    agree);
    }
}
