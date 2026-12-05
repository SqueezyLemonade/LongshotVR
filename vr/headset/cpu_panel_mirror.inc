// LongshotVR: a CPU-drawn headset panel's picture kept for the PC window (VR menu > Headset > Menu on PC: vr/headset/pc_mirror.inc).
// The radial menus (vr/menu/radial_draw.inc) and the wrist HUD (vr/menu/wrist_draw.inc) draw their pictures on the CPU and copy
// them straight into their own OpenXR swapchains, which the window cannot read: each finished picture is also put here, and
// the window's present uploads it into an image of its own when it changed. Only while Menu on PC is on.
// Included by vr/headset/vk_vr.cpp among its private helpers, before radial_draw.inc. Not compiled on its own.
struct CpuPanelMirror {
    std::mutex mu;
    std::vector<uint8_t> px;          // (premultiplied RGBA, w x h)
    uint32_t w = 0, h = 0;
    uint64_t gen = 0;                 // (a new picture each time)
    std::atomic<int64_t> shown_at{0}; // (steady ms the headset last showed the panel)
    void put(const uint8_t* p, uint32_t pw, uint32_t ph) {
        if (!opts.vr_menu_on_pc || !p || !pw || !ph) return;
        std::lock_guard lk(mu);
        px.assign(p, p + (size_t)pw * ph * 4);
        w = pw, h = ph, gen++;
    }
    void shown() {
        shown_at.store(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(),
                       std::memory_order_release);
    }
    bool showing() const {
        const int64_t at = shown_at.load(std::memory_order_acquire), now =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        return at && now - at < 200;
    }
};
CpuPanelMirror radial_mirror, wrist_mirror;
