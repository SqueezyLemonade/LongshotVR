// Hookshot VR: the VR menu's Sharpness, Saturation and Gamma, and the Colour vision correction row, on the game's finished picture.
//
// The desktop's Sharpness works in the window's scaling pass (gpu/vk/vk_framegen.cpp framegen_scale), after the headset has
// taken its copy (vr::present), so it never reached the headset. Here the slot's copy itself is changed, right after it is
// made: every way to the headset reads it (Mono's copy, From depth's and Stereo's warps, the flat screens, the Window view),
// both eyes alike, and the OpenXR layers (the VR menu, the wrist HUD, the marks) are not in it. The game's HUD is.
// With all of them neutral nothing is recorded or allocated and the headset's copy is the game's picture bit for bit.
//
// The correction (an Accessibility row of Longshot's, its saved key) was the window's present alone (vk_colour_vision.cpp); the
// layers outside the picture: colour_vision.inc.
//
// Order: sharpness, saturation, gamma, colour vision (shaders/vr_picture.comp), on the display-encoded 8-bit picture. Sharpness only in play:
// on a flat frame (a 2D menu, the title, a movie) the world screen scales the picture, and its text would ring.
//
// Included by vr/headset/vk_vr.cpp before frame_capture.inc; not a separate compilation unit.

// (the strongest Sharpness is half the desktop's lobe: at the full lobe a one-pixel checkerboard gains (1 + 4 x 0.1875) /
// (1 - 4 x 0.1875) = 7 times its contrast, at half of it 2.2 times, and in a headset, where the picture moves under every small
// head movement, that detail is what shimmers)
constexpr float kMaxSharpness = 0.5f;

struct PicturePush {
    uint32_t size[2]{};
    float sharpness = 0, saturation = 1, gamma = 1;
    int32_t colour_vision = 0;
};
/// What the rows ask (percent each); false: neutral, nothing to do
bool picture_push(int sharpness, int saturation, int gamma, int colour, bool sharpen, PicturePush& p) {
    p.sharpness = sharpen ? (float)std::clamp(sharpness, 0, 100) * .01f * kMaxSharpness : 0.0f;
    p.saturation = (float)std::clamp(saturation, 0, 200) * .01f;
    p.gamma = 100.0f / (float)std::clamp(gamma, 50, 150);   // (100%: exactly 1; more is brighter)
    p.colour_vision = colour_vision::enabled(colour) ? colour : 0;
    return p.sharpness > 0 || p.saturation != 1.0f || p.gamma != 1.0f || p.colour_vision;
}

struct Picture {
    VkDescriptorSetLayout set = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
    bool tried = false;
    Image out;   // (the changed picture, copied back; let go while all is neutral)
} picture;

bool picture_pipeline() {
    if (picture.pipe || picture.tried) return picture.pipe != VK_NULL_HANDLE;
    picture.tried = true;
    const VkDescriptorSetLayoutBinding b[2] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;   // (as the depth's copy: make_pipelines)
    dl.bindingCount = 2, dl.pBindings = b;
    const VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PicturePush)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pr;
    const VkShaderModule m = shader(VR_PICTURE_COMP_SPV, sizeof VR_PICTURE_COMP_SPV);
    if (m && vkCreateDescriptorSetLayout(dev.device, &dl, nullptr, &picture.set) == VK_SUCCESS) {
        pl.pSetLayouts = &picture.set;
        if (vkCreatePipelineLayout(dev.device, &pl, nullptr, &picture.layout) == VK_SUCCESS) {
            VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT, ci.stage.module = m, ci.stage.pName = "main";
            ci.layout = picture.layout;
            if (vkCreateComputePipelines(dev.device, VK_NULL_HANDLE, 1, &ci, nullptr, &picture.pipe) != VK_SUCCESS)
                picture.pipe = VK_NULL_HANDLE;
        }
    }
    if (m) vkDestroyShaderModule(dev.device, m, nullptr);
    if (!picture.pipe) logf("vr: picture: Sharpness, Saturation and Gamma could not be made: the game's picture as it is");
    return picture.pipe != VK_NULL_HANDLE;
}

/// Each present: the image the pass writes into let go while the rows are neutral (s.mu held; value: the frame being recorded)
void picture_idle(uint64_t value) {
    PicturePush p;
    if (!picture.out.image || picture_push(opts.vr_sharpness, opts.vr_saturation, opts.vr_gamma, menu_colour_vision_mode(), true, p)) return;
    s.retired_images.push_back({picture.out, value});
    picture.out = Image{};
}

/// A slot's picture (GENERAL, just copied) changed as the rows ask, in the replay's recording (s.mu held). sharpen: in play
void picture_adjust(VkCommandBuffer cmd, const Image& im, bool sharpen, uint64_t value) {
    PicturePush p;
    if (!picture_push(opts.vr_sharpness, opts.vr_saturation, opts.vr_gamma, menu_colour_vision_mode(), sharpen, p)) return;
    if (!picture_pipeline() || !replay_image(picture.out, VK_FORMAT_R8G8B8A8_UNORM,
                                             VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, im.w, im.h, value))
        return;
    p.size[0] = im.w, p.size[1] = im.h;
    const VkDescriptorImageInfo ii[2] = {{s.point, im.view, VK_IMAGE_LAYOUT_GENERAL},
                                         {VK_NULL_HANDLE, picture.out.view, VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet w[2];
    for (int i = 0; i < 2; i++) {
        w[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[i].dstBinding = (uint32_t)i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &ii[i];
    }
    barrier(cmd, picture.out.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    memory_barrier(cmd);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, picture.pipe);
    vkCmdPushDescriptorSetKHR(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, picture.layout, 0, 2, w);
    vkCmdPushConstants(cmd, picture.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof p, &p);
    vkCmdDispatch(cmd, (im.w + 7) / 8, (im.h + 7) / 8, 1);
    memory_barrier(cmd);
    VkImageCopy c{};
    c.srcSubresource = c.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.extent = {im.w, im.h, 1};
    vkCmdCopyImage(cmd, picture.out.image, VK_IMAGE_LAYOUT_GENERAL, im.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    memory_barrier(cmd);
    static int said = -1;
    const int now = p.colour_vision << 24 | opts.vr_sharpness << 16 | opts.vr_saturation << 8 | opts.vr_gamma;
    static int lines = 0;
    if (now != said && lines < 20)
        said = now, lines++, logf("vr: picture: sharpness %d%%, saturation %d%%, gamma %d%%, colour vision %d", opts.vr_sharpness,
                                opts.vr_saturation, opts.vr_gamma, p.colour_vision);
}
