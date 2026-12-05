// Hookshot VR: the Megaton Hammer in the VR hand that holds it (first person, VR tab: Hammer in the hands).
//
// A piece of vr/items/gear/held_gear.inc (so of vr/body/vk_vr_body.cpp), included there after the Deku Stick's
// (vr/items/deku_stick/held_stick.inc: its helpers, stick_game_hand), before anchored_skin, which hands it the hammer's
// draws. Not compiled on its own.
// The held model is Item_Hammer (Weapon_Hammer's): one rigid matrix (rig::hammer_*, made by vr/tools/generate/hand_sockets.py
// from the player's own files). It is held as the stick is: the VR wrist x the game's Weapon_L mount x (its grip back to
// its origin) x its bone, in the left hand; in the right on the mirrored mount.
// Which draws: only a hammer whose origin is in one of Link's own game hands is his held one; any other (an item get's, in
// a chest) is drawn as the game has it.
// Where it goes: the VR hand that holds it (vr::hammer_hand, from vr/input/controllers_host.c vr_hammer); hidden while it
// is let go and the game still puts it away (-2); and when no VR hand holds it (the game's own buttons) in the VR hand the
// game holds it in: first person never draws it in the game's pose.
// Where the VR hand holds it: just above the knob (rig::hammer_grip, hand_sockets.py HAMMER_GRIP); the game side places
// the hammer's actor the same way (hammer_host.c kVrHammerGripZ).
bool hammer_model(uint64_t vb0, uint64_t bytes) {
    if (bytes < rig::hammer_matrices * 48ull) return false;   // (some passes bind a larger buffer: only the palette moves)
    for (uint64_t s : rig::hammer_shapes)
        if (s == vb0) return true;
    return false;
}
// The game's hammer (world): its model's origin, from its rigid matrix
Aff hammer_game_model(const std::vector<float>& raw, V3 o) {
    Aff root_inv{};
    invert(aff(rig::hammer_root), &root_inv);
    return mul(shifted(aff(raw.data() + rig::hammer_rigid_slot * 12), o), root_inv);
}
std::shared_ptr<const std::vector<float>> held_hammer(const std::vector<float>& raw, V3 o, uint64_t frame, const LinkBody& body) {
    const Aff game = hammer_game_model(raw, o);
    Aff vr_hammer{};
    int side = -1, game_hand = -1;
    float nearest = 0;
    {
        std::lock_guard lk(cache_mu);
        game_hand = stick_game_hand(game.t, frame, body, &nearest);   // (the stick's test: its origin at a game wrist)
        if (game_hand < 0) {   // (not in Link's hands: drawn as the game has it)
            static std::atomic<int> told{0};
            if (told.fetch_add(1) < 8)
                logf("vr: hammer: a hammer %.2f m from Link's game hands left as the game draws it", nearest);
            return std::make_shared<std::vector<float>>(raw);
        }
        const int held = hammer_hand();
        if (held == -2) return std::make_shared<std::vector<float>>(raw.size(), 0.0f);   // (let go: hidden, every vertex at one point)
        side = held >= 0 ? held : game_hand;
        if (!body.hand[side].valid) return nullptr;
        const Entry* rig_now = canonical_rig(frame, body);
        if (!rig_now) return nullptr;
        const rig::Model& M = rig_now->adult ? rig::adult : rig::child;
        const Aff socket = aff(side ? (rig_now->adult ? rig::hammer_right_adult : rig::hammer_right_child)
                                    : (rig_now->adult ? rig::hammer_adult : rig::hammer_child));
        Aff root_inv{};
        invert(aff(rig::hammer_root), &root_inv);
        vr_hammer = mul(mul(shifted(aff(rig_now->out->data() + M.arm[side].wrist * 12), rig_now->origin), socket), root_inv);
    }
    Aff inv;
    if (!invert(game, &inv)) return nullptr;
    const Aff delta = mul(vr_hammer, inv);
    auto out = std::make_shared<std::vector<float>>(raw);
    for (size_t i = 0; i < rig::hammer_matrices; i++)
        store(out->data() + i * 12, shifted(mul(delta, shifted(aff(raw.data() + i * 12), o)), mul(o, -1.0f)));
    for (size_t i = 0; i < rig::hammer_matrices * 12; i++) if (!std::isfinite((*out)[i])) return nullptr;
    static std::atomic<int> told_side{-1};
    static std::atomic<int64_t> told_at{0};   // (and once a second for 10 s, to set beside the game's damage sensor)
    const int64_t ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    static std::atomic<int64_t> side_at{0};
    if (told_side.load() != side) side_at = ms;
    if (ms - side_at.load() < 10000 && ms - told_at.load() > 1000) {
        told_at = ms;
        const V3 head = add(apply(vr_hammer.r, v3(rig::hammer_head)), vr_hammer.t);
        logf("vr: hammer drawn: the head's middle at %.2f %.2f %.2f (%s VR hand)", head.x, head.y, head.z, side ? "right" : "left");
    }
    if (told_side.exchange(side) != side) {
        const V3 head = add(apply(vr_hammer.r, v3(rig::hammer_head)), vr_hammer.t);
        logf("vr: hammer held in the %s VR hand%s (the game holds it in Link's %s hand, %.2f m from its wrist; the VR head's "
             "middle at %.2f %.2f %.2f)", side ? "right" : "left", hammer_hand() < 0 ? " (the game's own, no VR grip)" : "",
             game_hand ? "right" : "left", nearest, head.x, head.y, head.z);
    }
    return out;
}
