// (OoT VR, true stereo) What the workers build first while an object's pipelines are missing. An object drawn each eye with the
// game's own pipelines (stereo_draw.inc VrFlatObject) asks its two-eye ones at each of its draws, two for a routed draw, and
// the game's own only when it is drawn, so in a new area every object's own pipeline stood behind all the two-eye ones asked
// before it, hundreds of them, and so did those of the draws into one-layer targets: a draw whose own was not ready was left out, for
// seconds (a cliff missing: 17 draws a frame for 32 s). Now each frame the own pipelines of the draws left out go to the queue's front, with the full-screen passes' (black or dark until theirs are built), then the
// two-eye ones of the objects drawn so this frame, in the order they are drawn. What is not in view is not hurried: it stays where
// it was queued. A draw may still be left out until its own pipeline is built: nothing is waited for, but no two-eye build not
// started yet goes before it.
// Included by stereo_draw.inc (before VrFlatFrame), so by vk_draw.cpp: jobs_hurry (vk_jobs.h) only.
constexpr size_t kHurryOwn = 64, kHurryTwins = 32;   // (a frame's, each once: the workers build a few a frame)
struct VrHurry {
    const std::atomic<bool>* own[kHurryOwn];
    const std::atomic<bool>* twins[kHurryTwins];
    size_t n_own = 0, n_twins = 0;
};
thread_local VrHurry vr_hurried;
template <size_t N>
inline void vr_hurry_note(const std::atomic<bool>* (&list)[N], size_t& n, const std::atomic<bool>& ready) {
    if (n < N && !ready.load(std::memory_order_acquire) && std::find(list, list + n, &ready) == list + n) list[n++] = &ready;
}
/// (a draw left out, or a full-screen pass) its pipeline goes before all the others'
inline void vr_hurry_own(const std::atomic<bool>& ready) { vr_hurry_note(vr_hurried.own, vr_hurried.n_own, ready); }
/// (an object drawn each eye this frame) its two-eye pipeline goes before those of objects not in view
inline void vr_hurry_twin(const std::atomic<bool>& ready) { vr_hurry_note(vr_hurried.twins, vr_hurried.n_twins, ready); }
/// (a frame's first draw into two-eye targets) the frame's before: the one hurried last is built first, so each list from its end,
/// the twins' first
inline void vr_hurry_frame() {
    for (size_t i = vr_hurried.n_twins; i-- > 0;) jobs_hurry(*vr_hurried.twins[i]);
    for (size_t i = vr_hurried.n_own; i-- > 0;) jobs_hurry(*vr_hurried.own[i]);
    vr_hurried.n_own = vr_hurried.n_twins = 0;
}

/// Draws left out of frames because neither way's pipeline was there, until none had been for two seconds' frames: the log says how
/// long an area took (the proof the order works, and what a player's log shows of holes)
struct VrLeftOut {
    uint64_t first = 0, last = 0;   // (frames)
    std::chrono::steady_clock::time_point began, ended;
    int frames = 0, draws = 0, most = 0, now = 0;
};
thread_local VrLeftOut vr_left_out;
constexpr uint64_t kLeftOutQuiet = 120;
inline void vr_left_out_note() {
    if (!vr_left_out.first) vr_left_out.began = std::chrono::steady_clock::now();
    vr_left_out.now++, vr_left_out.draws++;
}
inline void vr_left_out_frame(uint64_t frame) {   // (the frame before ended)
    VrLeftOut& l = vr_left_out;
    if (l.now) {
        if (!l.first) l.first = frame;
        l.last = frame, l.frames++, l.most = std::max(l.most, l.now), l.now = 0;
        l.ended = std::chrono::steady_clock::now();
    } else if (l.first && frame - l.last >= kLeftOutQuiet) {
        static std::atomic<int> told{0};
        if (told++ < 100)
            logf("vr: true stereo: draws left out (no pipeline yet, two-eye or the game's own): %d in %d frames over %.1f s, most %d in a "
                 "frame, none since", l.draws, l.frames, std::chrono::duration<double>(l.ended - l.began).count(), l.most);
        l = {};
    }
}
