// Hookshot VR: swords, sheaths and shields: stowed on the body, or held in a VR hand (the sword's authored
// palm socket).
//
// A piece of vr/body/vk_vr_body.cpp, included there in a fixed order: it uses the pieces before it. Not compiled on its own.
// Swords, sheaths and shields: separate small models the game attaches to Link's own bones: stowed, the upper chest
// (vr-item-dump-155545276157324: within ~4 cm of Spine_2/Neck, the rest belt motion); drawn or guarding, a hand. Left in the
// game's pose they followed the GAME's body, which turns with running while the VR torso faces the view: running in circles
// put them through the body. Each one is moved by the change, from the game's body upload to the VR pose, of the bone it is
// attached to now, so it keeps exactly the game's own attachment: on the VR back when stowed, in the VR hand, held as the
// game holds it, when drawn. All of a model's matrices move together (its belts keep their own motion).
// Which bone: the one it stays rigid to. Each game frame, its transform relative to the game's upper chest and to either
// wrist is compared with the last frame's; the one that holds still (smoothed over a few frames, with hysteresis) is its
// attachment. (A first build chose by distance to the wrists, 22/30 cm: a drawn sword's origin sat beyond it and stayed on
// the torso, so it played the game's hand animation, and the shield hovering at the threshold flipped and blinked. It
// also used the lower spine, which the game's guard and aim stances bend away from the chest: the stowed sword bounced.)
// Of several body uploads in one frame (shadow, depth, colour: not always the same animation snapshot), the one that keeps
// the chosen attachment most continuous is used, so a pass's mismatched snapshot does not jolt it.
// Signatures from the user's own models: vb0 size and palette matrices (Weapon_Sword_*, Weapon_Sheath_*, Weapon_Shield_*).
#include "../deku_stick/held_stick.inc"   // (the Deku Stick: a weapon too, held in a VR hand; anchored_skin hands it its draws)
#include "../hammer/held_hammer.inc"       // (the Megaton Hammer: the same, after the stick's helpers)
struct Anchored { uint64_t vb0; uint32_t matrices; };
constexpr Anchored kAnchored[] = {
    {56688, 1}, {87120, 1}, {86376, 1},                 // Master Sword: blade, grip coat, grip
    {146448, 1}, {118392, 1},                           // Master Sword (dark)
    {148632, 1}, {137712, 1}, {86880, 1},               // Biggoron, broken Biggoron, Kokiri swords
    {96600, 1}, {172416, 1}, {484288, 6}, {199276, 10}, // sheaths: Master, Master (dark), Kokiri, Biggoron
    {228696, 2}, {138320, 2}, {118560, 2}, {125916, 2}, {4872, 2},   // shields: Deku, Hylian, Hylian (dark), Mirror (2)
};
bool anchored_model(uint64_t vb0, uint64_t bytes) {
    for (const Anchored& a : kAnchored) if (a.vb0 == vb0 && bytes == a.matrices * 48ull) return true;
    return stick_model(vb0, bytes) || hammer_model(vb0, bytes) || bottle_model(vb0, bytes);
}
#include "shield_grip.inc"   // (the shield's grip, moved across its back for the left hand)
// The held shield while guarding (VR tab Shield when guarding: 0 Arm, 1 Guard turn, 2 Fist). The game wears the shield
// along the forearm, its face to the side, and in its own guard Link raises that forearm across his body: Arm (the default
// since 22 Nov) keeps it so, the shield following the hand as it is held, and the player raises the forearm to guard (the
// game's block faces the body's heading whatever the shield shows: vr/items/shield/guard_host.c). A VR arm held out toward
// an enemy points the forearm forward, so the shield faced sideways (player, headset 19 Nov): Guard turn turns it a quarter
// turn while the game guards, Fist all the time, its face (the shield's +y) to where the fist points (its -x;
// hand_sockets.py checks both), its long side (+z, the thumb's side) still up. The turn is about the grip: the Weapon_R
// mount, the shield's origin, where the palm holds it (the grip's middle within 2 mm of it). It was about the wrist joint,
// 7.5 cm (child) / 9.2 cm (adult) behind the grip, which swung the grip 11-13 cm out of the fingers while the arm held
// still (player, 22 Nov: the shield turned in the hand). The game side says when the game guards: its ZL held
// (vr::shield_guarding, from vr/input/controllers_host.c). The turn eases in and out over kShieldTurnMs. The right hand's
// pose; the left hand's (shield_left_*, the placement mirrored in x) turns the other way.
constexpr float kShieldTurnMs = 120.0f;
static float shield_turn_amount() {   // 0 on the arm .. 1 facing forward, eased (under cache_mu)
    static float amount = 0;
    static int64_t at = 0;
    const int64_t now = now_ms();
    const int mode = opts.vr_shield_pose;
    const float want = mode == 2 || (mode == 1 && shield_guarding()) ? 1.0f : 0.0f;
    const float step = at ? std::clamp((float)(now - at) / kShieldTurnMs, 0.0f, 1.0f) : 1.0f;
    at = now;
    amount += std::clamp(want - amount, -step, step);
    return amount;
}
static Aff shield_guard_pose(bool left, float amount) {   // (about the grip, the shield's origin: it stays in the palm)
    return {axis_angle({0, 0, 1}, (left ? -1.0f : 1.0f) * amount * 1.5707963f), {0, 0, 0}};
}

// The sword's charge glow (and any effect the game emits on its own sword): the game draws it on Link's game sword, at his
// game hand, so in first person it showed there and not on the VR sword (the user, 22 Nov, the spin's charge with magic: a
// blue glow, brighter at stage 2). An effect draw whose effect matrix sits on that sword (within kSwordGlowReach of its
// blade, grip to tip) is drawn on the VR sword, as the Deku Stick's flame is on the VR stick: its particle camera moved by
// the change from the game's sword to the VR one (held_sword_effect_move; the draw side is skin_draw.inc vr_arrow_effect).
constexpr float kSwordGlowReach = .25f;   // (m from the game's blade)
std::mutex sword_placed_mu;
Aff sword_placed_game{}, sword_placed_vr{};
float sword_placed_tip = .53f;   // (m along the model's z: the Kokiri Sword's tip; the Master Sword's 1.09)
std::chrono::steady_clock::time_point sword_placed_at{};
uint64_t sword_placed_vb0 = 0;   // (which sword: the log's)
bool held_sword_effects_live() {
    std::lock_guard lk(sword_placed_mu);
    return std::chrono::steady_clock::now() - sword_placed_at < std::chrono::milliseconds(150);
}
// (every 2 s while a VR hand holds a sword: the effects near the game's sword, moved and left by their distance, so a
// glow that is not moved shows how far from the blade it is: the bounded lines below run out on other effects first)
static void sword_effect_tally(int what, float near) {   // (what: 0 moved (+z), 3 moved (-z), 1 too far, 2 the camera check failed)
    static std::mutex mu;
    static int moved, moved_back, far_[8], cam;
    static std::chrono::steady_clock::time_point since{};
    std::lock_guard lk(mu);
    const auto now = std::chrono::steady_clock::now();
    if (what == 0) moved++;
    else if (what == 3) moved++, moved_back++;
    else if (what == 2) cam++;
    else if (near < .8f) far_[std::min(7, int(near * 10))]++;
    if (now - since < std::chrono::seconds(2)) return;
    static std::atomic<int> lines{0};
    if ((moved || cam || far_[2] || far_[3] || far_[4] || far_[5] || far_[6] || far_[7]) && lines.fetch_add(1) < 120)
        logf("vr: sword: effects near the game's sword (2 s): %d moved (%d of them on its -z side); left: %d 20-30 cm, %d "
             "30-40, %d 40-50, %d 50-60, %d 60-80 cm from its blade, %d failing the camera check", moved, moved_back, far_[2],
             far_[3], far_[4], far_[5], far_[6] + far_[7], cam);
    moved = moved_back = cam = 0;
    for (int& f : far_) f = 0;
    since = now;
}
// (The Mirror Shield's effects, its reflected beam and light, their end and its glints, are the game's own from where its
// model is: the game side puts the drawn Mirror Shield's bones on the VR shield, vr/items/shield/shield_host.c
// hos_vr_mirror_bones, so nothing of it is moved here. The 0.6 m move of 782d8582 kept the beam on the VR shield but not
// its end, which slid as game Link turned: true-shield.md.)
bool held_sword_effect_move(const float in[16], const float camera[3], float move[12]) {
    Aff game, vr;
    float tip;
    uint64_t which;
    {
        std::lock_guard lk(sword_placed_mu);
        if (std::chrono::steady_clock::now() - sword_placed_at > std::chrono::milliseconds(150)) return false;
        game = sword_placed_game, vr = sword_placed_vr, tip = sword_placed_tip, which = sword_placed_vb0;
    }
    // (the blade both ways from the grip along the model's z: the Kokiri Sword's runs along +z, but the Master Sword's
    // stage-2 glow sat 30-80 cm from a +z blade, its nearest point at the grip, headset 22 Nov 07:55: the other way)
    const V3 grip = game.t, end = add(apply(game.r, V3{0, 0, tip}), game.t), along = sub(end, grip), fx{in[12], in[13], in[14]};
    const float signed_t = std::clamp(dot(sub(fx, grip), along) / std::max(dot(along, along), 1e-6f), -1.0f, 1.0f);
    const float t = std::fabs(signed_t);
    const V3 on = add(grip, mul(along, signed_t));
    const float at[3] = {on.x, on.y, on.z};
    const float near = length(sub(fx, on));
    if (!arrow_fx::source_matches(in, at, camera)) {
        if (near < .8f) sword_effect_tally(2, near);
        static std::atomic<int> told_cam{0};   // (bounded: near the sword, but its camera not the effect layout's check)
        if (near < 1.0f && told_cam.fetch_add(1) < 20)
            logf("vr: sword: an effect %.2f m from the game's sword vb0 %llu (%.0f%% up) failed the camera check: left",
                 near, (unsigned long long)which, t * 100);
        return false;
    }
    if (!(near < kSwordGlowReach)) {
        sword_effect_tally(1, near);
        static std::atomic<int> told_far{0};   // (bounded: an effect near the sword left where it is, should one be its own)
        if (near < 1.0f && told_far.fetch_add(1) < 20)
            logf("vr: sword: an effect %.2f m from the game's sword vb0 %llu (%.0f%% up its blade) left where it is", near,
                 (unsigned long long)which, t * 100);
        return false;
    }
    Aff inv;
    if (!invert(game, &inv)) return false;
    store(move, mul(vr, inv));
    sword_effect_tally(signed_t < 0 ? 3 : 0, near);
    static std::atomic<uint64_t> told_vb0{0};
    static std::atomic<unsigned> told{0};   // (once for each quarter of the blade an effect sits on, each sword)
    if (told_vb0.exchange(which) != which) told = 0;
    const unsigned quarter = 1u << std::min(3, int(t * 4));
    if (!(told.fetch_or(quarter) & quarter))
        logf("vr: sword: an effect %.2f m from the game's sword vb0 %llu (%.0f%% up the blade) drawn on the VR sword", near,
             (unsigned long long)which, t * 100);
    return true;
}

// The draw of a model the game binds to Link, placed on the VR body as the game binds it (vr/items/gear/gear_bind_host.c,
// gear-on-body.md): its first palette matrix at the VR body's palette matrix of `slot` (the bind's, or a VR hand's wrist)
// x head x the game's own attachment x tail, every matrix of it moved alike. No distance, no stillness: the game's bone
// and the game's offset. nullptr: the bind is the other age's skeleton, or a bad matrix (cache_mu held)
static std::shared_ptr<const std::vector<float>> gear_bound(const GearBind& g, int slot, const std::vector<float>& raw, V3 o,
                                                            const Entry* vr, const Aff& head, const Aff& tail, Aff* placed_out) {
    const rig::Model& M = vr->adult ? rig::adult : rig::child;
    if (g.adult != vr->adult || slot < 0 || slot >= M.slots || vr->out->size() < (size_t)(slot + 1) * 12 || raw.size() < 12)
        return nullptr;
    const Aff placed = mul(mul(mul(shifted(aff(vr->out->data() + slot * 12), vr->origin), head), aff(g.a)), tail);
    Aff inv;
    if (!invert(shifted(aff(raw.data()), o), &inv)) return nullptr;
    const Aff delta = mul(placed, inv);
    auto out = std::make_shared<std::vector<float>>(raw.size());
    for (size_t i = 0; i < raw.size() / 12; i++)
        store(out->data() + i * 12, shifted(mul(delta, shifted(aff(raw.data() + i * 12), o)), mul(o, -1.0f)));
    for (float f : *out) if (!std::isfinite(f)) return nullptr;
    if (placed_out) *placed_out = placed;
    return out;
}

// The same, each palette matrix by its own attachment to the slot of Link's bone of its name (gear_bind_host.c: the boots on
// his legs, their flaps by the nearest bone he has; a rigid model all on the bind's bone): matrix i at the VR body's palette
// matrix of slots[i] x k[i]. nullptr: the other age's skeleton, a matrix with no slot, or a bad one (cache_mu held)
static std::shared_ptr<const std::vector<float>> gear_bound_each(const GearBind& g, const std::vector<float>& raw, V3 o,
                                                                 const Entry* vr) {
    const rig::Model& M = vr->adult ? rig::adult : rig::child;
    const size_t n = raw.size() / 12;
    if (g.adult != vr->adult || !n || n > (size_t)g.n || vr->out->size() < (size_t)M.slots * 12) return nullptr;
    auto out = std::make_shared<std::vector<float>>(raw.size());
    for (size_t i = 0; i < n; i++) {
        const int slot = g.slots[i];
        if (slot < 0 || slot >= M.slots) return nullptr;
        store(out->data() + i * 12, shifted(mul(shifted(aff(vr->out->data() + slot * 12), vr->origin), aff(g.k[i])), mul(o, -1.0f)));
    }
    for (float f : *out) if (!std::isfinite(f)) return nullptr;
    return out;
}
float aff_change(const Aff& a, const Aff& b) {   // metres, plus the largest axis change (about radians for small turns)
    float e = length(sub(a.t, b.t));
    for (int k = 0; k < 3; k++) e = std::max(e, length(sub(column(a.r, k), column(b.r, k))));
    return e;
}
std::shared_ptr<const std::vector<float>> anchored_skin(uint64_t vb0, const std::vector<float>& raw, V3 o, uint64_t frame,
                                                        const LinkBody& body, const GearBind* bind) {
    if (stick_model(vb0, raw.size() * 4ull)) return held_stick(raw, o, frame, body);   // (vr/items/deku_stick/held_stick.inc)
    if (hammer_model(vb0, raw.size() * 4ull)) return held_hammer(raw, o, frame, body);   // (vr/items/hammer/held_hammer.inc)
    if (bottle_model(vb0, raw.size() * 4ull)) return held_bottle(vb0, raw, o, frame, body);   // (vr/items/bottle/held_bottle.inc)
    std::lock_guard lk(cache_mu);
    const Entry* vr = canonical_rig(frame, body);
    if (!vr) return nullptr;
    const rig::Model& M = vr->adult ? rig::adult : rig::child;
    const bool sheath = (vb0 == 96600 || vb0 == 172416 || vb0 == 484288 || vb0 == 199276);
    const bool shield = (vb0 == 228696 || vb0 == 138320 || vb0 == 118560 || vb0 == 125916 || vb0 == 4872);
    const unsigned kind = shield ? 1u : 0u;
    const bool semantic = !sheath && (body.equipment_known & (1u << kind)) && body.equipment_owner[kind];
    // Stowed gear (a sheath, or a sword/shield the game reports put away): first person leaves it out unless the VR tab's
    // "Stowed gear" shows it. Its back attachment is learned from the game's own sword-to-chest relation, which drifts with
    // the game's belt physics and animations: it floated in front of the VR body (user report, bombs out). The player
    // cannot see their own back anyway. Every vertex at one point: not drawn.
    // A shield the game holds out with the hookshot (adult Link holds both): put away too while a VR hand holds the hookshot,
    // so the hand is not given both (user report, 17 Nov: the shield came out in the hand that took the hookshot). The same
    // beside any other item a VR hand holds (the Deku Stick, the Boomerang: the user, 22 Nov; tracking.inc shield_away).
    // (a two-handed sword, by the game's own actor name: the game puts the shield away with it; tracking.inc shield_away)
    if (bind && gear_two_handed_name(bind->name)) gear_two_handed_seen();
    if (shield && body.shield_away) return std::make_shared<std::vector<float>>(raw.size(), 0.0f);
    // The sword taken from the back by a VR hand (vr/input/controllers_host.c, vr::sword_hand): the sword in that hand and
    // the shield in the other, drawn or not in the game (its first swing draws it there).
    // Child Link's Hylian Shield stays the game's (worn on his back, his guard a crouch behind it): not put in the other VR
    // hand, and that hand stays free (kept_shield, vr/body/arms_and_pose.inc).
    const bool kept = shield && !vr->adult && vb0 == 138320;
    if (kept) kept_shield_at.store(now_ms(), std::memory_order_relaxed);
    int vr_sword = semantic ? sword_hand() : -1;
    if (kept && vr_sword >= 0) vr_sword = -1;
    // (-2: the sword let go, the game still putting it away (a swing's recovery first, seconds): the sword hidden meanwhile,
    // not shown in the game's own hand. The shield is not part of it: raised meanwhile (the game guards), it is drawn as
    // any shield the game holds out, on the VR wrist; review 18 Nov: it was hidden for the whole put-away wait)
    if (vr_sword == -2 && !shield && !opts.vr_show_stowed) return std::make_shared<std::vector<float>>(raw.size(), 0.0f);
    if (vr_sword == -2) vr_sword = -1;
    if (!opts.vr_show_stowed && vr_sword < 0 && (sheath || (semantic && !(body.equipment_drawn & (1u << kind))))) {
        auto out = std::make_shared<std::vector<float>>(raw.size(), 0.0f);
        return out;
    }
    // A sword's rigid palette (the Master Sword's, the Kokiri Sword's) = VR wrist skin * bind-space Weapon_L socket * sword Skl_Root.
    // The native Weapon_L bone has its own animation (including the draw), independent of Wrist_L. Learning a relative
    // transform from it caused first-draw floating, idle drift and unequal per-shape refinement. Use the authored bind
    // socket immediately and identically for blade/coat/grip and every render pass. The Biggoron Swords keep the learned path.
    if (sheath && vr_sword >= 0 && !opts.vr_show_stowed) return std::make_shared<std::vector<float>>(raw.size(), 0.0f);
    if (semantic && !shield && ((body.equipment_drawn & 1u) || vr_sword >= 0) && raw.size() == 12 &&
        (vb0 == 56688 || vb0 == 87120 || vb0 == 86376 || vb0 == 86880)) {
        const bool right = vr_sword == 1;   // (the game's own draw, and the left VR hand: Link's left hand)
        const bool kokiri = vb0 == 86880;
        const Aff socket = aff(kokiri ? (right ? (vr->adult ? rig::kokiri_sword_right_adult : rig::kokiri_sword_right_child)
                                               : (vr->adult ? rig::kokiri_sword_adult : rig::kokiri_sword_child))
                                      : (right ? (vr->adult ? rig::master_sword_right_adult : rig::master_sword_right_child)
                                               : (vr->adult ? rig::master_sword_adult : rig::master_sword_child)));
        const Aff wrist = shifted(aff(vr->out->data() + M.arm[right ? 1 : 0].wrist * 12), vr->origin);
        auto out = std::make_shared<std::vector<float>>(12);
        store(out->data(), shifted(mul(wrist, socket), mul(o, -1.0f)));
        for (float f : *out) if (!std::isfinite(f)) return nullptr;
        if (vr_sword >= 0) {   // (the game's sword and the VR one, world: for its effects, held_sword_effect_move)
            std::lock_guard lk(sword_placed_mu);
            sword_placed_game = shifted(aff(raw.data()), o), sword_placed_vr = mul(wrist, socket);
            sword_placed_tip = kokiri ? .53f : 1.09f, sword_placed_at = std::chrono::steady_clock::now(), sword_placed_vb0 = vb0;
        }
        return out;
    }
    // A drawn shield: smooth-skinned (Skl_Root, ArmStrap) in model space, so at rest both palette entries are its placement:
    // VR Wrist_R skin * the bind-space Weapon_R socket (rig::shield_*, from the same skeleton data as the sword's), for all
    // passes and every frame alike. Not learned from the game's animated pose: its guard/idle motion and the learned
    // attachment's drift no longer move it. The strap's own animation is dropped (it stays at rest).
    if (semantic && shield && ((body.equipment_drawn & 2u) || vr_sword >= 0) && raw.size() == 24) {
        const bool left = vr_sword == 1;   // (the sword in the right VR hand: the shield in the left)
        const Aff socket = aff(left ? (vr->adult ? rig::shield_left_adult : rig::shield_left_child)
                                    : (vr->adult ? rig::shield_adult : rig::shield_child));
        const Aff wrist = shifted(aff(vr->out->data() + M.arm[left ? 0 : 1].wrist * 12), vr->origin);
        auto out = std::make_shared<std::vector<float>>(24);
        const float turned = shield_turn_amount();   // (facing forward while guarding, VR tab Shield when guarding)
        Aff held = turned > 0 ? mul(socket, shield_guard_pose(left, turned)) : socket;
        // (the left hand's grip moved across the shield's back, for a shield the renderer recognised: the placement moved back
        // by as much, in the shield's own space before the guard turn, so the grip stays in the palm: shield_grip.inc)
        const rig::ShieldGrip* grip = left ? shield_grip_model(vb0) : nullptr;
        const bool grip_moved = grip_recognised(grip);
        if (grip_moved) held = mul(held, Aff{identity(), {grip->place, 0, 0}});
        {   // (for the game side's guard: where the drawn shield's face points, vr/items/shield/shield_host.c)
            float world[12];
            store(world, mul(wrist, held));
            shield_drawn_set(left ? 0 : 1, world, body.root);   // (with Link's place it was drawn about: the game side's
                                                                // placement follows him to where he is in its own frame)
        }
        const Aff placed = shifted(mul(wrist, held), mul(o, -1.0f));
        store(out->data(), placed), store(out->data() + 12, placed);
        for (float f : *out) if (!std::isfinite(f)) return nullptr;
        if (grip_moved) grip_palette_add(out);   // (its draws bind the moved grip: shield_grip_draw.inc)
        return out;
    }
    // Everything else (Biggoron's Sword, the broken one, a shield the sockets above do not take, stowed gear when shown): as
    // the game binds it, on the VR body (gear_bound). A sword a VR hand holds rides that hand's wrist with the game's own
    // attachment to its hand. No bind of the game's this moment (another model than Link's, or before the first one after
    // a load): nothing here (left out near Link while he has a VR body: link_worn_hidden). The learned attachment of before
    // (from game Link's pose by distance and stillness) is gone: his door, chest and loading-zone animations moved it.
    if (!bind) return nullptr;
    const bool held = !shield && !sheath && vr_sword >= 0;
    const int slot = held ? M.arm[vr_sword].wrist : bind->slot;
    // (no slide of our own along its hilt: the game's own grip holds it as the game does; the 15 cm slide tuned for the old
    // learned grip put the hand on Biggoron's blade over the game's exact one, headset 3 Dec)
    const Aff tail = {identity(), V3{0, 0, 0}};
    Aff placed{};
    std::shared_ptr<const std::vector<float>> out;
    if (held) {
        // A sword a VR hand holds: on that hand's wrist with the game's own grip, its attachment while the game holds it in
        // that same hand (its bind on that wrist's slot), kept per model, hand and age for while the game has it on his back
        // (a VR hand takes it before the first swing draws it: on the wrist the back's attachment floated it off the hand,
        // headset 2 Dec, Biggoron's Sword); none seen yet, that hand's Master Sword socket
        struct Grip { uint64_t vb0 = 0; int hand = -1; bool adult = false; Aff a{}; };
        static Grip grips[16];   // (cache_mu held)
        Aff grip{};
        bool have = false;
        if (bind->slot == M.arm[vr_sword].wrist) {
            grip = aff(bind->a), have = true;
            Grip* g = nullptr;
            for (Grip& x : grips) if (x.vb0 == vb0 && x.hand == vr_sword && x.adult == vr->adult) g = &x;
            if (!g) for (Grip& x : grips) if (!x.vb0) { g = &x; break; }
            if (g) g->vb0 = vb0, g->hand = vr_sword, g->adult = vr->adult, g->a = grip;
        } else
            for (const Grip& x : grips) if (x.vb0 == vb0 && x.hand == vr_sword && x.adult == vr->adult) grip = x.a, have = true;
        if (!have) grip = aff(vr_sword ? (vr->adult ? rig::master_sword_right_adult : rig::master_sword_right_child)
                                       : (vr->adult ? rig::master_sword_adult : rig::master_sword_child));
        placed = mul(mul(shifted(aff(vr->out->data() + slot * 12), vr->origin), grip), tail);
        Aff inv;
        if (!invert(shifted(aff(raw.data()), o), &inv)) return nullptr;
        const Aff delta = mul(placed, inv);
        auto moved = std::make_shared<std::vector<float>>(raw.size());
        for (size_t i = 0; i < raw.size() / 12; i++)
            store(moved->data() + i * 12, shifted(mul(delta, shifted(aff(raw.data() + i * 12), o)), mul(o, -1.0f)));
        for (float f : *moved) if (!std::isfinite(f)) return nullptr;
        out = moved;
    } else out = gear_bound_each(*bind, raw, o, vr);   // (each matrix on its own bone as the game has it)
    if (out && held) {   // (for its effects: held_sword_effect_move)
        std::lock_guard lk2(sword_placed_mu);
        sword_placed_game = shifted(aff(raw.data()), o), sword_placed_vr = placed;
        sword_placed_tip = vb0 == 137712 ? .45f : vb0 == 148632 ? 1.55f : 1.09f;   // (broken, Biggoron's, a Master Sword)
        sword_placed_at = std::chrono::steady_clock::now(), sword_placed_vb0 = vb0;
    }
    {   // (each model's bind as placed, once a bone)
        static std::mutex told_mu;
        static std::vector<std::pair<uint64_t, int>> told;
        std::lock_guard lk3(told_mu);
        if (told.size() < 64 && std::find(told.begin(), told.end(), std::make_pair(vb0, slot)) == told.end()) {
            told.emplace_back(vb0, slot);
            logf("vr: gear: vb0 %llu (%s) on the VR body's palette slot %d as the game binds it%s", (unsigned long long)vb0,
                 bind->name, slot, held ? " (in the VR hand that holds it)" : "");
        }
    }
    return out;
}

// A copy of the game's held sword (a model of one matrix sitting on it: the spin's charge glow at stage 2 is drawn so on the
// Master Sword and Biggoron's, behind the player at Link's game hand, headset 22 Nov) moved onto the VR sword by the same
// change as the sword; nullptr when it is not one. Unknown one-matrix models near the game's sword are logged (bounded).
std::shared_ptr<const std::vector<float>> held_sword_copy(uint64_t vb0, const std::vector<float>& raw, V3 o) {
    Aff game, vr;
    {
        std::lock_guard lk(sword_placed_mu);
        if (std::chrono::steady_clock::now() - sword_placed_at > std::chrono::milliseconds(150)) return nullptr;
        game = sword_placed_game, vr = sword_placed_vr;
    }
    if (raw.size() != 12) return nullptr;
    const Aff T = shifted(aff(raw.data()), o);
    const float off = length(sub(T.t, game.t)), turn = aff_change(T, game);
    if (!(off < .05f && turn < .10f)) {
        static std::mutex mu;
        static std::vector<uint64_t> told;
        std::lock_guard lk(mu);
        if (off < .5f && told.size() < 16 && std::find(told.begin(), told.end(), vb0) == told.end())
            told.push_back(vb0), logf("vr: sword: a model vb0 %llu %.2f m from the game's sword (turned %.2f) left as the game "
                                      "draws it", (unsigned long long)vb0, off, turn);
        return nullptr;
    }
    Aff inv;
    if (!invert(game, &inv)) return nullptr;
    auto out = std::make_shared<std::vector<float>>(12);
    store(out->data(), shifted(mul(mul(vr, inv), T), mul(o, -1.0f)));
    for (float f : *out) if (!std::isfinite(f)) return nullptr;
    static std::mutex mu;
    static std::vector<uint64_t> told;
    std::lock_guard lk(mu);
    if (told.size() < 16 && std::find(told.begin(), told.end(), vb0) == told.end())
        told.push_back(vb0), logf("vr: sword: a copy of the game's sword (vb0 %llu) drawn on the VR sword", (unsigned long long)vb0);
    return out;
}
