// Hookshot VR: the Colour vision correction row on the pixels of the layers that are not in the game's picture (the radial menu,
// the wrist HUD; the VR menu is Dear ImGui's, corrected as the Insert menu's: vr/menu/vr_menu.inc). The picture: picture.inc.
//
// Included by vr/headset/vk_vr.cpp before radial_draw.inc; not a separate compilation unit.

/// n premultiplied RGBA pixels corrected in place. Nothing when the row is off. One kept table a thread: a panel's colours repeat
void colour_vision_pixels(uint8_t* px, size_t n) {
    const int mode = menu_colour_vision_mode();
    if (!colour_vision::enabled(mode)) return;
    struct Entry { uint32_t from = 0, to = 0; };   // (0: black, which stays black)
    thread_local std::vector<Entry> table;
    thread_local int made_for = 0;
    if (made_for != mode) table.assign(1 << 13, Entry{}), made_for = mode;
    for (size_t i = 0; i < n; i++, px += 4) {
        const uint32_t a = px[3];
        if (!a || (px[0] == px[1] && px[1] == px[2])) continue;   // (greys stay as they are)
        uint32_t c = 0;   // (the colour without its alpha)
        for (int k = 0; k < 3; k++) c |= std::min(255u, (px[k] * 255u + a / 2) / a) << 8 * k;
        Entry& e = table[(c * 0x9E3779B1u) >> 19];
        if (e.from != c) {
            const auto rgb = colour_vision::correct_srgb({(c & 255) / 255.0f, (c >> 8 & 255) / 255.0f, (c >> 16) / 255.0f}, mode);
            e = {c, 0};
            for (int k = 0; k < 3; k++) e.to |= (uint32_t)(rgb[k] * 255.0f + 0.5f) << 8 * k;
        }
        for (int k = 0; k < 3; k++) px[k] = (uint8_t)(((e.to >> 8 * k & 255) * a + 127) / 255);
    }
}
