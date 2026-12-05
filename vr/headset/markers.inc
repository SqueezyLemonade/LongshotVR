// Hookshot VR: Controller markers (the aim reticles' picture: vr/items/aim/reticle_art.inc).
// Included by vr/headset/vk_vr.cpp in the order shown there; not a separate compilation unit.

/// Static controller markers (0 left, 1 right, 3 the palm socket): one colour each
bool make_marker(int h) {
    Eye& m = ctl.marker[h];
    if (ctl.marker_ready[h]) return true;
    if (!headset_gpu_free()) return false;
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.createFlags = XR_SWAPCHAIN_CREATE_STATIC_IMAGE_BIT;
    ci.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    ci.format = swap_format;
    ci.sampleCount = 1;
    const uint32_t size = 4;
    ci.width = ci.height = size;
    ci.faceCount = ci.arraySize = ci.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(s.session, &ci, &m.chain))) return false;
    uint32_t n = 0;
    xrEnumerateSwapchainImages(m.chain, 0, &n, nullptr);
    m.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
    xrEnumerateSwapchainImages(m.chain, n, &n, (XrSwapchainImageBaseHeader*)m.images.data());
    m.w = m.h = size;
    uint32_t index = 0;
    SwapTake take;
    // (a static image is acquired once: a failed one's chain is let go, made again at the next try, not left behind each frame)
    const auto drop_chain = [&] { xrDestroySwapchain(m.chain), m = Eye{}; };
    if (!swap_take(take, {m.chain}, &index, "marker")) return drop_chain(), false;
    if (!headset_record()) return swap_give(take), drop_chain(), false;
    const VkImage img = m.images[index].image;
    barrier(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkClearColorValue colour = h==3 ? VkClearColorValue{{.1f,1,.2f,1}} :
        h ? VkClearColorValue{{1.0f, 0.25f, 0.2f, 1.0f}} : VkClearColorValue{{0.2f, 0.5f, 1.0f, 1.0f}};
    const VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1, &range);
    barrier(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    const bool ok = headset_submit(take, VK_NULL_HANDLE, 0, "marker");
    ctl.marker_ready[h] = ok;
    if (ok) logf("vr: marker %d ready",h);
    return ok;
}

/// The marker of hand h as a quad layer in its grip space (false: not shown this frame)
bool hand_marker(int h, XrCompositionLayerQuad& q) {
    // (Show hands is the VR menu's Debug tab's: without it (a player build, or no HOOKSHOT_VR_DEBUG=1) an options file's
    // show_hands=1 from an earlier build draws nothing, since no row could turn it off)
#ifdef HOOKSHOT_VR_RESEARCH
    static const bool debug_tab = env_on("HOOKSHOT_VR_DEBUG");
#else
    static const bool debug_tab = false;
#endif
    if (!debug_tab || !opts.vr_show_hands || !ctl.attached || !ctl.now[h].valid || !make_marker(h)) return false;
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.space = ctl.grip_space[h];
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = ctl.marker[h].chain;
    q.subImage.imageRect.extent = {4, 4};
    q.pose.orientation = {-0.7071068f, 0, 0, 0.7071068f};   // (lying in the hand's palm plane, facing up)
    q.size = {0.05f, 0.05f};
    return true;
}
