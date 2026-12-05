// LongshotVR: the aim reticles' look, shared by every reticle we draw (VR menu, Items, Reticle): the first-person bow's and
// slingshot's (vr/game_layers.inc), the Boomerang's (vr/items/boomerang/boomerang_reticle.inc) and third person's for the
// slingshot, bow, hookshot and Boomerang (vr/items/aim/third_person_reticle.inc).
//
// Included by vr/headset/vk_vr.cpp after markers.inc (it uses the headset's helpers: swap_take, headset_record, barrier,
// cmd, headset_submit, memory_type, headset_gpu_free, qmul, s, opts). Not compiled on its own.
// - Shape: Classic (the game's own bow pointer, made at build time from the player's files: markers.inc's art), or one of
//   our own drawings: Dot, Ring, Cross, Ring dot. Each of ours has a dark outline, so it reads on snow and in a cave alike.
// - Color: White, Gold, Green, Red, Blue, Pink (Classic's white part takes it; its shadow stays dark). Opacity: 25-100%.
// - Animation: Off, Spin (it turns about its face, a quarter turn a second), Pulse (its size breathes 12% about once a
//   second). Both change only the quad's pose and size each frame: no new picture, nothing drawn again.
// - Depth (the first-person bow's and slingshot's, whose line runs from the bow hand): how far along the line it sits,
//   Near 3 m, Mid 6 m, Far 10 m (as before), at the same size to the eye. In Stereo the eyes meet on the reticle: one far
//   behind a near target doubles the target (or the reticle), so a player who mostly shoots close picks Near. Where the shot
//   lands is never guessed: the line is the arrow's own (vr/items/bow/bow_host.c). Third person's sits where the game's aim
//   says the shot lands already, the Boomerang's where it turns back.
// The picture (64 x 64, premultiplied) is composed on the CPU and uploaded to a swapchain of its own only when Shape, Color
// or Opacity change.

// ---- the picture: no headset or GPU needed (vr/tools/test.py check_reticle compiles from here) ---------------------------
constexpr int kReticlePx = 64;
enum { kReticleClassic = 0, kReticleDot, kReticleRing, kReticleCross, kReticleRingDot };
constexpr uint32_t kReticleColours[6] = {0xFFFFFF, 0xFFD34D, 0x5EE36A, 0xFF4D4D, 0x4DA6FF, 0xFF7AD9};   // (White .. Pink)
constexpr float kReticleDepths[3] = {3, 6, 10};   // (m along the bow's line: Near, Mid, Far)
struct ReticleLook {
    int shape = 0, colour = 0, opacity = 100;
    bool operator==(const ReticleLook& o) const { return shape == o.shape && colour == o.colour && opacity == o.opacity; }
};
/// The look the rows ask for, held to their ranges
ReticleLook reticle_look_of(int shape, int colour, int opacity) {
    return {std::clamp(shape, 0, 4), std::clamp(colour, 0, 5), std::clamp(opacity, 25, 100)};
}
/// One of our shapes' signed distance at (x, y), pixels from the middle (< 0 inside)
float reticle_sd(int shape, float x, float y) {
    const float r = std::hypot(x, y);
    const float dot = r - 5.5f, ring = std::fabs(r - 14) - 2.5f;
    if (shape == kReticleDot) return dot;
    if (shape == kReticleRing) return ring;
    if (shape == kReticleRingDot) return std::min(ring, r - 3.5f);
    // (the cross: four arms from 6 to 21 px out, 3 px thick, its middle open)
    const float ax = std::fabs(x), ay = std::fabs(y);
    auto arm = [](float along, float across) {
        const float qx = std::fabs(along - 13.5f) - 7.5f, qy = across - 1.5f;
        return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f);
    };
    return std::min(arm(ax, ay), arm(ay, ax));
}
/// The reticle's picture into px (kReticlePx square, RGBA premultiplied). classic: the game's pointer as 0..15 white and
/// shadow levels a pixel ([y][x][2]), or null (this build has none: a Ring then)
void reticle_compose(uint8_t* px, const ReticleLook& l, const uint8_t (*classic)[kReticlePx][2]) {
    const uint32_t c = kReticleColours[std::clamp(l.colour, 0, 5)];
    const float cr = ((c >> 16) & 255) / 255.0f, cg = ((c >> 8) & 255) / 255.0f, cb = (c & 255) / 255.0f;
    const float k = std::clamp(l.opacity, 25, 100) / 100.0f;
    const int shape = l.shape == kReticleClassic && !classic ? kReticleRing : l.shape;
    for (int y = 0; y < kReticlePx; y++)
        for (int x = 0; x < kReticlePx; x++) {
            float ink, edge;   // (the colour's cover and the outline's, 0..1)
            if (shape == kReticleClassic) {
                ink = classic[y][x][0] / 15.0f, edge = classic[y][x][1] / 15.0f * .75f;
            } else {
                const float sd = reticle_sd(shape, x + .5f - kReticlePx / 2.0f, y + .5f - kReticlePx / 2.0f);
                ink = std::clamp(.5f - sd, 0.0f, 1.0f);
                edge = std::clamp(.5f - (sd - 2), 0.0f, 1.0f) * .8f;   // (a 2 px dark outline round it)
            }
            const float a = (ink + (1 - ink) * edge) * k;
            uint8_t* p = px + ((size_t)y * kReticlePx + x) * 4;
            p[0] = (uint8_t)std::lround(cr * ink * k * 255), p[1] = (uint8_t)std::lround(cg * ink * k * 255);
            p[2] = (uint8_t)std::lround(cb * ink * k * 255), p[3] = (uint8_t)std::lround(a * 255);
        }
}
/// Animation (0 Off, 1 Spin, 2 Pulse) at t seconds: the turn about its face (radians) and the size's factor
void reticle_motion(int animation, double t, float* turn, float* scale) {
    *turn = 0, *scale = 1;
    if (animation == 1) *turn = (float)std::fmod(t * 1.5707963, 6.2831853);
    else if (animation == 2) *scale = 1 + .12f * (float)std::sin(t * 6.2831853 * 1.1);
}

// ---- the headset's part ----
struct ReticleArt {
    Eye eye;
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint8_t* pixels = nullptr;
    bool made = false, failed = false, have = false;
    ReticleLook shown;
} reticle_art;

/// The game's pointer (markers.inc's art, from the player's files) as white and shadow levels, once
const uint8_t (*reticle_classic())[kReticlePx][2] {
    static uint8_t levels[kReticlePx][kReticlePx][2];
    static bool made = false;
    if (!made) {
        made = true;
        const auto sample = [](const auto& mask, int x, int y) -> int {
            return x >= 0 && x < 32 && y >= 0 && y < (int)(sizeof(mask) / sizeof(mask[0])) ? mask[y][x] : 0;
        };
        for (int y = 0; y < kReticlePx; y++)
            for (int x = 0; x < kReticlePx; x++) {   // (as markers.inc composes it: the ten-metre pointer, four brackets round it)
                int white = sample(art::BowPointerTen_00, 16 + (x - 32) * 2, 16 + (y - 32) * 2);
                int shadow = sample(art::BowPointerTenSh_00, 16 + (x - 32) * 2, 16 + (y - 32) * 2);
                for (int side = 0; side < 4; side++) {
                    const int cx = side < 2 ? 32 : side == 2 ? 10 : 54, cy = side >= 2 ? 32 : side == 0 ? 10 : 54;
                    const int dx = x - cx, dy = y - cy;
                    const int sx = 16 + 2 * (side < 2 ? dx : dy), sy = 32 + 2 * (side < 2 ? dy : dx);
                    white = std::max(white, sample(art::BowPointer_00, sx, sy));
                    shadow = std::max(shadow, sample(art::BowPointerSh_00, sx, sy));
                }
                levels[y][x][0] = (uint8_t)((white + 8) / 17), levels[y][x][1] = (uint8_t)((shadow + 8) / 17);
            }
    }
    return levels;
}

bool reticle_make() {
    ReticleArt& r = reticle_art;
    if (r.made || r.failed) return r.made;
    r.failed = true;
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.usageFlags = XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT | XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    ci.format = swap_format;
    ci.sampleCount = 1;
    ci.width = ci.height = kReticlePx;
    ci.faceCount = ci.arraySize = ci.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(s.session, &ci, &r.eye.chain))) return false;
    uint32_t n = 0;
    xrEnumerateSwapchainImages(r.eye.chain, 0, &n, nullptr);
    r.eye.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN_KHR});
    xrEnumerateSwapchainImages(r.eye.chain, n, &n, (XrSwapchainImageBaseHeader*)r.eye.images.data());
    r.eye.w = r.eye.h = kReticlePx;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = (VkDeviceSize)kReticlePx * kReticlePx * 4;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateBuffer(dev.device, &bi, nullptr, &r.staging) != VK_SUCCESS) return false;
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev.device, r.staging, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = memory_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(dev.device, &ai, nullptr, &r.memory) != VK_SUCCESS ||
        vkBindBufferMemory(dev.device, r.staging, r.memory, 0) != VK_SUCCESS ||
        vkMapMemory(dev.device, r.memory, 0, bi.size, 0, (void**)&r.pixels) != VK_SUCCESS) return false;
    r.made = true, r.failed = false;
    return true;
}

/// The reticle's image as the rows ask now (composed and uploaded when they changed): its swapchain, or null (none yet)
XrSwapchain reticle_chain() {
    ReticleArt& r = reticle_art;
    if (!reticle_make()) return XR_NULL_HANDLE;
    const ReticleLook want = reticle_look_of(opts.vr_reticle_shape, opts.vr_reticle_colour, opts.vr_reticle_opacity);
    const XrSwapchain kept = r.have ? r.eye.chain : XR_NULL_HANDLE;   // (the picture as it was, while a new one cannot go up)
    if (r.have && want == r.shown) return r.eye.chain;
    if (!headset_gpu_free()) return kept;   // (a pending upload may read the staging memory)
    reticle_compose(r.pixels, want, reticle_classic());
    uint32_t index = 0;
    SwapTake take;
    if (!swap_take(take, {r.eye.chain}, &index, "reticle")) return kept;
    if (!headset_record()) return swap_give(take), kept;
    const VkImage img = r.eye.images[index].image;
    barrier(cmd, img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    region.imageExtent = {(uint32_t)kReticlePx, (uint32_t)kReticlePx, 1};
    vkCmdCopyBufferToImage(cmd, r.staging, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    barrier(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    if (!headset_submit(take, VK_NULL_HANDLE, 0, "reticle")) return kept;
    static int told = 0;
    if (told++ < 20) logf("vr: reticle: shape %d, colour %d, opacity %d%%", want.shape, want.colour, want.opacity);
    r.shown = want, r.have = true;
    return r.eye.chain;
}

/// A reticle's quad: our image, facing the head (turned about its face by Spin), at its place, its size (breathing by Pulse)
void reticle_quad(XrCompositionLayerQuad& q, XrSwapchain chain, const XrPosef& head, const XrVector3f& at, float size) {
    static const auto start = std::chrono::steady_clock::now();
    float turn, scale;
    reticle_motion(std::clamp(opts.vr_reticle_animation, 0, 2),
                   std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), &turn, &scale);
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    q.space = s.local;
    q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = chain;
    q.subImage.imageRect.extent = {kReticlePx, kReticlePx};
    q.pose.orientation = qmul(head.orientation, XrQuaternionf{0, 0, std::sin(turn / 2), std::cos(turn / 2)});
    q.pose.position = at;
    q.size = {size * scale, size * scale};
}
