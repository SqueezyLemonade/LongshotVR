// The game picture's size for the headset (the Output resolution, longshot_options.ini's output_res=), set by the launcher
// when Play starts the game in VR and the player has chosen none (the release sweep of 4 Dec, §1: with none chosen the game
// takes 2560 x 1440 or the monitor's size and shape, which the headset shows stretched with about half the pixels it wants).
// From the runtime's own numbers only: its recommended eye size (xrEnumerateViewConfigurationViews), never a headset's name.
// Header only, no other dependency: vr/tools/test.py check_launcher_picture_size compiles it.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

namespace pic {

// Each eye of the head view shows this share of the picture's width and height (measured on a Quest 3 through WiVRn, 4 Dec:
// a 2318 x 1931 cut of 2880 x 2304; the game's cameras take the headset's ratio whatever the picture's shape). So the picture
// that gives an eye its recommended pixels is the eye's size over these shares. (v1.1.0: the game refines the shape once a
// session's FOV is known)
constexpr double kEyeShareW = 0.805, kEyeShareH = 0.838;

// The game's own rule for an output size (host/hos_wide_size.h hos_output_size_valid): 640 x 360 at least, 5120 x 2880's
// pixels at most, from 5:4 to 48:9
inline bool valid(uint32_t w, uint32_t h) {
    return w >= 640 && h >= 360 && (uint64_t)w * h <= 5120ULL * 2880 && (uint64_t)w * 4 >= (uint64_t)h * 5 &&
           (uint64_t)w * 9 <= (uint64_t)h * 48;
}

// The picture for an eye's recommended size: its pixels kept, its shape held to the game's 5:4 to 48:9 (a headset's taller
// picture becomes 5:4 with the same pixels), at most 5120 x 2880's pixels, both sides a multiple of 8. False: no size (an eye
// of 0, or nothing valid)
inline bool for_eye(uint32_t eye_w, uint32_t eye_h, uint32_t *w, uint32_t *h) {
    if (!eye_w || !eye_h) return false;
    const double pw = eye_w / kEyeShareW, ph = eye_h / kEyeShareH;
    double ratio = pw / ph, pixels = pw * ph;
    if (ratio < 1.25) ratio = 1.25;
    if (ratio > 48.0 / 9.0) ratio = 48.0 / 9.0;
    if (pixels > 5120.0 * 2880.0) pixels = 5120.0 * 2880.0;
    const double hh = std::sqrt(pixels / ratio);
    uint32_t oh = (uint32_t)hh & ~7u, ow = (uint32_t)(hh * ratio) & ~7u;
    if (oh < 360) oh = 360;
    if (ow < 640) ow = 640;
    while ((uint64_t)ow * 4 < (uint64_t)oh * 5) ow += 8;   // (the multiples of 8 kept at 5:4 or wider)
    while ((uint64_t)ow * oh > 5120ULL * 2880) oh -= 8;
    if (!valid(ow, oh)) return false;
    *w = ow, *h = oh;
    return true;
}

inline std::string text(uint32_t w, uint32_t h) { return std::to_string(w) + "x" + std::to_string(h); }

// What to do with output_res= at Play: the options file's value now (empty: none), the launcher's marker (the value it wrote
// last: empty, none), the build's (the value the build's own run left for the game to carry over, system.h build_output_res:
// empty, none) and the headset's size. Written only where the player has chosen none: no value, the launcher's own (the
// marker's: a later headset gets its own) or the build's. A value the player set (anything else) is never touched.
struct Decision {
    bool write = false;
    std::string value, why;
};
inline Decision decide(const std::string &now, const std::string &marker, const std::string &build, const std::string &headset) {
    Decision d;
    if (headset.empty()) return d.why = "no headset size", d;
    if (!now.empty() && now != marker && now != build) return d.value = now, d.why = "kept: chosen by the player", d;
    if (now == headset) return d.value = now, d.why = "kept: already the headset's", d;
    d.write = true, d.value = headset;
    d.why = now.empty() ? "written: none was chosen" : now == marker ? "written: the launcher's earlier size" : "written: the build's default";
    return d;
}

}  // namespace pic
