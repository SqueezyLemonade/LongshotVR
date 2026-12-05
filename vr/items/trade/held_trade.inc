// Hookshot VR: a trade item in the VR hand that holds it (first person, option 1040: Trade items in the hands).
//
// A piece of vr/body/vk_vr_body.cpp, included there after vr/items/bottle/held_bottle.inc (it uses its bottle_grip_axes)
// and before vr/items/gear/equipment_skin.inc, which hands it the item's draws. Not compiled on its own.
// The held item is the game's own show-item actor (Item_<Name>, vr/items/trade/trade_host.c), placed by the game side on
// the VR hand a game frame ago; its model is drawn where the hand is now: every draw of it is moved by one change, from
// where the game has the model (its first palette matrix) to where the hand holds it (vr_trade_pose in
// vr/items/trade/trade_pose.h, the same place the game side puts the actor), so all its parts, and its own animation, move
// together. Which draws: the item's models (vk_vr_trade_items.h, made by vr/tools/generate/trade_items.py from the player's
// own files), only while the game side says a hand holds that item (vr::trade_hand, vr::trade_item: never during an event,
// whose own copy of the item is the game's to draw), and only near Link. Let go (-2), until the game side has deleted it,
// it is hidden.
constexpr float kTradeNearHand = .6f;   // (m: the model this close to the VR hand is the held one; the game side put it there)
constexpr float kTradeNearBody = 1.5f;  // (m: or this close to Link's root, if the game did not move it: not the broken sword,
                                        //  whose model is also Link's own broken Biggoron sword)
// (by its vertex buffer and its palette: the buffer bound may be longer than the model's matrices, as the bottle's)
const rig::TradeShape* trade_shape(uint64_t vb0, uint64_t bytes) {
    for (unsigned i = 0; i < rig::trade_shape_count; i++) {
        const rig::TradeShape& s = rig::trade_shapes[i];
        if (s.vb0 != vb0 || !s.matrices) continue;
        if (bytes >= s.matrices * 48ull && bytes < s.matrices * 48ull + 256) return &s;
        static std::atomic<int> told{0};
        if (told.fetch_add(1, std::memory_order_relaxed) < 8)
            logf("vr: trade: a draw of vb0 %llu with a %llu-byte palette, not the model's %u matrices", (unsigned long long)vb0,
                 (unsigned long long)bytes, s.matrices);
    }
    return nullptr;
}
// (only while a trade item is held or being put away: at any other time these models are the game's, an event's)
bool trade_model(uint64_t vb0, uint64_t bytes) { return trade_item() && trade_shape(vb0, bytes) != nullptr; }
// A held trade item's shape (by its vertex buffer alone): skin_draw.inc tries its palette in vertex uniform buffer 4 first, as
// for the bottle's; held_trade takes a palette only of the right size, near the hand
bool held_trade_draw(uint64_t vb0) {
    if (!trade_item()) return false;
    for (unsigned i = 0; i < rig::trade_shape_count; i++)
        if (rig::trade_shapes[i].vb0 == vb0) return true;
    return false;
}
// (bounded) each shape's first outcome: moved to the VR hand, hidden, or left as the game draws it
void trade_tell(uint64_t vb0, int item, float from_hand, const char* what) {
    static std::mutex mu;
    static std::vector<std::pair<uint64_t, int>> seen;
    std::lock_guard lk(mu);
    if (seen.size() >= 64 || std::find(seen.begin(), seen.end(), std::make_pair(vb0, item)) != seen.end()) return;
    seen.emplace_back(vb0, item);
    logf("vr: trade: item %d's shape vb0 %llu, %.2f m from the VR hand: %s", item, (unsigned long long)vb0, from_hand, what);
}
// Where the VR hand holds item's model now (world); false when that hand is not tracked
bool trade_vr_model(const LinkBody& body, int side, int item, Aff* out) {
    if (side < 0 || side > 1 || !body.hand[side].valid) return false;
    float gx[3], gz[3], origin[3], rot[9];
    bottle_grip_axes(body, side, gx, gz);
    if (!vr_trade_pose(item, side, body.hand[side].position, gx, gz, origin, rot)) return false;
    const float k = vr_trade_hold(item)->scale;   // (drawn at its own size: the papers smaller than the game shows them)
    *out = {{{{rot[0] * k, rot[1] * k, rot[2] * k}, {rot[3] * k, rot[4] * k, rot[5] * k}, {rot[6] * k, rot[7] * k, rot[8] * k}}},
            {origin[0], origin[1], origin[2]}};
    return true;
}
std::shared_ptr<const std::vector<float>> held_trade(uint64_t vb0, const std::vector<float>& raw, V3 o, uint64_t frame,
                                                     const LinkBody& body) {
    (void)frame;
    const rig::TradeShape* shape = trade_shape(vb0, raw.size() * 4ull);
    const int item = trade_item(), hand = trade_hand();
    const VrTradeHold* h = vr_trade_hold(item);
    if (!shape || !h || (int)shape->model != h->model) return nullptr;   // (another trade item's model: not the held one)
    const Aff game = shifted(aff(raw.data()), o);   // (the model's place: its first palette matrix)
    Aff place{};
    const bool tracked = trade_vr_model(body, hand >= 0 ? hand : 1, item, &place);   // (let go: the right hand's, for the near test)
    const float from_hand = tracked ? length(sub(game.t, place.t)) : 1e9f;
    const bool near = from_hand < kTradeNearHand ||
                      (h->model != kVrTradeSword && length(sub(game.t, v3(body.root))) < kTradeNearBody);
    if (!near) {
        trade_tell(vb0, item, from_hand, "not near Link: left as the game draws it");
        return nullptr;
    }
    if (hand == -2) {   // (let go: hidden until the game side has deleted it; every vertex at one point)
        trade_tell(vb0, item, from_hand, "let go: hidden");
        return std::make_shared<std::vector<float>>(raw.size(), 0.0f);
    }
    if (hand < 0 || !tracked) return nullptr;
    Aff inv;
    if (!invert(game, &inv)) return nullptr;
    const Aff delta = mul(place, inv);
    auto out = std::make_shared<std::vector<float>>(raw);
    for (size_t i = 0; i < shape->matrices; i++)
        store(out->data() + i * 12, shifted(mul(delta, shifted(aff(raw.data() + i * 12), o)), mul(o, -1.0f)));
    for (size_t i = 0; i < shape->matrices * 12ull; i++) if (!std::isfinite((*out)[i])) return nullptr;
    trade_tell(vb0, item, from_hand, "moved to the VR hand");
    static std::atomic<int> told_side{-1}, told_item{0};
    if (told_side.exchange(hand) != hand || told_item.exchange(item) != item)
        logf("vr: trade: item %d held in the %s VR hand (the game had it %.2f m from it)", item, hand ? "right" : "left", from_hand);
    return out;
}
