// LongshotVR: the 3D title's panel, the calls vk_vr.h declares (title_panel.inc has the panel). Included by vr/headset/vk_vr.cpp
// after vr/menu/vr_menu_api.inc, in namespace vr (active() is defined by then); host_api.inc has the C calls into it.

/// The title's view is held (the host, each present) and the headset is running: its 2D layer goes on the panel
bool title_panel_on() { return active() && opts.vr && title.scene.load(std::memory_order_acquire); }

bool title_split_due() { return title.scene.load(std::memory_order_relaxed) && title.split_frame != texture_frame_no() && title_panel_on(); }

/// (vk_draw.cpp draw_one, outside a pass, before the frame's first blended draw into the 2D layer's image t) t's picture, the
/// finished 3D one, copied for the eyes, both eyes' layers, and t cleared to opaque black: the game's 2D draws then land on
/// black and the present takes them for the panel (title_panel.inc). Once a frame; nothing done while eyes[] is not made yet
/// at t's size (the present makes it: title_make_eyes) or t cannot be copied and cleared
void title_split(VkCommandBuffer cmd, Texture* t) {
    if (!title_panel_on() || !t || !t->image || t->samples != VK_SAMPLE_COUNT_1_BIT) return;
    const uint64_t frame = texture_frame_no();
    if (title.split_frame == frame) return;
    title.split_frame = frame;
    title.split_layers = 0;
    const int layers = t->vr_eyes ? 2 : 1;
    std::lock_guard lk(s.mu);
    title.want_w = t->width, title.want_h = t->height;
    /* (the eyes' copy holds the image's bytes as they are, in its own format read as UNORM: a blit from its sRGB format into a
       UNORM copy decoded it to linear, and the world went to about a third of its brightness from the logo on, the eyes' picture
       measured by the hub, w12; before a split the eyes take the presented image, whose bytes are display-encoded) */
    /* (and a linear float image, B10G11R11_UFLOAT (122) on this PC, the hub's w13: its values are light, not display-encoded
       like the presented image's bytes: blitted into an R8G8B8A8_SRGB image (the blit encodes it), then copied as bytes into the
       eyes' R8G8B8A8_UNORM copy, so the eyes read it as they read the presented image; a third of the brightness before) */
    const bool linear = t->format == VK_FORMAT_B10G11R11_UFLOAT_PACK32 || t->format == VK_FORMAT_R16G16B16A16_SFLOAT ||
                        t->format == VK_FORMAT_R32G32B32A32_SFLOAT || t->format == VK_FORMAT_E5B9G9R9_UFLOAT_PACK32;
    const VkFormat bytes = linear ? VK_FORMAT_R8G8B8A8_UNORM
                         : t->format == VK_FORMAT_R8G8B8A8_SRGB ? VK_FORMAT_R8G8B8A8_UNORM
                         : t->format == VK_FORMAT_B8G8R8A8_SRGB ? VK_FORMAT_B8G8R8A8_UNORM
                         : t->format == VK_FORMAT_A8B8G8R8_SRGB_PACK32 ? VK_FORMAT_A8B8G8R8_UNORM_PACK32 : t->format;
    title.want_format = bytes, title.want_encode = linear;
    const VkImageUsageFlags need = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if ((t->usage & need) != need) {
        if (!title.told_usage) title.told_usage = true, logf("vr: title 3D: the 2D layer's image cannot be copied and cleared (usage %#x): the menu stays in the picture", (unsigned)t->usage);
        return;
    }
    for (int l = 0; l < layers; l++) {
        if (!(title.eyes[l].image && title.eyes[l].w == t->width && title.eyes[l].h == t->height && title.eyes[l].format == bytes)) return;
        if (linear && !(title.enc[l].image && title.enc[l].w == t->width && title.enc[l].h == t->height)) return;
    }
    ::mkwvk::rec::boundary(::mkwvk::rec::B_DIRECT);   // (records into the frame's command buffer directly)
    memory_barrier(cmd);
    for (int l = 0; l < layers; l++) {
        barrier(cmd, title.eyes[l].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkImageCopy b{};   // (bytes as they are: a copy, never a blit's format conversion into the eyes' copy)
        b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, l ? t->layers : 0u, 1};   // (the right eye's layer after the image's own)
        b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        b.extent = {t->width, t->height, 1};
        if (linear) {   // (encoded first: a blit into R8G8B8A8_SRGB writes the light display-encoded)
            barrier(cmd, title.enc[l].image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkImageBlit e{};
            e.srcSubresource = b.srcSubresource, e.dstSubresource = b.dstSubresource;
            e.srcOffsets[1] = e.dstOffsets[1] = {(int32_t)t->width, (int32_t)t->height, 1};
            vkCmdBlitImage(cmd, t->image, VK_IMAGE_LAYOUT_GENERAL, title.enc[l].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &e,
                           VK_FILTER_NEAREST);
            barrier(cmd, title.enc[l].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
            b.srcSubresource.baseArrayLayer = 0;
            vkCmdCopyImage(cmd, title.enc[l].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, title.eyes[l].image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b);
        } else
            vkCmdCopyImage(cmd, t->image, VK_IMAGE_LAYOUT_GENERAL, title.eyes[l].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b);
        barrier(cmd, title.eyes[l].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL);
    }
    const VkClearColorValue black{{0, 0, 0, 1}};
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, VK_REMAINING_ARRAY_LAYERS};
    vkCmdClearColorImage(cmd, t->image, VK_IMAGE_LAYOUT_GENERAL, &black, 1, &range);
    memory_barrier(cmd);
    title.split_layers = layers;
}

/// (vk_draw.cpp draw_one) this frame's 2D layer is the title panel's (the split made)
bool title_split_now() {
    return title.scene.load(std::memory_order_relaxed) && title.split_frame == texture_frame_no() && title.split_layers > 0;
}
/// (vk_draw.cpp draw_one) whether a draw into the title's 2D layer is left out. The hub's w10 on c12c65ec: two blended UI
/// programs drew into the eyes' picture as the logo came (dc310f71db89f779 and fc10fab78898d67e at frames 3522-3524, the
/// panel's first picture at 3526): the split gives up while the eyes' copies are not made yet at the picture's size, so
/// blended draws are left out until it can be made (no UI in the eyes' picture, the panel a frame later). And dc310f71, drawn
/// first in each frame of the title's UI, is taken for its full-screen backdrop pane (I): faint but not black, it keyed to a
/// veil over the whole 4.4 m panel, the dark filter the user saw: left out at the title
bool title_2d_skip(uint64_t key, bool blended) {
    if (!title.scene.load(std::memory_order_relaxed)) return false;
    if (blended && !title_split_now() && !title.told_usage) return true;   // (an image that cannot be split: the menu stays in the picture)
    return key == 0xdc310f71db89f779ULL;
}


/// (the host's display.c, through rx_vr_title_pointer) where a hand points on the panel, and its trigger
bool title_pointer(float* u, float* v, bool* pressed) {
    std::lock_guard lk(title.pointer_mu);
    if (!title.pointing || title_ms() - title.pointer_at > 200) return false;
    *u = title.u, *v = title.v, *pressed = title.pressed;
    return true;
}
