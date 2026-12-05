// Hookshot VR: the VR HUD in the headset (the game side, vr/menu/wrist_host.c, sends what it shows).
//
// Included by vr/headset/vk_vr.cpp after vr/comfort/vignette_layer.inc (it uses the headset's helpers: barrier, memory_type,
// cmd, swap_take, headset_submit, s, ctl, flat_screen, panel, opts, panel_ray). Not compiled on its own.
// In front of the head (about 1.7 m), following it with a slight lag. VR menu, General, HUD:
// - HUD: On, Off. Its cards: Simple (the hearts, magic, rupees and keys), Full (Simple and the map: the minimap, a dungeon's
//   map and compass icons). In first person a tap of the left X turns the map on or off (saved: vr_hud_map) and shows the HUD
//   a moment; the left Y is the VR menu's own (held), and X no longer reaches the game there (its attack: the VR sword's).
// - When it shows (several at once; the user's own words): Always On (the others greyed); On Value Change: Tooltip (a badge
//   of what changed: the hearts filling or emptying, the magic bar, the rupee total with the change by the rupee it came as,
//   the keys' count and its change) or Full HUD (the HUD as X left it); On Sword Draw (drawn or held); On Gear Draw (any
//   equipment drawn, or an item in a VR hand). And after a save loads or a loading zone, once Link is the player's again
//   (no event playing), kHudLoadSecs before it fades.
// - Layout: a corner (Top left ... Bottom right), or Split: the Simple card in one place, the map in another. Default spots
//   are a share of the located field of view, so they sit in view on every headset.
// - Adjust: as the Window view's Move mode: each laser's trigger on a panel drags it, the stick pushes it away or pulls it
//   closer, a corner dot resizes it; in Split each group on its own. B or Y ends it. Reset: the defaults. Every value is
//   saved (hidden rows: gpu/vk/menu/vr.cpp, vr_hud_panel_*, vr_hud_split_a_*, vr_hud_split_b_*).
// Nothing during an event, with the radial or the VR menu open, or a flat frame on the eyes.
// What it shows is the canvas board "Wrist check HUD" (approved 22 Nov): the user's leather (the VR menu's frame art,
// assets/vr/panel_frame.png, its middle) in a copper rim; the hearts by quarters, ten to a row; a magic bar once magic is
// owned; the rupees "N / wallet", then the mask Link wears (the game's own picture of it; none with the Lens's glasses or his
// own head; left out where the row has no room for it); in a dungeon its small keys with their count and the boss key, and in Full the map and the
// compass it has, dimmed until found. Icons: the game's own (the rupees, keys, map, compass: vk_vr_icons.h, from the
// player's files, vr/tools/generate/icons.py), else drawn shapes as the board's; hearts and the bar are drawn. Digits: the
// VR menu's font (Libertinus Serif Semibold, rasterized with Dear ImGui's stb_truetype).
// Full's minimap: the game's own map picture of the area or of the dungeon floor Link is on (the map menu's,
// vk_vr_wrist_maps.h: vr/tools/generate/wrist_maps.py, from the player's files) with Link's arrow where he is and facing his
// way; its frame sized to each map with margins, never cropped or stretched. No map to show (a dungeon before its map is
// found, a house, a grotto, the Lost Woods' fog): none.
// Drawn on the CPU like the radial menu (vr/menu/radial_draw.inc) into images of its own (two: Split's groups), only when
// what they show changes (the arrow: when Link moves a pixel or turns, at most 25 times a second, over the panel kept as it
// was), and their fade as a few recomposed steps (the core quad layer has no alpha of its own). Shown as quad layers.
// RX_VR_WRIST_TEST=1 (a test): the HUD shown all the time, with sample values when the game sends none: the fake headset's
// layer count shows it, headless.

// ---- what it shows, and when: no headset or GPU needed (vr/tools/test.py check_wrist_draw compiles from here) ------
constexpr int kWristW = 480, kWristH = 640;   // (the panel's image: the board's 400 units wide; its height by what it shows)
constexpr float kWristS = kWristW / 400.0f;   // (pixels a board unit)
constexpr float kWristMapW = 320, kWristMapH = 220;   // (the minimap's largest picture, board units: wrist_maps.py MAX_W, MAX_H)
enum { kWristBossKey = 1, kWristMap = 2, kWristCompass = 4 };   // (owned; the dungeon's has: the same << 4, and 128 small keys)
enum { kHudLife = 1, kHudMagic = 2, kHudRupees = 4, kHudKeys = 8 };   // (a change's kinds: a badge shows these alone)
// (the masks, by the game's item pictures' names: wrist_host.c vr_wrist_masks, the same order)
constexpr const char* kWristMasks[] = {"Armor_Child_Mask_Keaton", "Armor_Child_Mask_Skull", "Armor_Child_Mask_Spooky",
                                       "Armor_Child_Mask_Bunny", "Armor_Child_Mask_Truth", "Armor_Child_Mask_Goron",
                                       "Armor_Child_Mask_Zora", "Armor_Child_Mask_Gerudo"};
constexpr int kWristMaskCount = (int)(sizeof kWristMasks / sizeof kWristMasks[0]);
struct WristState {
    int shown = 0;   // (0: no save loaded, nothing to show)
    int life = 0, max_life = 0, mp = 0, mp_max = 0, rupees = 0, wallet = 200, keys = -1, dungeon = 0;
    int block = 0;   // (the game side's block bits, wrist_host.c kVrWrist*: kWristHide; not drawn)
    int gear = 0;    // (the gear out, wrist_host.c kVrWristGear*: 1 the sword, 2 any; not drawn)
    int mask = 0;    // (the mask worn: 1 + its index in kWristMasks; 0 none)
    int mode = 2;    // (what is drawn: 1 the Simple card (hearts, magic, rupees, keys), 2 Full (and the map))
    int part = 0;    // (0 all mode has, 1 the Simple card, 2 the map (its icons and the minimap): Split's groups)
    int badge = 0;   // (kHud*: a badge of these alone, small; 0 none)
    int rupee_delta = 0, key_delta = 0;   // (a badge's: the change)
    int rupee_last = 0;                   // (a badge's: the last rupee's worth, its colour by it)
    char hint[13] = "";                   // (the map's button as the controller names it, at the card's foot: "" none)
    bool adjust = false;   // (Adjust: its corner dots)
    uint32_t banc = 0, flags = 0;   // (the map's name hash; the asked map flags set: wrist_flags)
    int map = -1;    // (Full: the minimap's picture, art::wrist_maps; -1 none: wrist_map_pick)
    bool same_look(const WristState& o) const {
        return shown == o.shown && life == o.life && max_life == o.max_life && mp == o.mp && mp_max == o.mp_max &&
               rupees == o.rupees && wallet == o.wallet && keys == o.keys && dungeon == o.dungeon && mode == o.mode &&
               map == o.map && part == o.part && badge == o.badge && rupee_delta == o.rupee_delta && key_delta == o.key_delta &&
               rupee_last == o.rupee_last && !std::strcmp(hint, o.hint) && mask == o.mask &&
               adjust == o.adjust;
    }
};
struct WristLink {   // (Link in the game world: metres; facing: radians, atan2 of his forward's x and z)
    bool ok = false;
    float x = 0, y = 0, z = 0, facing = 0;
};
std::mutex wrist_mu;
WristState wrist_in;   // (wrist_mu) as the game side last sent it
WristLink wrist_link_in;
std::chrono::steady_clock::time_point wrist_at{};

void wrist_set(const int32_t* d, int n) {
    std::lock_guard lk(wrist_mu);
    WristState st;
    WristLink l;
    if (d && n >= 10 && d[0] == 1) {
        st.shown = 1;
        st.max_life = std::clamp(d[2], 4, 400), st.life = std::clamp(d[1], 0, st.max_life);
        st.mp_max = std::clamp(d[4], 0, 1000), st.mp = std::clamp(d[3], 0, st.mp_max);
        st.rupees = std::clamp(d[5], 0, 9999), st.wallet = std::clamp(d[6], 0, 9999);
        st.keys = std::clamp(d[7], -1, 99), st.dungeon = d[7] < 0 ? 0 : d[8] & 0xff;
    }
    st.block = d && n >= 10 ? d[9] : 0;
    if (d && n >= 18 && st.shown) st.gear = d[17];
    if (d && n >= 19 && st.shown) st.mask = std::clamp(d[18], 0, kWristMaskCount);
    if (d && n >= 17 && st.shown) {
        st.banc = (uint32_t)d[10], st.flags = (uint32_t)d[16];
        l.ok = d[15] != 0, l.x = d[11] * .001f, l.y = d[12] * .001f, l.z = d[13] * .001f, l.facing = d[14] * (3.14159265f / 18000);
    }
    wrist_in = st, wrist_link_in = l;
    wrist_at = std::chrono::steady_clock::now();
}

// ---- the minimap's picture: art::wrist_maps (vk_vr_wrist_maps.h) ----
/// The Bool flags the map pictures are shown by, each once, in the table's order (the game side reads them: bit k of
/// WristState::flags is the k-th): how many, at most max
int wrist_flags(uint32_t* out, int max) {
    int n = 0;
    for (int i = 0; i < art::wrist_map_count; i++) {
        const uint32_t f = art::wrist_maps[i].flag;
        bool seen = !f;
        for (int k = 0; k < n && !seen; k++) seen = out[k] == f;
        if (!seen && n < max) out[n++] = f;
    }
    return n;
}
/// Full's picture for now (-1: none, the Simple panel): the area's, or the dungeon floor's by Link's height once the
/// dungeon's map is found; of an area's pictures the last whose flag is set
int wrist_map_pick(const WristState& st, const WristLink& l) {
    if (st.mode != 2 || !st.shown || !st.banc || !l.ok) return -1;
    if (st.keys >= 0 && !(st.dungeon & kWristMap)) return -1;   // (a dungeon before its map is found)
    uint32_t flags[32];
    const int n = wrist_flags(flags, 32);
    int pick = -1;
    for (int i = 0; i < art::wrist_map_count; i++) {
        const art::WristMap& m = art::wrist_maps[i];
        if (m.banc != st.banc || l.y < m.y0 || l.y >= m.y1 || m.w <= 0 || m.h <= 0) continue;
        if (m.flag) {
            int k = 0;
            while (k < n && flags[k] != m.flag) k++;
            if (k >= n || !((st.flags >> k) & 1)) continue;
        }
        pick = i;
    }
    return pick;
}

constexpr float kWristFadeIn = .12f, kWristFadeOut = .25f;  // (s)
constexpr float kHudChangeSecs = 4, kHudBadgeSecs = 2.5f;   // (s a change shows the HUD; a badge)
constexpr float kHudPeekSecs = 4, kHudLoadSecs = 5;         // (s the HUD shows after X's tap; after a save or a loading zone)
constexpr float kHudTapSecs = .4f;                          // (s: a press of X let go within it is a tap)
constexpr int kWristHide = 32 | 64 | 128;                   // (wrist_host.c: an event, the radial menu, a map loading)
constexpr float kHudSettleSecs = 1.5f;                      // (s of play, nothing hiding it, before an arrival counts as Link's)

// ---- in front of the head ----
enum { kHudTopLeft = 0, kHudTopRight, kHudBottomLeft, kHudBottomRight, kHudSplit };
struct HudSpot { float yaw = 0, pitch = 0, dist = 1.7f, width = .34f; };   // (degrees from the head's forward, x right, y up; m)
constexpr float kHudDist = 1.7f;                           // (m: the corners' own spot; the saved distance replaces it, hud_adjusted:
                                                           // vr_options.inc's 113 cm by default)
constexpr float kHudWidth = .34f, kHudSplitWidth = .28f;   // (m: the default widths: one panel; each of Split's)
/// A corner's default spot by the FOV both eyes see (left, right, up, down): about half way to the edges, held within
/// degrees that keep it in a narrow headset's view and out of a wide one's lens edges
HudSpot hud_spot(const float fov[4], int where, bool split) {
    HudSpot h;
    h.dist = kHudDist, h.width = split ? kHudSplitWidth : kHudWidth;
    const bool right = where == kHudTopRight || where == kHudBottomRight, top = where == kHudTopLeft || where == kHudTopRight;
    h.yaw = right ? std::clamp(.5f * fov[1], 12.0f, 30.0f) : -std::clamp(.5f * fov[0], 12.0f, 30.0f);
    h.pitch = top ? std::clamp(.35f * fov[2], 8.0f, 22.0f) : -std::clamp(.45f * fov[3], 10.0f, 28.0f);
    return h;
}
/// A saved adjustment (degrees off the default spot, cm, percent of the default width) on a spot: where it goes
HudSpot hud_adjusted(HudSpot h, int yaw, int pitch, int dist_cm, int size_pct) {
    h.yaw += yaw, h.pitch = std::clamp(h.pitch + pitch, -89.0f, 89.0f);
    h.dist = std::clamp(dist_cm, 30, 500) * .01f, h.width *= std::clamp(size_pct, 30, 300) * .01f;
    return h;
}
/// The direction of a spot from the head (its forward -z, right +x, up +y)
void hud_dir(float yaw, float pitch, float out[3]) {
    const float y = yaw * 3.14159265f / 180, p = pitch * 3.14159265f / 180;
    out[0] = std::sin(y) * std::cos(p), out[1] = std::sin(p), out[2] = -std::cos(y) * std::cos(p);
}
/// A point in the head's frame (x right, y up, z back) as a spot's yaw, pitch (degrees) and distance (m): hud_dir's inverse
void hud_spot_of(const float p[3], float* yaw, float* pitch, float* dist) {
    *dist = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    *yaw = std::atan2(p[0], -p[2]) * 57.2958f, *pitch = std::atan2(p[1], std::hypot(p[0], p[2])) * 57.2958f;
}

// ---- when ----
/// The changes of Life (a hit, a heal), magic, rupees and keys, each shown a while (secs) after it came; none for the first
/// values, a save loaded, or the keys' count appearing or going (entering or leaving a dungeon)
struct HudChange {
    bool have = false;
    int life = 0, mp = 0, rupees = 0, keys = -1;   // (the last values seen)
    float left = 0;                                // (s still to show)
    int kinds = 0;                                 // (kHud*: what changed while this show lasts)
    int life_from = 0, rupee_delta = 0, key_delta = 0, rupee_last = 0;
};
/// One headset frame (dt: s since the last): the kinds shown now (0 none)
int hud_change(HudChange& c, const WristState& st, float dt, float secs) {
    if (!st.shown) {
        c = {};
        return 0;
    }
    int k = 0;
    if (c.have) {
        const bool fresh = !(c.left > 0);
        if (st.life != c.life) k |= kHudLife;
        if (st.mp != c.mp) k |= kHudMagic;
        if (st.rupees != c.rupees) k |= kHudRupees;
        if (st.keys != c.keys && st.keys >= 0 && c.keys >= 0) k |= kHudKeys;
        if (k) {
            if (fresh) c.kinds = 0, c.rupee_delta = c.key_delta = 0;
            if ((k & kHudLife) && !(c.kinds & kHudLife)) c.life_from = c.life;
            if (k & kHudRupees) c.rupee_delta += st.rupees - c.rupees, c.rupee_last = st.rupees - c.rupees;
            if (k & kHudKeys) c.key_delta += st.keys - c.keys;
            c.kinds |= k, c.left = secs;
        }
    }
    c.have = true, c.life = st.life, c.mp = st.mp, c.rupees = st.rupees, c.keys = st.keys;
    if (!k) c.left = std::max(0.0f, c.left - std::clamp(dt, 0.0f, .1f));
    if (!(c.left > 0)) c.kinds = 0;
    return c.kinds;
}
/// A badge's hearts: from where they were toward Life, a quarter every kHudFillStep (s since the change)
constexpr float kHudFillStep = .06f;
int hud_fill(int from, int to, float since) {
    const int steps = (int)(std::max(0.0f, since) / kHudFillStep);
    return from < to ? std::min(to, from + steps) : std::max(to, from - steps);
}
/// The rupee a change came as, by its worth (1 green, 5 blue, 20 red, 50 purple, 200 gold): 0..4; -1 none (spent, or none)
int hud_rupee_of(int worth) { return worth <= 0 ? -1 : worth >= 200 ? 4 : worth >= 50 ? 3 : worth >= 20 ? 2 : worth >= 5 ? 1 : 0; }
/// A tap of the left X (down: held now; spoiled: something else held with it, the Menu button): true once, as a short press
/// is let go
struct HudTap { bool down = false, spoiled = false; float held = 0; };
bool hud_tap(HudTap& t, bool down, bool spoiled, float dt) {
    bool tap = false;
    if (down) t.held = t.down ? t.held + std::clamp(dt, 0.0f, .1f) : 0, t.spoiled = (t.down && t.spoiled) || spoiled;
    else if (t.down) tap = !t.spoiled && t.held < kHudTapSecs;
    if (!down) t.spoiled = false;
    t.down = down;
    return tap;
}
/// A save loaded or a loading zone passed (shown again, another map): the HUD a moment once Link is the player's again: once
/// play has held kHudSettleSecs with nothing hiding it (no map loading, no event, no menu). The game raises an arrival's own
/// event (DefaultBootEvent, a door's) a few frames after the map's values come, so the first free frame is not yet the
/// player's (headset log 3 Dec: shown at 25.3 s, the event at 25.4 s hid it, and its end found the show spent)
struct HudArrival { bool was = false, pending = false; uint32_t banc = 0; float free = 0; };
bool hud_arrival(HudArrival& a, const WristState& st, bool hidden, float dt) {
    if (st.shown && (!a.was || st.banc != a.banc)) a.pending = true, a.free = 0;
    a.was = st.shown, a.banc = st.banc;
    if (!st.shown) a.pending = false;
    a.free = hidden ? 0 : a.free + std::clamp(dt, 0.0f, .1f);
    if (!a.pending || a.free < kHudSettleSecs) return false;
    a.pending = false;
    return true;
}

enum { kHudNone = 0, kHudBadge = 1, kHudSimple = 2, kHudFull = 3 };   // (what shows: nothing, a badge, a card)
struct HudRule {
    bool hud = true;        // (HUD: On, Off)
    bool map = true;        // (the map on: Full; off: Simple)
    bool always = false;    // (Always On)
    int on_change = 1;      // (On Value Change: 0 Off, 1 Tooltip, 2 Full HUD)
    bool sword = false, gear = false;   // (On Sword Draw, On Gear Draw)
    int gear_out = 0;       // (the gear out now: wrist_host.c kVrWristGear*, 1 the sword, 2 any)
    bool hidden = false;    // (kWristHide, no save, a menu, a flat frame: nothing)
};
/// What shows now: the card the map leaves (Full or Simple) when Always On, the sword or gear as asked, or a peek (X's tap,
/// an arrival); else On Value Change's for a change (Tooltip: a badge; Full HUD: the card); else nothing
int hud_show(const HudRule& r, bool changed, bool peek) {
    if (!r.hud || r.hidden) return kHudNone;
    const int card = r.map ? kHudFull : kHudSimple;
    if (r.always || peek || (r.sword && (r.gear_out & 1)) || (r.gear && (r.gear_out & 2))) return card;
    if (!changed || !r.on_change) return kHudNone;
    return r.on_change == 1 ? kHudBadge : card;
}
/// The fade: to nothing over kWristFadeOut (what it showed kept meanwhile), in from nothing over kWristFadeIn; a badge and the
/// cards trade places at once
struct WristFade {
    int what = kHudNone;   // (what is drawn: the last shown while fading out)
    float alpha = 0;
};
/// Whether a card (not a badge) is on screen now: X's tap toggles the map then, else only brings the HUD up
bool hud_card_shown(const WristFade& f) { return f.alpha > 0 && (f.what == kHudSimple || f.what == kHudFull); }
float wrist_fade(WristFade& f, int want, float dt) {
    dt = std::clamp(dt, 0.0f, .1f);
    if (want != kHudNone) f.what = want, f.alpha = std::min(1.0f, f.alpha + dt / kWristFadeIn);
    else if ((f.alpha = std::max(0.0f, f.alpha - dt / kWristFadeOut)) <= 0) f.what = kHudNone;
    return f.alpha;
}

// ---- drawing (premultiplied RGBA, sRGB values, in the board's units: x across 0..400, y down) ----
uint8_t* wrist_px = nullptr;            // (the panel's pixels being drawn: kWristW x kWristH)
const uint8_t* wrist_leather = nullptr; // (the leather behind it, opaque RGBA of the same size; null: plain)
struct WristCol { float r, g, b; };
constexpr WristCol wrist_hex(uint32_t c) { return {((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f}; }
WristCol wrist_mix(WristCol a, WristCol b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
void wrist_over(int x, int y, WristCol c, float a) {
    if (x < 0 || y < 0 || x >= kWristW || y >= kWristH || !(a > 0)) return;
    uint8_t* p = wrist_px + ((size_t)y * kWristW + x) * 4;
    a = std::min(a, 1.0f);
    const float k = 1 - a;
    p[0] = (uint8_t)std::clamp(c.r * a * 255 + p[0] * k, 0.0f, 255.0f);
    p[1] = (uint8_t)std::clamp(c.g * a * 255 + p[1] * k, 0.0f, 255.0f);
    p[2] = (uint8_t)std::clamp(c.b * a * 255 + p[2] * k, 0.0f, 255.0f);
    p[3] = (uint8_t)std::clamp(a * 255 + p[3] * k, 0.0f, 255.0f);
}
/// A shape by its signed distance (board units, < 0 inside) over the box x0..x1, y0..y1, in colour(y) at alpha a
template <class Sd, class Colour>
void wrist_shape(float x0, float y0, float x1, float y1, Sd sd, Colour colour, float a) {
    for (int y = std::max(0, (int)(y0 * kWristS) - 1); y <= std::min(kWristH - 1, (int)(y1 * kWristS) + 1); y++)
        for (int x = std::max(0, (int)(x0 * kWristS) - 1); x <= std::min(kWristW - 1, (int)(x1 * kWristS) + 1); x++) {
            const float px = (x + .5f) / kWristS, py = (y + .5f) / kWristS;
            const float cover = std::clamp(.5f - sd(px, py) * kWristS, 0.0f, 1.0f);
            if (cover > 0) wrist_over(x, y, colour(py), a * cover);
        }
}
template <class Sd>
void wrist_shape(float x0, float y0, float x1, float y1, Sd sd, WristCol c, float a) {
    wrist_shape(x0, y0, x1, y1, sd, [c](float) { return c; }, a);
}
float wrist_rrect_sd(float px, float py, float x0, float y0, float x1, float y1, float r) {
    const float qx = std::abs(px - (x0 + x1) / 2) - ((x1 - x0) / 2 - r), qy = std::abs(py - (y0 + y1) / 2) - ((y1 - y0) / 2 - r);
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}
float wrist_segment_d(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay, l = vx * vx + vy * vy;
    const float t = l > 0 ? std::clamp(((px - ax) * vx + (py - ay) * vy) / l, 0.0f, 1.0f) : 0;
    return std::hypot(px - ax - vx * t, py - ay - vy * t);
}
/// A closed polygon's signed distance (xy: n points)
float wrist_poly_sd(const float* xy, int n, float px, float py) {
    float d = 1e9f;
    bool inside = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const float ax = xy[2 * j], ay = xy[2 * j + 1], bx = xy[2 * i], by = xy[2 * i + 1];
        d = std::min(d, wrist_segment_d(px, py, ax, ay, bx, by));
        if ((ay > py) != (by > py) && px < ax + (bx - ax) * (py - ay) / (by - ay)) inside = !inside;
    }
    return inside ? -d : d;
}
/// The board's heart (its 30 x 27 path, cubic curves flattened), at x, y, its points into out (kWristHeartN pairs)
constexpr int kWristHeartN = 6 * 12;
void wrist_heart_points(float* out) {
    static const float c[6][8] = {{15, 25, 6, 18, 1, 13, 1, 8},     {1, 8, 1, 4, 4, 1, 8, 1},        {8, 1, 11, 1, 13.5f, 3, 15, 5.5f},
                                  {15, 5.5f, 16.5f, 3, 19, 1, 22, 1}, {22, 1, 26, 1, 29, 4, 29, 8}, {29, 8, 29, 13, 24, 18, 15, 25}};
    int k = 0;
    for (const auto& b : c)
        for (int i = 0; i < 12; i++) {
            const float t = i / 12.0f, u = 1 - t;
            out[k++] = u * u * u * b[0] + 3 * u * u * t * b[2] + 3 * u * t * t * b[4] + t * t * t * b[6];
            out[k++] = u * u * u * b[1] + 3 * u * u * t * b[3] + 3 * u * t * t * b[5] + t * t * t * b[7];
        }
}
/// A heart at x, y filled by quarters (0..4): the board's, its red part cut at 0, 9, 15, 21 or all 30 of its width
void wrist_heart(float x, float y, int quarters) {
    static float pts[kWristHeartN * 2];
    static bool made = false;
    if (!made) wrist_heart_points(pts), made = true;
    auto sd = [x, y](float px, float py) { return wrist_poly_sd(pts, kWristHeartN, px - x, py - y); };
    const float w = quarters <= 0 ? 0 : quarters >= 4 ? 30 : 3 + 6 * quarters;
    wrist_shape(x - 1, y - 1, x + 31, y + 28, [&](float px, float py) { return std::abs(sd(px, py)) - .75f; }, wrist_hex(0x8A5532), 1);
    wrist_shape(x, y, x + 30, y + 27, [&](float px, float py) { return sd(px, py) + .75f; }, wrist_hex(0x2E1A0E), 1);
    if (w <= 0) return;
    auto cut = [&](float px, float py) { return std::max(sd(px, py), px - (x + w)); };
    wrist_shape(x - 1, y - 1, x + w + 1, y + 28, [&](float px, float py) {
        return std::max(std::abs(sd(px, py)) - .75f, px - (x + w)); }, wrist_hex(0xF2BC8C), 1);
    wrist_shape(x, y, x + w, y + 27, [&](float px, float py) { return cut(px, py) + .75f; }, wrist_hex(0xD8453A), 1);
}

// ---- the game's icons (vk_vr_icons.h), bilinear: false when this build has none of that name ----
const unsigned char* wrist_icon(const char* name) {
    for (const art::Icon& i : art::icons)
        if (i.rgba && !std::strcmp(i.name, name)) return i.rgba;
    return nullptr;
}
bool wrist_blit(const char* name, float cx, float cy, float size, float alpha) {
    const unsigned char* src = wrist_icon(name);
    if (!src) return false;
    const int n = art::icon_size;
    const float px0 = (cx - size / 2) * kWristS, py0 = (cy - size / 2) * kWristS, ps = size * kWristS;
    for (int y = std::max(0, (int)py0); y < std::min(kWristH, (int)(py0 + ps) + 1); y++)
        for (int x = std::max(0, (int)px0); x < std::min(kWristW, (int)(px0 + ps) + 1); x++) {
            const float u = ((x + .5f) - px0) / ps * n - .5f, v = ((y + .5f) - py0) / ps * n - .5f;
            if (u < -1 || v < -1 || u > n || v > n) continue;
            const int x0 = std::clamp((int)std::floor(u), 0, n - 1), y0 = std::clamp((int)std::floor(v), 0, n - 1);
            const int x1 = std::min(x0 + 1, n - 1), y1 = std::min(y0 + 1, n - 1);
            const float fx = std::clamp(u - x0, 0.0f, 1.0f), fy = std::clamp(v - y0, 0.0f, 1.0f);
            float c[4];
            for (int k = 0; k < 4; k++) {
                const float a = src[(y0 * n + x0) * 4 + k] * (1 - fx) + src[(y0 * n + x1) * 4 + k] * fx;
                const float b = src[(y1 * n + x0) * 4 + k] * (1 - fx) + src[(y1 * n + x1) * 4 + k] * fx;
                c[k] = (a * (1 - fy) + b * fy) / 255.0f * alpha;
            }
            uint8_t* p = wrist_px + ((size_t)y * kWristW + x) * 4;
            const float k = 1 - c[3];
            for (int j = 0; j < 4; j++) p[j] = (uint8_t)std::clamp(c[j] * 255 + p[j] * k, 0.0f, 255.0f);
        }
    return true;
}

// ---- digits: the VR menu's font, each glyph rasterized once a size ----
const unsigned char* wrist_font_data();   // (the TTF: the build's bundled Libertinus Serif Semibold; null: no text)
struct WristGlyph {
    int w = 0, h = 0, x0 = 0, y0 = 0;
    float advance = 0;
    std::vector<unsigned char> a;
};
stbtt_fontinfo* wrist_font() {
    static stbtt_fontinfo info;
    static int ok = -1;
    if (ok < 0) {
        const unsigned char* data = wrist_font_data();
        ok = data && stbtt_InitFont(&info, data, stbtt_GetFontOffsetForIndex(data, 0)) ? 1 : 0;
    }
    return ok ? &info : nullptr;
}
const WristGlyph* wrist_glyph(int ch, int px) {
    static std::unordered_map<int, WristGlyph> cache;
    stbtt_fontinfo* f = wrist_font();
    if (!f || px <= 0 || px > 200) return nullptr;
    auto [it, fresh] = cache.try_emplace(ch * 256 + px);
    WristGlyph& g = it->second;
    if (fresh) {
        const float scale = stbtt_ScaleForMappingEmToPixels(f, (float)px);
        int adv = 0, lsb = 0, x1 = 0, y1 = 0;
        stbtt_GetCodepointHMetrics(f, ch, &adv, &lsb);
        stbtt_GetCodepointBitmapBox(f, ch, scale, scale, &g.x0, &g.y0, &x1, &y1);
        g.w = std::max(0, x1 - g.x0), g.h = std::max(0, y1 - g.y0), g.advance = adv * scale;
        g.a.assign((size_t)g.w * g.h, 0);
        if (g.w && g.h) stbtt_MakeCodepointBitmap(f, g.a.data(), g.w, g.h, g.w, scale, scale, ch);
    }
    return &g;
}
/// The text's width in board units at this size (board units: the CSS font-size)
float wrist_text_width(const char* t, float size) {
    float w = 0;
    for (; *t; t++)
        if (const WristGlyph* g = wrist_glyph((unsigned char)*t, (int)std::lround(size * kWristS))) w += g->advance;
    return w / kWristS;
}
/// Text from x, its digits centred on cy (a shadow below it: the board's text-shadow 0 1 2, its alpha; 0 none)
void wrist_text(const char* t, float x, float cy, float size, WristCol c, float a, float shadow) {
    const int px = (int)std::lround(size * kWristS);
    const WristGlyph* zero = wrist_glyph('0', px);
    if (!zero) return;
    const float base = cy * kWristS - (zero->y0 + zero->h / 2.0f);   // (the baseline, pixels: the digits' middle on cy)
    for (int pass = shadow > 0 ? 0 : 1; pass < 2; pass++) {
        float pen = x * kWristS;
        const float dy = pass == 0 ? kWristS : 0;
        for (const char* p = t; *p; p++) {
            const WristGlyph* g = wrist_glyph((unsigned char)*p, px);
            if (!g) continue;
            const int ox = (int)std::lround(pen) + g->x0, oy = (int)std::lround(base + dy) + g->y0;
            for (int j = 0; j < g->h; j++)
                for (int i = 0; i < g->w; i++)
                    if (const unsigned char v = g->a[(size_t)j * g->w + i])
                        wrist_over(ox + i, oy + j, pass == 0 ? WristCol{0, 0, 0} : c, v / 255.0f * (pass == 0 ? shadow : a));
            pen += g->advance;
        }
    }
}

// ---- the drawn icons (the board's, where the game's are not in this build) ----
void wrist_drawn_rupee(float x, float y, uint32_t body = 0x4FAE4A, uint32_t face = 0x7DD46F) {   // (20 x 30: green, else as given)
    static const float outer[] = {10, 1, 19, 9, 19, 21, 10, 29, 1, 21, 1, 9}, inner[] = {10, 6, 15, 10, 15, 20, 10, 24, 5, 20, 5, 10};
    auto so = [x, y](float px, float py) { return wrist_poly_sd(outer, 6, px - x, py - y); };
    wrist_shape(x - 1, y, x + 21, y + 30, [&](float px, float py) { return std::abs(so(px, py)) - .75f; }, wrist_mix(wrist_hex(face), {1, 1, 1}, .55f), 1);
    wrist_shape(x, y, x + 20, y + 30, [&](float px, float py) { return so(px, py) + .75f; }, wrist_hex(body), 1);
    wrist_shape(x, y, x + 20, y + 30, [x, y](float px, float py) { return wrist_poly_sd(inner, 6, px - x, py - y); },
                wrist_hex(face), .7f);
}
/// A key (the small one 14 x 28: ring radius 4.5, stroke 2.5; the boss key 20 x 30: 6 and 3), in colour c
void wrist_drawn_key(float x, float y, bool boss, WristCol c, float a) {
    const float cx = x + (boss ? 10 : 7), cy = y + (boss ? 7 : 6), r = boss ? 6 : 4.5f, w = (boss ? 3 : 2.5f) / 2;
    const float top = boss ? 13 : 10.5f, bottom = boss ? 28 : 26, b1 = boss ? 21 : 20, b2 = boss ? 26 : 24, l1 = boss ? 6 : 4, l2 = boss ? 5 : 3;
    wrist_shape(x - 2, y - 2, x + (boss ? 22 : 16), y + 31, [=](float px, float py) {
        float d = std::abs(std::hypot(px - cx, py - cy) - r) - w;
        d = std::min(d, wrist_segment_d(px, py, cx, y + top, cx, y + bottom) - w);
        d = std::min(d, wrist_segment_d(px, py, cx, y + b1, cx + l1, y + b1) - w);
        return std::min(d, wrist_segment_d(px, py, cx, y + b2, cx + l2, y + b2) - w);
    }, c, a);
}
void wrist_drawn_map(float x, float y, float a) {   // (26 x 24)
    static const float edge[] = {2, 4, 9, 1, 17, 4, 24, 1, 24, 20, 17, 23, 9, 20, 2, 23};
    wrist_shape(x - 1, y - 1, x + 27, y + 25, [x, y](float px, float py) {
        float d = std::abs(wrist_poly_sd(edge, 8, px - x, py - y)) - 1;
        d = std::min(d, wrist_segment_d(px - x, py - y, 9, 1, 9, 20) - 1);
        return std::min(d, wrist_segment_d(px - x, py - y, 17, 4, 17, 23) - 1);
    }, wrist_hex(0xE2D4B5), a);
}
void wrist_drawn_compass(float x, float y, float a) {   // (24 x 24)
    static const float needle[] = {12, 4, 15, 12, 12, 20, 9, 12};
    wrist_shape(x - 1, y - 1, x + 25, y + 25, [x, y](float px, float py) { return std::abs(std::hypot(px - x - 12, py - y - 12) - 10) - 1; },
                wrist_hex(0xE2D4B5), a);
    wrist_shape(x, y, x + 24, y + 24, [x, y](float px, float py) { return wrist_poly_sd(needle, 4, px - x, py - y); }, wrist_hex(0xD8453A), a);
}

// ---- the panel ----
constexpr int kWristSingleMagic = 480;   // (MPMax with single magic: the game counts tenths, headless 22 Nov "mp 390/480")
constexpr float kWristRim = 7, kWristPadX = 26, kWristPadY = 22, kWristGap = 16, kWristRow = 30;
constexpr float kWristMapPad = 10, kWristMapEdge = 3;   // (the minimap's margin round its picture; its copper edge)
constexpr float kWristDot = 16, kWristDotR = 9;         // (Adjust's corner dots: their middles in from the corners; radius)
constexpr float kWristHintH = 24;                       // (the map's button line at the foot)
/// The minimap's picture's size on the panel (board units): the map fitted into kWristMapW x kWristMapH, never stretched
bool wrist_map_size(const WristState& st, float* w, float* h) {
    if (st.map < 0 || st.map >= art::wrist_map_count) return false;
    const art::WristMap& m = art::wrist_maps[st.map];
    const float k = std::min(kWristMapW / m.w, kWristMapH / m.h);
    *w = m.w * k, *h = m.h * k;
    return true;
}
/// The minimap's frame's height under the rows (board units); 0: no map to show, the Simple layout
float wrist_minimap(const WristState& st) {
    float w, h;
    return wrist_map_size(st, &w, &h) ? h + 2 * (kWristMapPad + kWristMapEdge) : 0;
}
int wrist_heart_rows(const WristState& st) { return (std::clamp((st.max_life + 3) / 4, 1, 20) + 9) / 10; }
/// What a panel shows, top to bottom: the hearts, the magic bar (once owned), the row (the rupees, the keys; Full's map and
/// compass icons on it too), the map's icons on a row of their own (Split's map group), the minimap, and at the foot the map's
/// button (hint: its round button and "Map", right-aligned, on a line of its own, so nothing above it moves under it). The Simple card (Simple,
/// Split's first group): the hearts, magic and the row. Full: all. A badge (kHud*): only what changed, its rupees' and keys'
/// changes on the row
struct WristBlocks { bool hearts = false, magic = false, row = false, icons = false, map = false, hint = false; };
bool wrist_has_maps(const WristState& st) { return st.keys >= 0 && ((st.dungeon >> 4) & (kWristMap | kWristCompass)); }
WristBlocks wrist_blocks(const WristState& st) {
    WristBlocks b;
    if (st.badge) {
        b.hearts = st.badge & kHudLife, b.magic = (st.badge & kHudMagic) && st.mp_max > 0, b.row = st.badge & (kHudRupees | kHudKeys);
        return b;
    }
    if (st.part == 2) {   // (Split's map group: Full only; the map's button stays on the Simple card)
        b.icons = st.mode == 2 && wrist_has_maps(st), b.map = st.mode == 2 && wrist_minimap(st) > 0;
        return b;
    }
    b.hearts = true, b.magic = st.mp_max > 0, b.row = true;
    b.map = st.mode == 2 && st.part == 0 && wrist_minimap(st) > 0;
    b.hint = st.hint[0] != 0;
    return b;
}
/// Whether a panel has anything to show (Split's map group with no map: nothing)
bool wrist_any(const WristState& st) {
    const WristBlocks b = wrist_blocks(st);
    return st.shown && (b.hearts || b.magic || b.row || b.icons || b.map);
}
/// The panel's width (board units): the board's 400; a badge of the rupees or the keys alone, narrower
float wrist_width(const WristState& st) {
    const int k = st.badge & (kHudRupees | kHudKeys);
    return st.badge && !(st.badge & (kHudLife | kHudMagic)) && k != (kHudRupees | kHudKeys) ? 280 : 400;
}
/// The panel's height (board units) for what it shows (wrist_blocks), kWristGap between
float wrist_height(const WristState& st) {
    const WristBlocks b = wrist_blocks(st);
    const int rows = wrist_heart_rows(st);
    float h = 2 * (kWristRim + kWristPadY);
    int n = 0;
    auto add = [&](float block) { h += (n++ ? kWristGap : 0) + block; };
    if (b.hearts) add(rows * 27 + (rows - 1) * 4);
    if (b.magic) add(16);
    if (b.row) add(kWristRow);
    if (b.icons) add(kWristRow);
    if (b.map) add(wrist_minimap(st));
    if (b.hint) add(kWristHintH);
    return h;
}

/// The rupee icon by the wallet, as the game's HUD colours it: green (the child's), blue (the adult's), red (the giant's)
const char* wrist_rupee_icon(int wallet) { return wallet >= 1000 ? "Obj_Rupee_Red" : wallet >= 500 ? "Obj_Rupee_Blue" : "Obj_Rupee_Green"; }

// (Full: the minimap's picture, as wrist_compose draws it: its pixels, premultiplied RGBA of art::wrist_maps[st.map]'s size
// (the headset's part unpacks them); where it went, board units, for Link's arrow)
const uint8_t* wrist_map_rgba = nullptr;
struct WristRect { float x = 0, y = 0, w = 0, h = 0; } wrist_map_at;
/// A picture (premultiplied RGBA, w x h) over the box at x, y, bw x bh board units: bilinear
void wrist_picture(const uint8_t* src, int w, int h, float x, float y, float bw, float bh) {
    const int px0 = std::max(0, (int)(x * kWristS)), py0 = std::max(0, (int)(y * kWristS));
    const int px1 = std::min(kWristW, (int)std::ceil((x + bw) * kWristS)), py1 = std::min(kWristH, (int)std::ceil((y + bh) * kWristS));
    for (int py = py0; py < py1; py++)
        for (int px = px0; px < px1; px++) {
            const float u = ((px + .5f) / kWristS - x) / bw * w - .5f, v = ((py + .5f) / kWristS - y) / bh * h - .5f;
            const int x0 = std::clamp((int)std::floor(u), 0, w - 1), y0 = std::clamp((int)std::floor(v), 0, h - 1);
            const int x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
            const float fx = std::clamp(u - x0, 0.0f, 1.0f), fy = std::clamp(v - y0, 0.0f, 1.0f);
            uint8_t* p = wrist_px + ((size_t)py * kWristW + px) * 4;
            float c[4];
            for (int k = 0; k < 4; k++) {
                const float a = src[((size_t)y0 * w + x0) * 4 + k] * (1 - fx) + src[((size_t)y0 * w + x1) * 4 + k] * fx;
                const float b = src[((size_t)y1 * w + x0) * 4 + k] * (1 - fx) + src[((size_t)y1 * w + x1) * 4 + k] * fx;
                c[k] = (a * (1 - fy) + b * fy) / 255.0f;
            }
            const float k = 1 - c[3];
            for (int j = 0; j < 4; j++) p[j] = (uint8_t)std::clamp(c[j] * 255 + p[j] * k, 0.0f, 255.0f);
        }
}
/// Link's arrow on the minimap (the board's: a gold arrowhead, a dark edge), at his place on art::wrist_maps[map] and turned
/// his way (kept inside the picture when he is past its edge), over wrist_px at alpha a; false: no map or no Link
bool wrist_arrow(int map, const WristLink& l, float a) {
    if (map < 0 || map >= art::wrist_map_count || !l.ok || wrist_map_at.w <= 0) return false;
    const art::WristMap& m = art::wrist_maps[map];
    const float u = std::clamp((l.x - m.x0) / (m.x1 - m.x0), 0.0f, 1.0f), v = std::clamp((l.z - m.z0) / (m.z1 - m.z0), 0.0f, 1.0f);
    const float cx = wrist_map_at.x + u * wrist_map_at.w, cy = wrist_map_at.y + v * wrist_map_at.h;
    // (his forward (sin, cos of facing) in x and z is the picture's x and y: the arrow's tip, up at rest, turned onto it)
    const float sn = std::sin(l.facing), cs = std::cos(l.facing);
    static const float shape[] = {0, -10, 8, 9, 0, 4, -8, 9};
    float pts[8];
    for (int i = 0; i < 4; i++) {
        const float x = shape[2 * i], y = shape[2 * i + 1];   // (local: tip at -y; -y goes to (sn, cs))
        pts[2 * i] = cx - x * cs - y * sn, pts[2 * i + 1] = cy + x * sn - y * cs;
    }
    auto sd = [&](float px, float py) { return wrist_poly_sd(pts, 4, px, py); };
    wrist_shape(cx - 11, cy - 11, cx + 11, cy + 11, [&](float px, float py) { return std::abs(sd(px, py)) - .9f; }, wrist_hex(0x3A1F12), a);
    wrist_shape(cx - 11, cy - 11, cx + 11, cy + 11, [&](float px, float py) { return sd(px, py) + .9f; }, wrist_hex(0xF2D24A), a);
    return true;
}
float wrist_dungeon_row(const WristState& st, float right, float cy, int which);
constexpr float kWristMaskSize = 32, kWristMaskGap = 12;   // (the mask's picture, board units; the room kept either side of it)
/// Where the mask's picture goes on the row (its middle, board units): after the rupees (they end at text_end), its own room
/// either side short of what is at the right (from: the keys' left, or the row's end); -1 where it would not fit
float wrist_mask_x(float text_end, float from) {
    const float cx = text_end + kWristMaskGap + kWristMaskSize / 2;
    return cx + kWristMaskSize / 2 + kWristMaskGap <= from ? cx : -1;
}
void wrist_compose(const WristState& st) {
    std::memset(wrist_px, 0, (size_t)kWristW * kWristH * 4);
    if (!st.shown) return;
    const WristBlocks blocks = wrist_blocks(st);
    const float H = wrist_height(st), W = wrist_width(st);
    // (the copper rim: the board's gradient F2BC8C, A8683E at 45%, 6E3F22 at 80%, 3A1F12; corner 28)
    auto rim = [H](float py) {
        const float t = std::clamp(py / H, 0.0f, 1.0f);
        return t < .45f ? wrist_mix(wrist_hex(0xF2BC8C), wrist_hex(0xA8683E), t / .45f)
             : t < .8f  ? wrist_mix(wrist_hex(0xA8683E), wrist_hex(0x6E3F22), (t - .45f) / .35f)
                        : wrist_mix(wrist_hex(0x6E3F22), wrist_hex(0x3A1F12), (t - .8f) / .2f);
    };
    wrist_shape(0, 0, W, H, [H, W](float px, float py) { return wrist_rrect_sd(px, py, 0, 0, W, H, 28); }, rim, 1);
    // (the leather: the frame art's middle, its glow at the top, its darkened edges and inner shadow, as the board's)
    const float ix0 = kWristRim, iy0 = kWristRim, ix1 = W - kWristRim, iy1 = H - kWristRim;
    auto inner = [=](float px, float py) { return wrist_rrect_sd(px, py, ix0, iy0, ix1, iy1, 22); };
    for (int y = (int)(iy0 * kWristS); y <= std::min(kWristH - 1, (int)(iy1 * kWristS)); y++)
        for (int x = (int)(ix0 * kWristS); x <= (int)(ix1 * kWristS) && x < kWristW; x++) {
            const float px = (x + .5f) / kWristS, py = (y + .5f) / kWristS, sd = inner(px, py);
            const float cover = std::clamp(.5f - sd * kWristS, 0.0f, 1.0f);
            if (cover <= 0) continue;
            WristCol c = wrist_hex(0x24150B);
            if (wrist_leather) {
                const uint8_t* l = wrist_leather + ((size_t)y * kWristW + x) * 4;
                c = {l[0] / 255.0f, l[1] / 255.0f, l[2] / 255.0f};
            }
            const float ex = (px - W / 2) / ((ix1 - ix0) / 2), ey = (py - (iy0 + iy1) / 2) / ((iy1 - iy0) / 2);
            const float glow = std::hypot(ex, (py - (iy0 + (iy1 - iy0) * .3f)) / ((iy1 - iy0) / 2));
            c = wrist_mix(c, wrist_hex(0xFFC896), .08f * std::clamp(1 - glow / 1.2f, 0.0f, 1.0f));
            c = wrist_mix(c, {0, 0, 0}, .55f * std::clamp((std::hypot(ex, ey) / 1.414f - .55f) / .45f, 0.0f, 1.0f));
            c = wrist_mix(c, {0, 0, 0}, .6f * std::pow(std::clamp(1 + sd / 12, 0.0f, 1.0f), 2.0f));   // (inset 0 0 24 .6)
            if (-sd < 2 && py < iy0 + 22) c = wrist_mix(c, wrist_hex(0xFFD2AA), .25f);                  // (inset 0 2 .25)
            if (-sd < 3 && py > iy1 - 22) c = wrist_mix(c, {0, 0, 0}, .5f);                              // (inset 0 -3 .5)
            wrist_over(x, y, c, cover);
        }
    float x = ix0 + kWristPadX, y = iy0 + kWristPadY;
    const float right = ix1 - kWristPadX;
    bool first = true;
    auto gap = [&] { y += first ? 0 : kWristGap, first = false; };
    if (blocks.hearts) {   // (the hearts: ten a row, 30 x 27 with 4 between)
        gap();
        const int hearts = std::clamp((st.max_life + 3) / 4, 1, 20);
        for (int i = 0; i < hearts; i++)
            wrist_heart(x + (i % 10) * 34, y + (i / 10) * 31, std::clamp(st.life - i * 4, 0, 4));
        y += wrist_heart_rows(st) * 31 - 4;
    }
    if (blocks.magic) {   // (the magic bar: 200 wide, 340 with double magic; its copper edge 3, its green by MP)
        gap();
        const float bw = st.mp_max > kWristSingleMagic * 3 / 2 ? 340 : 200, by = y;
        wrist_shape(x, by, x + bw, by + 16, [=](float px, float py) { return wrist_rrect_sd(px, py, x, by, x + bw, by + 16, 8); },
                    [by](float py) { return wrist_mix(wrist_hex(0xF2BC8C), wrist_hex(0x6E3F22), std::clamp((py - by) / 16, 0.0f, 1.0f)); }, 1);
        auto well = [=](float px, float py) { return wrist_rrect_sd(px, py, x + 3, by + 3, x + bw - 3, by + 13, 6); };
        wrist_shape(x + 3, by + 3, x + bw - 3, by + 13, well, wrist_hex(0x1A0F08), 1);
        const float fill = (bw - 6) * st.mp / std::max(1, st.mp_max);
        if (fill > 0)
            wrist_shape(x + 3, by + 3, x + 3 + fill, by + 13, [=](float px, float py) { return std::max(well(px, py), px - (x + 3 + fill)); },
                        [by](float py) { return wrist_mix(wrist_hex(0x8FD46A), wrist_hex(0x3E8A2C), std::clamp((py - by - 3) / 10, 0.0f, 1.0f)); }, 1);
        y += 16;
    }
    char text[16];
    if (blocks.row && st.badge) {   // (a badge's row: the rupee total, its change by the rupee it came as; the keys' count and change)
        gap();
        const float cy = y + kWristRow / 2;
        float bx = x;
        if (st.badge & kHudRupees) {
            if (!wrist_blit(wrist_rupee_icon(st.wallet), bx + 10, cy, 34, 1)) wrist_drawn_rupee(bx, cy - 15);
            snprintf(text, sizeof text, "%d", st.rupees);
            wrist_text(text, bx + 30, cy, 26, wrist_hex(0xFFF0D8), 1, .8f);
            bx += 30 + wrist_text_width(text, 26) + 14;
            static const char* const icons[3] = {"Obj_Rupee_Green", "Obj_Rupee_Blue", "Obj_Rupee_Red"};
            static const uint32_t body[5] = {0x4FAE4A, 0x3A6FD8, 0xD8453A, 0x8A4FD0, 0xE0A92E}, face[5] = {0x7DD46F, 0x7AA6F0, 0xF07A6E, 0xB98AF0, 0xF5D27A};
            const int r = hud_rupee_of(st.rupee_last);
            if (r >= 0) {   // (the rupee it came as, smaller; the game's own where this build has it)
                if (r > 2 || !wrist_blit(icons[r], bx + 8, cy, 26, 1)) wrist_drawn_rupee(bx + 1, cy - 12, body[r], face[r]);
                bx += 20;
            }
            snprintf(text, sizeof text, "%+d", st.rupee_delta);
            wrist_text(text, bx + 4, cy + 1, 20, st.rupee_delta >= 0 ? wrist_hex(0xBFF0A8) : wrist_hex(0xF0B0A0), 1, .8f);
            bx += 4 + wrist_text_width(text, 20) + 20;
        }
        if (st.badge & kHudKeys) {
            if (!wrist_blit("Item_Dungeon_SmallKey", bx + 7, cy, 32, 1)) wrist_drawn_key(bx, cy - 14, false, wrist_hex(0xE3CB86), 1);
            snprintf(text, sizeof text, "%d", std::max(0, st.keys));
            wrist_text(text, bx + 18, cy, 22, wrist_hex(0xFFF0D8), 1, .8f);
            const float kx = bx + 18 + wrist_text_width(text, 22) + 8;
            snprintf(text, sizeof text, "%+d", st.key_delta);
            wrist_text(text, kx, cy + 1, 20, st.key_delta >= 0 ? wrist_hex(0xBFF0A8) : wrist_hex(0xF0B0A0), 1, .8f);
        }
        y += kWristRow;
    } else if (blocks.row) {   // (the rupees, "N / wallet"; a dungeon's keys at the right, and Full's map and compass)
        gap();
        const float cy = y + kWristRow / 2;
        if (!wrist_blit(wrist_rupee_icon(st.wallet), x + 10, cy, 34, 1)) wrist_drawn_rupee(x, cy - 15);
        snprintf(text, sizeof text, "%d", st.rupees);
        float tx = x + 30;
        wrist_text(text, tx, cy, 26, wrist_hex(0xFFF0D8), 1, .8f);
        tx += wrist_text_width(text, 26) + 8;
        snprintf(text, sizeof text, "/ %d", st.wallet);
        wrist_text(text, tx, cy + 1, 18, wrist_hex(0xCDBE9C), 1, 0);
        const float text_end = tx + wrist_text_width(text, 18);
        const float keys_left = st.keys >= 0 ? wrist_dungeon_row(st, right, cy, st.mode == 2 && st.part == 0 ? 3 : 1) : right;
        if (st.mask > 0 && st.mask <= kWristMaskCount) {   // (the mask worn: the game's own picture, between the rupees and the keys)
            const float mx = wrist_mask_x(text_end, keys_left);
            if (mx >= 0) wrist_blit(kWristMasks[st.mask - 1], mx, cy, kWristMaskSize, 1);
        }
        y += kWristRow;
    }
    if (blocks.icons) {   // (Split's map group: the dungeon's map and compass icons)
        gap();
        wrist_dungeon_row(st, right, y + kWristRow / 2, 2);
        y += kWristRow;
    }
    float mw, mh;
    if (blocks.map && wrist_map_size(st, &mw, &mh) && wrist_map_rgba) {
        // (Full: the minimap, its frame sized to the map: the board's copper edge, a dark well, the picture)
        gap();
        const float fw = mw + 2 * (kWristMapPad + kWristMapEdge), fh = mh + 2 * (kWristMapPad + kWristMapEdge);
        const float fx = (W - fw) / 2, fy = y;
        wrist_shape(fx, fy, fx + fw, fy + fh, [=](float px, float py) { return wrist_rrect_sd(px, py, fx, fy, fx + fw, fy + fh, 12); },
                    [=](float py) { return wrist_mix(wrist_hex(0xB97A4E), wrist_hex(0x3A1F12), std::clamp((py - fy) / fh, 0.0f, 1.0f)); }, 1);
        const float wx0 = fx + kWristMapEdge, wy0 = fy + kWristMapEdge, wx1 = fx + fw - kWristMapEdge, wy1 = fy + fh - kWristMapEdge;
        wrist_shape(wx0, wy0, wx1, wy1, [=](float px, float py) {
            return wrist_rrect_sd(px, py, wx0, wy0, wx1, wy1, 10); }, wrist_hex(0x160E08), 1);
        wrist_map_at = {fx + kWristMapEdge + kWristMapPad, fy + kWristMapEdge + kWristMapPad, mw, mh};
        wrist_picture(wrist_map_rgba, art::wrist_maps[st.map].w, art::wrist_maps[st.map].h, wrist_map_at.x, wrist_map_at.y, mw, mh);
        y += fh;   // (the map's button goes under it, never on it)
    }
    if (blocks.hint) {   // (the map's button: a round button with its name (a pill for a word), then "Map", at the right)
        gap();
        const float cy = y + kWristHintH / 2, name_w = wrist_text_width(st.hint, 17);
        const bool letter = std::strlen(st.hint) == 1;
        const float bw = letter ? 24 : name_w + 18, mw = wrist_text_width("Map", 18);
        const float bx = right - mw - 8 - bw, by0 = cy - 12, by1 = cy + 12;
        auto button = [=](float px, float py) { return wrist_rrect_sd(px, py, bx, by0, bx + bw, by1, 12); };
        wrist_shape(bx - 1, by0 - 1, bx + bw + 1, by1 + 1, [&](float px, float py) { return std::abs(button(px, py)) - 1.2f; },
                    wrist_hex(0xC9925E), 1);   // (its copper ring)
        wrist_shape(bx, by0, bx + bw, by1, [&](float px, float py) { return button(px, py) + 1.2f; }, wrist_hex(0x2A1A0E), 1);
        wrist_text(st.hint, bx + (bw - name_w) / 2, cy, 17, wrist_hex(0xFFF0D8), 1, 0);
        wrist_text("Map", right - mw, cy, 18, wrist_hex(0xCDBE9C), 1, .6f);
        y += kWristHintH;
    }
    if (st.adjust)   // (Adjust: a gold dot in each corner, to resize it by)
        for (int c = 0; c < 4; c++) {
            const float cx = c & 1 ? W - kWristDot : kWristDot, cy = c & 2 ? H - kWristDot : kWristDot;
            auto dot = [=](float px, float py) { return std::hypot(px - cx, py - cy) - kWristDotR; };
            wrist_shape(cx - kWristDotR - 2, cy - kWristDotR - 2, cx + kWristDotR + 2, cy + kWristDotR + 2,
                        [=](float px, float py) { return dot(px, py) - 2; }, wrist_hex(0x2A1608), 1);
            wrist_shape(cx - kWristDotR, cy - kWristDotR, cx + kWristDotR, cy + kWristDotR, dot, wrist_hex(0xFFD36A), 1);
        }
}
/// (which: 1 the keys (small keys and their count, the boss key), 2 the map and compass, 3 both; each the dungeon has)
/// (the dungeon row's left end, where it began: right when it holds nothing)
float wrist_dungeon_row(const WristState& st, float right, float cy, int which) {
    const int has = st.dungeon >> 4, own = st.dungeon & 15;
    const bool keys = (which & 1) && ((has & 8) || st.keys > 0), boss = (which & 1) && ((has & kWristBossKey) || (own & kWristBossKey));
    const bool map = (which & 2) && ((has & kWristMap) || (own & kWristMap));
    const bool compass = (which & 2) && ((has & kWristCompass) || (own & kWristCompass));
    char count[8];
    snprintf(count, sizeof count, "%d", st.keys);
    const float key_w = 14 + 4 + wrist_text_width(count, 22);
    float w = (keys ? key_w : 0) + (boss ? 20 : 0) + (map ? 26 : 0) + (compass ? 24 : 0);
    w += 12 * std::max(0, (int)keys + (int)boss + (int)map + (int)compass - 1);
    float gx = right - w;
    const float left = gx;
    auto dim = [own](int bit) { return (own & bit) ? 1.0f : .3f; };
    if (keys) {
        if (!wrist_blit("Item_Dungeon_SmallKey", gx + 7, cy, 32, 1)) wrist_drawn_key(gx, cy - 14, false, wrist_hex(0xE3CB86), 1);
        wrist_text(count, gx + 18, cy, 22, wrist_hex(0xFFF0D8), 1, .8f);
        gx += key_w + 12;
    }
    if (boss) {
        if (!wrist_blit("Item_Dungeon_BossKey", gx + 10, cy, 34, dim(kWristBossKey)))
            wrist_drawn_key(gx, cy - 15, true, wrist_hex(0xE9A34A), dim(kWristBossKey));
        gx += 20 + 12;
    }
    if (map) {
        if (!wrist_blit("Item_Dungeon_Map", gx + 13, cy, 32, dim(kWristMap))) wrist_drawn_map(gx, cy - 12, dim(kWristMap));
        gx += 26 + 12;
    }
    if (compass && !wrist_blit("Item_Dungeon_Compass", gx + 12, cy, 32, dim(kWristCompass)))
        wrist_drawn_compass(gx, cy - 12, dim(kWristCompass));
    return w > 0 ? left : right;
}
// ---- the headset's part ----

const unsigned char* wrist_font_data() { return longshot_font_heading; }

constexpr int kWristSteps = 4;   // (the fade's steps: each one a recompose and an upload)
struct HudQuad {   // (one panel's image and its layer: Split's two groups have one each)
    Eye eye;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint8_t* pixels = nullptr;            // (the staging buffer's, mapped)
    std::vector<uint8_t> base;            // (the panel composed at full alpha)
    bool made = false, failed = false, composed = false;
    WristState shown;                     // (what base shows)
    int level = -1;                       // (the alpha step uploaded: 1..kWristSteps; -1 none)
    float height = 0, width = 400;        // (base's, board units)
    int colour_vision = 0;                // (base's: the Colour vision correction row's mode)
    WristRect map_at;                     // (base's minimap, for Link's arrow over it)
    int arrow[4] = {-1, 0, 0, 0};         // (the arrow uploaded: its map, pixel x and y, 5-degree step)
    std::chrono::steady_clock::time_point uploaded{};
};
struct HudEdit {   // (Adjust)
    bool on = false, changed = false;
    int seen = -1;                        // (opts.vr_hud_adjust as last seen: a change begins it)
    XrPosef frame{{0, 0, 0, 1}, {0, 0, 0}};   // (the head when it began: the panels stay put in the room meanwhile)
    int hand = -1, piece = -1, what = 0;  // (the drag: its hand, the piece, 1 moved, 2 resized)
    float reach = 0, grab[2]{};
    bool trigger_was[2]{true, true}, back_was = true;
    bool aimed[2]{};
    int hover[2]{-1, -1}, hover_what[2]{};
    float hit[2][2]{}, along[2]{};
};
struct HudPiece {   // (a panel placed this frame)
    WristState st;
    XrPosef pose{{0, 0, 0, 1}, {0, 0, 0}};
    float w = 0, h = 0;                   // (m, as shown)
    int group = 0;                        // (its saved place: hud_fields)
};
struct WristPanel {
    HudQuad quad[2];
    std::vector<uint8_t> leather;         // (the leather under the panels)
    std::vector<uint8_t> map;             // (the minimap's picture unpacked: art::wrist_maps[map_at])
    int map_at = -1;
    HudChange change;
    float change_for = 0;                 // (s since this change's show began)
    WristFade fade;
    HudEdit edit;
    HudPiece pieces[2];
    int n_pieces = 0;
    HudTap tap;                           // (the left X: the map on or off)
    HudArrival arrival;                   // (a save loaded, a loading zone)
    float peek = 0;                       // (s the HUD still shows after a tap or an arrival)
    bool follow_have = false;
    XrQuaternionf follow{0, 0, 0, 1};     // (the head as the panels in front follow it, a little behind)
    std::chrono::steady_clock::time_point last{};
} wrist;
std::mutex wrist_draw_mu;   // (wrist_compose's globals: the headset's thread, and RX_VR_WRIST_SHOT's on the game's)
std::atomic<bool> wrist_options_dirty{false};   // (X turned the map on or off, or Adjust moved a panel: the VR menu's tick saves)
std::atomic<bool> hud_adjusting{false};         // (Adjust has the controllers: window_mask tells the game nothing of them)
/// Whether the options changed since last asked (vk_vr.h wrist_options_changed)
bool wrist_take_options_changed() { return wrist_options_dirty.exchange(false, std::memory_order_acq_rel); }

/// The leather under the panels, once
void wrist_leather_make() {
    static bool tried = false;
    if (tried) return;
    tried = true;
    uint32_t w = 0, h = 0;   // (the frame art's middle third across, as the board shows it at 300%; none in this build: plain)
    std::vector<unsigned char> art;
    if (panel_frame_pixels(&w, &h, art) && w > 3 && h > 3) {
        wrist.leather.assign((size_t)kWristW * kWristH * 4, 255);
        const float k = (w / 3.0f) / kWristW, sx0 = w / 2.0f - kWristW * k / 2, sy0 = h / 2.0f - kWristH * k / 2;
        for (int y = 0; y < kWristH; y++)
            for (int x = 0; x < kWristW; x++) {
                const int u = std::clamp((int)(sx0 + (x + .5f) * k), 0, (int)w - 1), v = std::clamp((int)(sy0 + (y + .5f) * k), 0, (int)h - 1);
                for (int c = 0; c < 3; c++) wrist.leather[((size_t)y * kWristW + x) * 4 + c] = art[((size_t)v * w + u) * 4 + c];
            }
    }
}
/// Full's picture unpacked into wrist.map (false: not in this build, or damaged)
bool wrist_map_load(int i) {
    if (i == wrist.map_at) return !wrist.map.empty();
    wrist.map_at = i, wrist.map.clear();
    if (i < 0 || i >= art::wrist_map_count) return false;
    const art::WristMap& m = art::wrist_maps[i];
    wrist.map.resize((size_t)m.w * m.h * 4);
    if (ZSTD_decompress(wrist.map.data(), wrist.map.size(), m.zst, m.size) != wrist.map.size()) {
        logf("vr: HUD: minimap picture %d would not unpack", i);
        wrist.map.clear();
        return false;
    }
    return true;
}
/// The panel for what is shown now, into wrist_px: the leather, the minimap's picture (and its arrow when l is given)
void wrist_draw(uint8_t* into, const WristState& st, const WristLink* l, float a) {
    wrist_px = into, wrist_leather = wrist.leather.empty() ? nullptr : wrist.leather.data();
    wrist_map_rgba = st.map >= 0 && wrist_map_load(st.map) ? wrist.map.data() : nullptr;
    wrist_map_at = {};
    wrist_compose(st);
    if (l) wrist_arrow(wrist_map_rgba ? st.map : -1, *l, a);
}

bool wrist_make(HudQuad& hq) {
    if (hq.made || hq.failed) return hq.made;
    hq.failed = true;
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    ci.format = swap_format;
    ci.sampleCount = 1;
    ci.width = kWristW, ci.height = kWristH;
    ci.faceCount = ci.arraySize = ci.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(s.session, &ci, &hq.eye.chain))) return false;
    uint32_t n = 0;
    xrEnumerateSwapchainImages(hq.eye.chain, 0, &n, nullptr);
    hq.eye.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
    xrEnumerateSwapchainImages(hq.eye.chain, n, &n, (XrSwapchainImageBaseHeader*)hq.eye.images.data());
    hq.eye.w = kWristW, hq.eye.h = kWristH;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = (VkDeviceSize)kWristW * kWristH * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateBuffer(dev.device, &bi, nullptr, &hq.staging) != VK_SUCCESS) return false;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev.device, hq.staging, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(dev.device, &ai, nullptr, &hq.memory) != VK_SUCCESS ||
        vkBindBufferMemory(dev.device, hq.staging, hq.memory, 0) != VK_SUCCESS ||
        vkMapMemory(dev.device, hq.memory, 0, bi.size, 0, (void**)&hq.pixels) != VK_SUCCESS) return false;
    hq.base.assign((size_t)kWristW * kWristH * 4, 0);
    wrist_leather_make();
    hq.made = true, hq.failed = false;
    logf("vr: HUD panel %d ready (%dx%d px, %s)", (int)(&hq - wrist.quad), kWristW, kWristH,
         wrist.leather.empty() ? "a plain panel" : "the frame art's leather");
    return true;
}

bool wrist_upload(HudQuad& hq) {
    uint32_t index = 0;
    SwapTake take;
    if (!swap_take(take, {hq.eye.chain}, &index, "HUD")) return false;
    if (!headset_record()) return swap_give(take), false;
    const VkImage img = hq.eye.images[index].image;
    barrier(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {(uint32_t)kWristW, (uint32_t)kWristH, 1};
    vkCmdCopyBufferToImage(cmd, hq.staging, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    barrier(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    return headset_submit(take, VK_NULL_HANDLE, 0, "HUD");
}

/// How far each way both eyes see (degrees: left, right, up, down), as the runtime located them; 45 where not located
void hud_fov(float fov[4]) {
    const XrFovf* f = s.eye_fov;
    const float k = 57.2958f;
    const float got[4] = {std::min(-f[0].angleLeft, -f[1].angleLeft) * k, std::min(f[0].angleRight, f[1].angleRight) * k,
                          std::min(f[0].angleUp, f[1].angleUp) * k, std::min(-f[0].angleDown, -f[1].angleDown) * k};
    for (int i = 0; i < 4; i++) fov[i] = std::isfinite(got[i]) && got[i] > 5 && got[i] < 90 ? got[i] : 45;
}

/// A rotation whose +z points from at to the eye and whose +y is as near the head's up as it can be (upright as you see it)
XrQuaternionf wrist_facing(const float at[3], const XrPosef& head) {
    float z[3] = {head.position.x - at[0], head.position.y - at[1], head.position.z - at[2]}, up[3];
    const float upv[3] = {0, 1, 0};
    qrot(head.orientation, upv, up);
    float n = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if (!(n > 1e-4f)) return head.orientation;
    for (float& v : z) v /= n;
    float x[3] = {up[1] * z[2] - up[2] * z[1], up[2] * z[0] - up[0] * z[2], up[0] * z[1] - up[1] * z[0]};
    n = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    if (!(n > 1e-4f)) return head.orientation;
    for (float& v : x) v /= n;
    const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    const float t = x[0] + y[1] + z[2];
    if (t > 0) {
        const float s4 = std::sqrt(t + 1) * 2;
        return {(y[2] - z[1]) / s4, (z[0] - x[2]) / s4, (x[1] - y[0]) / s4, s4 / 4};
    } else if (x[0] > y[1] && x[0] > z[2]) {
        const float s4 = std::sqrt(1 + x[0] - y[1] - z[2]) * 2;
        return {s4 / 4, (y[0] + x[1]) / s4, (z[0] + x[2]) / s4, (y[2] - z[1]) / s4};
    } else if (y[1] > z[2]) {
        const float s4 = std::sqrt(1 + y[1] - x[0] - z[2]) * 2;
        return {(y[0] + x[1]) / s4, s4 / 4, (z[1] + y[2]) / s4, (z[0] - x[2]) / s4};
    }
    const float s4 = std::sqrt(1 + z[2] - x[0] - y[1]) * 2;
    return {(z[0] + x[2]) / s4, (z[1] + y[2]) / s4, s4 / 4, (x[1] - y[0]) / s4};
}

/// The head as the panels in front follow it: a little behind its turns (kHudLag), at once when snap (a panel appearing)
constexpr float kHudLag = .12f;   // (s)
XrPosef hud_follow(const XrPosef& head, float dt, bool snap) {
    XrQuaternionf& q = wrist.follow;
    const XrQuaternionf t = head.orientation;
    if (snap || !wrist.follow_have) q = t, wrist.follow_have = true;
    else {
        const float k = 1 - std::exp(-std::clamp(dt, 0.0f, .1f) / kHudLag);
        const float sgn = q.x * t.x + q.y * t.y + q.z * t.z + q.w * t.w < 0 ? -1.0f : 1.0f;
        q = {q.x + (sgn * t.x - q.x) * k, q.y + (sgn * t.y - q.y) * k, q.z + (sgn * t.z - q.z) * k, q.w + (sgn * t.w - q.w) * k};
        const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        q = n > 1e-6f ? XrQuaternionf{q.x / n, q.y / n, q.z / n, q.w / n} : t;
    }
    return {q, head.position};
}
/// A spot in front of frame (a head): its middle, turned to face the eye, upright as the frame is
XrPosef hud_spot_pose(const XrPosef& frame, const HudSpot& h) {
    float d[3], r[3];
    hud_dir(h.yaw, h.pitch, d);
    qrot(frame.orientation, d, r);
    const float at[3] = {frame.position.x + r[0] * h.dist, frame.position.y + r[1] * h.dist, frame.position.z + r[2] * h.dist};
    return {wrist_facing(at, frame), {at[0], at[1], at[2]}};
}

/// Each saved place (group): 0 the one panel, 1 Split's Simple card, 2 Split's map. Its saved rows (vr/menu/vr_options.inc)
struct HudFields { int *yaw, *pitch, *dist, *size; };
HudFields hud_fields(int g) {
    switch (g) {
    case 1: return {&opts.vr_hud_a_yaw, &opts.vr_hud_a_pitch, &opts.vr_hud_a_distance, &opts.vr_hud_a_size};
    case 2: return {&opts.vr_hud_b_yaw, &opts.vr_hud_b_pitch, &opts.vr_hud_b_distance, &opts.vr_hud_b_size};
    default: return {&opts.vr_hud_panel_yaw, &opts.vr_hud_panel_pitch, &opts.vr_hud_panel_distance, &opts.vr_hud_panel_size};
    }
}
/// A group's spot as the defaults put it (fov: hud_fov), and as saved
HudSpot hud_group_base(int g, const float fov[4]) {
    return g == 0 ? hud_spot(fov, std::clamp(opts.vr_hud_layout, 0, 3), false) : hud_spot(fov, g == 1 ? kHudTopLeft : kHudTopRight, true);
}
HudSpot hud_group_spot(int g, const float fov[4]) {
    const HudFields f = hud_fields(g);
    return hud_adjusted(hud_group_base(g, fov), *f.yaw, *f.pitch, *f.dist, *f.size);
}

/// Adjust begun (the VR menu's Adjust) or ended (B or Y, the VR menu opened, the HUD off), once a frame
void hud_edit_mode(const XrPosef& head, bool hud_on) {
    HudEdit& ed = wrist.edit;
    if (ed.seen < 0) ed.seen = opts.vr_hud_adjust;
    if (opts.vr_hud_adjust != ed.seen) {
        ed.seen = opts.vr_hud_adjust;
        if (hud_on && !ed.on) {
            ed.on = true, ed.hand = -1, ed.trigger_was[0] = ed.trigger_was[1] = ed.back_was = true;
            ed.frame = {wrist.follow_have ? wrist.follow : head.orientation, head.position};
            panel_set_open(false);
            logf("vr: HUD: Adjust: point at a panel, hold the trigger and drag; B or Y ends it");
        }
    }
    const bool back = ctl.attached && ((ctl.now[0].buttons | ctl.now[1].buttons) & HOOKSHOT_VR_BTN_UPPER);
    if (ed.on && (!hud_on || panel_open() || (back && !ed.back_was))) {
        ed.on = false, ed.hand = -1;
        logf("vr: HUD: Adjust ended");
    }
    ed.back_was = back;
    if (!ed.on && ed.changed) ed.changed = false, wrist_options_dirty.store(true, std::memory_order_release);
    hud_adjusting.store(ed.on, std::memory_order_release);
}
/// Adjust's lasers on the pieces shown (wrist.pieces): the trigger on one drags it (the stick pushing it away or pulling it
/// closer), on a corner dot resizes it about its middle; the new place saved as each group's rows (degrees off its default
/// spot, cm, percent)
void hud_edit_drag(float dt, const float fov[4]) {
    HudEdit& ed = wrist.edit;
    if (!ed.on || !ctl.attached) return;
    const float fwd[3] = {0, 0, -1};
    for (int h = 0; h < 2; h++) {   // (each laser on each piece's plane, and what it is over)
        const HandState& hs = ctl.now[h];
        ed.aimed[h] = false, ed.hover[h] = -1;
        if (!hs.valid) continue;
        float d[3];
        qrot(hs.aim.orientation, fwd, d);
        float best_along = 1e9f;
        for (int i = 0; i < wrist.n_pieces; i++) {
            const HudPiece& pc = wrist.pieces[i];
            const XrQuaternionf inv = qinv(pc.pose.orientation);
            const float rel[3] = {hs.aim.position.x - pc.pose.position.x, hs.aim.position.y - pc.pose.position.y,
                                  hs.aim.position.z - pc.pose.position.z};
            float o[3], dl[3];
            qrot(inv, rel, o), qrot(inv, d, dl);
            if (!(o[2] > 0) || !(dl[2] < -1e-3f)) continue;   // (behind it, or pointing away)
            const float along = o[2] / -dl[2], x = o[0] + dl[0] * along, y = o[1] + dl[1] * along;
            const float unit = pc.w / wrist_width(pc.st);   // (m a board unit)
            const float dx = pc.w / 2 - kWristDot * unit, dy = pc.h / 2 - kWristDot * unit, r = std::max(.02f, 2.5f * kWristDotR * unit);
            int what = 0;
            if (std::hypot(std::fabs(x) - dx, std::fabs(y) - dy) < r) what = 2;
            else if (std::fabs(x) < pc.w / 2 && std::fabs(y) < pc.h / 2) what = 1;
            if (!what || along >= best_along) continue;
            best_along = along, ed.aimed[h] = true, ed.along[h] = along, ed.hit[h][0] = x, ed.hit[h][1] = y;
            ed.hover[h] = i, ed.hover_what[h] = what;
        }
    }
    for (int h = 0; h < 2; h++) {   // (the triggers: a drag taken, held, let go)
        const float trig = ctl.now[h].trigger;
        const bool press = trig > .75f && !ed.trigger_was[h], release = trig < .4f;
        if (trig > .75f) ed.trigger_was[h] = true;
        else if (release) ed.trigger_was[h] = false;
        if (ed.hand == h && release) ed.hand = -1;
        if (press && ed.hand < 0 && ed.hover[h] >= 0) {
            ed.hand = h, ed.piece = ed.hover[h], ed.what = ed.hover_what[h];
            ed.reach = ed.along[h], ed.grab[0] = ed.hit[h][0], ed.grab[1] = ed.hit[h][1];
            hookshot_vr_rumble(h, .15f, .015f);
        }
    }
    if (ed.hand < 0 || ed.piece < 0 || ed.piece >= wrist.n_pieces) return;
    const HandState& hs = ctl.now[ed.hand];
    const HudPiece& pc = wrist.pieces[ed.piece];
    const HudFields f = hud_fields(pc.group);
    if (!hs.valid) return;
    if (ed.what == 1) {   // (moved: held where the laser took it, the stick pushing it along the laser)
        ed.reach = std::clamp(ed.reach + hs.stick[1] * 1.5f * dt, .3f, 5.0f);
        float d[3], off[3], wo[3];
        qrot(hs.aim.orientation, fwd, d);
        off[0] = ed.grab[0], off[1] = ed.grab[1], off[2] = 0;
        qrot(pc.pose.orientation, off, wo);
        const float c[3] = {hs.aim.position.x + d[0] * ed.reach - wo[0] - ed.frame.position.x,
                            hs.aim.position.y + d[1] * ed.reach - wo[1] - ed.frame.position.y,
                            hs.aim.position.z + d[2] * ed.reach - wo[2] - ed.frame.position.z};
        float local[3], yaw, pitch, dist;
        qrot(qinv(ed.frame.orientation), c, local);
        hud_spot_of(local, &yaw, &pitch, &dist);
        const HudSpot base = hud_group_base(pc.group, fov);
        const int y = (int)std::lround(yaw - base.yaw), p = (int)std::lround(pitch - base.pitch), cm = std::clamp((int)std::lround(dist * 100), 30, 500);
        if (y != *f.yaw || p != *f.pitch || cm != *f.dist) *f.yaw = y, *f.pitch = p, *f.dist = cm, ed.changed = true;
    } else if (ed.what == 2 && ed.aimed[ed.hand] && ed.hover[ed.hand] == ed.piece) {   // (a corner: its size, about its middle)
        const float w = std::max(2 * std::fabs(ed.hit[ed.hand][0]), 2 * std::fabs(ed.hit[ed.hand][1]) * pc.w / std::max(pc.h, 1e-3f));
        const int size = std::clamp((int)std::lround(*f.size * w / std::max(pc.w, 1e-3f) / 5) * 5, 30, 300);
        if (size != *f.size) *f.size = size, ed.changed = true;
    }
}
/// Adjust's lasers (one a hand, to the piece it points at, else 1.5 m), as the VR menu's: how many
int hud_edit_rays(XrCompositionLayerQuad rays[2], const XrPosef& head) {
    if (!wrist.edit.on) return 0;
    int n = 0;
    for (int h = 0; h < 2; h++) {
        if (!ctl.now[h].valid) continue;
        PanelHand p{};
        p.pointing = true;
        p.distance = wrist.edit.aimed[h] ? std::min(wrist.edit.along[h], 8.0f) : 1.5f;
        if (panel_ray(h, p, head, rays[n])) n++;
    }
    return n;
}

/// One piece as a quad layer: composed and uploaded when what it shows or its fade step changed (false: nothing shown)
bool hud_quad_layer(HudQuad& hq, const HudPiece& pc, const WristLink& link, float alpha, XrCompositionLayerQuad& q) {
    const WristState& st = pc.st;
    if (!(alpha > 0) || !wrist_any(st)) { hq.level = -1; return false; }
    if (!wrist_make(hq)) return false;
    const auto now = std::chrono::steady_clock::now();
    const int level = std::clamp((int)std::ceil(alpha * kWristSteps - .01f), 1, kWristSteps);
    // (Link's arrow: its place in pixels and its heading in 5-degree steps; a change redraws it, 25 times a second at most)
    int arrow[4] = {-1, 0, 0, 0};
    if (st.map >= 0 && link.ok) {
        const art::WristMap& m = art::wrist_maps[st.map];
        arrow[0] = st.map;
        arrow[1] = (int)std::lround((link.x - m.x0) / (m.x1 - m.x0) * m.w), arrow[2] = (int)std::lround((link.z - m.z0) / (m.z1 - m.z0) * m.h);
        arrow[3] = (int)std::lround(link.facing * 57.2958f / 5);
    }
    const bool moved = !std::equal(arrow, arrow + 4, hq.arrow) && now - hq.uploaded >= std::chrono::milliseconds(40);
    const int colour_vision_now = menu_colour_vision_mode();
    if (hq.colour_vision != colour_vision_now) hq.composed = false;   // (the Colour vision correction row changed)
    const bool first = &hq == wrist.quad;
    if (!hq.composed || !st.same_look(hq.shown) || level != hq.level || moved) {
        if (headset_gpu_free()) {   // (before the staging memory is written: a pending upload may read it)
            std::lock_guard lk(wrist_draw_mu);
            if (!hq.composed || !st.same_look(hq.shown)) {
                wrist_draw(hq.base.data(), st, nullptr, 1);
                hq.map_at = wrist_map_at;
                colour_vision_pixels(hq.base.data(), hq.base.size() / 4);
                hq.colour_vision = colour_vision_now;
                hq.shown = st, hq.composed = true, hq.height = wrist_height(st), hq.width = wrist_width(st);
            }
            const float a = (float)level / kWristSteps;
            for (size_t i = 0; i < hq.base.size(); i++) hq.pixels[i] = (uint8_t)(hq.base[i] * a + .5f);
            wrist_px = hq.pixels, wrist_map_at = hq.map_at;   // (the arrow over the panel as composed)
            wrist_map_rgba = st.map >= 0 && wrist_map_load(st.map) ? wrist.map.data() : nullptr;
            wrist_arrow(wrist_map_rgba ? st.map : -1, link, a);
            if (first)
                wrist_mirror.put(hq.pixels, kWristW, (uint32_t)std::clamp((int)std::ceil(hq.height * kWristS), 1, kWristH));   // VR HOOK (vr/headset/pc_mirror.inc)
            if (!wrist_upload(hq)) { hq.level = -1; return false; }
            hq.level = level, hq.uploaded = now;
            std::copy(arrow, arrow + 4, hq.arrow);
        } else if (hq.level < 0 || !st.same_look(hq.shown)) return false;   // (else the last step uploaded, a frame more)
    }
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q.space = s.local;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = hq.eye.chain;
    const int wpx = std::clamp((int)std::ceil(hq.width * kWristS), 1, kWristW), hpx = std::clamp((int)std::ceil(hq.height * kWristS), 1, kWristH);
    q.subImage.imageRect.extent = {wpx, hpx};
    q.pose = pc.pose;
    q.size = {pc.w, pc.h};
    if (first) wrist_mirror.shown();   // VR HOOK (vr/headset/pc_mirror.inc)
    return true;
}

/// The VR HUD's quad layers this frame (out: up to two; Split's groups): how many
int hud_layers(XrCompositionLayerQuad out[2], const XrPosef& head) {
    static const bool test = [] {
        const char* e = vr_research_getenv("RX_VR_WRIST_TEST");
        const bool on = e && atoi(e) == 1;
        if (on) logf("vr: RX_VR_WRIST_TEST=1 (test): the HUD shown all the time, in front of the head");
        return on;
    }();
    const auto now = std::chrono::steady_clock::now();
    const float dt = wrist.last.time_since_epoch().count() ? std::clamp(std::chrono::duration<float>(now - wrist.last).count(), 0.0f, .1f) : 0;
    wrist.last = now;
    WristState st;
    WristLink link;
    {
        std::lock_guard lk(wrist_mu);
        st = wrist_in, link = wrist_link_in;
        if (now - wrist_at > std::chrono::milliseconds(300)) st.shown = 0, st.block = 0;   // (the game side gone quiet)
    }
    const bool hud = opts.vr_wrist_hud != 0;
    bool map = opts.vr_hud_map != 0;
    hud_edit_mode(head, hud);
    const bool editing = wrist.edit.on;
    if ((test || editing) && !st.shown) {   // (sample values: the board's)
        st.shown = 1, st.life = 14, st.max_life = 24, st.mp = 30, st.mp_max = 48, st.rupees = 87, st.wallet = 200;
        st.keys = 1, st.dungeon = kWristMap | (8 | kWristBossKey | kWristMap | kWristCompass) << 4;
    }
    const bool menus = s.menu_visible.load() || panel.open.load() || flat_screen.shown;
    HudRule rule;
    rule.hud = hud, rule.map = map, rule.always = test || opts.vr_hud_always, rule.on_change = std::clamp(opts.vr_hud_on_value_change, 0, 2);
    rule.sword = opts.vr_hud_sword, rule.gear = opts.vr_hud_gear, rule.gear_out = st.gear;
    rule.hidden = !editing && (!st.shown || (st.block & kWristHide) || menus);
    {   // (the left X, first person, nothing else in front: a tap turns the map on or off and shows the HUD a moment)
        const uint32_t b = ctl.attached && ctl.now[0].valid ? ctl.now[0].buttons : 0;
        const bool free = opts.vr_mode == 1 && hud && !rule.hidden && !editing;
        if (hud_tap(wrist.tap, free && (b & HOOKSHOT_VR_BTN_LOWER), (b & HOOKSHOT_VR_BTN_MENU) != 0, dt)) {
            const bool on_screen = hud_card_shown(wrist.fade);
            if (on_screen) {
                map = rule.map = !map, opts.vr_hud_map = map ? 1 : 0;
                wrist_options_dirty.store(true, std::memory_order_release);
            }
            wrist.peek = kHudPeekSecs;
            logf("vr: HUD: X: %s", !on_screen ? "the HUD up" : map ? "the map on (Full)" : "the map off (Simple)");
        }
    }
    if (hud_arrival(wrist.arrival, st, rule.hidden, dt)) wrist.peek = std::max(wrist.peek, kHudLoadSecs);
    if (rule.hidden) wrist.peek = 0;
    wrist.peek = std::max(0.0f, wrist.peek - dt);
    const int kinds = hud_change(wrist.change, st, dt, rule.on_change == 1 ? kHudBadgeSecs : kHudChangeSecs);   // (Tooltip: the badge's)
    wrist.change_for = kinds ? wrist.change_for + dt : 0;
    const int want = editing ? (map ? kHudFull : kHudSimple) : hud_show(rule, kinds != 0, wrist.peek > 0);
    const bool appearing = !(wrist.fade.alpha > 0);
    float alpha = editing ? 1 : wrist_fade(wrist.fade, want, dt);
    const int what = editing ? want : wrist.fade.what;
    {   // (the log, bounded: each change of what shows and why)
        static int was = kHudNone, told = 0;
        if (want != was && told < 300) {
            told++;
            logf("vr: HUD: %s (%s%s%s%s%s)", want == kHudFull ? "Full" : want == kHudSimple ? "Simple" : want == kHudBadge ? "a badge" : "nothing",
                 rule.always ? "always" : "", kinds ? ", a change" : "", wrist.peek > 0 ? ", a tap or an arrival" : "",
                 rule.gear_out & 1 ? ", the sword out" : rule.gear_out & 2 ? ", gear out" : "", rule.hidden ? ", hidden" : "");
        }
        was = want;
    }
    // (the pieces: what each shows and where)
    float fov[4];
    hud_fov(fov);
    const XrPosef frame = editing ? wrist.edit.frame : hud_follow(head, dt, appearing);
    st.mode = what == kHudFull ? 2 : 1, st.adjust = editing;
    if (what == kHudBadge) {
        st.badge = wrist.change.kinds ? wrist.change.kinds : wrist.pieces[0].st.badge;   // (fading out: as it was)
        st.rupee_delta = wrist.change.rupee_delta, st.key_delta = wrist.change.key_delta, st.rupee_last = wrist.change.rupee_last;
        if (wrist.change.kinds & kHudLife) st.life = hud_fill(wrist.change.life_from, st.life, wrist.change_for);
    }
    // (the map's button, where the tap works (first person), the controller has one and there is a map here to show (the game's
    // own map picture for this place: wrist_map_pick as Full would): at the bottom right of the card, under the map when it
    // shows; in Split always the Simple card's; never on a badge)
    char hint[sizeof st.hint] = "";
    WristState full_here = st;
    full_here.mode = 2, full_here.part = 0;
    if (opts.vr_mode == 1 && what != kHudBadge && wrist_map_pick(full_here, link) >= 0) {
        std::lock_guard lk(s.pose_mu);
        std::snprintf(hint, sizeof hint, "%s", ctl.lower_name.c_str());
        if (std::strlen(hint) == 1) hint[0] = (char)std::toupper((unsigned char)hint[0]);
    }
    wrist.n_pieces = 0;
    auto add = [&](int part, int group) {
        HudPiece& pc = wrist.pieces[wrist.n_pieces];
        pc.st = st, pc.st.part = part, pc.group = group;
        pc.st.map = what == kHudFull && part != 1 ? wrist_map_pick(pc.st, link) : -1;
        if (part != 2) std::memcpy(pc.st.hint, hint, sizeof hint);
        if (!wrist_any(pc.st)) return;
        const HudSpot spot = hud_group_spot(group, fov);
        pc.w = spot.width * wrist_width(pc.st) / 400, pc.h = spot.width * wrist_height(pc.st) / 400;   // (a board unit as wide on each)
        pc.pose = hud_spot_pose(frame, spot);
        wrist.n_pieces++;
    };
    if (what != kHudNone && st.shown) {
        const bool split = opts.vr_hud_layout == kHudSplit;
        if (what == kHudBadge) add(0, split ? 1 : 0);
        else if (!split) add(0, 0);
        else {
            add(1, 1);
            if (what == kHudFull) add(2, 2);
        }
    }
    hud_edit_drag(dt, fov);
    if (test) alpha = hud ? 1 : 0;
    int n = 0;
    for (int i = 0; i < 2; i++)
        if (i < wrist.n_pieces && hud_quad_layer(wrist.quad[i], wrist.pieces[i], link, alpha, out[n])) n++;
        else if (i >= wrist.n_pieces) wrist.quad[i].level = -1;
    return n;
}
/// (RX_VR_WRIST_SHOT=<folder>, a test: also without a headset) every 2 s on the game side's call, the panel as it would show
/// now, Full's minimap and arrow among it, written as <folder>/wrist.pam (RGBA, premultiplied): its picture, headless
void wrist_shot() {
    static const char* dir = vr_research_getenv("RX_VR_WRIST_SHOT");
    static std::chrono::steady_clock::time_point at{};
    static int told = 0;
    if (!dir || !*dir) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - at < std::chrono::seconds(2)) return;
    at = now;
    WristState st;
    WristLink l;
    {
        std::lock_guard lk(wrist_mu);
        st = wrist_in, l = wrist_link_in;
    }
    if (!st.shown) return;
    st.mode = opts.vr_hud_map ? 2 : 1;
    st.map = wrist_map_pick(st, l);
    std::vector<uint8_t> px((size_t)kWristW * kWristH * 4);
    {
        std::lock_guard lk(wrist_draw_mu);
        wrist_leather_make();
        wrist_draw(px.data(), st, &l, 1);
    }
    const int h = std::clamp((int)std::ceil(wrist_height(st) * kWristS), 1, kWristH);
    const std::string path = std::string(dir) + "/wrist.pam";
    if (FILE* f = fopen((path + ".new").c_str(), "wb")) {
        fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", kWristW, h);
        fwrite(px.data(), 1, (size_t)kWristW * h * 4, f);
        fclose(f);
        std::rename((path + ".new").c_str(), path.c_str());
    }
    if (told < 40) {
        told++;
        const art::WristMap* m = st.map >= 0 ? &art::wrist_maps[st.map] : nullptr;
        logf("vr: wrist shot: mode %d, banc %#x, Link %s %.1f %.1f %.1f facing %.0f deg, minimap %d%s (%d maps in this build)",
             st.mode, st.banc, l.ok ? "at" : "not known,", l.x, l.y, l.z, l.facing * 57.2958f, st.map,
             m ? (m->flag ? " (a later picture)" : "") : " (none: the Simple panel)", art::wrist_map_count);
    }
}

