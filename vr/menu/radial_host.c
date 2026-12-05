/* Hookshot VR: the VR radial menus, first person (VR tab: Stick click menus: VR radial).

   A clean left stick click opens the item menu, a clean right stick click the equipment menu: what you own and can use at
   your age (vr/menu/radial_items.h), drawn by the renderer as a ring floating in the world (vr/menu/radial_draw.inc). Push
   that hand's stick toward one to highlight it; let the stick back to the middle to select it; click again to close without
   selecting (a click of the other stick switches menus). While the item menu is open the left stick does not move Link,
   while the equipment menu is open the right stick does not turn or jump (vr/input/stick_host.c, controllers_host.c).
   Items are selected through the game's own pouch_assignableitem_change (f_81231c00: the inventory, a flag (0 adult, else
   child: as its callers pass it; adult tested), the item's number, 0, 1), found headless on 17 Nov from its name string; it
   selected the Longshot and the Deku Stick, and the game's selection reader saw them. Equipment is equipped through the
   pause menu's own equip call (f_80a9acd0: the inventory manager *0x84e98e28, the address of a pointer to the name, 3, 0;
   found headless by catching the pause menu's copy of "Armor_Adult_Goron" into the manager); headless it changed the tunic
   and the sword with no menu open. What is worn: the save's PlayerStatus.EquipWeapon, EquipShield, EquipArmor and EquipBoot
   (strings, murmur3 hashes of those names), which the call updates at once. The boots and the Lens of Truth are toggles,
   switched by the game's own switches (oot_vr_radial_toggle).

   Game-side code, included by host/hos_main.c (its VR HOOK block) after vr/input/quick_select_host.c and
   vr/items/bottle/bottle_host.c (vr_bottle_owned, vr_bottle_content: the bottles' entries; it uses quick_select_host.c's
   selection reader's results and oot_item_count, oot_gamedata_bool, oot_gamedata_string from host/hos_main.c). Not compiled
   on its own. */
#include "radial_items.h"

int rx_option(int id, int otherwise);
int rx_vr_radial(const int32_t *data, int n);
static volatile int oot_vr_radial_side = -1;          /* the open menu: -1 none, 0 items (left stick), 1 equipment (right) */
static volatile int oot_vr_radial_highlight = -1;     /* the highlighted slot, or -1 */
static volatile int oot_vr_radial_pending = -1;       /* a selection for the game's thread: side * 256 + its table's index */
/* Each menu's entries (their table's indexes), listed by the game's thread twice a second, and the open menu's own copy:
   taken from them as it opens and kept until it closes, so a slot shown is the slot selected whatever is listed meanwhile.
   The input's thread opens, picks and selects (oot_vr_radial_controls), the game's lists and draws (oot_vr_radial_frame):
   both under one spin lock, held for a few dozen ints at a time and never across a call into the game (review 20 Nov: the
   game checked the menu was closed, then rewrote the list and its count; a click between them opened the menu on a list
   half rewritten). */
typedef struct { int count, index[VR_RADIAL_SLOTS]; } VrRadialList;
static int oot_vr_radial_lock_word;
static VrRadialList oot_vr_radial_live[2];   /* (0 the items, 1 the equipment, as last listed) */
static VrRadialList oot_vr_radial_shown;     /* (the open menu's, from the live list as it opened) */
static void oot_vr_radial_lock(void) {
    while (__atomic_exchange_n(&oot_vr_radial_lock_word, 1, __ATOMIC_ACQUIRE))
        while (__atomic_load_n(&oot_vr_radial_lock_word, __ATOMIC_RELAXED)) {}
}
static void oot_vr_radial_unlock(void) { __atomic_store_n(&oot_vr_radial_lock_word, 0, __ATOMIC_RELEASE); }
/* (the game's thread) the lists just made, both at once */
static void oot_vr_radial_publish(const int *items, int n, const int *gear, int g) {
    oot_vr_radial_lock();
    oot_vr_radial_live[0].count = n, oot_vr_radial_live[1].count = g;
    for (int k = 0; k < n; k++) oot_vr_radial_live[0].index[k] = items[k];
    for (int k = 0; k < g; k++) oot_vr_radial_live[1].index[k] = gear[k];
    oot_vr_radial_unlock();
}
/* (the game's thread) the open menu and its entries (open: its own copy; closed: the item list), as one; side as -1 .. 1 */
static int oot_vr_radial_now(VrRadialList *out, int side_of_closed) {
    oot_vr_radial_lock();
    const int side = __atomic_load_n(&oot_vr_radial_side, __ATOMIC_RELAXED);
    *out = side >= 0 ? oot_vr_radial_shown : oot_vr_radial_live[side_of_closed];
    oot_vr_radial_unlock();
    return side;
}
static volatile int oot_vr_radial_child;
int hos_vr_ocarina_held(void);   /* (vr/items/ocarina/ocarina_host.c: a VR hand holds the ocarina: its ring is green) */
static int oot_vr_radial_bottle[5] = {-1, -1, -1, -1, -1};   /* each bottle's content as last listed (its icon) */

int hos_vr_radial_open(void) { return __atomic_load_n(&oot_vr_radial_side, __ATOMIC_RELAXED) + 1; }   /* (0 none, 1 items, 2 equipment) */

/* The open wheel's stick: which slot it points at, and the one selected when it comes back to the middle. A stick let go
   springs back through the rim with a sideways wobble, which took the slot next to the one meant at the last moment (the
   user, 4 Dec). So the highlight follows the stick only near full tilt and while it is not falling back from its peak (the
   peak eases down to where a stick held still rests, a few frames), a neighbour is taken only past the border by a part of
   a slot, and back in the middle the slot kept is the one selected. Slot 0 at the top, clockwise. */
#define VR_RADIAL_AIM .8f         /* (the highlight follows the stick only from this far out) */
#define VR_RADIAL_FALL .1f        /* (this far under its peak, the stick is falling back: the highlight kept) */
#define VR_RADIAL_PEAK_EASE .97f  /* (each frame the peak comes this much toward where the stick is, near the rim) */
#define VR_RADIAL_SELECT .25f     /* (back under this: the slot kept is selected) */
#define VR_RADIAL_STICKY .25f     /* (a neighbour's slot only past the border by this much of a slot's width) */
typedef struct { float peak; int armed, slot; } VrRadialPick;   /* (slot: the one highlighted, -1 none) */
static const VrRadialPick vr_radial_pick_none = {0, 0, -1};
/* One frame of the stick (x, y) on a wheel of n slots: the slot selected, else -1 */
static int vr_radial_pick(VrRadialPick *p, float x, float y, int n) {
    const float m = sqrtf(x * x + y * y);
    p->peak = m > p->peak ? m : m < VR_RADIAL_AIM ? m : p->peak * VR_RADIAL_PEAK_EASE + m * (1 - VR_RADIAL_PEAK_EASE);
    if (n > 0 && m >= VR_RADIAL_AIM && m > p->peak - VR_RADIAL_FALL) {
        float a = atan2f(x, y);
        if (a < 0) a += 6.2831853f;
        const float f = a / (6.2831853f / n);   /* (in slots: slot k's middle at k) */
        int k = (int)lroundf(f) % n;
        if (p->slot >= 0 && p->slot < n && k != p->slot) {   /* (past the border by enough, or the slot kept) */
            float d = f - p->slot;
            if (d > n * .5f) d -= n;
            if (d < -n * .5f) d += n;
            if (fabsf(d) < .5f + VR_RADIAL_STICKY) k = p->slot;
        }
        p->slot = k, p->armed = 1;
    } else if (p->armed && m < VR_RADIAL_SELECT) {
        const int k = p->slot;
        *p = vr_radial_pick_none;
        return k;
    }
    return -1;
}

/* (host/nn_hid.c, through hos_oot_vr_menu_controls) the stick clicks and the sticks, with "VR radial" chosen. The clicks are
   read from the controllers themselves (their stick buttons, before any controller layout: through the player's layout the
   click came to the game as another button and opened its own menu, 17 Nov); vr/input/controllers_host.c keeps them from
   the game. A click: pressed and let go within 0.4 s with no menu button meanwhile (the Minus and Hookshot menu chords), and
   for the left one no right stick pushed (the D-pad chord). With the Menu button row at Both sticks, not while the other one
   is down too: both are the VR menu's. */
static uint64_t oot_vr_radial_controls(uint64_t buttons) {
    const uint64_t LS = 1ULL << 4, RS = 1ULL << 5;
    static int was[2], pending[2];
    static VrRadialPick pick = {0, 0, -1};
    static int64_t pressed_at[2];
    const int64_t now = hos_now_ns();
    uint32_t hw[64] = {0};
    const int tracked = rx_vr_hands(hw);
    uint32_t bt[2] = {0, 0};
    float rx = 0, ry = 0;
    if (tracked) memcpy(&bt[0], &hw[1 + 25], 4), memcpy(&bt[1], &hw[1 + 26 + 25], 4), memcpy(&rx, &hw[1 + 26 + 23], 4),
                 memcpy(&ry, &hw[1 + 26 + 24], 4);
    int side = __atomic_load_n(&oot_vr_radial_side, __ATOMIC_RELAXED);
    for (int h = 0; h < 2; h++) {
        const int down = (bt[h] & 4) != 0;
        if (down && !was[h]) pending[h] = 1, pressed_at[h] = now;
        if (pending[h] && ((bt[0] & 8) || (!h && rx * rx + ry * ry > .3f))) pending[h] = 0;   /* (chords: not a click) */
        if ((bt[0] & 4) && (bt[1] & 4) && rx_option(1034, 0) == 1) pending[h] = 0;
        const int click = !down && was[h] && pending[h] && now - pressed_at[h] < 400000000LL;
        if (!down) pending[h] = 0;
        was[h] = down;
        if (!click) continue;
        int count = 0;
        oot_vr_radial_lock();   /* (the list it opens on taken as one: its count and its entries) */
        side = __atomic_load_n(&oot_vr_radial_side, __ATOMIC_RELAXED);
        const int closing = side == h;
        if (closing) side = -1;
        else if ((count = oot_vr_radial_live[h].count) > 0) side = h, oot_vr_radial_shown = oot_vr_radial_live[h];
        __atomic_store_n(&oot_vr_radial_side, side, __ATOMIC_RELAXED);
        oot_vr_radial_unlock();
        if (closing) hos_log("vr: radial: closed (clicked again), nothing selected");
        else if (count > 0) {
            pick = vr_radial_pick_none;
            __atomic_store_n(&oot_vr_radial_highlight, -1, __ATOMIC_RELAXED);
            hos_log("vr: radial: %s menu opened (%d)", h ? "equipment" : "item", count);
        } else hos_log("vr: radial: no %s to show", h ? "equipment" : "items");
    }
    if (side >= 0) {   /* (the clicked controller's own stick: the direction picks, back to the middle selects) */
        float x = 0, y = 0;
        if (tracked) memcpy(&x, &hw[1 + 26 * side + 23], 4), memcpy(&y, &hw[1 + 26 * side + 24], 4);
        const int n = oot_vr_radial_shown.count;   /* (this thread's own copy: only it writes the open menu's) */
        const int armed = pick.armed, k = vr_radial_pick(&pick, x, y, n);
        if (pick.armed) __atomic_store_n(&oot_vr_radial_highlight, pick.slot, __ATOMIC_RELAXED);
        if (armed && !pick.armed) {   /* (back in the middle: the slot shown is the one selected, the open menu's own copy) */
            oot_vr_radial_lock();
            if (k >= 0 && k < n) __atomic_store_n(&oot_vr_radial_pending, side * 256 + oot_vr_radial_shown.index[k], __ATOMIC_RELAXED);
            __atomic_store_n(&oot_vr_radial_side, -1, __ATOMIC_RELAXED);
            oot_vr_radial_unlock();
        }
    }
    return buttons & ~(LS | RS);
}

/* the gear now worn, by the save's names: PlayerStatus.EquipWeapon, EquipShield, EquipArmor, and EquipBoot (the pair of boots
   chosen: on or not is the pouch's state 10) */
static void oot_vr_radial_worn(Ctx *c, char worn[4][64]) {
    static const uint32_t keys[4] = {0xa95a3521u, 0xee463235u, 0x008d7f0cu, 0xd107a85du};
    for (int i = 0; i < 4; i++) if (!oot_gamedata_string(c, keys[i], worn[i], 64)) worn[i][0] = 0;
}
/* What Link wears on his head, by the save's own name: PlayerStatus.EquipHeadArmor (murmur3 0x59d9c7b3): a mask
   (Armor_Child_Mask_X), the Lens's glasses (Armor_GlassTruth) or his own head (Armor_Child_Default_Head / Adult). Kept for
   the wrist HUD (hos_vr_worn_head: a worn mask, to show later), each change logged. The Echo Gem's accessory: by its field
   PlayerStatus.EquipAccessory (0x8d2ecf92) when the save has one (not seen yet: what is read is logged) */
static char oot_vr_radial_head[64], oot_vr_radial_accessory[64];
static volatile int64_t oot_vr_radial_lens_wait;   /* (the Lens chosen: its switch once the glasses are on the head, until then) */
static int oot_vr_radial_lock_head;
/* The Echo Gem's on-state: the game's own flag IsEquipAgonyStone (its name in the game's image; a GameData bool), read by
   whichever of its two names the save has (murmur3 0xf10c4b4a, or 0x58bda396 under PlayerStatus.): -1 neither found.
   (EquipAccessory is no field of the save: headset 3 Dec) */
static uint32_t oot_vr_radial_gem_key;
static int oot_vr_radial_gem(Ctx *c) {
    static const uint32_t keys[2] = {0xf10c4b4au, 0x58bda396u};
    int v = 0;
    if (oot_vr_radial_gem_key && oot_gamedata_bool(c, oot_vr_radial_gem_key, &v)) return v != 0;
    for (int k = 0; k < 2; k++)
        if (oot_gamedata_bool(c, keys[k], &v)) {
            oot_vr_radial_gem_key = keys[k];
            hos_log("vr: radial: the Echo Gem's flag is %s (%s now)", k ? "PlayerStatus.IsEquipAgonyStone" : "IsEquipAgonyStone", v ? "on" : "off");
            return v != 0;
        }
    return -1;
}
static void oot_vr_radial_read_head(Ctx *c) {
    char head[64] = "", acc[64] = "";
    if (!oot_gamedata_string(c, 0x59d9c7b3u, head, sizeof head)) head[0] = 0;
    {
        const int gem = oot_vr_radial_gem(c);   /* (the Echo Gem as an accessory's name: on, its name; off or unknown, none) */
        if (gem == 1) snprintf(acc, sizeof acc, "Item_AgonyStone");
    }
    while (__atomic_exchange_n(&oot_vr_radial_lock_head, 1, __ATOMIC_ACQUIRE)) {}
    const int head_changed = strcmp(head, oot_vr_radial_head), acc_changed = strcmp(acc, oot_vr_radial_accessory);
    memcpy(oot_vr_radial_head, head, sizeof head), memcpy(oot_vr_radial_accessory, acc, sizeof acc);
    __atomic_store_n(&oot_vr_radial_lock_head, 0, __ATOMIC_RELEASE);
    void rx_vr_head_mask(int worn);   /* (vr/headset/bridges_host.c: a mask worn, for the renderer's first-person hiding) */
    rx_vr_head_mask(!strncmp(head, "Armor_Child_Mask_", 17));
    static unsigned told;
    if ((head_changed || acc_changed) && told++ < 64)
        hos_log("vr: radial: worn on the head %s; the Echo Gem %s", head[0] ? head : "(not read)", acc[0] ? "on" : "off or not known");
}
/* the worn head armor's name into out (64 bytes): 1 when a mask is worn (the wrist HUD, later) */
int hos_vr_worn_head(char out[64]) {
    while (__atomic_exchange_n(&oot_vr_radial_lock_head, 1, __ATOMIC_ACQUIRE)) {}
    memcpy(out, oot_vr_radial_head, 64);
    __atomic_store_n(&oot_vr_radial_lock_head, 0, __ATOMIC_RELEASE);
    return !strncmp(out, "Armor_Child_Mask_", 17);
}

/* ---- the toggles: the boots and the Lens of Truth ------------------------------------------------------------------------
   The game keeps them in its pouch (the inventory manager, *0x84e98e28) as states it reads with f_802f04a0(pouch, k) and
   sets with f_833c7760(pouch, k, on): k 9 the Lens on, k 10 the boots on, PlayerStatus.EquipBoot naming which pair (the pause
   menu's equip call sets it). Its own switches are called, never a button:
   - the Lens: f_804d8420 (no argument: the pouch from its slot), what Link's head-armor update f_804d7b20 calls on the
     Lens's request; it flips state 9 and tells the HUD; the game's magic (f_802efdc0, MagicRecover) drains it from there,
     and Link's head-armor update puts the glasses' look on.
   - the boots: f_83036740(an object whose +0x110 is Link's actor), what Link's boots update f_804d6eb0 calls on the boots'
     request; it asks the game first (f_830423c0: Link's combat component, components +0x358, byte +0xe59 bit 0 refuses)
     and flips state 10; Link's boots update then makes him heavy or hovering (EquipmentUser +0x13c6) by EquipBoot.
   A pair not named in EquipBoot is put there by the pause menu's equip first, as the game's own event action does
   (f_829317a0: the pair equipped when not named, else state 10 on) [read, 2 Dec, the translated code]. Off is state 10 off:
   Link walks in his Kokiri Boots again, EquipBoot keeping the pair for next time (as the game's switch leaves it). Ideas
   from AtomicUzumaki's HookshotVR PR #13 (the Lens's switch, the boots by the equip call and state 10) */
static uint64_t oot_vr_radial_pouch(Ctx *c) {
    const uint64_t pouch = recomp_load64(c, 0x84e98e28ULL);
    return pouch >= HOS_HEAP_BASE && !(pouch & 7) && hos_guest_range(pouch, 0x3bd0) ? pouch : 0;
}
/* the pouch's state k (9 the Lens on, 10 the boots on): 1 on, 0 off, -1 not known */
static int oot_vr_radial_state(Ctx *c, int k) {
    const uint64_t pouch = oot_vr_radial_pouch(c);
    A64Fn get = a64_lookup(0x802f04a0ULL);
    if (!pouch || !get) return -1;
    const Ctx saved = *c;
    c->x[31] = (c->x[31] - 0x100) & ~0xfULL;
    c->x[0] = pouch, c->x[1] = (uint64_t)k;
    get(c);
    const int on = (int)(c->x[0] & 1);
    *c = saved;
    return on;
}
/* the game's Lens switch, f_804d8420: 1 when called */
static int oot_vr_radial_lens_switch(Ctx *c) {
    A64Fn flip = a64_lookup(0x804d8420ULL);
    if (!flip || !oot_vr_radial_pouch(c)) return 0;
    const Ctx saved = *c;
    c->x[31] = (c->x[31] - 0x100) & ~0xfULL;
    c->x[0] = 0;
    flip(c);
    *c = saved;
    return 1;
}
/* the game's boots switch, f_83036740, for Link (oot_vr_player_actor, checked by its vtable as the shield's code does): 1 when
   called (it may still refuse: state 10 says) */
static int oot_vr_radial_boots_switch(Ctx *c) {
    const uint64_t link = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
    A64Fn flip = a64_lookup(0x83036740ULL);
    const uint64_t parts = link >= HOS_HEAP_BASE && hos_guest_range(link, 0x278) && recomp_load64(c, link) == 0x84b45e18ULL
                         ? recomp_load64(c, link + 0x270) : 0;
    const uint64_t combat = parts >= HOS_HEAP_BASE && hos_guest_range(parts, 0x360) ? recomp_load64(c, parts + 0x358) : 0;
    if (!flip || !oot_vr_radial_pouch(c) || combat < HOS_HEAP_BASE || !hos_guest_range(combat, 0xe60)) return 0;
    const Ctx saved = *c;
    const uint64_t object = (c->x[31] - 0x200) & ~0xfULL;   /* (the switch reads only +0x110; its own frame goes below) */
    recomp_store64_sp(c, object + 0x110, link);
    c->x[31] = object;
    c->x[0] = object;
    flip(c);
    *c = saved;
    return 1;
}
static void oot_vr_radial_equip(Ctx *c, const char *name);
/* (the game's thread) the game's own pouch_assignableitem_change, as the item menu selects (f_81231c00: the inventory, the
   age flag, the item's number, 0, 1): 1 when called */
static int oot_vr_radial_assign(Ctx *c, int item) {
    const uint64_t slot = recomp_load64(c, 0x84c9e0d0ULL);
    const uint64_t pouch = slot >= 0x80000000ULL && !(slot & 7) && hos_guest_range(slot, 8) ? recomp_load64(c, slot) : 0;
    A64Fn change = a64_lookup(0x81231c00ULL);
    if (pouch < HOS_HEAP_BASE || !change) return 0;
    const int child = __atomic_load_n(&oot_vr_radial_child, __ATOMIC_RELAXED);
    const Ctx saved = *c;
    c->x[31] = (c->x[31] - 0x100) & ~0xfULL;
    c->x[0] = pouch, c->x[1] = (uint64_t)(child ? 1 : 0), c->x[2] = (uint64_t)item, c->x[3] = 0, c->x[4] = 1;
    change(c);
    *c = saved;
    return 1;
}

/* (the game's thread) a toggle chosen on the equipment menu (kind VR_RADIAL_BOOTS or VR_RADIAL_LENS): on, or off when it is
   on (boots: when the pair chosen is the pair on, `boot` the EquipBoot named before); what the game made of it is logged */
static void oot_vr_radial_toggle(Ctx *c, const VrRadialGear *g, const char *boot) {
    if (g->kind == VR_RADIAL_LENS) {
        const int on = oot_vr_radial_state(c, 9);
        int64_t mp = -1;
        const int known = hos_oot_gamedata_int(0x76b18200u, &mp);   /* (PlayerStatus.MP) */
        if (on < 0) {
            hos_log("vr: radial: the Lens of Truth: the pouch is not there, nothing done");
            return;
        }
        if (!on && known && mp <= 0) {   /* (no magic left: the Lens does not go on) */
            hos_log("vr: radial: the Lens of Truth: no magic, not turned on");
            return;
        }
        if (!oot_vr_radial_lens_switch(c)) {
            hos_log("vr: radial: the Lens of Truth: the game's switch is not there");
            return;
        }
        hos_log("vr: radial: the Lens of Truth %s: now %s (magic %lld)", on ? "off" : "on",
                oot_vr_radial_state(c, 9) == 1 ? "on" : "off", (long long)mp);
        return;
    }
    const int on = oot_vr_radial_state(c, 10), same = !strcmp(boot, g->name);
    if (on < 0) {
        hos_log("vr: radial: %s: the pouch is not there, nothing done", g->name);
        return;
    }
    const int want = !(on && same);
    if (want && !same) oot_vr_radial_equip(c, g->name);   /* (the pair named first, as the game's event does) */
    const int named = oot_vr_radial_state(c, 10);
    const int called = named != want ? oot_vr_radial_boots_switch(c) : 1;
    const int now = oot_vr_radial_state(c, 10);
    hos_log("vr: radial: %s %s: now %s%s", g->name, want ? "on" : "off", now == 1 ? "on" : "off",
            now == want ? "" : called ? " (the game kept them)" : " (Link not found)");
}

/* (the game's thread) one of vr_radial_items owned: a bottle from the save, the bombs by a bag, the rest (the trade items and
   masks too) by the pouch's count; listed and, again, as it is selected (a trade item handed over with the menu open) */
static int oot_vr_radial_owned(Ctx *c, const VrRadialItem *it) {
    if (!strncmp(it->own, "bottle:", 7)) return vr_bottle_owned(c, it->own[7] - 'A');   /* (A..E: 0..4) */
    if (it->item == 2)   /* (bombs: a bag) */
        return oot_item_count(c, "Item_BombBag_Small") > 0 || oot_item_count(c, "Item_BombBag_Medium") > 0 ||
               oot_item_count(c, "Item_BombBag_Large") > 0;
    return oot_item_count(c, it->own) > 0;
}

/* (RX_VR_RADIAL_TEST=3, headless, a copied save) each trade item of Link's age, and the Keaton Mask for the child, given by
   the game's own pouch change, selected through the wheel's path, taken away again, and selected once more (refused: not
   owned); the lists are logged as they change. One step each 1.5 s from 10 s after the item list is first made (in play),
   and again from the start after Link's age changes (the bridge's age switch); items the save had are left alone */
static void oot_vr_radial_trade_test(Ctx *c, int64_t now, int listed) {
    static int step = -1, given, was_child = -1;
    static int64_t start;
    const int child = __atomic_load_n(&oot_vr_radial_child, __ATOMIC_RELAXED);
    if (listed > 0 && child != was_child) start = now, step = -1, given = 0, was_child = child;
    if (!start) return;
    const int want = (int)((now - start) / 1500000000LL) - 7;   /* (step 0 10.5 s after) */
    if (want <= step) return;
    step = want;
    int rows[VR_RADIAL_ITEMS], n = 0;
    for (int i = 0; i < VR_RADIAL_ITEMS; i++) {
        const VrRadialItem *it = &vr_radial_items[i];
        const int trade = (it->item >= 31 && it->item <= 44) || it->item == 20;
        if (trade && it->age == (child ? 2 : 1)) rows[n++] = i;
    }
    const int k = step / 4, phase = step % 4;
    if (k >= n) {
        if (k == n && !phase) hos_log("vr: radial test: trade done (%d items)", n);
        return;
    }
    const VrRadialItem *it = &vr_radial_items[rows[k]];
    char name[64];
    if (!oot_mask_alias(it->own, name, sizeof name)) snprintf(name, sizeof name, "%s", it->own);   /* (masks: as the shop adds them) */
    if (phase == 0) {
        const int had = oot_item_count(c, it->own);
        given = had == 0 && oot_pouch_change(c, name, 1) >= 0;
        hos_log("vr: radial test: trade %s: had %d, %s (now %d)", it->own, had, given ? "given" : "left alone", oot_item_count(c, it->own));
    } else if (phase == 1) __atomic_store_n(&oot_vr_radial_pending, rows[k], __ATOMIC_RELAXED);
    else if (phase == 2 && given) {
        oot_pouch_change(c, name, -1);
        hos_log("vr: radial test: trade %s taken (now %d)", it->own, oot_item_count(c, it->own));
    } else if (phase == 3 && given) __atomic_store_n(&oot_vr_radial_pending, rows[k], __ATOMIC_RELAXED);
}

/* (the game's thread) equip one of vr_radial_gear through the pause menu's own call */
static void oot_vr_radial_equip(Ctx *c, const char *name) {
    const uint64_t manager = recomp_load64(c, 0x84e98e28ULL);
    A64Fn equip = a64_lookup(0x80a9acd0ULL);
    if (manager < HOS_HEAP_BASE || !equip || strlen(name) >= 0x60) return;
    const Ctx saved = *c;
    const uint64_t frame = (c->x[31] - 0x100) & ~0xfULL;
    memcpy(A64_PTR(frame + 0x40), name, strlen(name) + 1);
    recomp_store64_sp(c, frame + 0x20, frame + 0x40);
    c->x[31] = frame;
    c->x[0] = manager, c->x[1] = frame + 0x20, c->x[2] = 3, c->x[3] = 0;
    equip(c);
    *c = saved;
    hos_log("vr: radial: equipped %s", name);
}

/* (every game frame, from vr/camera/view_host.c, after the selection reader) what each menu shows (twice a second), a
   pending selection made through the game's own calls, and the open menu's state to the renderer */
static void oot_vr_radial_frame(Ctx *c) {
    static int64_t listed_at;
    static char worn[4][64];
    static int toggled[2] = {-1, -1};   /* (the Lens on, the boots on: as last read) */
    const int64_t now = hos_now_ns();
    static int test = -1;   /* (RX_VR_RADIAL_TEST, headless, 15 s in: the lists logged; 1: the second item selected, 2: the
                               Zora Tunic (else the first other tunic) equipped, 3: the trade items given, selected, taken) */
    if (test < 0) test = vr_research_int("RX_VR_RADIAL_TEST", 0);
    if (test) {
        static int64_t first;
        static int done;
        if (!first) first = now;
        VrRadialList items, gear;
        oot_vr_radial_lock();
        items = oot_vr_radial_live[0], gear = oot_vr_radial_live[1];
        oot_vr_radial_unlock();
        if (test == 3) oot_vr_radial_trade_test(c, now, items.count);
        if (!done && now - first > 15000000000LL && items.count > 1) {
            done = 1;
            for (int k = 0; k < items.count; k++)
                hos_log("vr: radial test: item slot %d: %s", k, vr_radial_items[items.index[k]].icon);
            for (int k = 0; k < gear.count; k++)
                hos_log("vr: radial test: equipment slot %d: %s", k, vr_radial_gear[gear.index[k]].name);
            hos_log("vr: radial test: worn %s, %s, %s, %s (boots %s, the Lens %s)", worn[0], worn[1], worn[2], worn[3],
                    toggled[1] == 1 ? "on" : "off", toggled[0] == 1 ? "on" : "off");
            if (test == 1) __atomic_store_n(&oot_vr_radial_pending, items.index[1], __ATOMIC_RELAXED);
            for (int k = 0; test == 2 && k < gear.count; k++) {
                const VrRadialGear *g = &vr_radial_gear[gear.index[k]];
                if (g->kind == 2 && strcmp(g->name, worn[2])) __atomic_store_n(&oot_vr_radial_pending, 256 + gear.index[k], __ATOMIC_RELAXED);
                if (g->kind == 2 && !strcmp(g->name, "Armor_Adult_Zora") && strcmp(g->name, worn[2])) break;
            }
        }
    }
    if (rx_option(901, 0) != 1 && !test) {
        oot_vr_radial_lock();
        __atomic_store_n(&oot_vr_radial_side, -1, __ATOMIC_RELAXED);
        oot_vr_radial_unlock();
        rx_vr_radial(NULL, 0);
        return;
    }
    if (now - listed_at > 500000000LL) {
        listed_at = now;
        int child = 1;
        if (!oot_gamedata_bool(c, 0xcea220d3u, &child)) child = 1;
        __atomic_store_n(&oot_vr_radial_child, child, __ATOMIC_RELAXED);
        int list[VR_RADIAL_SLOTS], n = 0, longshot = 0;
        for (int i = 0; i < VR_RADIAL_ITEMS && n < VR_RADIAL_SLOTS; i++) {
            const VrRadialItem *it = &vr_radial_items[i];
            if ((it->age == 1 && child) || (it->age == 2 && !child)) continue;
            const int bottle = !strncmp(it->own, "bottle:", 7) ? it->own[7] - 'A' : -1;   /* (A..E: 0..4) */
            int have = oot_vr_radial_owned(c, it);
            if (bottle >= 0 && have) {
                const int content = vr_bottle_content(c, bottle);
                oot_vr_radial_bottle[bottle] = content >= -1 ? content : -1;
            }
            if (it->item == 6 && have) longshot = 1;
            if (it->item == 5 && longshot) have = 0;
            if (have) list[n++] = i;
        }
        int gear[VR_RADIAL_SLOTS], g = 0, bigger = 0;   /* (bigger: a later blade owned, its earlier forms not shown) */
        int ocarina = 0;   /* (the Ocarina of Time owned: the Fairy Ocarina not shown) */
        for (int i = 0; i < VR_RADIAL_GEAR && g < VR_RADIAL_SLOTS; i++) {
            const VrRadialGear *it = &vr_radial_gear[i];
            if ((it->age == 1 && child) || (it->age == 2 && !child)) continue;
            const int have = oot_item_count(c, it->kind == VR_RADIAL_LENS ? VR_RADIAL_LENS_OWN : it->name) > 0;
            const int blade = !strcmp(it->name, "Weapon_Sword_Biggoron") || !strcmp(it->name, "Weapon_Sword_Giant");
            if (!strcmp(it->name, "Weapon_Sword_Giant") || !strcmp(it->name, "Weapon_Sword_BrokenGiant")) { if (bigger) continue; }
            if (blade && have) bigger = 1;
            if (it->kind == VR_RADIAL_OCARINA && (ocarina || !rx_option(980, 0))) continue;   /* (Ocarina in the hands off) */
            if (it->kind == VR_RADIAL_OCARINA && have) ocarina = 1;
            if (have) gear[g++] = i;
        }
        oot_vr_radial_worn(c, worn);
        oot_vr_radial_read_head(c);
        toggled[0] = oot_vr_radial_state(c, 9), toggled[1] = oot_vr_radial_state(c, 10);
        oot_vr_radial_publish(list, n, gear, g);   /* (an open menu keeps its own copy: its slots stay put) */
        static int last[VR_RADIAL_SLOTS], last_n = -1;   /* (the test: the item list logged as it changes) */
        if (test == 3 && (n != last_n || memcmp(list, last, sizeof list[0] * n))) {
            char line[1024];
            int at = 0;
            for (int k = 0; k < n && at < (int)sizeof line - 64; k++)
                at += snprintf(line + at, sizeof line - at, "%s%s", k ? ", " : "", vr_radial_items[list[k]].icon);
            line[at] = 0;
            hos_log("vr: radial test: items now (%d): %s", n, line);
            memcpy(last, list, sizeof list[0] * n), last_n = n;
        }
    }
    {   /* (the Lens chosen with something else on the head: once the glasses are there, on, if the equip left it off) */
        const int64_t until = __atomic_load_n(&oot_vr_radial_lens_wait, __ATOMIC_RELAXED);
        if (until) {
            oot_vr_radial_read_head(c);
            if (!strcmp(oot_vr_radial_head, "Armor_GlassTruth")) {
                __atomic_store_n(&oot_vr_radial_lens_wait, 0, __ATOMIC_RELAXED);
                if (oot_vr_radial_state(c, 9) != 1 && oot_vr_radial_lens_switch(c))
                    hos_log("vr: radial: the Lens of Truth on, the glasses now on the head: now %s", oot_vr_radial_state(c, 9) == 1 ? "on" : "off");
                else hos_log("vr: radial: the Lens of Truth: the glasses on the head, the Lens %s", oot_vr_radial_state(c, 9) == 1 ? "on" : "off");
                toggled[0] = oot_vr_radial_state(c, 9);
            } else if (hos_now_ns() > until) {
                __atomic_store_n(&oot_vr_radial_lens_wait, 0, __ATOMIC_RELAXED);
                hos_log("vr: radial: the Lens of Truth: the glasses did not reach the head (it holds %s)", oot_vr_radial_head);
            }
        }
    }
    const int pending = __atomic_exchange_n(&oot_vr_radial_pending, -1, __ATOMIC_RELAXED);
    if (pending >= 0 && pending < VR_RADIAL_ITEMS && !oot_vr_radial_owned(c, &vr_radial_items[pending])) {
        hos_log("vr: radial: %s not owned now: not selected", vr_radial_items[pending].icon);   /* (handed over meanwhile) */
    } else if (pending >= 0 && pending < VR_RADIAL_ITEMS) {
        if (oot_vr_radial_assign(c, vr_radial_items[pending].item))
            hos_log("vr: radial: selected %s (item %d)", vr_radial_items[pending].icon, vr_radial_items[pending].item);
    } else if (pending >= 256 && pending < 256 + VR_RADIAL_GEAR) {
        const VrRadialGear *it = &vr_radial_gear[pending - 256];
        void hos_vr_ocarina_take_from_radial(void);   /* (vr/items/ocarina/ocarina_host.c) */
        if (it->kind == VR_RADIAL_OCARINA) {
            hos_vr_ocarina_take_from_radial();
            hos_log("vr: radial: %s into the right hand", it->name);
        } else if (it->kind == VR_RADIAL_BOOTS || it->kind == VR_RADIAL_LENS) {   /* (chosen again: off) */
            int lens_later = 0;
            if (it->kind == VR_RADIAL_LENS) {
                /* (the head holds one thing, the save's EquipHeadArmor, and the pouch's state 9 is that thing on (a mask
                   worn sets it too: the headset log of 3 Dec), so the Lens is on only with the glasses on the head. Not
                   there (a mask, the plain head): the glasses put on by the pause menu's equip, and the Lens's switch
                   turned on only once the head shows them, if the equip has not turned it on itself) */
                oot_vr_radial_read_head(c);
                if (strcmp(oot_vr_radial_head, "Armor_GlassTruth")) {
                    hos_log("vr: radial: the Lens of Truth: the glasses on the head first (it holds %s)", oot_vr_radial_head);
                    oot_vr_radial_equip(c, "Armor_GlassTruth");
                    __atomic_store_n(&oot_vr_radial_lens_wait, hos_now_ns() + 2000000000LL, __ATOMIC_RELAXED);
                    lens_later = 1;
                }
            }
            if (!lens_later) oot_vr_radial_toggle(c, it, worn[3]);
            oot_vr_radial_worn(c, worn);
            toggled[0] = oot_vr_radial_state(c, 9), toggled[1] = oot_vr_radial_state(c, 10);
        } else if (it->kind == VR_RADIAL_HEAD) {
            /* (a mask: worn, or Link's own head again when it is the one worn; the pause menu's own equip both ways. The head
               holds one thing, the save's EquipHeadArmor: the Lens's glasses or a mask, so a mask put on replaces the glasses,
               and the wheel lights what the head holds. The pouch's state 9 is whatever is on the head, a mask too: never turned
               over with a mask on (that took the mask's state, headset log 3 Dec). The item button's selection is left alone:
               the player's item stays theirs (gear-on-body.md, build 29)) */
            oot_vr_radial_read_head(c);
            const int on = !strcmp(oot_vr_radial_head, it->name);
            const int child = __atomic_load_n(&oot_vr_radial_child, __ATOMIC_RELAXED);
            const char *plain = child ? "Armor_Child_Default_Head" : "Armor_Adult_Default_Head";
            oot_vr_radial_equip(c, on ? plain : it->name);
            oot_vr_radial_read_head(c);
            hos_log("vr: radial: %s %s: the head now %s", it->name, on ? "off" : "on", oot_vr_radial_head[0] ? oot_vr_radial_head : "(not read)");
        } else if (it->kind == VR_RADIAL_ACCESSORY) {
            /* (the Echo Gem: its own flag turned over, IsEquipAgonyStone; not found, the pause menu's equip as before) */
            const int gem = oot_vr_radial_gem(c);
            if (gem >= 0 && oot_gamedata_set_bool(c, oot_vr_radial_gem_key, !gem))
                hos_log("vr: radial: the Echo Gem %s: now %s", gem ? "off" : "on", oot_vr_radial_gem(c) == 1 ? "on" : "off");
            else {
                oot_vr_radial_equip(c, it->name);
                hos_log("vr: radial: the Echo Gem: its flag not found, the pause menu's equip called");
            }
            oot_vr_radial_read_head(c);
        } else if (strcmp(worn[it->kind], it->name)) {   /* (already worn: nothing to do) */
            oot_vr_radial_equip(c, it->name);
            oot_vr_radial_worn(c, worn);
        }
    }
    /* (to the renderer: the open side, the count, the highlighted slot, the current slots as bits (the selected item; the
       worn sword, shield and tunic, the boots on, the Lens on), and the entries, as indexes into that side's table) */
    int32_t data[4 + VR_RADIAL_SLOTS];
    VrRadialList entries;   /* (taken as one, then read with no lock held: the worn names and the ocarina are the game's) */
    const int side = oot_vr_radial_now(&entries, 0);
    const int shown = side < 0 ? 0 : side;
    const int n = entries.count;
    int32_t current = 0;
    for (int k = 0; k < n; k++) {
        const int i = entries.index[k];
        if (shown == 0 ? vr_radial_items[i].item == __atomic_load_n(&oot_vr_selected_index, __ATOMIC_RELAXED)
                       : vr_radial_gear[i].kind == VR_RADIAL_OCARINA ? hos_vr_ocarina_held()
                       : vr_radial_gear[i].kind == VR_RADIAL_LENS ? toggled[0] == 1 && !strcmp(oot_vr_radial_head, "Armor_GlassTruth")
                       : vr_radial_gear[i].kind == VR_RADIAL_BOOTS ? toggled[1] == 1 && !strcmp(worn[3], vr_radial_gear[i].name)
                       : vr_radial_gear[i].kind == VR_RADIAL_HEAD ? !strcmp(oot_vr_radial_head, vr_radial_gear[i].name)
                       : vr_radial_gear[i].kind == VR_RADIAL_ACCESSORY ? !strcmp(oot_vr_radial_accessory, vr_radial_gear[i].name)
                       : !strcmp(worn[vr_radial_gear[i].kind], vr_radial_gear[i].name)) current |= 1 << k;
    }
    data[0] = side, data[1] = n;
    data[2] = __atomic_load_n(&oot_vr_radial_highlight, __ATOMIC_RELAXED), data[3] = current;
    for (int k = 0; k < n; k++) {   /* (a bottle's entry carries its content for its icon: index + 256 x (content + 2)) */
        const int i = entries.index[k];
        const int bottle = shown == 0 && !strncmp(vr_radial_items[i].own, "bottle:", 7) ? vr_radial_items[i].own[7] - 'A' : -1;
        data[4 + k] = bottle >= 0 ? i + 256 * (oot_vr_radial_bottle[bottle] + 2) : i;
    }
    rx_vr_radial(data, 4 + n);
}
