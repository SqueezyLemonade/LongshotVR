/* Hookshot VR: a trade item's controls in the VR hands (first person, option 1040: Trade items in the hands).

   A piece of vr/input/controllers_host.c (so of host/nn_hid.c), included there after the bottle's controls: it uses that
   file's HookshotVrHand reads. Not compiled on its own. The game side is vr/items/trade/trade_host.c (in host/hos_main.c):
   it makes the item's own actor and places it on the hand that holds it.

   With a trade item selected and owned (the VR radial menu, or the game's own): a grip of either hand takes it (grip
   holds, as for the bottle), not one behind the shoulder that is the sword's or one near a bomb; letting go of the grip
   puts it away.
   Using it (option 1041, Show item): the holding hand's trigger is the game's own use of the item, its show: the game's
   item button (ZR) tapped once for kVrTradeZrNs as it goes down, whichever hand holds it. The game then does all of it
   (ExecutePlayerShowItem, docs/vr-knowledge/research/trade-items-plan.md section 1.1): the person Link attends to takes
   it by their own table and plays their own event, or the game's own "not useful here" scene plays. Meanwhile no other
   trigger is the game's ZR (a right trigger with the item not in a hand shows nothing, as for the bottle), and the holding
   hand's trigger is never the game's ZL. Held out to someone who takes it (option 1042, Hand over: the game side's
   hos_vr_trade_offer_take), the same tap. */
#define kVrTradeZrNs 130000000LL   /* (the game's ZR tapped this long: 8 frames, as the bottle's own use) */
int hos_vr_trade_selected(void);   /* (vr/items/trade/trade_host.c: the selected trade item, owned; 0 none) */
int hos_vr_trade_offer_take(void);   /* (the same: 1 once when the held item is held out to someone who takes it) */
static volatile int vr_trade_holder_now = -1;
int hos_vr_trade_holder(void) { return __atomic_load_n(&vr_trade_holder_now, __ATOMIC_RELAXED); }

/* which hand holds the trade item (-1 none). on: first person, the option on, a trade item selected; free: not in a menu.
   While on, the game's ZR in *raw is only the use's tap (option 1041) */
static int vr_trade(const HookshotVrHand hands[2], int on, int free, uint64_t *raw, int64_t now) {
    int hos_vr_bomb_in_reach(int hand);   /* (vr/items/bomb/bomb_host.c: a grip near a bomb takes the bomb) */
    int hos_vr_event_playing(void);       /* (vr/camera/view_host.c: an event plays, a talk among them) */
    static int holder = -1, grip_was[2], use_was;
    static int64_t zr_until;
    for (int k = 0; k < 2; k++) {
        /* (tracking lost a moment: the grip as it was, never a let-go by itself, as the sword's and the stick's) */
        const int grip = hands[k].valid ? hands[k].squeeze > (grip_was[k] ? 0.35f : 0.55f) : grip_was[k];
        if (holder < 0 && on && free && grip && !grip_was[k] && hos_vr_sword_holder() < 0 && !hos_vr_sword_claims(k) &&
            !hos_vr_bomb_in_reach(k)) {
            holder = k;
            hos_log("vr: trade: item %d taken by the %s hand", hos_vr_trade_selected(), k ? "right" : "left");
        }
        if (holder == k && (!grip || !on)) {
            holder = -1;
            hos_log("vr: trade: let go%s", on ? "" : " (not selected or not first person)");
        }
        grip_was[k] = grip;
    }
    __atomic_store_n(&vr_trade_holder_now, holder, __ATOMIC_RELAXED);
    const int use_on = on && rx_option(1041, 0);
    if (use_on) {   /* (Show item: the holding hand's trigger, or the item held out, is the game's show, one tap) */
        *raw &= ~(1ULL << HOS_PAD_RTRIGGER);
        if (holder >= 0) *raw &= ~(1ULL << (holder ? HOS_PAD_RTRIGGER : HOS_PAD_LTRIGGER));
        const int use = holder >= 0 && hands[holder].valid && hands[holder].trigger > (use_was ? 0.35f : 0.55f);
        const int offer = holder >= 0 && hos_vr_trade_offer_take();
        if (((use && !use_was) || offer) && free && !hos_vr_event_playing() && now >= zr_until) {
            zr_until = now + kVrTradeZrNs;
            hos_log("vr: trade: item %d shown (%s, the %s hand): the game's item button", hos_vr_trade_selected(),
                    offer ? "held out" : "trigger", holder ? "right" : "left");
        }
        use_was = use;
        if (now < zr_until) *raw |= 1ULL << HOS_PAD_RTRIGGER;
    } else use_was = 0, zr_until = 0;
    return holder;
}
