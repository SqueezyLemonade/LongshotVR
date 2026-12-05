/* Hookshot VR: what hangs on Link, by the game's own model bind (game side). docs/vr-knowledge/research/gear-on-body.md.

   Link's sword, shield, sheath, Deku Stick, ocarina and its holder (and whatever else the game binds to him) are each an
   actor whose ModelBind component (its components +0x18) holds the bound parent (+0x80 its id) and the bone by name (+0x88:
   "Pod_A" on his back, "Pod_B" at his belt, "Weapon_L" / "Weapon_R" in his hands), and places the model there each frame
   (Longshot game-core layout/attach.rs; the headless probe, 2 Dec: every one of them bound to Link so, the bone changing as
   the game draws or stows it). The renderer placed these by learning each one's place against game Link's bones from
   distance and stillness, which the game's own animations (doors, chests, loading zones) fooled.

   Here, for each actor bound to Link:
   - its actor update (hos_vr_gear_bind_actor, from vr/items/shield/shield_host.c's per-actor update) records it with its
     model's unit and the bone's palette slot in Link's skeleton: the bone by its name, then up its parents to the first
     one with a palette slot (Pod_A, Pod_B and the Weapon sockets have none);
   - right after its model's world calc (hos_vr_gear_bind_calc, from the skeleton calc's game hooks: shield_host.c
     hos_vr_mirror_bones), with its bones and Link's fresh from the same frame, its attachment is worked out as the game
     has it: the item's first palette matrix against Link's palette matrix of that slot (A = inv(Link's) x the item's,
     both as the palette builder makes them: world x inverse bind, or the world for a rigid slot), and handed to the
     renderer with the two palette buffers the item's draws bind ([pool + 8] + the block's offset; a pool begins with the
     text POOL), rx_vr_gear_bind. The renderer puts the item's first matrix at the VR body's same slot x A: the game's own
     place on the VR body, whatever its animation does. No distance, no stillness.
   - and the same for each of its palette matrices: a skinned model on Link's own bones (the Iron and Hover Boots: Leg_1_L,
     Ankle_L, Toe_L ... with flaps of their own, Ph_Boots_*) follows his bone of the same name, each matrix by its own
     attachment K_i = inv(Link's palette matrix of that bone's slot) x its palette matrix i; a bone of its own (a flap) by
     its nearest parent of a name his skeleton has; a rigid model (a sword, a shield) by the bind's bone, as A. Bound
     with no bone named (a bind to several bones: the boots), the per-matrix slots alone.
   Not compiled on its own: included by host/hos_main.c after shield_host.c (its matrix helpers). */

void rx_vr_gear_bind(uint64_t addr0, uint64_t addr1, uint32_t bytes, int slot, int adult, const float a[12], const char *name,
                     int n, const int16_t *slots, const float *k);

#define kGearBinds 16
#define kGearPoolMagic 0x224c4f4f50ULL   /* ("POOL\"": a palette pool's first word) */
typedef struct {
    volatile uint64_t actor, unit;
    volatile int slot;            /* (Link's palette slot the bone hangs from; -1 none) */
    volatile uint64_t skel;       /* (Link's skeleton that slot is of: a new one, the age switch, finds it again) */
    volatile int64_t at;          /* (its last actor update) */
    char name[64];   /* (oot_vr_equipment_name's) */
    char bone[48];
    uint64_t map_res, map_skel;  /* (the item's skeleton resource and Link's skeleton map[] was made for) */
    int n;                        /* (its palette matrices, at most kGearMatrices) */
    int16_t map[64];              /* (each palette matrix's Link palette slot, by bone name; -1: the bind's) */
} VrGearBind;
#define kGearMatrices 64
static VrGearBind vr_gear_binds[kGearBinds];

/* a bone's name (u16 length, then the text) is `want` */
static int vr_gear_bone_named(Ctx *c, uint64_t bone, const char *want) { return vr_mirror_bone_is(c, bone, want); }

/* the bind's bone name: +0x88 a pointer to the text, or the text */
static void vr_gear_text(Ctx *c, uint64_t at, char out[48]) {
    memset(out, 0, 48);
    const uint64_t p = hos_guest_range(at, 8) ? recomp_load64(c, at) : 0;
    const uint64_t src = p >= 0x80000000ULL && hos_guest_range(p, 48) ? p : at;
    for (int i = 0; i < 47 && hos_guest_range(src + i, 1); i++) {
        const unsigned ch = (recomp_load32(c, (src + i) & ~3ULL) >> (((src + i) & 3) * 8)) & 0xff;
        if (!ch) break;
        if (ch < 33 || ch > 126) { out[0] = 0; return; }
        out[i] = (char)ch;
    }
}

/* the model's skeleton of a unit, and its resource */
static uint64_t vr_gear_skel(Ctx *c, uint64_t U) {
    return U >= HOS_HEAP_BASE && hos_guest_range(U + 0xf8, 8) ? recomp_load64(c, U + 0xf8) : 0;
}
static uint64_t vr_gear_res(Ctx *c, uint64_t S) {
    const uint64_t r = S >= HOS_HEAP_BASE && hos_guest_range(S, 0x40) ? recomp_load64(c, S) : 0;
    return r >= HOS_HEAP_BASE && hos_guest_range(r, 0x40) ? r : 0;
}

/* Link's palette slot for a bone of his by name: the bone, else its nearest parent with one; -1 none */
static int vr_gear_link_slot(Ctx *c, uint64_t S, const char *bone_name) {
    const uint64_t res = vr_gear_res(c, S);
    if (!res) return -1;
    const int nb = vr_mirror_u16(c, res + 0x38), ns = vr_mirror_u16(c, res + 0x3a), nr = vr_mirror_u16(c, res + 0x3c);
    const uint64_t bones = recomp_load64(c, res + 0x10), m2b = recomp_load64(c, res + 0x18);
    if (nb <= 0 || nb > 1024 || bones < HOS_HEAP_BASE || m2b < HOS_HEAP_BASE) return -1;
    int b = -1;
    for (int i = 0; i < nb && b < 0; i++) if (vr_gear_bone_named(c, bones + 0x58ULL * i, bone_name)) b = i;
    for (int depth = 0; b >= 0 && depth < 64; depth++) {
        for (int s = 0; s < ns + nr && s < 512; s++) if (vr_mirror_u16(c, m2b + 2ULL * s) == b) return s;
        b = (int16_t)vr_mirror_u16(c, bones + 0x58ULL * b + 0x22);
    }
    return -1;
}

/* a palette matrix as the game's palette builder makes it, absolute (the unit's origin added back): slot s of skeleton S */
static int vr_gear_palette(Ctx *c, uint64_t U, uint64_t S, int s, VrMirrorMat *out) {
    const uint64_t res = vr_gear_res(c, S), w = S && hos_guest_range(S + 0x20, 8) ? recomp_load64(c, S + 0x20) : 0;
    if (!res || w < HOS_HEAP_BASE) return 0;
    const int nb = vr_mirror_u16(c, res + 0x38), ns = vr_mirror_u16(c, res + 0x3a), nr = vr_mirror_u16(c, res + 0x3c);
    const uint64_t m2b = recomp_load64(c, res + 0x18), ib = recomp_load64(c, res + 0x20);
    if (s < 0 || s >= ns + nr || m2b < HOS_HEAP_BASE) return 0;
    const int b = vr_mirror_u16(c, m2b + 2ULL * s);
    if (b < 0 || b >= nb || !hos_guest_range(w + 64ULL * b, 64)) return 0;
    VrMirrorMat m = vr_mirror_read(c, w + 64ULL * b);
    if ((recomp_load32(c, U + 0x2fc) & 0x100u) != 0)
        for (int r = 0; r < 3; r++) m.m[r * 4 + 3] += vr_mirror_f(c, U + 0x2d0 + 4ULL * r);
    if (s < ns) {
        VrMirrorMat inv;
        if (ib < HOS_HEAP_BASE) return 0;
        for (int j = 0; j < 12; j++) inv.m[j] = vr_mirror_f(c, ib + 48ULL * s + 4ULL * j);
        m = vr_mirror_mul(&m, &inv);
    }
    for (int j = 0; j < 12; j++) if (!isfinite(m.m[j])) return 0;
    *out = m;
    return 1;
}

/* every actor's update: one bound to Link recorded (its unit, the bone's slot in his skeleton) */
void hos_vr_gear_bind_actor(Ctx *c, uint64_t actor) {
    const uint64_t player = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    if (!player || !actor || actor == player || !hos_guest_range(actor + 0x270, 8) || !hos_guest_range(player + 0x18, 4)) return;
    const uint64_t comps = recomp_load64(c, actor + 0x270);
    const uint64_t mb = comps >= HOS_HEAP_BASE && hos_guest_range(comps + 0x18, 8) ? recomp_load64(c, comps + 0x18) : 0;
    if (mb < HOS_HEAP_BASE || !hos_guest_range(mb, 0x1a8)) return;
    /* (bound to Link: his id; or bound to an actor that is bound to him, one step: a worn mask may hang on his head piece,
       not on him, headset 3 Dec: the mask drawn on game Link's head. The parent through the link: +0x78 its handle object,
       whose +0x40 is the actor while its +0x48 is still the id at +0x80, the engine's own stale test) */
    const uint32_t link_id = recomp_load32(c, player + 0x18), parent_id = recomp_load32(c, mb + 0x80);
    if (parent_id != link_id) {
        const uint64_t h = recomp_load64(c, mb + 0x78);
        const uint64_t parent = h >= HOS_HEAP_BASE && hos_guest_range(h, 0x50) && recomp_load32(c, h + 0x48) == parent_id ? recomp_load64(c, h + 0x40) : 0;
        if (!parent || parent == actor || !hos_guest_range(parent + 0x270, 8)) return;
        const uint64_t pc = recomp_load64(c, parent + 0x270);
        const uint64_t pmb = pc >= HOS_HEAP_BASE && hos_guest_range(pc + 0x18, 8) ? recomp_load64(c, pc + 0x18) : 0;
        if (pmb < HOS_HEAP_BASE || !hos_guest_range(pmb, 0x88) || recomp_load32(c, pmb + 0x80) != link_id) return;
        static unsigned told;
        if (told++ < 16) {
            char name[64], pname[64];
            oot_vr_equipment_name(c, actor, 0x260, name);
            oot_vr_equipment_name(c, parent, 0x260, pname);
            hos_log("vr: gear: %s bound to %s, itself bound to Link: his gear", name[0] ? name : "?", pname[0] ? pname : "?");
        }
    }
    const uint64_t U = oot_vr_gear_resolve(c, actor), link_U = oot_vr_gear_resolve(c, player);
    const uint64_t link_S = vr_gear_skel(c, link_U);
    if (!U || !link_S) return;
    char bone[48];
    vr_gear_text(c, mb + 0x88, bone);   /* (empty: a bind to several bones, the boots; their matrices map by name alone) */
    /* its entry: this actor's, or a free or stale one */
    const int64_t now = hos_now_ns();
    VrGearBind *e = NULL;
    for (int i = 0; i < kGearBinds && !e; i++) if (vr_gear_binds[i].actor == actor) e = &vr_gear_binds[i];
    for (int i = 0; i < kGearBinds && !e; i++)
        if (!vr_gear_binds[i].actor || now - vr_gear_binds[i].at > 2000000000LL) e = &vr_gear_binds[i];
    if (!e) return;
    const int changed = e->actor != actor || e->unit != U || strcmp(e->bone, bone) || e->skel != link_S;
    if (changed) {
        __atomic_store_n(&e->unit, 0, __ATOMIC_RELEASE);   /* (not read meanwhile) */
        e->actor = actor;
        memcpy(e->bone, bone, sizeof e->bone);
        oot_vr_equipment_name(c, actor, 0x260, e->name);
        if (!e->name[0]) oot_vr_equipment_name(c, actor, 0x20, e->name);
        e->slot = bone[0] ? vr_gear_link_slot(c, link_S, bone) : -1;
        e->map_res = 0;   /* (its matrices mapped again at the next calc) */
        e->skel = link_S;
        static unsigned told;
        if (told++ < 48) hos_log("vr: gear: %s bound to Link's %s (his palette slot %d)", e->name[0] ? e->name : "?", bone, e->slot);
        __atomic_store_n(&e->unit, U, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&e->at, now, __ATOMIC_RELEASE);
}

/* each palette matrix of the item's skeleton S: Link's palette slot of the bone of its name, else of its nearest parent's
   name that his skeleton has; -1 none (the bind's slot then). Not by the names Root and Skl_Root (every model's own root) */
static void vr_gear_map(Ctx *c, VrGearBind *e, uint64_t S, uint64_t link_S) {
    const uint64_t res = vr_gear_res(c, S);
    e->n = 0;
    if (!res) return;
    const int nb = vr_mirror_u16(c, res + 0x38), ns = vr_mirror_u16(c, res + 0x3a), nr = vr_mirror_u16(c, res + 0x3c);
    const uint64_t bones = recomp_load64(c, res + 0x10), m2b = recomp_load64(c, res + 0x18);
    if (nb <= 0 || nb > 512 || bones < HOS_HEAP_BASE || m2b < HOS_HEAP_BASE) return;
    const int n = ns + nr < kGearMatrices ? ns + nr : kGearMatrices;
    int mapped = 0;
    for (int i = 0; i < n; i++) {
        int b = vr_mirror_u16(c, m2b + 2ULL * i), slot = -1;
        for (int depth = 0; b >= 0 && b < nb && depth < 32 && slot < 0; depth++) {
            char name[48];
            const uint64_t np = recomp_load64(c, bones + 0x58ULL * b);
            memset(name, 0, sizeof name);
            const int len = np >= HOS_HEAP_BASE && hos_guest_range(np, 2) ? vr_mirror_u16(c, np) : 0;
            for (int k = 0; k < len && k < 47; k++) name[k] = (char)(recomp_load32(c, (np + 2 + k) & ~3ULL) >> (((np + 2 + k) & 3) * 8));
            if (name[0] && strcmp(name, "Root") && strcmp(name, "Skl_Root")) slot = vr_gear_link_slot(c, link_S, name);
            b = (int16_t)vr_mirror_u16(c, bones + 0x58ULL * b + 0x22);
        }
        e->map[i] = (int16_t)slot;
        mapped += slot >= 0;
    }
    e->n = n, e->map_res = res, e->map_skel = link_S;
    static unsigned told;
    if (told++ < 24) hos_log("vr: gear: %s: %d palette matrices, %d of them on Link's bones of their names", e->name, n, mapped);
}

/* after a unit's world calc: a gear model's attachment to Link, from both skeletons as the game has them now */
void hos_vr_gear_bind_calc(Ctx *c, uint64_t U) {
    if (!U) return;
    VrGearBind *e = NULL;
    for (int i = 0; i < kGearBinds && !e; i++) if (__atomic_load_n(&vr_gear_binds[i].unit, __ATOMIC_ACQUIRE) == U) e = &vr_gear_binds[i];
    if (!e || hos_now_ns() - __atomic_load_n(&e->at, __ATOMIC_ACQUIRE) > 500000000LL) return;
    const uint64_t player = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    const uint64_t link_U = player ? oot_vr_gear_resolve(c, player) : 0, link_S = vr_gear_skel(c, link_U), S = vr_gear_skel(c, U);
    if (!link_S || !S || link_S != e->skel) return;
    if (e->map_res != vr_gear_res(c, S) || e->map_skel != link_S) vr_gear_map(c, e, S, link_S);
    /* each palette matrix's attachment K_i, on its bone's slot or the bind's; A (the first matrix's on the bind's slot) */
    static _Thread_local int16_t slots[kGearMatrices];
    static _Thread_local float k[kGearMatrices * 12];
    float a[12];
    int have_a = 0;
    for (int i = 0; i < e->n; i++) {
        const int slot = e->map[i] >= 0 ? e->map[i] : e->slot;
        VrMirrorMat link_pal, item_pal, inv, m;
        slots[i] = -1;
        if (slot < 0 || !vr_gear_palette(c, link_U, link_S, slot, &link_pal) || !vr_gear_palette(c, U, S, i, &item_pal) ||
            !vr_mirror_inv(&link_pal, &inv))
            continue;
        m = vr_mirror_mul(&inv, &item_pal);
        slots[i] = (int16_t)slot;
        memcpy(k + 12 * i, m.m, sizeof m.m);
    }
    if (e->slot >= 0 && e->n > 0) {
        VrMirrorMat link_pal, item_pal, inv, m;
        if (vr_gear_palette(c, link_U, link_S, e->slot, &link_pal) && vr_gear_palette(c, U, S, 0, &item_pal) && vr_mirror_inv(&link_pal, &inv))
            m = vr_mirror_mul(&inv, &item_pal), memcpy(a, m.m, sizeof a), have_a = 1;
    }
    if (!have_a) for (int j = 0; j < 12; j++) a[j] = j % 5 == 0 ? 1.0f : 0.0f;   /* (no bind bone: the identity, unused) */
    /* the palette buffers its draws bind: the skeleton's two blocks (0x48 each) name a pool (word 3, its top bits a tag),
       an offset (word 4) and the bytes (word 5) */
    const uint64_t blocks = hos_guest_range(S + 0x38, 8) ? recomp_load64(c, S + 0x38) : 0;
    uint64_t addr[2] = {0, 0};
    uint32_t bytes = 0;
    for (int b = 0; b < 2 && blocks >= HOS_HEAP_BASE && hos_guest_range(blocks + 0x48ULL * b, 0x30); b++) {
        const uint64_t pool = recomp_load64(c, blocks + 0x48ULL * b + 0x18) & 0xffffffffffULL;
        if (pool < HOS_HEAP_BASE || !hos_guest_range(pool, 0x10) || recomp_load64(c, pool) != kGearPoolMagic) continue;
        addr[b] = recomp_load64(c, pool + 8) + recomp_load64(c, blocks + 0x48ULL * b + 0x20);
        bytes = (uint32_t)recomp_load64(c, blocks + 0x48ULL * b + 0x28);
    }
    if (!addr[0] && !addr[1]) {
        static unsigned told;
        if (told++ < 8) hos_log("vr: gear: %s: no palette pool found for its draws (blocks %#llx)", e->name, (unsigned long long)blocks);
        return;
    }
    int child = 1;
    if (!oot_gamedata_bool(c, 0xcea220d3u, &child)) child = 1;   /* (Sequence_IsChildhood, as oot_vr_player_root) */
    rx_vr_gear_bind(addr[0], addr[1], bytes, have_a ? e->slot : -1, !child, a, e->name, e->n, slots, k);
}
