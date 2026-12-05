/* Hookshot VR: trade items in the VR hands (game side), first person (option 1040, on with Arms).

   A trade item (Weird Egg 31 to Claim Check 44) has no actor outside the game's events: the game makes its model only
   inside one (EventCreateShowItem: the item's actor, Item_<Name>, in Link's ActorHolder slot "ShowItem"; deleted by
   EventDeleteShowItem). With a trade item selected and owned, a VR hand's grip (vr/items/trade/trade_controls.inc) makes
   the same actor with the game's own calls, as that event node does (docs/vr-knowledge/research/trade-items-plan.md
   section 6.1, read again in the image 26 Nov: f_8095f170, f_8095f400, f_80964e50, f_82e9fe50, f_80c373e0), and places it
   on that hand every update (vr/items/trade/trade_pose.h); letting go deletes it (f_80965ea0). The renderer draws its model
   where the VR hand is at draw time (vr/items/trade/held_trade.inc). No event plays, so no scene and no animation of Link.
   - Not while an event plays: the moment one starts, our copy is deleted (the event shows its own; its Create deletes a
     full slot itself anyway), and none is made until it has ended.
   - "Ours" is never a kept pointer that is used: each update reads the slot's actor again and checks its name. The pointer
     is kept only to tell ours from an event's copy of the same item.
   - The item must be owned (the radial's own test, vr/menu/radial_host.c oot_vr_radial_owned): a traded item is let go.
   Using it (option 1041, Show item, vr/items/trade/trade_controls.inc): the holding hand's trigger taps the game's item
   button, the game's own show: the person Link attends to takes it by their own table and plays their own event, or the
   game's "not useful here" scene plays. Held out (option 1042, Hand over): while a hand holds the item and no event plays,
   the person Link attends to (his attention component's target, as ExecutePlayerShowItem asks it: category 0, then 1) is
   read every kVrTradeLookNs; when their own ShowItemReplaceEventParam takes this item (vr_trade_takes, the walk of the
   game's accept check f_8282a150) and the hand reaches out to them (vr_trade_offered), the same tap: the game's accept
   then plays their event. Nobody else is ever offered anything, so holding an item out never plays the useless scene.

   A research probe is at the end, off unless RX_VR_TRADE_PROBE is set (1 log; 2 the actor made by hand and placed above
   Link; 3 each item of a list held in turn by a stand-in right hand: the real path), on a copied save, the items given
   and selected by the probe itself (RX_VR_TRADE_ITEMS, RX_VR_TRADE_ITEM).

   Game-side code, included by host/hos_main.c (its VR HOOK block) after vr/menu/radial_host.c (it uses its owned test, and
   vr/items/bottle/bottle_host.c's vr_bottle_call and vr/items/bomb/bomb_host.c's vr_bomb_place). Not compiled on its own. */
#include "trade_pose.h"

#define kVrTradeOption 1040              /* (Trade items in the hands: on with Arms, first person) */
#define kVrTradeAskNs 500000000LL        /* (a create asked again this often until the slot has the actor) */
#define kVrTradeOwnedNs 500000000LL      /* (the owned test read again this often) */
#define kVrTradeTellNs 100000000LL       /* (the renderer told again this often: it forgets after 250 ms) */
#define kVrTradeShowItemText 0x83d1c180ULL   /* (the image's own "ShowItem": the slot's name, as the event nodes pass it) */
int hos_vr_trade_holder(void);           /* (vr/items/trade/trade_controls.inc: the VR hand holding it, or -1) */
void rx_vr_trade_hand(int hand, int item);   /* (vr/headset/bridges_host.c) */
int hos_vr_event_playing(void);          /* (vr/camera/view_host.c) */
#define kVrTradeUseOption 1041           /* (Show item: the holding hand's trigger is the game's show, trade_controls.inc) */
#define kVrTradeOfferOption 1042         /* (Hand over: held out to someone who takes it, the same show) */
#define kVrTradeLookNs 100000000LL       /* (the person Link attends to, read this often while an item is held) */
#define kVrTradeOutM 0.35f               /* (held out: the hand this far out from Link toward the person, horizontally) */
#define kVrTradeBackM 0.20f              /* (... and offered again only once it was drawn back under this) */
#define kVrTradeOutCos 0.766f            /* (... within 40 degrees of the way to them) */
#define kVrTradeDwellNs 250000000LL      /* (... for this long: not a hand swung past) */
static volatile int vr_trade_offer_now;   /* (1: held out to someone who takes it; the controls tap the item button once) */
int hos_vr_trade_offer_take(void) { return __atomic_exchange_n(&vr_trade_offer_now, 0, __ATOMIC_RELAXED); }
static volatile int vr_trade_selected_now;      /* the selected item while it is a trade item and owned, else 0 */
static volatile uint64_t vr_trade_actor_now;    /* our actor while a VR hand holds it (0: none) */
static volatile int vr_trade_probe_item;        /* (the research probe: the item it selected; the selection reader, run from
                                                   the VR camera, may have nothing headless) */
static volatile int vr_trade_probe_hand = -1;   /* (the research probe's stand-in hand, -1 none) */
int hos_vr_trade_selected(void) { return __atomic_load_n(&vr_trade_selected_now, __ATOMIC_RELAXED); }

/* A guest call on a stack frame of ours (data the call reads goes above it, at frame + 0x10 .. + 0x200); returns x0 */
static uint64_t vr_trade_frame(Ctx *c) { return (c->x[31] - 0x200) & ~0xfULL; }
static uint64_t vr_trade_call_on(Ctx *c, uint64_t frame, uint64_t fn, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3) {
    A64Fn f = a64_lookup(fn);
    if (!f) return 0;
    const Ctx saved = *c;
    c->x[31] = frame;
    c->x[0] = a0, c->x[1] = a1, c->x[2] = a2, c->x[3] = a3;
    f(c);
    const uint64_t r = c->x[0];
    *c = saved;
    return r;
}
/* a virtual method of obj (its vtable + off) */
static uint64_t vr_trade_method(Ctx *c, uint64_t obj, uint64_t off, uint64_t a1) {
    if (obj < HOS_HEAP_BASE || !hos_guest_range(obj, 8)) return 0;
    const uint64_t vt = recomp_load64(c, obj);
    if (vt < 0x80000000ULL || !hos_guest_range(vt + off, 8)) return 0;
    return vr_bottle_call(c, recomp_load64(c, vt + off), obj, a1, 0, 0, 0, 0, 0);
}

/* Link's ActorHolder (f_8095f170) and its slot "ShowItem" (f_8095f400(holder, &cell, 0), the cell holding the text's
   address, as ExecuteEventCreateShowItem's update passes it); 0 when either is missing */
static uint64_t vr_trade_slot(Ctx *c, uint64_t player, uint64_t *holder) {
    static int checked = -1;
    if (checked < 0) {   /* (the text the cell points at: this game's own "ShowItem", or nothing is asked) */
        char text[9];
        for (int k = 0; k < 9; k++) text[k] = (char)recomp_load8(c, kVrTradeShowItemText + k);
        checked = !memcmp(text, "ShowItem", 9);
        if (!checked) hos_log("vr: trade: the slot's name is not where this game version had it: no trade items in the hands");
    }
    *holder = checked ? vr_bottle_call(c, 0x8095f170ULL, player, 0, 0, 0, 0, 0, 0) : 0;
    if (*holder < HOS_HEAP_BASE) {
        *holder = 0;
        return 0;
    }
    const uint64_t frame = vr_trade_frame(c);
    recomp_store64_sp(c, frame + 0x20, kVrTradeShowItemText);
    const uint64_t slot = vr_trade_call_on(c, frame, 0x8095f400ULL, *holder, frame + 0x20, 0, 0);
    return slot >= HOS_HEAP_BASE && hos_guest_range(slot, 8) ? slot : 0;
}

/* The slot's actor (its method +0x88), or 0; name: its actor name */
static uint64_t vr_trade_slot_actor(Ctx *c, uint64_t slot, char name[64]) {
    name[0] = 0;
    if (!(vr_trade_method(c, slot, 0x40, 0) & 1)) return 0;   /* (it holds one) */
    const uint64_t actor = vr_trade_method(c, slot, 0x88, 0);
    if (!oot_vr_equipment_ptr(actor, 0x340)) return 0;
    const uint32_t life = recomp_load32(c, actor + 0x2c);
    if (life >= 7 && life < 12) return 0;   /* (being destroyed: as the equipment reader) */
    oot_vr_equipment_name(c, actor, 0x260, name);
    if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
    return actor;
}

/* The name buffer the event node builds (0x2c bytes: a pointer to its own +0xc, its size 32, the text) at frame + 0x40 */
static uint64_t vr_trade_name_buffer(Ctx *c, uint64_t frame, const char *text) {
    const uint64_t b = frame + 0x40;
    recomp_store64_sp(c, b, b + 0xc);
    recomp_store32(c, b + 8, 32);
    memset(A64_PTR(b + 0xc), 0, 32);
    size_t n = 0;
    while (text && n < 31 && text[n]) n++;
    if (n) memcpy(A64_PTR(b + 0xc), text, n);
    return b;
}
/* item's actor name, as the game's names it (f_80964e50(player), f_82e9fe50(names, &buffer, item)); 0 when not known */
static int vr_trade_actor_name(Ctx *c, uint64_t player, int item, char out[32]) {
    out[0] = 0;
    const uint64_t names = vr_bottle_call(c, 0x80964e50ULL, player, 0, 0, 0, 0, 0, 0);
    if (names < HOS_HEAP_BASE) return 0;
    const uint64_t frame = vr_trade_frame(c), b = vr_trade_name_buffer(c, frame, NULL);
    vr_trade_call_on(c, frame, 0x82e9fe50ULL, names, b, (uint64_t)item, 0);
    const uint64_t text = recomp_load64(c, b);
    if (text < 0x80000000ULL || !hos_guest_range(text, 32)) return 0;
    for (int k = 0; k < 31; k++) if (!(out[k] = (char)recomp_load8(c, text + k))) break;
    out[31] = 0;
    return !strncmp(out, "Item_", 5);
}
/* asks for the actor named name in the slot (f_80c373e0(holder, slot, &buffer, 0)): 1 when the game took the ask */
static int vr_trade_create(Ctx *c, uint64_t holder, uint64_t slot, const char *name) {
    if (!(vr_trade_method(c, slot, 0x48, 0) & 1)) return 0;   /* (the slot can take a create) */
    const uint64_t frame = vr_trade_frame(c), b = vr_trade_name_buffer(c, frame, name);
    return (int)(vr_trade_call_on(c, frame, 0x80c373e0ULL, holder, slot, b, 0) & 1);
}
/* Shows the slot's new actor where origin and rot say, as ExecuteEventIgnitionShowItem's update does once the slot answers
   ready (its method +0x10): the slot's method +0x18 given a placement (+0 the record's vtable, *0x84c9e0a0 + 0x10; +8 the
   place; +0x14 the turn, row by row as an actor's at +0x328; +0x38 the scale; +0x48 0; +0x50 7: all three). Without it
   the actor is made but neither drawn nor moved (headless 26 Nov: it stayed at Link's feet, no draw of it). 1: shown */
static int vr_trade_ignite(Ctx *c, uint64_t slot, const float origin[3], const float rot[9]) {
    if (!(vr_trade_method(c, slot, 0x10, 0) & 1)) return 0;   /* (not ready yet) */
    const uint64_t vt = recomp_load64(c, slot);
    const uint64_t record = recomp_load64(c, 0x84c9e0a0ULL);
    if (vt < 0x80000000ULL || !hos_guest_range(vt + 0x18, 8) || record < 0x80000000ULL) return 0;
    const uint64_t frame = vr_trade_frame(c), p = frame + 0x40;
    const float one = 1.0f;
    uint32_t w;
    recomp_store64_sp(c, p, record + 0x10);
    for (int k = 0; k < 3; k++) memcpy(&w, &origin[k], 4), recomp_store32(c, p + 8 + 4 * k, w);
    for (int k = 0; k < 9; k++) memcpy(&w, &rot[k], 4), recomp_store32(c, p + 0x14 + 4 * k, w);
    memcpy(&w, &one, 4);
    for (int k = 0; k < 3; k++) recomp_store32(c, p + 0x38 + 4 * k, w);
    recomp_store64_sp(c, p + 0x48, 0);
    recomp_store32(c, p + 0x50, 7);
    return (int)(vr_trade_call_on(c, frame, recomp_load64(c, vt + 0x18), slot, p, 0, 0) & 1);
}
static void vr_trade_delete(Ctx *c, uint64_t holder, uint64_t slot) { vr_bottle_call(c, 0x80965ea0ULL, holder, slot, 0, 0, 0, 0, 0); }

/* The person Link attends to: his attention component ([[player + 0x270] + 0x158]) asked for its target of category cat
   (f_800dc3e0(attention, &cat, &handle, 0)), as ExecutePlayerShowItem's update asks it (0, then 1), the handle as it builds
   it (+0 the handle type's [0x84c9db48] + 0x10, +8 0, +0x10 the generation -1, +0x14 1) and lets it go ([0x84c9db50] + 0x10,
   f_8022b6f0). The handle's actor when live ([entry + 0x48] its generation, [entry + 0x40] the actor, not being
   destroyed), else 0. Read anew each time: never kept */
static uint64_t vr_trade_attention(Ctx *c, uint64_t player, int cat) {
    const uint64_t comps = recomp_load64(c, player + 0x270);
    if (comps < HOS_HEAP_BASE || !hos_guest_range(comps + 0x158, 8)) return 0;
    const uint64_t attention = recomp_load64(c, comps + 0x158);
    const uint64_t kind = recomp_load64(c, 0x84c9db48ULL), done = recomp_load64(c, 0x84c9db50ULL);
    if (attention < HOS_HEAP_BASE || kind < 0x80000000ULL || done < 0x80000000ULL) return 0;
    const uint64_t frame = vr_trade_frame(c), h = frame + 0x18;
    recomp_store32(c, frame + 0x10, (uint32_t)cat);
    recomp_store64_sp(c, h, kind + 0x10);
    recomp_store64_sp(c, h + 8, 0);
    recomp_store64_sp(c, h + 0x10, 0x1ffffffffULL);
    vr_trade_call_on(c, frame, 0x800dc3e0ULL, attention, frame + 0x10, h, 0);
    const uint64_t entry = recomp_load64(c, h + 8);
    const uint32_t gen = recomp_load32(c, h + 0x10);
    uint64_t actor = 0;
    if (gen != 0xffffffffu && entry >= HOS_HEAP_BASE && hos_guest_range(entry + 0x40, 16) && recomp_load32(c, entry + 0x48) == gen) {
        actor = recomp_load64(c, entry + 0x40);
        if (!oot_vr_equipment_ptr(actor, 0x340)) actor = 0;
        else {
            const uint32_t life = recomp_load32(c, actor + 0x2c);
            if (life >= 7 && life < 12) actor = 0;
        }
    }
    recomp_store64_sp(c, h, done + 0x10);
    vr_trade_call_on(c, frame, 0x8022b6f0ULL, h, 0, 0, 0);
    return actor;
}
/* actor takes item by their own ShowItemReplaceEventParam (f_80ccdbf0(actor)), as the game's accept check f_8282a150 walks
   it: an entry with an event name (f_81135210), the item as its ShowItemType (f_8280e460) and, when it uses its invalid
   condition (f_8280e520), its GameData flag (f_8280e580) not set. 1 yes (event: the entry's event name), 0 not this item,
   -1 they take none (no such parameter, or it is not loaded: the game's own path then waits on a lock, not taken here) */
static int vr_trade_takes(Ctx *c, uint64_t actor, int item, char event[48]) {
    event[0] = 0;
    const uint64_t param = vr_bottle_call(c, 0x80ccdbf0ULL, actor, 0, 0, 0, 0, 0, 0);
    if (param < HOS_HEAP_BASE || !hos_guest_range(param + 0x28, 8)) return -1;
    const uint64_t res = recomp_load64(c, param + 0x28);
    if (res < HOS_HEAP_BASE || !hos_guest_range(res, 16) || !recomp_load64(c, res)) return -1;
    const uint64_t frame = vr_trade_frame(c);
    recomp_store64_sp(c, frame + 0x10, res);
    recomp_store32(c, frame + 0x18, recomp_load32(c, res + 0xc));
    const uint64_t list = vr_trade_call_on(c, frame, 0x8280e730ULL, frame + 0x10, 0, 0, 0);
    uint64_t node = list >= HOS_HEAP_BASE ? vr_trade_call_on(c, frame, 0x8280dfc0ULL, list, 0, 0, 0) : 0;
    for (int nodes = 0; node >= HOS_HEAP_BASE && hos_guest_range(node, 0x20) && nodes < 32; nodes++, node = recomp_load64(c, node + 0x18)) {
        const int n = (int)recomp_load32(c, node + 8);
        const uint64_t entries = recomp_load64(c, node + 0x10);
        for (int i = 0; i < n && i < 64 && entries >= HOS_HEAP_BASE && hos_guest_range(entries + 8 * i, 8); i++) {
            const uint64_t e = recomp_load64(c, entries + 8 * i);
            if (e < HOS_HEAP_BASE) continue;
            const uint64_t name = vr_bottle_call(c, 0x81135210ULL, e, 0, 0, 0, 0, 0, 0);
            const uint64_t text = name >= HOS_HEAP_BASE && hos_guest_range(name, 8) ? recomp_load64(c, name) : 0;
            if (text < 0x80000000ULL || !hos_guest_range(text, 48) || !recomp_load8(c, text)) continue;
            const uint64_t type = vr_bottle_call(c, 0x8280e460ULL, e, 0, 0, 0, 0, 0, 0);
            if (type < 0x80000000ULL || !hos_guest_range(type, 4) || (int)recomp_load32(c, type) != item) continue;
            const uint64_t use = vr_bottle_call(c, 0x8280e520ULL, e, 0, 0, 0, 0, 0, 0);
            if (use >= 0x80000000ULL && hos_guest_range(use, 1) && recomp_load8(c, use) == 1) {
                const uint64_t flag = vr_bottle_call(c, 0x8280e580ULL, e, 0, 0, 0, 0, 0, 0);
                int set = 0;
                if (flag >= 0x80000000ULL && hos_guest_range(flag, 4) && oot_gamedata_bool(c, recomp_load32(c, flag), &set) && set) continue;
            }
            for (int k = 0; k < 47; k++) if (!(event[k] = (char)recomp_load8(c, text + k))) break;
            event[47] = 0;
            return 1;
        }
    }
    return 0;
}
/* The people whose ShowItemReplaceEventParam takes a trade item (trade-items-plan.md section 2, the actor packs' own tables).
   Only for a table the game has not bound yet (vr_trade_takes -1: it binds it on its first show, through a lock and a pool
   of its own, not done from here): then a person named here is offered the item and the game's accept decides */
static const char *const kVrTradeTakers[] = {
    "Npc_Hylia_Malon_Child", "Npc_Hylia_Talon_Child", "Npc_Hylia_Talon_Child_SecondTime", "Npc_Hylia_Soldier_003",
    "Npc_Hylia_Talon_Adult", "Npc_Hylia_Talon_Adult_Kakariko", "Npc_Hylia_Malon_Adult", "Npc_Hylia_049_Adult",
    "Npc_Hylia_017_Adult", "Npc_Hylia_053_Adult", "Npc_Kokiri_Fado_Adult", "Npc_Hylia_012_Adult", "Npc_Goron_Biggoron_Adult",
    "Npc_Goron_Medigoron_Adult", "Npc_Zora_KingZora_adult", "Npc_Hylia_045_Adult"};
static int vr_trade_taker(const char *name) {
    for (size_t i = 0; i < sizeof kVrTradeTakers / sizeof kVrTradeTakers[0]; i++) if (!strcmp(name, kVrTradeTakers[i])) return 1;
    return 0;
}
/* (Hand over) the hand at w (world, m) held out from Link (at link) toward the person (at to): how far out toward them
   (horizontally, m; 0 when not within kVrTradeOutCos of the way to them) */
static float vr_trade_offered(const float hand[3], const float link[3], const float to[3]) {
    const float dx = to[0] - link[0], dz = to[2] - link[2], hx = hand[0] - link[0], hz = hand[2] - link[2];
    const float d = sqrtf(dx * dx + dz * dz), out = sqrtf(hx * hx + hz * hz);
    if (d < 1e-3f || out < 1e-3f) return 0;
    const float along = (hx * dx + hz * dz) / d;
    return along >= out * kVrTradeOutCos ? along : 0;
}
/* (Link's update, an item held, no event) the person Link attends to; held out to them when they take it: the tap asked of
   the controls (hos_vr_trade_offer_take). Offered again only after the hand was drawn back, or after an event */
static void vr_trade_offer_step(Ctx *c, uint64_t player, int item, int hand, int64_t now) {
    static int64_t looked_at, out_since;
    static int armed = 1, takes_was = -2, item_was;
    static char who_was[64];
    if (now - looked_at < kVrTradeLookNs) return;
    looked_at = now;
    uint64_t who = vr_trade_attention(c, player, 0);
    if (!who) who = vr_trade_attention(c, player, 1);
    char name[64] = "", event[48] = "";
    if (who) {
        oot_vr_equipment_name(c, who, 0x260, name);
        if (!name[0]) oot_vr_equipment_name(c, who, 0x20, name);
    }
    float w[42], link[3], to[3];
    for (int k = 0; k < 3; k++) link[k] = vr_bomb_f(c, player + 796 + 4 * k), to[k] = who ? vr_bomb_f(c, who + 796 + 4 * k) : 0;
    const float out = who && rx_vr_hands_world(w) && w[21 * hand] >= .5f ? vr_trade_offered(w + 21 * hand + 1, link, to) : 0;
#ifdef HOOKSHOT_VR_RESEARCH
    {   /* (research builds: how far out the hand is, each second while Link attends to someone) */
        static int64_t logged;
        if (who && now - logged > 1000000000LL)
            logged = now, hos_log("vr: trade probe: the %s hand %.2f m out toward %s (%.2f m away), armed %d", hand ? "right" : "left", out,
                                  name[0] ? name : "someone", sqrtf((to[0] - link[0]) * (to[0] - link[0]) + (to[2] - link[2]) * (to[2] - link[2])), armed);
    }
#endif
    if (out < kVrTradeBackM) armed = 1;
    if (out < kVrTradeOutM) out_since = 0;
    else if (!out_since) out_since = now;
    const int takes = who && out_since && armed && now - out_since >= kVrTradeDwellNs ? vr_trade_takes(c, who, item, event) : -2;
    if (strcmp(name, who_was) || item != item_was) {
        snprintf(who_was, sizeof who_was, "%s", name), item_was = item;
        hos_log("vr: trade: attending to %s with item %d", name[0] ? name : "nobody", item);
    }
    if (takes != -2 && takes != takes_was)
        hos_log("vr: trade: item %d held out to %s: %s%s", item, name[0] ? name : "someone",
                takes > 0 ? "they take it: " : takes == 0 ? "not theirs" : "they take nothing", event);
    if (takes != -2) takes_was = takes;
    if (takes > 0 || (takes == -1 && vr_trade_taker(name))) {
        if (takes < 0) hos_log("vr: trade: item %d held out to %s, whose table is not bound yet: the game's accept decides", item, name);
        armed = 0, out_since = 0, __atomic_store_n(&vr_trade_offer_now, 1, __ATOMIC_RELAXED);
    }
    else if (takes == 0) armed = 0;   /* (not theirs: asked again once drawn back; -1, their table not loaded yet: asked again) */
}

/* The selected item while it is a trade item (31 to 44), else 0 */
static int vr_trade_selected_item(void) {
    const int probe = __atomic_load_n(&vr_trade_probe_item, __ATOMIC_RELAXED);
    const int item = probe ? probe : __atomic_load_n(&oot_vr_selected_index, __ATOMIC_RELAXED);
    return vr_trade_hold(item) ? item : 0;
}
/* item is owned: the radial's own test, by its row (the pouch's count) */
static int vr_trade_owned(Ctx *c, int item) {
    for (int i = 0; i < VR_RADIAL_ITEMS; i++)
        if (vr_radial_items[i].item == item) return oot_vr_radial_owned(c, &vr_radial_items[i]);
    return 0;
}
/* the hand holding it: the controls' (or the research probe's stand-in), -1 none */
static int vr_trade_hand_now(void) {
    const int probe = __atomic_load_n(&vr_trade_probe_hand, __ATOMIC_RELAXED);
    return probe >= 0 ? probe : hos_vr_trade_holder();
}

/* (Link's update, or the item's own) the held item placed on the VR hand, as the renderer draws it */
static void vr_trade_place(Ctx *c, uint64_t actor, int item) {
    const int hand = vr_trade_hand_now();
    float w[42], origin[3], rot[9];
    if (hand < 0 || !rx_vr_hands_world(w) || w[21 * hand] < .5f) return;
    const float *o = w + 21 * hand;
    if (vr_trade_pose(item, hand, o + 1, o + 9, o + 15, origin, rot)) vr_bomb_place(c, actor, origin, rot);
}

/* (Link's update) the item's actor made while a VR hand holds it, deleted once none does */
static void vr_trade_link_update(Ctx *c, uint64_t player) {
    static int64_t asked_at, owned_at, told_at;
    static int owned_item, owned, asks, told = -100, told_item;
    static uint64_t ours;           /* (our actor's address, compared only: never read through) */
    static char ours_name[32];
    static int shown;               /* (ours has been shown: vr_trade_ignite) */
    const int64_t now = hos_now_ns();
    const int item = vr_trade_selected_item();
    if (item != owned_item || now - owned_at > kVrTradeOwnedNs) owned_item = item, owned_at = now, owned = item && vr_trade_owned(c, item);
    __atomic_store_n(&vr_trade_selected_now, item && owned ? item : 0, __ATOMIC_RELAXED);
    const int hand = vr_trade_hand_now(), event = hos_vr_event_playing();
    const int want = rx_option(kVrTradeOption, 0) && hos_oot_vr_first_person() && !event && item && owned && hand >= 0;
    if (!want && !ours) {   /* (nothing of ours: nothing to read) */
        __atomic_store_n(&vr_trade_actor_now, 0, __ATOMIC_RELAXED);
        if (told != -1 || now - told_at >= kVrTradeTellNs) told = -1, told_at = now, rx_vr_trade_hand(-1, 0);
        return;
    }
    uint64_t holder = 0;
    const uint64_t slot = vr_trade_slot(c, player, &holder);
    char name[64] = "";
    const uint64_t actor = slot ? vr_trade_slot_actor(c, slot, name) : 0;
    if (ours && actor != ours) {   /* (gone: deleted by an event's Create, or with Link) */
        hos_log("vr: trade: %s is no longer in the slot%s", ours_name, actor ? " (another actor is: an event's)" : "");
        ours = 0;
    }
    char wanted[32] = "";
    if (want && !vr_trade_actor_name(c, player, item, wanted) && asks < 1) {
        asks++;
        hos_log("vr: trade: no actor name for item %d: not held", item);
    }
    if (want && wanted[0] && actor && actor == ours && strcmp(name, wanted)) {   /* (ours, for another item: the egg hatched) */
        hos_log("vr: trade: %s let go for %s", name, wanted);
        vr_trade_delete(c, holder, slot);
        ours = 0;
    } else if (want && wanted[0] && !actor && slot && now - asked_at > kVrTradeAskNs) {
        asked_at = now;
        const int ok = vr_trade_create(c, holder, slot, wanted);
        static int logged;
        if (logged < 12) logged++, hos_log("vr: trade: asked for %s (item %d) in the %s hand: %d", wanted, item, hand ? "right" : "left", ok);
    } else if (want && wanted[0] && actor && !ours && strcmp(name, wanted)) {   /* (the slot holds another's: left alone) */
        static int logged;
        if (logged < 4) logged++, hos_log("vr: trade: the slot holds %s, not ours: %s not made", name[0] ? name : "an actor", wanted);
    } else if (want && actor && !ours && !strcmp(name, wanted)) {   /* (made: ours from now on) */
        ours = actor;
        snprintf(ours_name, sizeof ours_name, "%s", name);
        hos_log("vr: trade: %s made (actor %#llx) and held in the %s hand", name, (unsigned long long)actor, hand ? "right" : "left");
    }
    if (!want && ours && actor == ours) {
        vr_trade_delete(c, holder, slot);
        hos_log("vr: trade: %s put away (%s)", ours_name, event ? "an event began" : hand < 0 ? "let go" : !item || !owned ? "no longer selected or owned" : "off");
        ours = 0;
    }
    if (!ours) shown = 0;   /* (a new actor may have the old one's address: shown again) */
    if (want && ours && actor == ours && !shown) {
        float w[42], origin[3], rot[9];
        if (rx_vr_hands_world(w) && w[21 * hand] > .5f &&
            vr_trade_pose(item, hand, w + 21 * hand + 1, w + 21 * hand + 9, w + 21 * hand + 15, origin, rot) &&
            vr_trade_ignite(c, slot, origin, rot)) {
            shown = 1;
            hos_log("vr: trade: %s shown in the %s hand", ours_name, hand ? "right" : "left");
        }
    }
    const uint64_t held = want && ours && actor == ours ? actor : 0;
    __atomic_store_n(&vr_trade_actor_now, held, __ATOMIC_RELAXED);
    if (held) vr_trade_place(c, held, item);
    if (held && rx_option(kVrTradeUseOption, 0) && rx_option(kVrTradeOfferOption, 0)) vr_trade_offer_step(c, player, item, hand, now);
    /* (the renderer: the hand and the item while ours is held; -2 while ours is still there, let go: hidden meanwhile) */
    const int tell = held ? hand : ours ? -2 : -1, tell_item = held || ours ? item : 0;
    if (tell != told || tell_item != told_item || now - told_at >= kVrTradeTellNs)
        told = tell, told_item = tell_item, told_at = now, rx_vr_trade_hand(tell, tell_item);
}

#ifdef HOOKSHOT_VR_RESEARCH   /* (the research probe and its stand-in hand: research builds only) */
static volatile uint64_t vr_trade_probe_above;   /* (mode 2: this actor placed 1.3 m above Link each update) */
/* the item given (when not owned) and selected, as the radial's test does */
static void vr_trade_probe_select(Ctx *c, uint64_t player, uint64_t inventory, int item, int child) {
    char wanted[32];
    const int named = vr_trade_actor_name(c, player, item, wanted);
    for (int i = 0; i < VR_RADIAL_ITEMS; i++) {
        const VrRadialItem *it = &vr_radial_items[i];
        if (it->item != item) continue;
        const int had = oot_item_count(c, it->own);
        if (!had) oot_pouch_change(c, it->own, 1);
        hos_log("vr: trade probe: %s had %d, now %d; the game names item %d %s", it->own, had, oot_item_count(c, it->own), item,
                named ? wanted : "(nothing)");
    }
    vr_bottle_call(c, 0x81231c00ULL, inventory, child ? 1 : 0, (uint64_t)item, 0, 1, 0, 0);
    __atomic_store_n(&vr_trade_probe_item, item, __ATOMIC_RELAXED);
    hos_log("vr: trade probe: selected item %d through pouch_assignableitem_change (%s)", item, child ? "child" : "adult");
}
/* RX_VR_TRADE_PROBE: 1 log; 2 one item (RX_VR_TRADE_ITEM, default 33) made by the game's calls at 4 s, placed above Link,
   deleted at 12 s; 3 each item of RX_VR_TRADE_ITEMS (a list, 33,31,32; else RX_VR_TRADE_ITEM) of Link's age in turn, 16 s
   each from 4 s: selected, held by the stand-in right hand from 2 to 14 s into its turn (the real path), let go; 4 as 3,
   without the stand-in hand: the controls' own (the scripted hands' grip and trigger, FAKE_XR_HANDS). Starts again when
   Link's actor changes (an age switch). Every mode logs whom Link attends to (category 0 and 1) and whether they take the
   selected item */
static void vr_trade_probe(Ctx *c, uint64_t player) {
    static int mode = -1, items[16], n, step, done_logged;
    static int64_t first;
    static uint64_t link_was;
    if (mode < 0) {
        mode = vr_research_int("RX_VR_TRADE_PROBE", 0);
        const char *list = vr_research_getenv("RX_VR_TRADE_ITEMS");
        for (const char *q = list; q && *q && n < 16;) {
            items[n++] = atoi(q);
            while (*q && *q != ',') q++;
            if (*q) q++;
        }
        if (!n) items[n++] = vr_research_int("RX_VR_TRADE_ITEM", 33);
    }
    if (!mode) return;
    const uint64_t inventory = vr_bottle_inventory(c);
    if (!inventory) return;
    const int64_t now = hos_now_ns();
    if (player != link_was) link_was = player, first = 0, step = 0, done_logged = 0, __atomic_store_n(&vr_trade_probe_hand, -1, __ATOMIC_RELAXED);
    if (!first) first = now;
    const float t = (float)((now - first) / 1e9);
    uint64_t holder = 0;
    const uint64_t slot = vr_trade_slot(c, player, &holder);
    char name[64];
    const uint64_t actor = slot ? vr_trade_slot_actor(c, slot, name) : 0;
    {   /* (every 0.25 s, on change: the selection, the slot, its actor) */
        static int64_t looked;
        static uint64_t sig_was = 1;
        if (now - looked > 250000000LL) {
            looked = now;
            const int holds = slot ? (int)(vr_trade_method(c, slot, 0x40, 0) & 1) : -1;
            const int free = slot ? (int)(vr_trade_method(c, slot, 0x48, 0) & 1) : -1;
            const uint64_t sig = ((uint64_t)holds + 3) * 7 + (uint64_t)free * 31 + actor * 131 +
                                 (uint64_t)__atomic_load_n(&oot_vr_selected_index, __ATOMIC_RELAXED) * 977 +
                                 (uint64_t)hos_vr_event_playing() * 7919;
            if (sig != sig_was) {
                float p[3] = {0, 0, 0}, l[3];
                for (int k = 0; k < 3 && actor; k++) p[k] = vr_bomb_f(c, actor + 796 + 4 * k);
                for (int k = 0; k < 3; k++) l[k] = vr_bomb_f(c, player + 796 + 4 * k);
                hos_log("vr: trade probe: t %.2f: selected %d (probe %d), event %d, holder %#llx slot %#llx holds %d free %d, actor %#llx %s "
                        "at %.2f %.2f %.2f (Link at %.2f %.2f %.2f) life %u flags %#x", t, __atomic_load_n(&oot_vr_selected_index, __ATOMIC_RELAXED),
                        __atomic_load_n(&vr_trade_probe_item, __ATOMIC_RELAXED), hos_vr_event_playing(), (unsigned long long)holder,
                        (unsigned long long)slot, holds, free, (unsigned long long)actor, actor ? name : "-", p[0], p[1], p[2], l[0], l[1], l[2],
                        actor ? recomp_load32(c, actor + 0x2c) : 0, actor ? recomp_load32(c, actor + 0x4ac) : 0);
                sig_was = sig;
            }
        }
    }
    {   /* (every 2 s while a hand holds ours: where the game has it, and the hand) */
        static int64_t placed_log;
        const uint64_t held = __atomic_load_n(&vr_trade_actor_now, __ATOMIC_RELAXED);
        float w[42];
        if (held && held == actor && now - placed_log > 2000000000LL && rx_vr_hands_world(w)) {
            placed_log = now;
            hos_log("vr: trade probe: t %.2f: %s at %.2f %.2f %.2f, the right hand at %.2f %.2f %.2f (valid %.0f)", t, name,
                    vr_bomb_f(c, actor + 796), vr_bomb_f(c, actor + 800), vr_bomb_f(c, actor + 804), w[22], w[23], w[24], w[21]);
        }
    }
    {   /* (every 0.5 s, on change: whom Link attends to, and whether they take the selected item) */
        static int64_t looked;
        static char was[160];
        if (now - looked > 500000000LL && !hos_vr_event_playing()) {
            looked = now;
            char line[160] = "", name[64], event[48];
            const int item = vr_trade_selected_item();
            for (int cat = 0; cat < 2; cat++) {
                const uint64_t who = vr_trade_attention(c, player, cat);
                name[0] = 0;
                if (who) oot_vr_equipment_name(c, who, 0x260, name);
                if (who && !name[0]) oot_vr_equipment_name(c, who, 0x20, name);
                const int takes = who && item ? vr_trade_takes(c, who, item, event) : -2;
                float d = 0;
                for (int k = 0; who && k < 3; k += 2) { const float e = vr_bomb_f(c, who + 796 + 4 * k) - vr_bomb_f(c, player + 796 + 4 * k); d += e * e; }
                const size_t n = strlen(line);
                snprintf(line + n, sizeof line - n, "%s%d: %s %.2f m takes %d %s", cat ? "; " : "", cat, who ? (name[0] ? name : "?") : "-",
                         sqrtf(d), takes, takes > 0 ? event : "");
            }
            if (strcmp(line, was)) snprintf(was, sizeof was, "%s", line), hos_log("vr: trade probe: t %.2f: item %d, attending %s", t, item, line);
        }
    }
    if (mode == 1 || hos_vr_event_playing()) return;
    int child = 1;
    if (!oot_gamedata_bool(c, 0xcea220d3u, &child)) child = 1;
    if (mode == 2) {   /* mode 2: the game's calls by hand: made at 4 s, placed above Link, deleted at 12 s */
        static int asked, deleted;
        if (step == 0 && t > 2) step = 1, vr_trade_probe_select(c, player, inventory, items[0], child);
        if (t > 4 && !asked && slot) {
            char wanted[32];
            if (vr_trade_actor_name(c, player, items[0], wanted))
                asked = 1, hos_log("vr: trade probe: t %.2f: asked for %s: %d", t, wanted, vr_trade_create(c, holder, slot, wanted));
        }
        __atomic_store_n(&vr_trade_probe_above, t > 4 && t < 12 ? actor : 0, __ATOMIC_RELAXED);
        if (t >= 12 && !deleted && slot) deleted = 1, vr_trade_delete(c, holder, slot), hos_log("vr: trade probe: t %.2f: deleted", t);
        return;
    }
    /* mode 3: each item of Link's age in turn, the stand-in right hand holding it; 4: the turn from RX_VR_TRADE_PICK_FILE when
       set (its number, read each second: a run's route picks the item), the controls' own hands */
    int turn = t < 4 ? -1 : (int)((t - 4) / 16), k = -1;
    if (mode == 4 && vr_research_getenv("RX_VR_TRADE_PICK_FILE")) {
        static int64_t read_at;
        static int picked = -1;
        if (now - read_at > 1000000000LL) {
            read_at = now;
            FILE *f = fopen(vr_research_getenv("RX_VR_TRADE_PICK_FILE"), "r");
            if (f) { if (fscanf(f, "%d", &picked) != 1) picked = -1; fclose(f); }
        }
        turn = t < 4 ? -1 : picked;
    }
    for (int i = 0, seen = 0; i < n; i++)
        if ((items[i] <= 33) == !!child && seen++ == turn) k = i;
    if (turn >= 0 && k < 0) {
        __atomic_store_n(&vr_trade_probe_hand, -1, __ATOMIC_RELAXED);
        if (!done_logged) done_logged = 1, hos_log("vr: trade probe: t %.2f: done (%s)", t, child ? "child" : "adult");
        return;
    }
    if (k < 0) return;
    const float in = t - 4 - 16.0f * (float)turn;
    if (step != turn + 1) step = turn + 1, vr_trade_probe_select(c, player, inventory, items[k], child);
    if (mode == 3) __atomic_store_n(&vr_trade_probe_hand, in > 2 && in < 14 ? 1 : -1, __ATOMIC_RELAXED);
}
#else
static void vr_trade_probe(Ctx *c, uint64_t player) { (void)c, (void)player; }
#endif

/* (host/hos_main.c hos_oot_lift_player, VR HOOK: every actor's movement update) Link's: the item made or deleted; the held
   item's: placed on the VR hand */
void hos_vr_trade_actor_update(Ctx *c, uint64_t actor) {
    if (!actor) return;
    if (actor == __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED)) {
        vr_trade_probe(c, actor);
        vr_trade_link_update(c, actor);
        return;
    }
    if (actor == __atomic_load_n(&vr_trade_actor_now, __ATOMIC_RELAXED)) vr_trade_place(c, actor, vr_trade_selected_item());
#ifdef HOOKSHOT_VR_RESEARCH
    {   /* (the probe, any mode: each person (an Npc_ actor) once, with where they are: a place to put Link for a run) */
        static int mode = -1, n;
        static uint64_t seen[2048];   /* (open addressing; full at 1500: no more names read) */
        if (mode < 0) mode = vr_research_int("RX_VR_TRADE_PROBE", 0);
        unsigned i = (unsigned)((actor >> 4) * 2654435761u) & 2047u;
        while (seen[i] && seen[i] != actor) i = (i + 1) & 2047u;
        if (mode && !seen[i] && n < 1500) {
            char name[64];
            seen[i] = actor, n++;
            oot_vr_equipment_name(c, actor, 0x260, name);
            if (!name[0]) oot_vr_equipment_name(c, actor, 0x20, name);
            if (!strncmp(name, "Npc_", 4))
                hos_log("vr: trade probe: %s at %.2f %.2f %.2f", name, vr_bomb_f(c, actor + 796), vr_bomb_f(c, actor + 800), vr_bomb_f(c, actor + 804));
        }
    }
    if (actor == __atomic_load_n(&vr_trade_probe_above, __ATOMIC_RELAXED)) {   /* (the probe's mode 2) */
        const uint64_t link = __atomic_load_n(&oot_vr_player_actor, __ATOMIC_RELAXED);
        float origin[3], rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, was[3];
        for (int k = 0; k < 3; k++) origin[k] = vr_bomb_f(c, link + 796 + 4 * k) + (k == 1 ? 1.3f : 0), was[k] = vr_bomb_f(c, actor + 796 + 4 * k);
        static int64_t logged;
        if (hos_now_ns() - logged > 1000000000LL)
            logged = hos_now_ns(), hos_log("vr: trade probe: the item found at %.2f %.2f %.2f, placed at %.2f %.2f %.2f", was[0], was[1],
                                           was[2], origin[0], origin[1], origin[2]);
        vr_bomb_place(c, actor, origin, rot);
    }
#endif
}
