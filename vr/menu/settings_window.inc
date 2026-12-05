// LongshotVR: Longshot's own menu (the Insert menu: its Graphics, Audio, Gameplay... tabs) in the headset as a window in the
// room. vk_menu.cpp draws it as it always does (its one Dear ImGui frame, to the PC's window and to a private image:
// vk_replay.cpp menu_target / menu_ready); here the menu's column of that image (the 16:9 middle draw_menu lays its pages
// in) is shown on a quad fixed in the room, and the controllers' lasers point at it: vr/menu/settings_pointer.inc makes them
// the menu's own mouse (vk_menu.cpp reads it as host->pointer's). Opened from the VR menu's Game settings button
// (vr/menu/vr_menu.inc vrm_open), or the PC's keys as ever.
//
// Its frame: a copper dot past each corner, a bar under it and Back left of the bar. Back (the trigger on it), or holding the
// VR menu's button (Y, the left Menu button, F2: vr_menu_api.inc panel_toggle), closes it as F1 does and opens the VR menu
// again where it was (vr/menu/vr_menu.inc vrm_key: once Longshot's menu has closed, after its restart question if it asks
// one). B goes back inside Longshot's menu as ever. The trigger on the bar moves it (held where the laser took it,
// the stick pushing it away or pulling it closer: the Window view's Move mode, window_view.inc), on a corner dot sizes it
// about its middle (its shape stays the picture's). It faces you, upright. Where it goes is saved as its size, its distance
// ahead and its height against your eyes (settings_window_width, _distance, _height): opened again, in front of you there.
// The trigger on the picture is the mouse's left button (settings_pointer.inc), and while a hand's laser is on the window its
// trigger is not the game pad's (the menu's tab keys); the sticks and buttons stay the menu's as before.
//
// Included by vr/headset/vk_vr.cpp after window_view.inc (it uses its handles' way and the VR menu's ray and dot:
// vr_menu_layer.inc panel_ray, panel_make_dot). Not compiled on its own.

constexpr float kSetMargin = .04f;       // (the frame's sides past the picture, as parts of its width)
constexpr float kSetTop = .04f, kSetBottom = .1f;   // (above and below it)
constexpr float kSetDot = .02f;          // (a corner dot's middle past the picture's corner, each way, and its radius drawn)
constexpr float kSetDotHit = .035f;      // (a laser this near a corner dot's middle takes it)
constexpr float kSetBarY = .06f, kSetBarW = .25f, kSetBarH = .02f;   // (the bar: its middle under the picture, its size)
constexpr float kSetBackW = .16f, kSetBackH = .05f, kSetBackIn = .06f;   // (Back: its size, its left edge this far in from
                                                                           // the picture's (clear of the corner dot), on the bar's line)
constexpr float kSetMinW = .5f, kSetMaxW = 3.0f;   // (m)
constexpr int kSetFramePx = 1280;        // (the frame's picture, as wide: Back's word sharp)

struct SettingsWindow {
    bool shown = false, placed = false;
    XrPosef pose{};              // the picture's middle and turn in the room (s.local)
    float w = 1.4f, h = .7875f;  // its size (m): h from the picture's shape
    int hand = -1, what = 0;     // the hand dragging, and what: 1 the window (the bar), 2 its size (a corner dot)
    float reach = 0, grab[2]{};  // (moving: how far along the laser it is held, and where on it the laser took it)
    int hover[2]{-1, -1};        // each hand's: -1 nothing, 0-3 a corner dot, 4 the bar, 5 the picture, 6 Back
    float hit[2][2]{}, along[2]{};
    bool aimed[2]{};
    bool trigger_was[2]{true, true};
    bool picture_press[2]{};     // (a press that began on the picture: the menu's, until let go)
    bool changed = false;
    std::atomic<bool> options_changed{false};
    std::atomic<bool> back_asked{false};   // (Back, or the VR menu's button held: vr_menu_api.inc settings_back_take)
    std::chrono::steady_clock::time_point last{};
    Eye frame;
    bool frame_made = false, frame_failed = false;
    // (pose_mu: the menu's thread reads them, settings_hands; host_api.inc's hands, settings_mask)
    SettingsHand hands[2];
    bool owns[2]{};              // (that hand's trigger is the window's, not the game pad's)
} settings;

/// The picture's place on the frame's own axes (x right, y up, m from the picture's middle) of a point the laser met
bool settings_local(const XrPosef& pose, const XrVector3f& p, const float d[3], float out[2], float* along) {
    float o[3], dl[3];
    const float rel[3] = {p.x - pose.position.x, p.y - pose.position.y, p.z - pose.position.z};
    qrot(qinv(pose.orientation), rel, o);
    qrot(qinv(pose.orientation), d, dl);
    if (!(o[2] > 0) || !(dl[2] < -1e-3f)) return false;   // (behind it, or pointing away)
    const float t = o[2] / -dl[2];
    if (!(t < 8)) return false;
    out[0] = o[0] + dl[0] * t, out[1] = o[1] + dl[1] * t, *along = t;
    return true;
}
/// Corner dot i's middle (0 top left, 1 top right, 2 bottom right, 3 bottom left), the frame's axes
void settings_corner(int i, float w, float h, float out[2]) {
    const float sx = i == 1 || i == 2 ? 1 : -1, sy = i < 2 ? 1 : -1;
    out[0] = sx * (w * .5f + kSetDot * w), out[1] = sy * (h * .5f + kSetDot * w);
}
/// Back's middle (the frame's axes)
void settings_back_at(float w, float h, float out[2]) { out[0] = (-.5f + kSetBackIn + kSetBackW * .5f) * w, out[1] = -(h * .5f + kSetBarY * w); }
/// What a point of the frame's plane is over: 0-3 a corner dot, 4 the bar, 5 the picture, 6 Back, -1 none
int settings_part(float x, float y, float w, float h) {
    for (int i = 0; i < 4; i++) {
        float c[2];
        settings_corner(i, w, h, c);
        if (std::hypot(x - c[0], y - c[1]) < std::max(kSetDotHit * w, .03f)) return i;
    }
    const float by = -(h * .5f + kSetBarY * w);
    if (std::fabs(x) < (kSetBarW * .5f + .02f) * w && std::fabs(y - by) < std::max((kSetBarH * .5f + .02f) * w, .02f)) return 4;
    if (std::fabs(x) <= w * .5f && std::fabs(y) <= h * .5f) return 5;
    float b[2];
    settings_back_at(w, h, b);
    if (std::fabs(x - b[0]) < (kSetBackW * .5f + .01f) * w && std::fabs(y - b[1]) < std::max((kSetBackH * .5f + .01f) * w, .025f)) return 6;
    return -1;
}
/// Its place from the saved rows, ahead of the head along its heading, facing it
void settings_place(const XrPosef& head) {
    const float yaw = window_yaw(head.orientation);
    const float dist = std::clamp(opts.vr_settings_distance, 40, 300) * .01f;
    settings.w = std::clamp(opts.vr_settings_width, 50, 300) * .01f;
    settings.pose.position = {head.position.x - std::sin(yaw) * dist, head.position.y + std::clamp(opts.vr_settings_height, -100, 100) * .01f,
                              head.position.z - std::cos(yaw) * dist};
    settings.pose.orientation = radial_facing(settings.pose.position, {head.position.x, settings.pose.position.y, head.position.z});
    settings.placed = true;
    logf("vr: game settings: the window %.2f m wide, %.2f m ahead, %+.2f m from the eyes", settings.w, dist,
         std::clamp(opts.vr_settings_height, -100, 100) * .01f);
}
/// Its place now as the saved rows say it (a drag ended): its size, how far ahead of the head and how high against the eyes
void settings_note_place(const XrPosef& head) {
    const float dx = settings.pose.position.x - head.position.x, dz = settings.pose.position.z - head.position.z;
    auto cm5 = [](float m) { return (int)std::lround(m * 20) * 5; };   // (to 5 cm, as the rows step)
    const int w = cm5(settings.w), d = cm5(std::hypot(dx, dz)), y = cm5(settings.pose.position.y - head.position.y);
    opts.vr_settings_width = std::clamp(w, 50, 300), opts.vr_settings_distance = std::clamp(d, 40, 300);
    opts.vr_settings_height = std::clamp(y, -100, 100);
    settings.options_changed.store(true, std::memory_order_release);
}

/// Once a headset frame, before its layers: shown (Longshot's menu has a picture for the headset) or not; placed as it opens;
/// each laser on its frame; a drag taken, held, let go; the hands on the picture for the menu's thread
void settings_window_frame(const XrPosef& head, bool shown) {
    const auto now = std::chrono::steady_clock::now();
    const float dt = settings.last.time_since_epoch().count() ? std::clamp(std::chrono::duration<float>(now - settings.last).count(), 0.0f, .1f) : 0;
    settings.last = now;
    if (shown != settings.shown) {
        settings.shown = shown, settings.hand = -1;
        settings.trigger_was[0] = settings.trigger_was[1] = true;   // (a trigger held as it opens is not a press)
        if (!shown && settings.changed) settings.changed = false, settings_note_place(head);
        if (!shown) settings.placed = false;   // (opened again: in front of you, where the rows say)
        logf("vr: [%.1f s] game settings window %s", run_s(), shown ? "shown" : "closed");
    }
    if (shown && !settings.placed) settings_place(head);
    for (int h = 0; h < 2; h++) settings.aimed[h] = false, settings.hover[h] = -1;
    if (shown && ctl.attached)
        for (int h = 0; h < 2; h++) {   // (each laser on the frame's plane, and what it is over)
            const HandState& hs = ctl.now[h];
            if (!hs.valid) continue;
            const float fwd[3] = {0, 0, -1};
            float d[3];
            qrot(hs.aim.orientation, fwd, d);
            if (!settings_local(settings.pose, hs.aim.position, d, settings.hit[h], &settings.along[h])) continue;
            settings.aimed[h] = true;
            settings.hover[h] = settings_part(settings.hit[h][0], settings.hit[h][1], settings.w, settings.h);
        }
    SettingsHand out[2];
    for (int h = 0; h < 2; h++) {   // (the triggers: a drag or a press of the picture taken, held, let go)
        const float trig = shown && ctl.attached && ctl.now[h].valid ? ctl.now[h].trigger : 0;
        const bool press = trig > .75f && !settings.trigger_was[h], release = trig < .4f;
        if (trig > .75f) settings.trigger_was[h] = true;
        else if (release) settings.trigger_was[h] = false;
        if (settings.hand == h && release) {
            settings.hand = -1;
            if (settings.changed) settings.changed = false, settings_note_place(head);
        }
        if (release) settings.picture_press[h] = false;
        if (press && settings.hand < 0 && settings.hover[h] >= 0 && settings.hover[h] < 5) {
            settings.hand = h, settings.what = settings.hover[h] == 4 ? 1 : 2;
            settings.reach = settings.along[h], settings.grab[0] = settings.hit[h][0], settings.grab[1] = settings.hit[h][1];
            hookshot_vr_rumble(h, .15f, .015f);
        } else if (press && settings.hover[h] == 5) settings.picture_press[h] = true;
        else if (press && settings.hover[h] == 6) {   // (Back: Longshot's menu closes, the VR menu opens again)
            settings.back_asked.store(true, std::memory_order_release);
            hookshot_vr_rumble(h, .12f, .012f);
            logf("vr: game settings: Back");
        }
        SettingsHand& o = out[h];
        o.pointing = settings.hover[h] == 5 && settings.hand != h;
        o.u = settings.hit[h][0] / settings.w + .5f, o.v = .5f - settings.hit[h][1] / settings.h;
        o.down = settings.picture_press[h];
    }
    if (settings.hand >= 0 && ctl.now[settings.hand].valid) {
        const int h = settings.hand;
        const HandState& hs = ctl.now[h];
        if (settings.what == 1) {   // (the window: held where the laser took it, the stick pushing it along the laser)
            settings.reach = std::clamp(settings.reach + hs.stick[1] * 1.5f * dt, .3f, 6.0f);
            const float fwd[3] = {0, 0, -1};
            float d[3], wo[3];
            qrot(hs.aim.orientation, fwd, d);
            const float off[3] = {settings.grab[0], settings.grab[1], 0};
            qrot(settings.pose.orientation, off, wo);
            const XrVector3f c{hs.aim.position.x + d[0] * settings.reach - wo[0], hs.aim.position.y + d[1] * settings.reach - wo[1],
                               hs.aim.position.z + d[2] * settings.reach - wo[2]};
            settings.pose.position = c;
            settings.pose.orientation = radial_facing(c, {head.position.x, c.y, head.position.z});
            settings.changed = true;
        } else if (settings.aimed[h]) {   // (a corner dot: the size about the middle, the picture's shape kept)
            const float ax = std::fabs(settings.hit[h][0]), ay = std::fabs(settings.hit[h][1]), shape = settings.h / settings.w;
            const float w = std::clamp(std::max(ax / (.5f + kSetDot), ay / (.5f * shape + kSetDot)), kSetMinW, kSetMaxW);
            if (std::fabs(w - settings.w) > 1e-3f) settings.w = w, settings.h = w * shape, settings.changed = true;
        }
    }
    std::lock_guard lk(s.pose_mu);
    for (int h = 0; h < 2; h++) {
        SettingsHand& o = settings.hands[h];
        if (out[h].down && !o.down) o.presses++, o.press_u = out[h].u, o.press_v = out[h].v;
        if (!out[h].down && o.down) o.releases++;
        o.pointing = out[h].pointing, o.u = out[h].u, o.v = out[h].v, o.down = out[h].down;
        // (the trigger the window's: on its frame, or pressed there and not let go yet, closed meanwhile too: Back's press
        // never reaches the game as it closes)
        const bool held = ctl.attached && ctl.now[h].valid && ctl.now[h].trigger > .3f;
        settings.owns[h] = shown ? settings.hover[h] >= 0 || settings.hand == h || settings.picture_press[h] : settings.owns[h] && held;
    }
}

/// The hands on the picture, for the menu's thread (vk_vr.h settings_hands, settings_pointer.inc): false while it is not shown
bool settings_hands_now(SettingsHand out[2]) {
    std::lock_guard lk(s.pose_mu);
    out[0] = settings.hands[0], out[1] = settings.hands[1];
    return settings.shown;
}
/// Whether a drag changed its saved place since last asked (vk_vr.h window_options_changed: the menu's thread saves)
bool settings_take_changed() { return settings.options_changed.exchange(false, std::memory_order_acq_rel); }

/// (host_api.inc's hands through vr_menu_api.inc settings_mask, pose_mu held) a trigger the window has is not the game pad's
/// (the menu's tab keys); nor is the stick of the hand moving it (it pushes the window)
void settings_mask_now(int h, float& trigger, float* stick) {
    if (!settings.owns[h]) return;
    trigger = 0;
    if (stick && settings.hand == h) stick[0] = stick[1] = 0;
}

/// The frame's picture, made once: a copper dot past each corner, the bar under it and Back, premultiplied, on nothing
bool settings_make_frame() {
    if (settings.frame_made || settings.frame_failed) return settings.frame_made;
    if (!headset_gpu_free()) return false;   // (not a failure: tried again once the headset's last submit is done)
    settings.frame_failed = true;
    const float fw = 1 + 2 * kSetMargin, fh = 9.0f / 16 + kSetTop + kSetBottom;   // (as parts of the picture's width, at 16:9)
    const int W = kSetFramePx, H = (int)std::lround(kSetFramePx * fh / fw);
    std::vector<uint8_t> px((size_t)W * H * 4, 0);
    const float unit = W / fw;   // (pixels a picture's width)
    const float ox = kSetMargin * unit, oy = kSetTop * unit, pw = unit, ph = unit * 9 / 16;   // (the picture's top left and size)
    auto put = [&](int x, int y, float a, float core) {
        if (x < 0 || y < 0 || x >= W || y >= H || a <= 0) return;
        uint8_t* o = px.data() + ((size_t)y * W + x) * 4;
        const float r = core + (1 - core) * .95f, g = core + (1 - core) * .74f, b = core + (1 - core) * .55f;   // (#F2BC8C)
        if (a * 255 <= o[3]) return;
        o[0] = (uint8_t)std::lround(r * a * 255), o[1] = (uint8_t)std::lround(g * a * 255), o[2] = (uint8_t)std::lround(b * a * 255);
        o[3] = (uint8_t)std::lround(a * 255);
    };
    for (int i = 0; i < 4; i++) {   // (the corner dots: a light core in a copper ring)
        const float cx = ox + (i == 1 || i == 2 ? pw + kSetDot * unit : -kSetDot * unit), cy = oy + (i < 2 ? -kSetDot * unit : ph + kSetDot * unit);
        const float r = kSetDot * unit;
        for (int y = (int)(cy - r - 2); y <= (int)(cy + r + 2); y++)
            for (int x = (int)(cx - r - 2); x <= (int)(cx + r + 2); x++) {
                const float d = std::hypot(x + .5f - cx, y + .5f - cy) / r;
                put(x, y, std::clamp((1.05f - d) * 8, 0.0f, 1.0f) * .9f, std::clamp((.45f - d) * 6, 0.0f, 1.0f));
            }
    }
    {   // (the bar: a rounded copper bar)
        const float cx = ox + pw * .5f, cy = oy + ph + kSetBarY * unit, hw = kSetBarW * unit * .5f, hh = kSetBarH * unit * .5f;
        for (int y = (int)(cy - hh - 2); y <= (int)(cy + hh + 2); y++)
            for (int x = (int)(cx - hw - 2); x <= (int)(cx + hw + 2); x++) {
                const float dx = std::max(0.0f, std::fabs(x + .5f - cx) - (hw - hh)), d = std::hypot(dx, y + .5f - cy) / hh;
                put(x, y, std::clamp((1.05f - d) * 8, 0.0f, 1.0f) * .85f, 0);
            }
    }
    {   // (Back: a dark button in a copper rim, its word in the VR menu's font, left of the bar)
        const float x0 = ox + kSetBackIn * unit, x1 = x0 + kSetBackW * unit, cy = oy + ph + kSetBarY * unit, hh = kSetBackH * unit * .5f, r = hh * .6f;
        for (int y = (int)(cy - hh - 2); y <= (int)(cy + hh + 2); y++)
            for (int x = (int)(x0 - 2); x <= (int)(x1 + 2); x++) {
                const float qx = std::max(0.0f, std::fabs(x + .5f - (x0 + x1) * .5f) - ((x1 - x0) * .5f - r));
                const float qy = std::max(0.0f, std::fabs(y + .5f - cy) - (hh - r));
                const float d = std::hypot(qx, qy) - r;   // (outside the rounded rectangle: > 0)
                if (d > 1.5f || x < 0 || y < 0 || x >= W || y >= H) continue;
                const float a = std::clamp(.5f - d, 0.0f, 1.0f), rim = std::clamp(1.5f - std::fabs(d + 2.0f), 0.0f, 1.0f);
                uint8_t* o = px.data() + ((size_t)y * W + x) * 4;
                const float fill = .82f * a, k = rim * .95f;   // (premultiplied: a dark brown, the copper rim #F2BC8C over it)
                const float c[4] = {.07f * fill * (1 - k) + .95f * k, .05f * fill * (1 - k) + .74f * k, .04f * fill * (1 - k) + .55f * k,
                                    fill * (1 - k) + k};
                for (int j = 0; j < 4; j++) o[j] = (uint8_t)std::lround(std::clamp(c[j], 0.0f, 1.0f) * 255);
            }
        if (stbtt_fontinfo* f = wrist_font()) {   // (the word, light copper, centred)
            const char* word = "Back";
            const float scale = stbtt_ScaleForMappingEmToPixels(f, hh * 1.25f);
            int asc = 0, desc = 0, gap = 0, width = 0;
            stbtt_GetFontVMetrics(f, &asc, &desc, &gap);
            for (const char* c = word; *c; c++) {
                int adv = 0, lsb = 0;
                stbtt_GetCodepointHMetrics(f, *c, &adv, &lsb);
                width += adv;
            }
            float pen = (x0 + x1) * .5f - width * scale * .5f;
            const float base = cy + (asc + desc) * scale * .5f;
            for (const char* c = word; *c; c++) {
                int adv = 0, lsb = 0, gx0, gy0, gx1, gy1;
                stbtt_GetCodepointHMetrics(f, *c, &adv, &lsb);
                stbtt_GetCodepointBitmapBox(f, *c, scale, scale, &gx0, &gy0, &gx1, &gy1);
                const int gw = gx1 - gx0, gh = gy1 - gy0;
                if (gw > 0 && gh > 0) {
                    std::vector<unsigned char> g((size_t)gw * gh);
                    stbtt_MakeCodepointBitmap(f, g.data(), gw, gh, gw, scale, scale, *c);
                    const int bx = (int)std::lround(pen) + gx0, by = (int)std::lround(base) + gy0;
                    for (int y = 0; y < gh; y++)
                        for (int x = 0; x < gw; x++) {
                            const int X = bx + x, Y = by + y;
                            if (X < 0 || Y < 0 || X >= W || Y >= H || !g[(size_t)y * gw + x]) continue;
                            const float a = g[(size_t)y * gw + x] / 255.0f;
                            uint8_t* o = px.data() + ((size_t)Y * W + X) * 4;   // (over the button, premultiplied)
                            const float tr = 1.0f, tg = .86f, tb = .68f;   // (#FFDBAD)
                            o[0] = (uint8_t)std::lround(tr * a * 255 + o[0] * (1 - a)), o[1] = (uint8_t)std::lround(tg * a * 255 + o[1] * (1 - a));
                            o[2] = (uint8_t)std::lround(tb * a * 255 + o[2] * (1 - a)), o[3] = (uint8_t)std::lround(a * 255 + o[3] * (1 - a));
                        }
                }
                pen += adv * scale;
            }
        }
    }
    Eye& m = settings.frame;
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.createFlags = XR_SWAPCHAIN_CREATE_STATIC_IMAGE_BIT;
    ci.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    ci.format = swap_format;
    ci.sampleCount = 1;
    ci.width = (uint32_t)W, ci.height = (uint32_t)H;
    ci.faceCount = ci.arraySize = ci.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(s.session, &ci, &m.chain))) return false;
    uint32_t n = 0;
    xrEnumerateSwapchainImages(m.chain, 0, &n, nullptr);
    m.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
    xrEnumerateSwapchainImages(m.chain, n, &n, (XrSwapchainImageBaseHeader*)m.images.data());
    m.w = (uint32_t)W, m.h = (uint32_t)H;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bci.size = (VkDeviceSize)px.size();
    bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateBuffer(dev.device, &bci, nullptr, &staging) != VK_SUCCESS) return false;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev.device, staging, &mr);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    void* mapped = nullptr;
    bool ok = mai.memoryTypeIndex != UINT32_MAX && vkAllocateMemory(dev.device, &mai, nullptr, &memory) == VK_SUCCESS &&
              vkBindBufferMemory(dev.device, staging, memory, 0) == VK_SUCCESS &&
              vkMapMemory(dev.device, memory, 0, bci.size, 0, &mapped) == VK_SUCCESS;
    if (ok) {
        std::memcpy(mapped, px.data(), px.size());
        uint32_t index = 0;
        SwapTake take;
        ok = swap_take(take, {m.chain}, &index, "settings frame");
        if (ok && !headset_record()) swap_give(take), ok = false;
        if (ok) {
            const VkImage img = m.images[index].image;
            barrier(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkBufferImageCopy region{};
            region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            region.imageExtent = {(uint32_t)W, (uint32_t)H, 1};
            vkCmdCopyBufferToImage(cmd, staging, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            barrier(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
            ok = headset_submit(take, VK_NULL_HANDLE, 0, "settings frame", [staging, memory] {
                vkDestroyBuffer(dev.device, staging, nullptr);
                vkFreeMemory(dev.device, memory, nullptr);
            });
            staging = VK_NULL_HANDLE, memory = VK_NULL_HANDLE;   // (now headset_submit's to let go)
        }
    }
    if (staging) vkDestroyBuffer(dev.device, staging, nullptr);
    if (memory) vkFreeMemory(dev.device, memory, nullptr);
    settings.frame_made = ok, settings.frame_failed = !ok;
    return ok;
}

/// A quad on the window's plane: its middle at (x, y) of the frame's axes, 1 mm toward you per lift, w x h
XrCompositionLayerQuad settings_quad_at(float x, float y, float lift, float w, float h) {
    float right[3], up[3], normal[3];
    const float ax[3] = {1, 0, 0}, ay[3] = {0, 1, 0}, az[3] = {0, 0, 1};
    qrot(settings.pose.orientation, ax, right);
    qrot(settings.pose.orientation, ay, up);
    qrot(settings.pose.orientation, az, normal);
    XrCompositionLayerQuad q{XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q.space = s.local;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.pose.orientation = settings.pose.orientation;
    const XrVector3f& c = settings.pose.position;
    q.pose.position = {c.x + right[0] * x + up[0] * y + normal[0] * lift * .001f, c.y + right[1] * x + up[1] * y + normal[1] * lift * .001f,
                       c.z + right[2] * x + up[2] * y + normal[2] * lift * .001f};
    q.size = {w, h};
    return q;
}

/// The window's layers for this frame: slot k's picture (make_menu_quad: the menu's column) on the window, its frame under it,
/// and over it each laser's ray and dot. Into layers from n, room permitting (kept: one for the loading bar). False: no picture
bool settings_layers(int k, const XrPosef& head, XrCompositionLayerQuad& picture, XrCompositionLayerQuad extra[5],
                     const XrCompositionLayerBaseHeader** layers, uint32_t& n) {
    float shape = 0;
    if (n + 1 >= (uint32_t)kBombMarkLayersMax || !make_menu_quad(k, picture, &shape)) return false;
    settings.h = settings.w * shape;
    picture.space = s.local;
    picture.pose = settings.pose;
    picture.size = {settings.w, settings.h};
    int e = 0;
    const float fw = settings.w * (1 + 2 * kSetMargin), fh = settings.w * (shape + kSetTop + kSetBottom);
    if (n + 3 < (uint32_t)kBombMarkLayersMax && settings_make_frame()) {   // (the frame: under the picture)
        extra[e] = settings_quad_at(0, settings.w * (kSetTop - kSetBottom) * .5f, 0, fw, fh);
        extra[e].subImage.swapchain = settings.frame.chain;
        extra[e].subImage.imageRect.extent = {(int32_t)settings.frame.w, (int32_t)settings.frame.h};
        layers[n++] = (const XrCompositionLayerBaseHeader*)&extra[e++];
    }
    layers[n++] = (const XrCompositionLayerBaseHeader*)&picture;
    for (int h = 0; h < 2; h++) {   // (each laser: its ray to the frame's plane, and its dot there; else 1.5 m of ray)
        if (!ctl.attached || !ctl.now[h].valid || n + 2 >= (uint32_t)kBombMarkLayersMax) continue;
        PanelHand p{};
        p.pointing = true;
        p.distance = settings.aimed[h] ? std::min(settings.along[h], 8.0f) : 1.5f;
        if (panel_ray(h, p, head, extra[e])) layers[n++] = (const XrCompositionLayerBaseHeader*)&extra[e++];
        if (settings.hover[h] >= 0 && panel_make_dot()) {
            extra[e] = settings_quad_at(settings.hit[h][0], settings.hit[h][1], 2, .024f, .024f);
            extra[e].subImage.swapchain = panel.dot.chain;
            extra[e].subImage.imageRect.extent = {(int32_t)panel.dot.w, (int32_t)panel.dot.h};
            layers[n++] = (const XrCompositionLayerBaseHeader*)&extra[e++];
        }
    }
    return true;
}
