// LongshotVR: the headset's floating panels on the PC window too (VR menu > Headset > Menu on PC, opts.vr_menu_on_pc, on by
// default): while a panel is up, its newest picture is copied onto the window's image, fitted with its aspect kept, so a
// recording of the window shows the menus the headset sees. The panels are OpenXR quad layers that only the runtime puts
// together, so the window never had them. The sources (panel_sources), the lowest first:
//   the 3D title's panel (vr/title3d/title_panel.inc): in the left eye's view of the title, where it stands (title_to_window:
//   the window shows that view then), else centred, 80% of the window;
//   the wrist HUD (vr/menu/wrist_draw.inc): an inset at the right, 30% of the window's height;
//   the radial item and gear wheels (vr/menu/radial_draw.inc): centred, 60% of the height;
//   the VR menu (vr/menu/vr_menu_layer.inc): centred, 80%, over everything, with the hands' pointer dots.
// The GPU-drawn ones (the VR menu, the title's panel) are read from their newest finished slot; the CPU-drawn ones (the radial,
// the wrist HUD) from their kept copy (vr/headset/cpu_panel_mirror.inc), uploaded here into an image of their own when it
// changed. A panel added later is one more entry. Nothing is done while no panel is up. A copy (a blit), not a blend: a panel's
// transparent parts show black (the window's image takes copies only here; a blend would be a draw into it). Not mirrored:
// the aim reticles, the bombs' marks, the vignette (not menus).
//
// Included by vr/headset/vk_vr.cpp after vr/title3d/title_api.inc, in namespace vr. Called from the window's present
// (gpu/vk/vk_replay.cpp present_image), its image in TRANSFER_DST_OPTIMAL, before the Insert menu's overlays.

enum class PanelPlace { Centre, Right };
struct PanelSource {
    VkImage image = VK_NULL_HANDLE;
    uint32_t w = 0, h = 0;
    float fit = .8f;                  // (of the window's width and height: the part it may fill)
    PanelPlace place = PanelPlace::Centre;
    int dots = 0;
    float u[2]{}, v[2]{};             // (the pointers' dots, 0..1 across the picture, v down)
};

/// The newest finished picture of a ring of slots (its lock held by the caller)
const MenuSlot* newest_slot(const MenuSlot* slots, int n) {
    const uint64_t done = vk_timeline_done();
    const MenuSlot* best = nullptr;
    for (int i = 0; i < n; i++)
        if (slots[i].value && slots[i].value <= done && slots[i].color.image && (!best || slots[i].value > best->value)) best = &slots[i];
    return best;
}

/// A CPU-drawn panel's image on the window's side, its picture uploaded through two staging buffers in turn when it changed
struct CpuPanelImage {
    Image image;
    VkBuffer staging[2]{};
    VkDeviceMemory memory[2]{};
    uint8_t* mapped[2]{};
    size_t size = 0;
    int next = 0;
    uint64_t gen = 0;
    bool ready = false;
};
CpuPanelImage radial_window, wrist_window;
bool cpu_panel_image(VkCommandBuffer cmd, CpuPanelMirror& m, CpuPanelImage& im, PanelSource& out) {
    if (!m.showing()) return false;
    std::lock_guard lk(m.mu);
    if (!m.w || !m.h || m.px.size() != (size_t)m.w * m.h * 4) return false;
    if (m.gen != im.gen || !im.ready) {
        // (the window's format family: an sRGB window image takes sRGB values as they are, as the panels' own images do)
        const bool srgb = dev.swap_view_format == VK_FORMAT_R8G8B8A8_SRGB || dev.swap_view_format == VK_FORMAT_B8G8R8A8_SRGB;
        const VkFormat f = srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
        if (!(im.image.image && im.image.w == m.w && im.image.h == m.h && im.image.format == f)) {
            if (im.image.image) destroy_image(im.image);
            im.image = Image{}, im.ready = false;
            if (!make_image(im.image, f, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, m.w, m.h)) return false;
        }
        if (im.size < m.px.size()) {
            for (int i = 0; i < 2; i++) {
                if (im.staging[i]) vkDestroyBuffer(dev.device, im.staging[i], nullptr), vkFreeMemory(dev.device, im.memory[i], nullptr);
                im.staging[i] = VK_NULL_HANDLE, im.memory[i] = VK_NULL_HANDLE, im.mapped[i] = nullptr;
            }
            im.size = 0;
            for (int i = 0; i < 2; i++) {
                VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
                bi.size = m.px.size(), bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
                if (vkCreateBuffer(dev.device, &bi, nullptr, &im.staging[i]) != VK_SUCCESS) return false;
                VkMemoryRequirements mr;
                vkGetBufferMemoryRequirements(dev.device, im.staging[i], &mr);
                VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                ai.allocationSize = mr.size;
                ai.memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(dev.device, &ai, nullptr, &im.memory[i]) != VK_SUCCESS ||
                    vkBindBufferMemory(dev.device, im.staging[i], im.memory[i], 0) != VK_SUCCESS ||
                    vkMapMemory(dev.device, im.memory[i], 0, bi.size, 0, (void**)&im.mapped[i]) != VK_SUCCESS)
                    return false;
            }
            im.size = m.px.size();
        }
        const int k = im.next;
        im.next ^= 1;
        memcpy(im.mapped[k], m.px.data(), m.px.size());
        barrier(cmd, im.image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {m.w, m.h, 1};
        vkCmdCopyBufferToImage(cmd, im.staging[k], im.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        barrier(cmd, im.image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
        im.gen = m.gen, im.ready = true;
    }
    out.image = im.image.image, out.w = m.w, out.h = m.h;
    return true;
}

/// The panels up now, the lowest first (cmd: for the CPU-drawn ones' uploads)
int panel_sources(VkCommandBuffer cmd, PanelSource out[4], bool title_in_3d = false) {
    int n = 0;
    if (!title_in_3d && title.scene.load(std::memory_order_acquire) && title_ms() - title.picture_at.load(std::memory_order_acquire) < 500) {
        std::lock_guard lk(title.mu);
        if (const MenuSlot* sl = newest_slot(title.slots, kPanelSlots)) {
            PanelSource& p = out[n++];
            p.image = sl->color.image, p.w = sl->color.w, p.h = sl->color.h;
            std::lock_guard pk(title.pointer_mu);
            if (title.pointing) p.u[0] = title.u, p.v[0] = title.v, p.dots = 1;
        }
    }
    {
        PanelSource p;
        p.fit = .3f, p.place = PanelPlace::Right;
        if (cpu_panel_image(cmd, wrist_mirror, wrist_window, p)) out[n++] = p;
    }
    {
        PanelSource p;
        p.fit = .6f;
        if (cpu_panel_image(cmd, radial_mirror, radial_window, p)) out[n++] = p;
    }
    if (panel.visible.load(std::memory_order_acquire) && panel.open.load(std::memory_order_acquire)) {
        std::lock_guard lk(panel.mu);
        if (const MenuSlot* sl = newest_slot(panel.slots, kPanelSlots)) {
            PanelSource& p = out[n++];
            p.image = sl->color.image, p.w = sl->color.w, p.h = sl->color.h;
            std::lock_guard pk(s.pose_mu);
            for (int hnd = 0; hnd < 2; hnd++)
                if (panel.hands[hnd].pointing) p.u[p.dots] = panel.hands[hnd].u, p.v[p.dots] = panel.hands[hnd].v, p.dots++;
        }
    }
    return n;
}

/// (the user, 1 Dec: "the PC would reflect being able to look around the 3D environment and show the floating title screen") At
/// the 3D title the window shows what the left eye sees: its picture (the game's 3D without its 2D layer, title_split's eyes'
/// copy) cropped to the window's shape, following the head, and the title's panel in it where it stands, from that eye, cut out
/// as in the headset, with the hands' pointer dot (shaders/vr_title_window.comp). Drawn into an image of ours at most 2048 on a
/// side, copied as bytes into an sRGB twin and blitted to the window, so any window format takes it. Menu on PC governs it.
/// False: not drawn (the panel then goes on flat, as before)
struct TitleWindow {
    VkDescriptorSetLayout set = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
    bool tried = false;
    Image out, out_srgb;   // (2048 x 2048 each, made once: a part the window's shape written)
    // (the left eye's pose and the picture's tangents, from the newest captured frame: kept when its lock is busy)
    XrPosef eye{};
    float tan_x = 0, tan_y = 0;
    bool pose_ok = false, from_slot = false;
} title_window;
bool title_window_pipeline() {
    if (title_window.pipe || title_window.tried) return title_window.pipe != VK_NULL_HANDLE;
    title_window.tried = true;
    if (!dev.push_descriptor || !s.linear) return false;
    const VkDescriptorSetLayoutBinding b[3] = {{0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                                               {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
                                               {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    dl.bindingCount = 3, dl.pBindings = b;
    const VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 128};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pr;
    const VkShaderModule m = shader(VR_TITLE_WINDOW_COMP_SPV, sizeof VR_TITLE_WINDOW_COMP_SPV);
    if (m && vkCreateDescriptorSetLayout(dev.device, &dl, nullptr, &title_window.set) == VK_SUCCESS) {
        pl.pSetLayouts = &title_window.set;
        if (vkCreatePipelineLayout(dev.device, &pl, nullptr, &title_window.layout) == VK_SUCCESS) {
            VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT, ci.stage.module = m, ci.stage.pName = "main";
            ci.layout = title_window.layout;
            if (vkCreateComputePipelines(dev.device, VK_NULL_HANDLE, 1, &ci, nullptr, &title_window.pipe) != VK_SUCCESS)
                title_window.pipe = VK_NULL_HANDLE;
        }
    }
    if (m) vkDestroyShaderModule(dev.device, m, nullptr);
    if (!title_window.pipe) logf("vr: title 3D: the window's view of the title could not be made: the window as before");
    return title_window.pipe != VK_NULL_HANDLE;
}
bool title_to_window(VkCommandBuffer cmd, VkImage dst, uint32_t w, uint32_t h) {
    if (!title.scene.load(std::memory_order_acquire) || title_ms() - title.picture_at.load(std::memory_order_acquire) > 500) return false;
    const Image& eye = title.eyes[0];
    if (!eye.image || !eye.view || !title_window_pipeline()) return false;
    {   // (the newest frame's left eye: the head pose the game drew with, moved along its right in true stereo)
        std::unique_lock lk(s.mu, std::try_to_lock);
        const int k = lk.owns_lock() ? s.newest.load(std::memory_order_acquire) : -1;
        if (k >= 0 && k < kSlots && s.slots[k].drawn_ok && s.slots[k].proj[0] > 0 && s.slots[k].proj[5] > 0) {
            const Slot& sl = s.slots[k];
            XrPosef e = sl.drawn;
            if (sl.eyes_mode) {
                float right[3];
                const float ax[3] = {1, 0, 0};
                qrot(e.orientation, ax, right);
                e.position.x += right[0] * sl.eye_shift[0], e.position.y += right[1] * sl.eye_shift[0], e.position.z += right[2] * sl.eye_shift[0];
            }
            title_window.eye = e, title_window.tan_x = 1 / sl.proj[0], title_window.tan_y = 1 / sl.proj[5], title_window.pose_ok = true;
            title_window.from_slot = true;
        } else if (lk.owns_lock()) {   // (no depth copied at the title, so no drawn pose: the user's 28d730e2 never took this view.
            // The head pose the game was last given (hookshot_vr_head) and the tangents it draws the title with, the left eye's
            // along its right in true stereo)
            std::unique_lock pk(s.pose_mu, std::try_to_lock);
            if (pk.owns_lock() && s.pose_seq && s.fov_tan_x > .1f && s.fov_tan_y > .1f) {
                XrPosef e = s.poses[s.pose_seq % kPoses].pose;
                if (opts.vr_stereo == 4 && eyes_frame()) {
                    float right[3];
                    const float ax[3] = {1, 0, 0};
                    qrot(e.orientation, ax, right);
                    const float h = -eyes_half();
                    e.position.x += right[0] * h, e.position.y += right[1] * h, e.position.z += right[2] * h;
                }
                title_window.eye = e, title_window.tan_x = s.fov_tan_x, title_window.tan_y = s.fov_tan_y, title_window.pose_ok = true;
                title_window.from_slot = false;
            }
        }
    }
    if (!title_window.pose_ok) {
        return false;
    }
    const VkImageUsageFlags out_use = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (!make_image(title_window.out, VK_FORMAT_R8G8B8A8_UNORM, out_use, 2048, 2048) ||
        !make_image(title_window.out_srgb, VK_FORMAT_R8G8B8A8_SRGB,
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 2048, 2048))
        return false;
    // (the part written: the window's shape, at most 2048 on its longer side)
    const float aspect = (float)w / (float)h;
    const uint32_t ow = aspect >= 1 ? std::min<uint32_t>(w, 2048) : std::max<uint32_t>(2, (uint32_t)(std::min<uint32_t>(h, 2048) * aspect));
    const uint32_t oh = aspect >= 1 ? std::max<uint32_t>(2, (uint32_t)(ow / aspect)) : std::min<uint32_t>(h, 2048);
    // (cropped to the window's shape: the picture's full width when the window is the wider, else its full height)
    const float tx = title_window.tan_x, ty = title_window.tan_y;
    const float wtx = aspect >= tx / ty ? tx : ty * aspect, wty = aspect >= tx / ty ? tx / aspect : ty;
    float push[32]{};
    const XrPosef& e = title_window.eye;
    float ax[3], ay[3], az[3];
    const float x1[3] = {1, 0, 0}, y1[3] = {0, 1, 0}, z1[3] = {0, 0, 1};
    qrot(e.orientation, x1, ax), qrot(e.orientation, y1, ay), qrot(e.orientation, z1, az);
    VkImageView panel_view = VK_NULL_HANDLE;
    float mode = 0, du = -1, dv = 0;
    XrPosef pp{};
    float pw = 0, ph = 0;
    {
        std::lock_guard lk(title.mu);
        if (const MenuSlot* sl = newest_slot(title.slots, kPanelSlots); sl && sl->color.view && title.anchored) {
            panel_view = sl->color.view, pp = title.pose, pw = title.width, ph = title.height;
            mode = title_cut_out() ? 1.0f : 2.0f;
            std::lock_guard pk(title.pointer_mu);
            if (title.pointing) du = title.u, dv = title.v;
        }
    }
    float pr[3], pu[3];
    qrot(pp.orientation, x1, pr), qrot(pp.orientation, y1, pu);
    const float vals[32] = {e.position.x, e.position.y, e.position.z, panel_view ? mode : 0.0f,
                            ax[0], ax[1], ax[2], tx, ay[0], ay[1], ay[2], ty, az[0], az[1], az[2], du,
                            pp.position.x, pp.position.y, pp.position.z, pw * .5f, pr[0], pr[1], pr[2], ph * .5f,
                            pu[0], pu[1], pu[2], dv, wtx, wty, (float)ow, (float)oh};
    std::memcpy(push, vals, sizeof push);
    memory_barrier(cmd);
    barrier(cmd, title_window.out.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    const VkDescriptorImageInfo ii[3] = {{VK_NULL_HANDLE, title_window.out.view, VK_IMAGE_LAYOUT_GENERAL},
                                         {s.linear, eye.view, VK_IMAGE_LAYOUT_GENERAL},
                                         {s.linear, panel_view ? panel_view : eye.view, VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet wr[3];
    for (int i = 0; i < 3; i++) {
        wr[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wr[i].dstBinding = (uint32_t)i, wr[i].descriptorCount = 1;
        wr[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        wr[i].pImageInfo = &ii[i];
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, title_window.pipe);
    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, title_window.layout, 0, 3, wr);
    vkCmdPushConstants(cmd, title_window.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof push, push);
    vkCmdDispatch(cmd, (ow + 7) / 8, (oh + 7) / 8, 1);
    memory_barrier(cmd);
    // (the window's format: an 8-bit UNORM one shows its bytes as display-encoded, so ours go to it as they are; any other (sRGB,
    // or HDR's linear float) through the sRGB twin, whose blit decodes them. Through the twin on a UNORM window, the light was
    // written as bytes, three times too dark: the user's "darkness filter" on the PC at the logo, 1 Dec)
    const VkFormat wf = dev.swap_format;
    const bool raw = wf == VK_FORMAT_B8G8R8A8_UNORM || wf == VK_FORMAT_R8G8B8A8_UNORM || wf == VK_FORMAT_A8B8G8R8_UNORM_PACK32;
    if (!raw) {
        barrier(cmd, title_window.out_srgb.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy cp{};   // (bytes as they are: display-encoded, read as sRGB by the blit)
        cp.srcSubresource = cp.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        cp.extent = {ow, oh, 1};
        vkCmdCopyImage(cmd, title_window.out.image, VK_IMAGE_LAYOUT_GENERAL, title_window.out_srgb.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
        barrier(cmd, title_window.out_srgb.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    }
    VkImageBlit b{};
    b.srcSubresource = b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    b.srcOffsets[1] = {(int32_t)ow, (int32_t)oh, 1};
    b.dstOffsets[1] = {(int32_t)w, (int32_t)h, 1};
    vkCmdBlitImage(cmd, raw ? title_window.out.image : title_window.out_srgb.image,
                   raw ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b,
                   VK_FILTER_LINEAR);
    memory_barrier(cmd);
    return true;
}

/// Whether any panel may be up now (before anything is recorded: nothing at all is done without one)
bool any_panel_up() {
    return (title.scene.load(std::memory_order_acquire) && title_ms() - title.picture_at.load(std::memory_order_acquire) < 500) ||
           radial_mirror.showing() || wrist_mirror.showing() ||
           (panel.visible.load(std::memory_order_acquire) && panel.open.load(std::memory_order_acquire));
}

/// (gpu/vk/vk_replay.cpp present_image, the window's thread) the panels up now onto the window's image dst (w x h)
void panels_to_window(VkCommandBuffer cmd, VkImage dst, uint32_t w, uint32_t h) {
    if (!opts.vr_menu_on_pc || !active() || !cmd || !dst || w < 16 || h < 16 || !any_panel_up()) return;
    ::mkwvk::rec::boundary(::mkwvk::rec::B_DIRECT);   // (as menu_ready: records into the present's command buffer directly)
    static Image dot;   // (the pointers' dot: a small image of the menu's copper, made once, on this thread)
    static bool dot_cleared = false;
    if (!dot.image && make_image(dot, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, 4, 4))
        dot_cleared = false;
    memory_barrier(cmd);
    const bool title_in_3d = title_to_window(cmd, dst, w, h);   // (the 3D title: the left eye's view, its panel in it)
    PanelSource src[4];
    const int n = panel_sources(cmd, src, title_in_3d);
    if (!n) return;
    if (dot.image && !dot_cleared) {
        barrier(cmd, dot.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        const VkClearColorValue copper{{.95f, .74f, .55f, 1}};
        const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, dot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &copper, 1, &range);
        barrier(cmd, dot.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
        dot_cleared = true;
    }
    memory_barrier(cmd);
    for (int i = 0; i < n; i++) {
        const PanelSource& p = src[i];
        if (!p.w || !p.h || !p.image) continue;
        const float scale = std::min(w * p.fit / p.w, h * p.fit / p.h);   // (its aspect kept)
        const int32_t dw = std::max<int32_t>(2, (int32_t)(p.w * scale)), dh = std::max<int32_t>(2, (int32_t)(p.h * scale));
        const int32_t margin = (int32_t)(h * .04f);
        const int32_t x0 = p.place == PanelPlace::Right ? (int32_t)w - dw - margin : ((int32_t)w - dw) / 2;
        const int32_t y0 = p.place == PanelPlace::Right ? (int32_t)h - dh - margin : ((int32_t)h - dh) / 2;
        VkImageBlit b{};
        b.srcSubresource = b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        b.srcOffsets[1] = {(int32_t)p.w, (int32_t)p.h, 1};
        b.dstOffsets[0] = {x0, y0, 0}, b.dstOffsets[1] = {x0 + dw, y0 + dh, 1};
        vkCmdBlitImage(cmd, p.image, VK_IMAGE_LAYOUT_GENERAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
        if (!dot.image) continue;
        const int32_t r = std::max<int32_t>(3, (int32_t)(h * .006f));
        for (int k = 0; k < p.dots; k++) {
            const int32_t cx = x0 + (int32_t)(p.u[k] * dw), cy = y0 + (int32_t)(p.v[k] * dh);
            VkImageBlit d{};
            d.srcSubresource = d.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            d.srcOffsets[1] = {4, 4, 1};
            d.dstOffsets[0] = {std::clamp(cx - r, 0, (int32_t)w - 1), std::clamp(cy - r, 0, (int32_t)h - 1), 0};
            d.dstOffsets[1] = {std::clamp(cx + r, 1, (int32_t)w), std::clamp(cy + r, 1, (int32_t)h), 1};
            vkCmdBlitImage(cmd, dot.image, VK_IMAGE_LAYOUT_GENERAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &d, VK_FILTER_NEAREST);
        }
    }
    memory_barrier(cmd);
}
