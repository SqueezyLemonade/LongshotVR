/* Hookshot VR: the Megaton Hammer in the VR hands (game side), first person (VR tab: Hammer in the hands, option 1050).

   Adult Link's Megaton Hammer is the game's own item and actor; the VR mod moves it to the VR hand, as it does the Deku
   Stick (vr/items/deku_stick/deku_stick_host.c), and its swing hits as the VR sword's does: the Blade's own stroke and
   contact set the game's attack up on Link's SensorHit (vr/items/sword/blade_hits.inc, the hammer's row), no swing of
   Link's. The controls (a grip takes it out, letting go puts it away) are vr/input/controllers_host.c vr_hammer; its
   model in the VR hand is vr/items/hammer/held_hammer.inc.

   What is known (game 1.1.1, the player's own files, read-only, 26 Nov; research/night-hammer.md):
   - Taken out, the hammer is the actor Weapon_Hammer (pack Pack/Actor/Weapon_Hammer.pack.zs, model Item_Hammer), held in
     Link's SubWeapon slot as the Deku Stick is (sword-hit-calls.md section 4: WeaponType LargeSword, hold Hammer, BaseAttack
     3, DamageType Hammer). Its attack sensor Item_Hammer_AtkPlayer sits on its head (z 1.0-1.1 m, x -0.2, r about 0.32),
     tracking the actor (as every weapon's): placed on the VR hand, it is where the VR head is.
   - The model (Item_Hammer, one rigid matrix: Skl_Root 0.555 m up z): the handle z -0.18 to 0.63 m, a knob below it, the
     head z 0.72 to 1.33 m, its striking face toward +x, its spike toward -x. The VR hand holds it just above the knob
     (HAMMER_GRIP in vr/tools/generate/hand_sockets.py), so the actor is placed kVrHammerGripZ up the fist.
   - Taken out and swung (headless 26 Nov, RX_VR_HAMMER_TEST, h1-h8 in research/night-hammer.md): the hammer sits in
     Link's EquipmentUser slot 1 while selected, not out; the game's per-slot draw (f_806d6820) leaves it in. Its item
     button (ZR) with the hammer away takes it out AND swings: action state 0 -> 0x8, his main slot asks 0x70, 0x408, the
     attack set up from his animation with AttackTypes 107 and 116 (direction 2, mask 0). With it out, ZR (or a 0x70 of
     ours) does nothing, and the attack button (WEST) puts it away and slashes with the sword, as with the stick.
     AttackType 107 set up by us on a VR stroke (the Blade's way, mask 1 or 0) is refused: 107 is taken for the row of
     Link's fist (At Punch_L) the swing sets up beside the hammer's own (blade_hits.inc kVrAtkHammer).
   So: the grip's take is ZR, its swing refused (blade_hits.inc hos_vr_action_request: his 0x70 made 0x28 while a VR hand
   holds it; not the sword's stance, whose forced Drawn kept the hammer in), so it comes out with no swing. Its hits are the Blade's (vr_blade_weapon_update,
   as the stick's): its stroke measured in the room with the hammer's own Swing arc and Swing speed rows (options 1051,
   1052), the contact swept along its head, the game's attack set up with the hammer's row (AttackType 116, the Weapon
   sensor in the SubWeapon slot, DamageType Hammer: enemies, rusted switches, pegs, rocks the game's own way).
   The first build's swing (the game's put-away, then ZR: its take swings) is gone: two swings close together raced it,
   the hammer vanished and stopped (headset 26 Nov), and the user wants a hit like the sword's, no swing of Link's.

   Game-side code, included by host/hos_main.c (its VR HOOK block) after vr/items/deku_stick/deku_stick_host.c; it uses
   vr/items/sword/sword_host.c (vr_held_blade_pose, blade_hits.inc's stroke) and the equipment readers. Not compiled on its
   own. */
#define kVrHammerActorName "Weapon_Hammer"
#define kVrHammerItemName "Item_Hammer"     /* (its model's name: accepted too, in case the name read is that one) */
#define kVrHammerGripZ 0.08f                /* (m: the hammer's origin this far up the fist from the VR hand: -HAMMER_GRIP[2]) */
int hos_vr_hammer_holder(void);             /* (vr/input/controllers_host.c: the VR hand holding the hammer, or -1) */

static volatile uint64_t oot_vr_hammer_actor;    /* the game's hammer actor in Link's equipment slots, while out (0: none) */
static volatile int oot_vr_hammer_out_now;       /* the game has it out (its Equipment state 1) */
static volatile int oot_vr_hammer_slot = -1;     /* the EquipmentUser slot it is in (-1: not found) */
int hos_vr_hammer_out(void) { return __atomic_load_n(&oot_vr_hammer_out_now, __ATOMIC_RELAXED); }
int hos_vr_hammer_slot(void) { return __atomic_load_n(&oot_vr_hammer_slot, __ATOMIC_RELAXED); }
/* (vr/input/controllers_host.c vr_hammer, any thread) its slot drawn by the game's own per-slot draw, f_806d6820(Link's
   EquipmentUser, slot) (as blade_hits.inc draws the stick's), on Link's next update; always 1 */
static volatile int oot_vr_hammer_draw_wanted;
int hos_vr_hammer_draw(void) { __atomic_store_n(&oot_vr_hammer_draw_wanted, 1, __ATOMIC_RELEASE); return 1; }

/* The hammer actor in Link's EquipmentUser slots (as deku_stick_host.c's oot_vr_stick_find reads them), or 0; *out: its
   Equipment component says it is out; *slot: which slot */
static uint64_t oot_vr_hammer_find(Ctx *c, int *out, int *slot, int list) {
    *out = 0, *slot = -1;
    const uint64_t player = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    if (!oot_vr_equipment_ptr(player, 0x278)) return 0;
    const uint64_t components = recomp_load64(c, player + 0x270);
    const uint64_t user = oot_vr_equipment_ptr(components, 0x208) ? recomp_load64(c, components + 0x200) : 0;
    if (!oot_vr_equipment_ptr(user, 0x13c4)) return 0;
    for (int s = 0; s < 8; s++) {
        const uint64_t handle = user + 0x20 + 0x18 * (uint64_t)s;
        const uint32_t generation = recomp_load32(c, handle + 0x10);
        const uint64_t entry = recomp_load64(c, handle + 8);
        if (generation == UINT32_MAX || !oot_vr_equipment_ptr(entry, 0x50) || recomp_load32(c, entry + 0x48) != generation) continue;
        const uint64_t actor = recomp_load64(c, entry + 0x40);
        if (!oot_vr_equipment_ptr(actor, 0x278)) continue;
        const uint32_t life = recomp_load32(c, actor + 0x2c);
        if (life >= 7 && life < 12) continue;   /* (being destroyed: as the equipment reader) */
        char name[64];
        oot_vr_equipment_name(c, actor, 0x260, name);
        if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
        if (list) hos_log("vr: hammer: not found; Link's equipment slot %d holds %s", s, name[0] ? name : "(no name)");
        if (strcmp(name, kVrHammerActorName) && strcmp(name, kVrHammerItemName)) continue;
        const uint64_t parts = recomp_load64(c, actor + 0x270);
        const uint64_t equipment = oot_vr_equipment_ptr(parts, 0x1e0) ? recomp_load64(c, parts + 0x1d8) : 0;
        if (oot_vr_equipment_ptr(equipment, 0xa0))
            *out = (recomp_load8(c, equipment + 0x98) & 1) &&
                   (recomp_load32(c, equipment + 0x9c) == 1 || (recomp_load8(c, user + 0x13bc + s) & 2));
        *slot = s;
        return actor;
    }
    return 0;
}

/* ---- The research run, headless (RX_VR_HAMMER_TEST=1, on a COPIED save, research builds): once adult Link's save is
   loaded, the hammer given if the save has none (the debug tools' pouch edit) and selected by the game's own call, as the
   VR radial selects it (as the boomerang's test) */
#if defined(HOOKSHOT_VR_RESEARCH) && (defined(_WIN32) || defined(__linux__))
static void vr_hammer_research(Ctx *c, int64_t now) {
    static int test = -1, given, selected;
    static int64_t loaded_at;
    if (test < 0) test = vr_research_int("RX_VR_HAMMER_TEST", 0);
    if (test != 1 || selected) return;
    int child = 1;
    if (!oot_gamedata_bool(c, 0xcea220d3u, &child) || child) { loaded_at = 0; return; }   /* (adult only: the age switch first) */
    const int have = oot_pouch_count(c, kVrHammerItemName);
    if (have < 0) return;
    if (!loaded_at) loaded_at = now;
    if (!given && now - loaded_at > 5000000000LL) {   /* (the save settled) */
        given = 1;
        if (have == 0) hos_log("vr: hammer test: given (status %d)", oot_pouch_change(c, kVrHammerItemName, 1));
        else hos_log("vr: hammer test: owned already (%d)", have);
    }
    if (given && now - loaded_at > 7000000000LL) {
        selected = 1;
        const uint64_t slot = recomp_load64(c, 0x84c9e0d0ULL);
        const uint64_t pouch = slot >= 0x80000000ULL && !(slot & 7) && hos_guest_range(slot, 8) ? recomp_load64(c, slot) : 0;
        A64Fn change = a64_lookup(0x81231c00ULL);   /* (pouch_assignableitem_change, as vr/menu/radial_host.c) */
        if (pouch >= HOS_HEAP_BASE && change) {
            const Ctx saved = *c;
            c->x[31] = (c->x[31] - 0x100) & ~0xfULL;
            c->x[0] = pouch, c->x[1] = 0, c->x[2] = 7, c->x[3] = 0, c->x[4] = 1;   /* (adult, item 7: the Hammer, radial_items.h) */
            change(c);
            *c = saved;
            hos_log("vr: hammer test: selected");
        }
        oot_vr_note_selected_item(c);
    }
}
/* (the same run) the hammer's targets near Link, each logged when it moves (a peg driven in, a switch pressed down, a rock
   gone): Obj_FireTemple_HammerSlipPillar (the pegs), Obj_HammerSwitch (rusted switches), Obj_BrokenRock; names read once
   an actor, bounded */
#define kVrHammerSeen 64
static void vr_hammer_research_target(Ctx *c, uint64_t actor) {
    static int test = -1;
    if (test < 0) test = vr_research_int("RX_VR_HAMMER_TEST", 0);
    if (test != 1 || !hos_guest_range(actor + 796, 12)) return;
    {   /* (only within 6 m of Link: a map has hundreds of actors) */
        float d2 = 0;
        for (int k = 0; k < 3; k++) { const float e = vr_bomb_f(c, actor + 796 + 4 * k) - vr_link_pos[k]; d2 += e * e; }
        if (!(d2 < 36.0f)) return;
    }
    static uint64_t seen[kVrHammerSeen];
    static int kind[kVrHammerSeen];   /* (1 not one, 2 one) */
    static float at[kVrHammerSeen][3];
    static unsigned next, told;
    int i = 0;
    while (i < kVrHammerSeen && seen[i] != actor) i++;
    if (i == kVrHammerSeen) {
        char name[64];
        oot_vr_equipment_name(c, actor, 0x260, name);
        if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
        i = next++ % kVrHammerSeen, seen[i] = actor;
        kind[i] = !strncmp(name, "Obj_FireTemple_HammerSlipPillar", 31) || !strncmp(name, "Obj_HammerSwitch", 16) ||
                  !strncmp(name, "Obj_BrokenRock", 14) ? 2 : 1;
        for (int k = 0; k < 3; k++) at[i][k] = vr_bomb_f(c, actor + 796 + 4 * k);
        if (kind[i] == 2 && told < 200)
            told++, hos_log("vr: hammer test: target %s %#llx at %.2f %.2f %.2f (Link at %.2f %.2f %.2f)", name,
                            (unsigned long long)actor, at[i][0], at[i][1], at[i][2], vr_link_pos[0], vr_link_pos[1], vr_link_pos[2]);
        return;
    }
    if (kind[i] != 2) return;
    float p[3];
    for (int k = 0; k < 3; k++) p[k] = vr_bomb_f(c, actor + 796 + 4 * k);
    const float d = fabsf(p[0] - at[i][0]) + fabsf(p[1] - at[i][1]) + fabsf(p[2] - at[i][2]);
    if (d > 0.02f && told < 200) {
        told++, hos_log("vr: hammer test: target %#llx MOVED %.2f %.2f %.2f -> %.2f %.2f %.2f", (unsigned long long)actor,
                        at[i][0], at[i][1], at[i][2], p[0], p[1], p[2]);
        memcpy(at[i], p, sizeof p);
    }
}
#else
static void vr_hammer_research(Ctx *c, int64_t now) { (void)c, (void)now; }
static void vr_hammer_research_target(Ctx *c, uint64_t actor) { (void)c, (void)actor; }
#endif

/* (host/hos_main.c hos_oot_lift_player, VR HOOK: every actor's movement update) Link's update: which hammer actor is out,
   logged once per change. The hammer's update: placed on the VR hand while one holds it, its swing and contact the Blade's. */
void hos_vr_hammer_actor_update(Ctx *c, uint64_t actor) {
    if (!actor) return;
    if (actor == __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED)) {
        int hos_vr_hammer_selected(void);
        vr_hammer_research(c, hos_now_ns());   /* (headless only: RX_VR_HAMMER_TEST) */
        int out = 0, slot = -1;
        const int on = rx_option(1050, 0) && hos_vr_hammer_selected();
        uint64_t hammer = on ? oot_vr_hammer_find(c, &out, &slot, 0) : 0;
        if (__atomic_exchange_n(&oot_vr_hammer_draw_wanted, 0, __ATOMIC_ACQUIRE) && on && hammer && !out && slot >= 0) {
            const uint64_t parts = recomp_load64(c, actor + 0x270);
            const uint64_t user = oot_vr_equipment_ptr(parts, 0x208) ? recomp_load64(c, parts + 0x200) : 0;
            static unsigned told;
            if (oot_vr_equipment_ptr(user, 0x13c4)) {
                if (told++ < 20) hos_log("vr: hammer: drawn by the game's own call: f_806d6820(EquipmentUser, %d), action state %#x",
                                         slot, hos_vr_link_action());
                vr_blade_call(c, kVrDrawSlot, user, (uint64_t)slot, 0, NULL, 0);
            }
        }
        {   /* (bounded: the hammer selected and a VR hand holding it, but no hammer in his slots: what the slots hold, once a
               second at most, 4 times a run, so a different actor name shows in the log) */
            static int64_t listed_at;
            static unsigned lists;
            const int64_t now = hos_now_ns();
            if (!hammer && on && hos_vr_hammer_holder() >= 0 && lists < 4 && now - listed_at > 1000000000LL)
                lists++, listed_at = now, hammer = oot_vr_hammer_find(c, &out, &slot, 1);
        }
        static uint64_t hammer_was;
        static int out_was, slot_was = -2;
        if (hammer != hammer_was || out != out_was || slot != slot_was)
            hos_log("vr: hammer: %s%s (actor %#llx, slot %d, action state %#x)", hammer ? "the game's hammer " : "no hammer",
                    hammer ? (out ? "out in Link's hand" : "not out") : "", (unsigned long long)hammer, slot, hos_vr_link_action());
        hammer_was = hammer, out_was = out, slot_was = slot;
        {   /* (while a VR hand holds it: Link's action state when it changes, bounded: the states of the game's own swing) */
            static uint32_t action_was;
            static unsigned told;
            const uint32_t action = hos_vr_link_action();
            if (hos_vr_hammer_holder() >= 0 && action != action_was && told < 200)
                told++, hos_log("vr: hammer: action state %#x -> %#x%s", action_was, action, out ? "" : " (not out)");
            action_was = action;
        }
        __atomic_store_n(&oot_vr_hammer_slot, slot, __ATOMIC_RELAXED);
        __atomic_store_n(&oot_vr_hammer_out_now, out, __ATOMIC_RELAXED);
        __atomic_store_n(&oot_vr_hammer_actor, out ? hammer : 0, __ATOMIC_RELAXED);
        /* (its model kept from the game's near-plane test while a VR hand holds it: the hookshot's slot, as the stick's, never
           two at once (one item is selected), vr/items/gear/gear_near_host.c) */
        if (out && hos_vr_hammer_holder() >= 0) {
            static int64_t looked;
            static uint64_t model;
            const int64_t now = hos_now_ns();
            if (now - looked > 300000000LL) looked = now, model = oot_vr_gear_resolve(c, hammer);
            __atomic_store_n(&oot_vr_gear_hook_model, model, __ATOMIC_RELEASE);
            __atomic_store_n(&oot_vr_gear_hook_time, now, __ATOMIC_RELEASE);
        }
        return;
    }
    vr_hammer_research_target(c, actor);   /* (headless only: RX_VR_HAMMER_TEST) */
    if (actor != __atomic_load_n(&oot_vr_hammer_actor, __ATOMIC_RELAXED)) return;
    static int64_t logged;
    static float set_at[3];
    static int have_set;
    const int hand = hos_vr_hammer_holder();
    if (hand < 0 || !hos_vr_hammer_out() || !rx_option(1050, 0)) { have_set = 0; return; }
    const int64_t now = hos_now_ns();
    if (have_set && now - logged > 1000000000LL) {   /* (once a second: did the last placement hold until this update?) */
        float p[3];
        for (int k = 0; k < 3; k++) p[k] = vr_bomb_f(c, actor + 796 + 4 * k);
        hos_log("vr: hammer actor: placed at %.2f %.2f %.2f, found at %.2f %.2f %.2f next update", set_at[0], set_at[1],
                set_at[2], p[0], p[1], p[2]);
        logged = now;
    }
    float origin[3], rot[9];
    if (!vr_held_blade_pose(hand, origin, rot)) return;
    for (int k = 0; k < 3; k++) origin[k] += rot[3 * k + 2] * kVrHammerGripZ;   /* (up the fist: rot's third column, the handle) */
    vr_blade_weapon_update(c, actor, hand, origin, rot);   /* (Sword hits: Blade, blade_hits.inc: its swings hit, held where they touched) */
    vr_bomb_place(c, actor, origin, rot);
    memcpy(set_at, origin, sizeof set_at), have_set = 1;
    {   /* (where the game's own damage sensor sits, Item_Hammer_AtkPlayer: x -0.2, z 1.0-1.1 of the actor, beside the drawn
           head's middle, model (-0.11, 0, 1.02): held_hammer.inc logs that one. Once a second for 10 s a take, each hand) */
        static int64_t told_at, taken_at;
        static int hand_was = -1;
        if (hand != hand_was) hand_was = hand, taken_at = now;
        if (now - taken_at < 10000000000LL && now - told_at > 1000000000LL) {
            told_at = now;
            float sensor[3], head[3];
            for (int k = 0; k < 3; k++)
                sensor[k] = origin[k] - 0.2f * rot[3 * k] + 1.05f * rot[3 * k + 2], head[k] = origin[k] - 0.11f * rot[3 * k] + 1.02f * rot[3 * k + 2];
            hos_log("vr: hammer: the game's damage sensor at %.2f %.2f %.2f (%s hand; its actor's own head middle %.2f %.2f %.2f)",
                    sensor[0], sensor[1], sensor[2], hand ? "right" : "left", head[0], head[1], head[2]);
        }
    }
}
