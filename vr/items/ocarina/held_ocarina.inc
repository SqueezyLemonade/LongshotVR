// Hookshot VR: the ocarina on the VR belt, first person (VR tab: Ocarina in the hands, option 980).
//
// A piece of vr/body/vk_vr_body.cpp, included there after vr/items/gear/held_gear.inc (it uses the rig cache,
// canonical_rig and aff_change) and before vr/items/gear/equipment_skin.inc, which hands it the ocarina's draws. Not
// compiled on its own.
//
// Link carries his ocarina at the back of his belt once he owns one: a holder (Item_OcarinaHolder_Fairy or _Time, its band
// of belt leather round it) with the ocarina in it (Item_Ocarina_Fairy or _Time). Which ones the game draws is its own
// choice (none, the Fairy Ocarina, the Ocarina of Time); their draws are recognised by their vertex buffer sizes
// (rig::ocarina_shapes, rig::ocarina_holder_shapes: vk_vr_ocarina.h, made by vr/tools/generate/ocarina.py). Drawn where the
// game wears them, they floated off the VR body; before this they were hidden in first person (on worn_items.py's list; now,
// whenever they have no VR pose, link_worn_hidden hides them by their equipment kind).
//
// Where they go: on the VR body's belt, at its front (VR menu Ocarina, Belt side: left or right), where the player sees it
// and can reach it.
// - Where the game has each one is its own model bind (vr/items/gear/gear_bind_host.c, gear-on-body.md): both hang on Link's
//   bone Pod_B at his belt with the same offset. The game side hands over that attachment (the model's first palette matrix
//   against Link's palette slot the bone hangs from); here it is put on the VR body's same slot, then turned about the VR
//   waist joint's upright axis from where the game wears it (at his back) to the front left or right. Nothing is learned
//   from his pose: before, the attachment was learned by distance and stillness, and his door and loading-zone animations
//   (and an older frame's body, 6c7d327d) put the ocarina off the belt (the user, 2 Dec).
// - No bind of the game's this moment (the first frames after a load): left out near Link (link_worn_hidden).
// In a VR hand: while the game side says a VR hand holds it (ocarina_hand: vr/items/ocarina/ocarina_host.c), the ocarina is
// drawn in that hand: with the game's own grip while the game binds it to that hand's wrist (Link playing it), else on the
// hand's Weapon_L mount (the hookshot's, rig::hookshot_left_* / _right_*); its holder stays on the belt. Each draw on the belt
// also tells the game side where it is (ocarina_belt_drawn), for the grip that takes it.
// RX_VR_NO_OCARINA=1 turns this off (hidden, as before), for comparison.
constexpr float kOcarinaBeltAngle = 0.70f;   // (radians from his front toward his left: 40 degrees, the front left; the
                                             // VR menu's Ocarina, Belt side Right: as far toward his right)
static float ocarina_belt_angle() { return opts.vr_ocarina_side ? -kOcarinaBeltAngle : kOcarinaBeltAngle; }

bool ocarina_model(uint64_t vb0, uint64_t bytes) {
    if (!vb0 || bytes != rig::ocarina_matrices * 48ull) return false;
    for (uint64_t s : rig::ocarina_shapes) if (s == vb0) return true;
    return false;
}
bool ocarina_holder_model(uint64_t vb0, uint64_t bytes) {
    if (!vb0 || bytes != rig::ocarina_holder_matrices * 48ull) return false;
    for (uint64_t s : rig::ocarina_holder_shapes) if (s == vb0) return true;
    return false;
}
// (skin_draw.inc) an ocarina or holder draw: its colour pass binds the palette in vertex uniform buffer 4, not 3
bool held_ocarina_draw(uint64_t vb0) {
    for (uint64_t s : rig::ocarina_shapes) if (s && s == vb0) return true;
    for (uint64_t s : rig::ocarina_holder_shapes) if (s && s == vb0) return true;
    return false;
}
static bool ocarina_enabled() {
    static const bool off = env_on("RX_VR_NO_OCARINA");
    return !off && opts.vr_ocarina;
}

// The turn about the waist joint's upright axis (model space) that takes the holder from where the game wears it to the belt
// side's angle; the angle it was worn at into *worn (radians from his front toward his left)
static Aff ocarina_belt_turn(const Aff& holder_rel, V3 waist, float* worn) {
    const V3 d = sub(holder_rel.t, waist);
    *worn = std::atan2(d.x, d.z);
    const M3 r = axis_angle({0, 1, 0}, ocarina_belt_angle() - *worn);
    return {r, sub(waist, apply(r, waist))};
}

// The ocarina's or the holder's draw on the VR belt or in a VR hand: its palette moved from the game's place to the VR
// one, or nullptr (not placed this frame: left out near Link by link_worn_hidden). Where the game has it is the game's own
// model bind (vr/items/gear/gear_bind_host.c: Pod_B, his belt, or a hand while he plays it), never learned from his pose.
std::shared_ptr<const std::vector<float>> held_ocarina(const std::vector<float>& raw, V3 o, uint64_t frame,
                                                       const LinkBody& body, bool holder, const GearBind* bind) {
    if (!ocarina_enabled() || raw.size() < 12) return nullptr;
    std::lock_guard lk(cache_mu);
    const Entry* vr = canonical_rig(frame, body);
    if (!vr) return nullptr;
    const rig::Model& M = vr->adult ? rig::adult : rig::child;
    if (vr->out->size() < (size_t)M.slots * 12) return nullptr;
    const bool bound = bind && bind->adult == vr->adult && bind->slot >= 0 && bind->slot < M.slots;
    const int hand = holder ? -1 : ocarina_hand();
    Aff placed{};
    if (hand >= 0) {
        // in a VR hand: the game's own grip when the game has it bound to that hand's wrist (Link playing it), else the
        // hand's Weapon_L mount (the hookshot's, rig::hookshot_left_* / _right_*)
        const Aff wrist = shifted(aff(vr->out->data() + M.arm[hand].wrist * 12), vr->origin);
        const bool grip = bound && bind->slot == M.arm[hand].wrist;
        placed = grip ? mul(wrist, aff(bind->a))
                      : mul(wrist, aff(hand ? (vr->adult ? rig::hookshot_right_adult : rig::hookshot_right_child)
                                            : (vr->adult ? rig::hookshot_left_adult : rig::hookshot_left_child)));
        static std::atomic<int> told{-1};
        if (told.exchange(hand * 2 + (grip ? 1 : 0)) != hand * 2 + (grip ? 1 : 0))
            logf("vr: ocarina: in the %s VR hand (%s)", hand ? "right" : "left", grip ? "the game's own grip" : "on the Weapon_L mount");
    } else {
        if (!bound) return nullptr;
        // on the VR belt: where the game binds it on his belt, put on the VR waist and turned about the waist joint's upright
        // axis to the front (the Belt side's), the ocarina with its holder (they share the bind)
        const Aff vr_waist = shifted(aff(vr->out->data() + M.waist * 12), vr->origin);
        Aff waist_inv;
        if (!invert(vr_waist, &waist_inv)) return nullptr;
        const Aff rel = mul(mul(waist_inv, shifted(aff(vr->out->data() + bind->slot * 12), vr->origin)), aff(bind->a));
        // (the turn is the holder's, the ocarina's too while its holder was drawn lately, so it stays in its holder: their
        // models' roots differ, and each turned by its own the ocarina would come out of it)
        static Aff holder_turn[2];
        static uint64_t holder_turn_frame[2] = {~0ull, ~0ull};
        static float holder_worn[2];
        const int age = vr->adult ? 1 : 0;
        float worn = 0;
        Aff turn = ocarina_belt_turn(rel, v3(M.waist_pos), &worn);
        if (holder) holder_turn[age] = turn, holder_turn_frame[age] = frame, holder_worn[age] = worn;
        else if (holder_turn_frame[age] != ~0ull && holder_turn_frame[age] <= frame && frame - holder_turn_frame[age] <= 2)
            turn = holder_turn[age], worn = holder_worn[age];
        placed = mul(mul(vr_waist, turn), rel);
        static std::atomic<int> told{0};
        if (told.fetch_add(1) < 4)
            logf("vr: ocarina: %s on the VR belt as the game binds it (%s, worn %.0f degrees from his front, turned to the front %s)",
                 holder ? "the holder" : "the ocarina", bind->name, worn * 57.2958f, opts.vr_ocarina_side ? "right" : "left");
        if (!holder) {
            const float at[3] = {placed.t.x, placed.t.y, placed.t.z};
            ocarina_belt_drawn(at);
        }
    }
    Aff game_inv;
    if (!invert(shifted(aff(raw.data()), o), &game_inv)) return nullptr;
    const Aff delta = mul(placed, game_inv);
    auto out = std::make_shared<std::vector<float>>(raw.size());
    for (size_t i = 0; i < raw.size() / 12; i++)
        store(out->data() + i * 12, shifted(mul(delta, shifted(aff(raw.data() + i * 12), o)), mul(o, -1.0f)));
    for (float f : *out) if (!std::isfinite(f)) return nullptr;
    return out;
}
