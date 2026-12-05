// LongshotVR: the 3D title's floating panel (the VR menu's Title Screen at 3D: vr/title3d). While the title's map is seen from its held
// viewpoint (vr/camera/view_host.c oot_vr_title_view; the host says so each present: hookshot_vr_title_scene), the game's 2D
// layer (the logo, the buttons, the file select, and the movie if it is drawn there) is taken out of the eyes' picture and
// shown on a quad fixed in the room in front of the viewpoint, with the hands' rays pointing at it as the game's mouse.
//
// How the 2D layer is taken out, with no draw of the game's moved: the image the game draws it into is the one HUD size learns
// (vk_draw.cpp vr_hud_target: the last other target before the pass into the presented image). Before the frame's first
// blended draw into it (title_split, vk_draw.cpp draw_one, outside a pass), that image holds the finished 3D picture: it is
// copied, both eyes' layers, into eyes[], and the image cleared to opaque black, so the game's 2D draws land on black. At the
// present (frame_capture.inc present), the eyes are given eyes[] in place of the presented image, and the presented image's
// middle 16:9 (where VR has the game draw every menu, host_wide_menus), now the 2D layer alone, becomes the panel's picture.
// A frame with no split (the image not learned yet, or no blended draw into it) is presented as before: the menu in the
// eyes' picture, as in P1.
//
// Included by vr/headset/vk_vr.cpp among its private helpers, after vr/menu/vr_menu_layer.inc (its dot and ray, qrot,
// panel_head_yaw, radial_facing, PanelHand), before game_layers.inc and frame_capture.inc, which call it; title_api.inc has the
// calls vk_vr.h declares. Not compiled on its own.
// (the user, 1 Dec: the logo small, on black, often behind them. Now 4.4 m wide at 2.6 m, about 80 degrees across (it was 1.6 m
// at 1.5 m, 56), a little below the eyes, placed where the head faces as the title comes up, and cut out: its black keyed to
// alpha (shaders/vr_title_key.comp), blended by source alpha, core OpenXR)
constexpr float kTitlePanelWidthMetres = 4.4f, kTitlePanelDistanceMetres = 2.6f, kTitlePanelBelowEyesMetres = .25f;
// (the user, 1 Dec: "placed too low, it clips into the ground ... maybe 25%": the centre raised by a quarter of the panel's own
// height (4.4 m wide, 16:9: 2.475 m, so 0.62 m: from 0.25 m below the eyes to 0.37 m above))
constexpr float kTitlePanelRaise = .25f;
float title_panel_width() { return kTitlePanelWidthMetres; }
float title_panel_distance() { return kTitlePanelDistanceMetres; }
/// the panel's centre over the eyes, for a panel this tall
float title_panel_lift(float height) { return -kTitlePanelBelowEyesMetres + kTitlePanelRaise * height; }
// (each preset's panel side: Center, Left, Right, its heading from the scene's forward, radians about +y: Left 32 degrees to
// the left. The panel faces the head wherever it is)
constexpr float kTitlePanelSideYaw[3] = {0.0f, 0.5585f, -0.5585f};

struct TitlePanel {
    std::atomic<bool> scene{false};   // (the host: the title's view held this present, hookshot_vr_title_scene)
    std::atomic<float> fade{0};       // (the host: the world faded to black by that much, the tour's: hookshot_vr_title_fade)
    std::atomic<int> side{0};         // (the host: the preset's panel side, 0 Center, 1 Left, 2 Right: hookshot_vr_title_side)
    std::atomic<float> intro{1};      // (the world's intro black, 0..1, for the host's theme: hookshot_vr_title_intro)
    std::atomic<bool> map{false};     // (the host: the title's map up, fed by it, its view held or not: hookshot_vr_title_map)
    std::atomic<int> anchor_seq{0};   // (the host: its forward anchored again, hookshot_vr_title_anchor: the panel placed from it)
    int anchor_seen = -1;
    float anchor_yaw = 0;             // (the head's yaw in the room at the last anchor: the scene's intended look; the panel's forward)
    int anchored_side = -1;
    Eye fade_eye;                     // (the fade's black image, cleared to its level when that changes: smooth, every frame)
    float fade_level = -1;
    bool fade_failed = false;
    // (the replay's thread: the split, then the present)
    Image eyes[2];
    uint32_t want_w = 0, want_h = 0;          // (the 2D layer image's size: eyes[] made at the present, which knows its value)
    VkFormat want_format = VK_FORMAT_R8G8B8A8_UNORM;   // (and its bytes' format: the image's own, its sRGB read as UNORM)
    bool want_encode = false;                 // (a linear float image: encoded through enc[], R8G8B8A8_SRGB, then copied)
    Image enc[2];
    uint64_t split_frame = ~0ull;
    int split_layers = 0;                     // (this frame's split: the eyes' layers copied; 0: none)
    bool told_usage = false;
    // (the panel's pictures: written at the present, read by the headset thread)
    std::mutex mu;
    MenuSlot slots[kPanelSlots];
    int next = 0;
    std::atomic<int> reading{-1};
    std::atomic<int64_t> picture_at{0};       // (steady ms of the last picture made: the panel shows while it is fresh)
    // (the headset thread)
    Eye eye;
    uint64_t copied = 0;
    bool anchored = false;
    XrPosef pose{};
    float width = kTitlePanelWidthMetres, height = kTitlePanelWidthMetres * 9 / 16;
    // (the pointer, for the host: pointer_mu)
    std::mutex pointer_mu;
    bool pointing = false, pressed = false;
    float u = 0, v = 0;
    int64_t pointer_at = 0;
} title;

int64_t title_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
bool title_running() { return s.running && s.session_running && opts.vr; }   // (as active(), which is defined after this file)

// ---- the replay's thread ----
/// (frame_capture.inc present, its lock held) the frame's split, once: true when the eyes are to come from eyes[]
bool title_take_split() {   // (any split since the last present is this present's: the frame number has moved on by now)
    const bool split = title.split_layers > 0;
    title.split_layers = 0;
    return split;
}
/// (present) eyes[] made for the next frames at the 2D layer image's size: here, where the frame's value is known
void title_make_eyes(uint64_t value) {
    if (!title.want_w || !title.want_h) return;
    const VkImageUsageFlags usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    for (Image& e : title.eyes)
        if (!(e.image && e.w == title.want_w && e.h == title.want_h && e.format == title.want_format))
            replay_image(e, title.want_format, usage, title.want_w, title.want_h, value);
    if (title.want_encode)
        for (Image& e : title.enc)
            if (!(e.image && e.w == title.want_w && e.h == title.want_h))
                replay_image(e, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                             title.want_w, title.want_h, value);
}
/// (present) the presented image's middle 16:9, the 2D layer alone after a split, as the panel's next picture
/// The panel's key (shaders/vr_title_key.comp): its picture's black see-through, its logo, text and boxes solid with a soft dark
/// halo (alpha = brightness looked ghostly, the user 1 Dec), and its quad blended by source alpha on any runtime (the user, 1 Dec: "still has black background"; the FB blend extension
/// did not take on WiVRn). Made once; none: the panel opaque, as before
struct TitleKey {
    VkDescriptorSetLayout set = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
    bool tried = false;
    std::atomic<bool> keyed{false};   // (the last picture was keyed: the quad blends by its alpha)
    Image src;                        // (the picture's copy the key reads: it reads around each pixel, the halo)
} title_key;
bool title_key_wanted() { return dev.push_descriptor; }
bool title_key_pipeline() {
    if (title_key.pipe || title_key.tried) return title_key.pipe != VK_NULL_HANDLE;
    title_key.tried = true;
    const VkDescriptorSetLayoutBinding b[2] = {{0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                                               {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    dl.bindingCount = 2, dl.pBindings = b;
    const VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 8};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pr;
    const VkShaderModule m = shader(VR_TITLE_KEY_COMP_SPV, sizeof VR_TITLE_KEY_COMP_SPV);
    if (m && vkCreateDescriptorSetLayout(dev.device, &dl, nullptr, &title_key.set) == VK_SUCCESS) {
        pl.pSetLayouts = &title_key.set;
        if (vkCreatePipelineLayout(dev.device, &pl, nullptr, &title_key.layout) == VK_SUCCESS) {
            VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT, ci.stage.module = m, ci.stage.pName = "main";
            ci.layout = title_key.layout;
            if (vkCreateComputePipelines(dev.device, VK_NULL_HANDLE, 1, &ci, nullptr, &title_key.pipe) != VK_SUCCESS)
                title_key.pipe = VK_NULL_HANDLE;
        }
    }
    if (m) vkDestroyShaderModule(dev.device, m, nullptr);
    if (!title_key.pipe) logf("vr: title 3D: the panel's key could not be made: the panel opaque");
    return title_key.pipe != VK_NULL_HANDLE;
}
void title_key_run(VkCommandBuffer cmd, const Image& im, uint64_t value) {
    const bool ok = title_key_wanted() && title_key_pipeline() && im.view &&
                    replay_image(title_key.src, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                                 im.w, im.h, value) && title_key.src.view;
    title_key.keyed.store(ok, std::memory_order_release);
    if (!ok) return;
    barrier(cmd, title_key.src.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    memory_barrier(cmd);
    VkImageCopy cp{};
    cp.srcSubresource = cp.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    cp.extent = {im.w, im.h, 1};
    vkCmdCopyImage(cmd, im.image, VK_IMAGE_LAYOUT_GENERAL, title_key.src.image, VK_IMAGE_LAYOUT_GENERAL, 1, &cp);
    const VkDescriptorImageInfo ii[2] = {{VK_NULL_HANDLE, title_key.src.view, VK_IMAGE_LAYOUT_GENERAL},
                                         {VK_NULL_HANDLE, im.view, VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet w[2];
    for (int i = 0; i < 2; i++) {
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstBinding = (uint32_t)i, w[i].descriptorCount = 1, w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w[i].pImageInfo = &ii[i];
    }
    const uint32_t size[2] = {im.w, im.h};
    memory_barrier(cmd);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, title_key.pipe);
    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, title_key.layout, 0, 2, w);
    vkCmdPushConstants(cmd, title_key.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof size, size);
    vkCmdDispatch(cmd, (im.w + 7) / 8, (im.h + 7) / 8, 1);
    memory_barrier(cmd);
}
void title_picture(VkCommandBuffer cmd, VkImage src, int32_t x0, int32_t y0, int32_t w, int32_t h, uint64_t value) {
    if ((int64_t)w * 9 < (int64_t)h * 16) {   // (the band the game draws its menus in)
        const int32_t band = std::max<int32_t>(2, (int32_t)((int64_t)w * 9 / 16) & ~1);
        y0 += (h - band) / 2, h = band;
    }
    std::lock_guard lk(title.mu);
    int k = title.next;
    if (k == title.reading.load(std::memory_order_acquire)) k = (k + 1) % kPanelSlots;
    title.next = (k + 1) % kPanelSlots;
    MenuSlot& sl = title.slots[k];
    if (!replay_image(sl.color, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, (uint32_t)w, (uint32_t)h, value))
        return;
    barrier(cmd, sl.color.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageBlit b{};
    b.srcSubresource = b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    b.srcOffsets[0] = {x0, y0, 0}, b.srcOffsets[1] = {x0 + w, y0 + h, 1};
    b.dstOffsets[1] = {w, h, 1};
    vkCmdBlitImage(cmd, src, VK_IMAGE_LAYOUT_GENERAL, sl.color.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_NEAREST);
    barrier(cmd, sl.color.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    title_key_run(cmd, sl.color, value);   // (its black see-through, its logo and text solid with a dark halo)
    sl.value = value;
    title.picture_at.store(title_ms(), std::memory_order_release);
}

// ---- the headset thread ----
bool title_make_eye(uint32_t w, uint32_t h) {
    Eye& eye = title.eye;
    if (eye.chain && eye.w == w && eye.h == h) return true;
    if (eye.chain) xrDestroySwapchain(eye.chain);
    eye = Eye{};
    title.copied = 0;
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    ci.format = swap_format;
    ci.sampleCount = 1;
    ci.width = w, ci.height = h;
    ci.faceCount = ci.arraySize = ci.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(s.session, &ci, &eye.chain))) return false;
    uint32_t n = 0;
    xrEnumerateSwapchainImages(eye.chain, 0, &n, nullptr);
    eye.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
    xrEnumerateSwapchainImages(eye.chain, n, &n, (XrSwapchainImageBaseHeader*)eye.images.data());
    eye.w = w, eye.h = h;
    return true;
}
/// The newest finished picture into the panel's swapchain, when there is one not copied yet (as panel_copy)
bool title_copy() {
    if (!headset_gpu_free()) return title.copied != 0;
    int k = -1;
    uint64_t best = 0;
    {
        std::lock_guard lk(title.mu);
        bool any = false;
        for (const MenuSlot& sl : title.slots) any = any || sl.value;
        const uint64_t done = any ? vk_timeline_done() : 0;
        for (int i = 0; i < kPanelSlots; i++)
            if (title.slots[i].value && title.slots[i].value <= done && title.slots[i].value > best) best = title.slots[i].value, k = i;
        if (k < 0 || best <= title.copied) return title.copied != 0;
        title.reading = k;
    }
    MenuSlot& sl = title.slots[k];
    uint32_t index = 0;
    SwapTake take;
    bool ok = title_make_eye(sl.color.w, sl.color.h) && swap_take(take, {title.eye.chain}, &index, "title panel");
    if (ok && !headset_record()) swap_give(take), ok = false;
    if (!ok) title.reading = -1;
    if (ok) {
        const VkImage dst = title.eye.images[index].image;
        barrier(cmd, dst, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageBlit b{};
        b.srcSubresource = b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        b.srcOffsets[1] = b.dstOffsets[1] = {(int32_t)sl.color.w, (int32_t)sl.color.h, 1};
        vkCmdBlitImage(cmd, sl.color.image, VK_IMAGE_LAYOUT_GENERAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_NEAREST);
        barrier(cmd, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        ok = headset_submit(take, vk_timeline_semaphore(), sl.value, "title panel", [] { title.reading = -1; });
    }
    if (ok) title.copied = best;
    return title.copied != 0;
}
/// Where hand h's aim meets the panel, in its picture's 0..1 (u right, v down)
bool title_point(int h, PanelHand& o) {
    o.pointing = false;
    const HandState& hs = ctl.now[h];
    if (!ctl.attached || !hs.valid) return false;
    float right[3], up[3], normal[3], d[3];
    const float ax[3] = {1, 0, 0}, ay[3] = {0, 1, 0}, az[3] = {0, 0, 1}, fwd[3] = {0, 0, -1};
    qrot(title.pose.orientation, ax, right);
    qrot(title.pose.orientation, ay, up);
    qrot(title.pose.orientation, az, normal);
    qrot(hs.aim.orientation, fwd, d);
    const float c[3] = {title.pose.position.x, title.pose.position.y, title.pose.position.z};
    const float org[3] = {hs.aim.position.x, hs.aim.position.y, hs.aim.position.z};
    const float denom = d[0] * normal[0] + d[1] * normal[1] + d[2] * normal[2];
    if (denom > -1e-3f) return false;   // (pointing away from its face, or along it)
    const float t = ((c[0] - org[0]) * normal[0] + (c[1] - org[1]) * normal[1] + (c[2] - org[2]) * normal[2]) / denom;
    if (!(t > .02f && t < 8)) return false;
    float rel[3];
    for (int k = 0; k < 3; k++) rel[k] = org[k] + t * d[k] - c[k];
    const float x = rel[0] * right[0] + rel[1] * right[1] + rel[2] * right[2], y = rel[0] * up[0] + rel[1] * up[1] + rel[2] * up[2];
    const float u = x / title.width + .5f, v = .5f - y / title.height;
    if (u < 0 || u > 1 || v < 0 || v > 1) return false;
    o.pointing = true, o.u = u, o.v = v, o.distance = t;
    return true;
}
/// The pointer's dot on the panel (the VR menu's dot image)
bool title_dot(const PanelHand& p, XrCompositionLayerQuad& q) {
    if (!p.pointing || !panel_make_dot()) return false;
    float right[3], up[3], normal[3];
    const float ax[3] = {1, 0, 0}, ay[3] = {0, 1, 0}, az[3] = {0, 0, 1};
    qrot(title.pose.orientation, ax, right);
    qrot(title.pose.orientation, ay, up);
    qrot(title.pose.orientation, az, normal);
    const float x = (p.u - .5f) * title.width, y = (.5f - p.v) * title.height;
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q.space = s.local;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = panel.dot.chain;
    q.subImage.imageRect.extent = {(int32_t)panel.dot.w, (int32_t)panel.dot.h};
    q.pose.orientation = title.pose.orientation;
    q.pose.position = {title.pose.position.x + right[0] * x + up[0] * y + normal[0] * .002f,
                       title.pose.position.y + right[1] * x + up[1] * y + normal[1] * .002f,
                       title.pose.position.z + right[2] * x + up[2] * y + normal[2] * .002f};
    q.size = {.03f, .03f};
    return true;
}
/// The panel's pose for this head at heading yaw (the scene's forward is 0: local -z, where the held view looks), its distance
/// ahead, a little below the eyes, facing the head
/// The panel cut out: its last picture keyed (title_key_run: its black see-through), its quad blended by that alpha
bool title_cut_out() { return title_key.keyed.load(std::memory_order_acquire); }
/// (the headset thread, each frame: the fade's and the panel's layers) the host anchored the title's forward (its start, the
/// world showing, after each runtime recenter): the head's yaw now is the scene's intended look, and the panel's place is set
/// from it (its side, distance and height), not from the head later; placed again at the next panel frame
void title_anchor_tick(const XrPosef& head) {
    const int a = title.anchor_seq.load(std::memory_order_acquire);
    if (a == title.anchor_seen) return;
    title.anchor_seen = a, title.anchor_yaw = panel_head_yaw(head), title.anchored = false;
}
XrPosef title_place(const XrPosef& head, float yaw, float height) {
    XrPosef p;
    const float d = title_panel_distance();
    p.position = {head.position.x - std::sin(yaw) * d, head.position.y + title_panel_lift(height), head.position.z - std::cos(yaw) * d};
    p.orientation = radial_facing(p.position, {head.position.x, p.position.y, head.position.z});
    return p;
}
/// (game_layers.inc) the panel and its pointers' rays and dots, while the title's picture is fresh. It is placed once a title,
/// Panel distance ahead at the preset's side from where the head faces then, a little below the eyes, facing the
/// head, and stays there
bool title_panel_layer(XrCompositionLayerQuad& q, XrCompositionLayerQuad rays[4], int* n_rays, const XrPosef& head) {
    *n_rays = 0;
    title_anchor_tick(head);
    const bool fresh = title_running() && title.scene.load(std::memory_order_acquire) &&
                       title_ms() - title.picture_at.load(std::memory_order_acquire) < 500;
    if (!fresh || panel.open.load(std::memory_order_acquire) || !title_copy()) {   // (the VR menu open: it has the controllers)
        if (!fresh) title.anchored = false;
        std::lock_guard lk(title.pointer_mu);
        title.pointing = false;
        return false;
    }
    const int side = std::clamp(title.side.load(std::memory_order_acquire), 0, 2);
    if (!title.anchored || side != title.anchored_side) {   // (placed once a title, and again when the side changes)
        title.width = title_panel_width(), title.height = title.width * (float)title.eye.h / (float)title.eye.w;
        title.pose = title_place(head, title.anchor_yaw + kTitlePanelSideYaw[side], title.height), title.anchored = true;
        title.anchored_side = side;
    }
    PanelHand hands[2];
    int pointer = -1;
    for (int h = 1; h >= 0; h--)   // (the right hand first: it wins when both point)
        if (title_point(h, hands[h]) && pointer < 0) pointer = h;
    {
        std::lock_guard lk(title.pointer_mu);
        title.pointing = pointer >= 0;
        if (pointer >= 0) {
            title.u = hands[pointer].u, title.v = hands[pointer].v;
            title.pressed = ctl.now[pointer].trigger > .55f;
            title.pointer_at = title_ms();
        } else title.pressed = false;
    }
    // (the hands' rays and dots, on Linux too since the game's menus take the ray there: host/oot_menu.c, host/posix/display_sdl.c)
    for (int h = 0; h < 2; h++)
        if (panel_ray(h, hands[h], head, rays[*n_rays])) ++*n_rays;
    for (int h = 0; h < 2; h++)
        if (title_dot(hands[h], rays[*n_rays])) ++*n_rays;
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = 0;   // (the 2D layer was drawn over black: opaque unless keyed, title_key_run)
    if (title_cut_out()) q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;   // (premultiplied: the key's)
    q.space = s.local;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = title.eye.chain;
    q.subImage.imageRect.extent = {(int32_t)title.eye.w, (int32_t)title.eye.h};
    q.pose = title.pose;
    q.size = {title.width, title.height};
    return true;
}

/// The fade's black image at level f (premultiplied black, alpha f): one small swapchain, cleared again when the level moves by
/// more than 1/255 and the headset's GPU is free (else the last level shows a frame longer). Sixteen fixed steps read as steps
/// over a slow fade (1 Dec)
bool title_fade_image(float f) {
    if (title.fade_failed) return false;
    Eye& m = title.fade_eye;
    if (!m.chain) {
        if (!headset_gpu_free()) return false;
        XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        ci.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
        ci.format = swap_format;
        ci.sampleCount = 1;
        ci.width = ci.height = 4;
        ci.faceCount = ci.arraySize = ci.mipCount = 1;
        if (XR_FAILED(xrCreateSwapchain(s.session, &ci, &m.chain))) return title.fade_failed = true, false;
        uint32_t n = 0;
        xrEnumerateSwapchainImages(m.chain, 0, &n, nullptr);
        m.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
        xrEnumerateSwapchainImages(m.chain, n, &n, (XrSwapchainImageBaseHeader*)m.images.data());
        m.w = m.h = 4;
    }
    if (std::fabs(f - title.fade_level) > 1.0f / 255 && headset_gpu_free()) {
        uint32_t index = 0;
        SwapTake take;
        if (swap_take(take, {m.chain}, &index, "title fade")) {
            if (!headset_record()) swap_give(take);
            else {
                const VkImage img = m.images[index].image;
                barrier(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
                const VkClearColorValue colour{{0, 0, 0, f}};
                const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1, &range);
                barrier(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                if (headset_submit(take, VK_NULL_HANDLE, 0, "title fade")) title.fade_level = f;
            }
        }
    }
    return title.fade_level >= 0;
}
/// The world held black from the first frame the title's map is up (the host feeds it: before its view holds, which showed a
/// flash of the map building at launch, the user 1 Dec), until kTitleIntroHoldMs after its view holds or its panel's first
/// picture (the logo), whichever comes first (waiting for the logo alone was long, and a button brings the logo early), then
/// shown over kTitleIntroFadeMs, eased. The panel shows over the black. At most 25 s black. The headset thread, each frame
// (the user, 1 Dec: the logo too late; 2500 and 2500 before, cut by 60% and 40%. The logo's own start is the game's: logged below
// from the view's hold, "the logo ... after the view held")
constexpr int64_t kTitleIntroHoldMs = 1000, kTitleIntroFadeMs = 1500;
float title_intro_black_now();
float title_intro_black() {
    const float b = title_intro_black_now();
    title.intro.store(b, std::memory_order_release);
    return b;
}
bool title_world_up() { return title.scene.load(std::memory_order_acquire) || title.map.load(std::memory_order_acquire); }
float title_intro_black_now() {
    static int64_t since = 0, held = 0, shown = 0;
    const int64_t now = title_ms();
    if (!title_running() || !title_world_up()) { since = held = shown = 0; return 0; }
    if (!since) since = now;
    if (!held && title.scene.load(std::memory_order_acquire)) held = now;
    const int64_t pic = title.picture_at.load(std::memory_order_acquire);
    if (!shown && held && now - held >= kTitleIntroHoldMs) shown = now;   // (its view held)
    if (!shown && held && pic >= held) shown = now;   // (its logo)
    if (!shown && now - since > 25000) shown = now;
    if (!shown) return 1;
    const float x = std::clamp((float)(now - shown) / (float)kTitleIntroFadeMs, 0.0f, 1.0f);
    return 1.0f - x * x * (3.0f - 2.0f * x);   // (eased at both ends)
}
bool title_fade_layer(XrCompositionLayerQuad& q, const XrPosef& head) {
    title_anchor_tick(head);
    const float f = std::max(title.fade.load(std::memory_order_acquire), title_intro_black());
    if (!title_running() || !title_world_up() || f < 1.0f / 255 || !title_fade_image(f)) return false;
    float ahead[3];
    const float fwd[3] = {0, 0, -1};
    qrot(head.orientation, fwd, ahead);
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q.space = s.local;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = title.fade_eye.chain;
    q.subImage.imageRect.extent = {4, 4};
    q.pose.orientation = head.orientation;
    q.pose.position = {head.position.x + ahead[0] * .3f, head.position.y + ahead[1] * .3f, head.position.z + ahead[2] * .3f};
    q.size = {4, 4};   // (wider than any eye's view at 0.3 m)
    return true;
}

/// (host_api.inc hookshot_vr_hands) a hand's trigger kept from the game while it points at the title's panel
void title_trigger_mask(int h, float& trigger) {
    (void)h;
    // (its trigger is the click (title.pressed, from the controller itself), not
    // the game's ZL or ZR too. The user, 1 Dec: a click on Continue chose New Game, the row below: the press also reached the
    // game as a shoulder button)
    std::lock_guard lk(title.pointer_mu);
    if (title.pointing && title_ms() - title.pointer_at < 200) trigger = 0;
}
