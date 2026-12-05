// LongshotVR: the launch's loading bar in the headset (the user, 1 Dec: "while the game loads I kind of just sit in a black void
// ... a fixed progress bar that doesn't follow our headset"). From the session's first frame until the game's first picture
// (and, with the 3D title, over the title map's black until its world shows), a small panel fixed in the room: 2 m ahead of
// where the head faced as it was placed, at eye height, facing it; placed again after a runtime recenter. On it one word,
// "Loading" (the start-up screen's title while it prepares shaders), and a bar. Drawn here, no game art.
//
// Its fill from real milestones, never back: the start-up screen's own bar (gpu/vk/vk_menu.cpp startup_fraction: the shader
// preparation) up to 50%, then the game's first picture 70%, the title's map up 85%, its view held 95%, 100% as it goes; between
// them it creeps toward the next (10 s a step), stopping short of it. It fades out over 0.4 s once the game's picture is there
// (the 3D title: once its world starts to show) and is done for the session; 2 minutes at most. Logged.
//
// Included by vr/headset/vk_vr.cpp after vr/title3d/title_panel.inc (title_world_up, title.intro), before frame_loop.inc
// (loading_layer, each frame).

constexpr int kLoadW = 640, kLoadH = 160;          // (the panel's picture, pixels)
constexpr float kLoadWidth = .9f, kLoadAhead = 2;   // (its width in the room and its distance ahead, m)
struct LoadingPanel {
    Eye eye;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint8_t* pixels = nullptr;
    bool made = false, failed = false, finished = false, placed = false;
    XrPosef pose{};
    int changes_seen = -1;
    int64_t t0 = 0, last = 0, picture_since = 0, flat_since = 0;
    float shown = 0, alpha = 0;
    int drawn_fill = -1, drawn_level = -1;
    std::string label, drawn_label;
    int milestone = 0;   // (the last one logged: 0 none, 1 shaders, 2 picture, 3 the title's map, 4 its view)
} loading;

bool loading_make() {
    if (loading.made || loading.failed) return loading.made;
    loading.failed = true;
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    ci.format = swap_format;
    ci.sampleCount = 1;
    ci.width = kLoadW, ci.height = kLoadH;
    ci.faceCount = ci.arraySize = ci.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(s.session, &ci, &loading.eye.chain))) return false;
    uint32_t n = 0;
    xrEnumerateSwapchainImages(loading.eye.chain, 0, &n, nullptr);
    loading.eye.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
    xrEnumerateSwapchainImages(loading.eye.chain, n, &n, (XrSwapchainImageBaseHeader*)loading.eye.images.data());
    loading.eye.w = kLoadW, loading.eye.h = kLoadH;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = (VkDeviceSize)kLoadW * kLoadH * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateBuffer(dev.device, &bi, nullptr, &loading.staging) != VK_SUCCESS) return false;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev.device, loading.staging, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(dev.device, &ai, nullptr, &loading.memory) != VK_SUCCESS ||
        vkBindBufferMemory(dev.device, loading.staging, loading.memory, 0) != VK_SUCCESS ||
        vkMapMemory(dev.device, loading.memory, 0, bi.size, 0, (void**)&loading.pixels) != VK_SUCCESS) return false;
    loading.made = true, loading.failed = false;
    return true;
}

/// The panel's picture at this fill (0..1000) and level (0..1): premultiplied, display-encoded bytes (the swapchain's sRGB
/// format takes them as they are, as the wrist HUD's)
void loading_draw(int fill, float level, const std::string& label) {
    uint8_t* px = loading.pixels;
    const auto rrect = [](float x, float y, float x0, float y0, float x1, float y1, float r) {   // (signed distance, px)
        const float qx = std::max(std::fabs(x - (x0 + x1) * .5f) - ((x1 - x0) * .5f - r), 0.0f);
        const float qy = std::max(std::fabs(y - (y0 + y1) * .5f) - ((y1 - y0) * .5f - r), 0.0f);
        return std::sqrt(qx * qx + qy * qy) - r;
    };
    const float bx0 = 48, bx1 = kLoadW - 48, by0 = 108, by1 = 126;
    const float fx = bx0 + (bx1 - bx0) * fill / 1000.0f;
    for (int y = 0; y < kLoadH; y++)
        for (int x = 0; x < kLoadW; x++) {
            const float cx = x + .5f, cy = y + .5f;
            float r = .07f, g = .06f, b = .05f, a = std::clamp(.5f - rrect(cx, cy, 1, 1, kLoadW - 1, kLoadH - 1, 28), 0.0f, 1.0f) * .9f;
            const float track = std::clamp(.5f - rrect(cx, cy, bx0, by0, bx1, by1, 9), 0.0f, 1.0f);
            if (track > 0) {   // (the bar's track, and its copper fill (the VR menu's) up to the fill)
                const float on = std::clamp(fx - cx + .5f, 0.0f, 1.0f);
                const float tr = .19f + (.95f - .19f) * on, tg = .17f + (.74f - .17f) * on, tb = .15f + (.55f - .15f) * on;
                r += (tr - r) * track, g += (tg - g) * track, b += (tb - b) * track, a = a + (1 - a) * track;
            }
            uint8_t* p = px + ((size_t)y * kLoadW + x) * 4;
            a *= level;
            p[0] = (uint8_t)std::lround(r * a * 255), p[1] = (uint8_t)std::lround(g * a * 255), p[2] = (uint8_t)std::lround(b * a * 255);
            p[3] = (uint8_t)std::lround(a * 255);
        }
    // (the word, centred over the bar, in the VR menu's font, a cream)
    const int size = 46;
    float w = 0;
    for (char ch : label)
        if (const WristGlyph* gl = wrist_glyph((unsigned char)ch, size)) w += gl->advance;
    float pen = (kLoadW - w) * .5f;
    const int base = 82;
    for (char ch : label) {
        const WristGlyph* gl = wrist_glyph((unsigned char)ch, size);
        if (!gl) continue;
        for (int y = 0; y < gl->h; y++)
            for (int x = 0; x < gl->w; x++) {
                const int X = (int)pen + gl->x0 + x, Y = base + gl->y0 + y;
                if (X < 0 || Y < 0 || X >= kLoadW || Y >= kLoadH) continue;
                const float c = gl->a[(size_t)y * gl->w + x] / 255.0f * level;
                uint8_t* p = px + ((size_t)Y * kLoadW + X) * 4;
                const float cr = .96f, cg = .91f, cb = .82f;
                p[0] = (uint8_t)std::lround(cr * 255 * c + p[0] * (1 - c)), p[1] = (uint8_t)std::lround(cg * 255 * c + p[1] * (1 - c));
                p[2] = (uint8_t)std::lround(cb * 255 * c + p[2] * (1 - c)), p[3] = (uint8_t)std::lround(255 * c + p[3] * (1 - c));
            }
        pen += gl->advance;
    }
    colour_vision_pixels(px, (size_t)kLoadW * kLoadH);
}
bool loading_upload() {
    uint32_t index = 0;
    SwapTake take;
    if (!swap_take(take, {loading.eye.chain}, &index, "loading bar")) return false;
    if (!headset_record()) return swap_give(take), false;
    const VkImage img = loading.eye.images[index].image;
    barrier(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {(uint32_t)kLoadW, (uint32_t)kLoadH, 1};
    vkCmdCopyBufferToImage(cmd, loading.staging, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    barrier(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    return headset_submit(take, VK_NULL_HANDLE, 0, "loading bar");
}

/// (frame_loop.inc, each frame, after the game's layers) the loading bar's quad this frame, if any. picture: a game picture
/// was found for this frame
bool loading_layer(XrCompositionLayerQuad& q, const XrPosef& head, bool picture) {
    if (loading.finished && loading.alpha <= 0) return false;
    if (loading.failed) return false;
    const int64_t now = title_ms();
    if (!loading.t0) loading.t0 = now;
    const float dt = loading.last ? std::min(.1f, (now - loading.last) / 1000.0f) : 0;
    loading.last = now;
    // (what it waits for: the game's first picture; with the 3D title, its world showing past the title map's black)
    const bool title3d = opts.vr_title == 1, up = title_world_up(), black = up && title.intro.load(std::memory_order_acquire) >= .999f;
    if (picture && !loading.picture_since) loading.picture_since = now;
    if (!picture) loading.picture_since = 0;
    if (picture && !up) { if (!loading.flat_since) loading.flat_since = now; } else loading.flat_since = 0;
    const char* why = nullptr;
    if (!loading.finished) {
        if (title3d && up && !black) why = "the title's world showing";
        else if (!title3d && loading.picture_since && now - loading.picture_since > 1000) why = "the game's picture";
        else if (title3d && loading.flat_since && now - loading.flat_since > 15000) why = "the game's picture, no 3D title";
        else if (now - loading.t0 > 120000) why = "2 minutes";
        if (why) loading.finished = true;
    }
    const bool want = !loading.finished && (!picture || black);
    const float step = dt / .4f;
    loading.alpha = want ? std::min(1.0f, loading.alpha + step) : std::max(0.0f, loading.alpha - step);
    // (the fill: the milestones reached, never back; toward the next meanwhile)
    std::string title_text;
    const double f = startup_fraction(&title_text);
    int m = 0;
    float floor_ = .02f, next = .5f;
    if (f >= 0) floor_ = .05f + .45f * (float)std::clamp(f, 0.0, 1.0), next = .5f, m = 1;
    if (picture || loading.picture_since) floor_ = std::max(floor_, .70f), next = .85f, m = 2;
    if (up) floor_ = std::max(floor_, .85f), next = .95f, m = 3;
    if (title.scene.load(std::memory_order_acquire)) floor_ = std::max(floor_, .95f), next = 1, m = 4;
    if (!m && f < 0) floor_ = .02f, next = .5f;
    if (loading.finished) floor_ = next = 1;
    loading.shown = std::max(loading.shown, floor_);
    if (loading.shown < next - .03f) loading.shown += (next - .03f - loading.shown) * (1 - std::exp(-dt / 10.0f));
    if (m > loading.milestone) loading.milestone = m;
    if (loading.alpha <= 0) return false;
    if (!loading_make()) {
        logf("vr: loading bar could not be made: none");
        return false;
    }
    // (placed 2 m ahead of where the head faces, level, at eye height; again after a runtime recenter)
    const int changes = s.space_changes.load();
    if (!loading.placed || changes != loading.changes_seen) {
        float fwd[3];
        const float ahead[3] = {0, 0, -1};
        qrot(head.orientation, ahead, fwd);
        const float l = std::hypot(fwd[0], fwd[2]);
        const float dx = l > 1e-3f ? fwd[0] / l : 0, dz = l > 1e-3f ? fwd[2] / l : -1;
        loading.pose.position = {head.position.x + dx * kLoadAhead, head.position.y, head.position.z + dz * kLoadAhead};
        loading.pose.orientation = radial_facing(loading.pose.position, {head.position.x, head.position.y, head.position.z});
        loading.placed = true, loading.changes_seen = changes;
    }
    std::string label = "Loading";
    if (!title_text.empty() && std::count(title_text.begin(), title_text.end(), ' ') <= 1 && title_text.size() <= 20) label = title_text;
    const int fill = (int)std::lround(loading.shown * 1000), level = (int)std::lround(loading.alpha * 16);
    if ((fill / 4 != loading.drawn_fill / 4 || level != loading.drawn_level || label != loading.drawn_label) && headset_gpu_free()) {
        loading_draw(fill, level / 16.0f, label);
        if (loading_upload()) loading.drawn_fill = fill, loading.drawn_level = level, loading.drawn_label = label;
    }
    if (loading.drawn_level < 0) return false;
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q.space = s.local;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = loading.eye.chain;
    q.subImage.imageRect.extent = {kLoadW, kLoadH};
    q.pose = loading.pose;
    q.size = {kLoadWidth, kLoadWidth * kLoadH / kLoadW};
    return true;
}
