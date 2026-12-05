// (OoT VR, true stereo) Whether 16 floats (rows as stored) are a view-projection, or a projection alone, made with the scene's
// projection: told by its own shape, so no camera seen at another time is compared (the head always moves in the headset). With
// P's first row (P00, 0, P02, 0), second (0, P11, P12, 0), third (0, 0, A, B), fourth (0, 0, -1, 0) and a view of three unit axes:
// the w row's first three are unit, the third row's are along it, and what is left of the first two rows beside it is P00 and P11
// times two axes at right angles. Header only, so the tester can build it alone (vr/tools/test.py stereo_mesh_placed).
#pragma once
#include <algorithm>
#include <cmath>

namespace mkwvk::vr {

inline bool scene_view_projection(const float m[16], float p00) {
    double w[3] = {m[12], m[13], m[14]}, beside[3][3], length[3];
    const double unit = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
    if (!(std::fabs(unit - 1.0) < 2e-3)) return false;   // (an orthographic one's is zero)
    for (int r = 0; r < 3; r++) {
        const double along = (m[r * 4] * w[0] + m[r * 4 + 1] * w[1] + m[r * 4 + 2] * w[2]) / unit;
        for (int k = 0; k < 3; k++) beside[r][k] = m[r * 4 + k] - along * w[k];
        length[r] = std::sqrt(beside[r][0] * beside[r][0] + beside[r][1] * beside[r][1] + beside[r][2] * beside[r][2]);
        if (r == 2 && !(length[r] <= 2e-3 * std::max(1.0, std::fabs(along)))) return false;
    }
    if (!(std::fabs(length[0] - p00) < 0.0015) || !(length[1] > 0.05 && length[1] < 20.0)) return false;
    const double dot = beside[0][0] * beside[1][0] + beside[0][1] * beside[1][1] + beside[0][2] * beside[1][2];
    return std::fabs(dot) <= 3e-3 * length[0] * length[1];
}

// (the log's, STE-36 at a 16:9 picture) The P00 of a view-projection of that shape made with any projection: row 0's length beside
// the w row, the same test at it; -1 when the 16 floats are none
inline double view_projection_p00(const float m[16]) {
    const double w[3] = {m[12], m[13], m[14]}, unit = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
    if (!(std::fabs(unit - 1.0) < 2e-3)) return -1;
    const double along = (m[0] * w[0] + m[1] * w[1] + m[2] * w[2]) / unit;
    double l = 0;
    for (int k = 0; k < 3; k++) l += (m[k] - along * w[k]) * (m[k] - along * w[k]);
    l = std::sqrt(l);
    return scene_view_projection(m, (float)l) ? l : -1;
}

}  // namespace mkwvk::vr
