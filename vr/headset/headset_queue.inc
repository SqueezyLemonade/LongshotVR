// LongshotVR: the headset's queue: whose it is, and what may use it when.
// Included by vr/headset/vk_vr.cpp in the order shown there; not a separate compilation unit.
//
// Vulkan wants a queue used by one thread at a time, and OpenXR lets the runtime use the session's queue inside its calls
// (XR_KHR_vulkan_enable: xrBeginFrame, xrEndFrame, xrAcquireSwapchainImage, xrReleaseSwapchainImage; the session's and the
// swapchains' calls are held to the same here: runtimes submit their layout changes there).
//
// own: the family has two queues (NVIDIA's drivers): the headset's is index 1, nothing else submits there. The headset thread
//   holds s.queue_mu from xrBeginFrame to xrEndFrame; the renderer takes it for vkDeviceWaitIdle, which needs every queue
//   (vk_replay.cpp device_wait_idle_locked, with dev.present_mu held: that order).
// shared: the family has one queue (Mesa's and AMD's drivers, Intel's): the replay's own. Every submit and present of the
//   renderer's there is under dev.present_mu, so the headset's submits and the runtime's calls take it too, each call on its
//   own: never across a wait (xrWaitFrame, xrWaitSwapchainImage, our fence), so the renderer and its recorder thread wait a
//   call's length at most. s.queue_mu is then not used at all (the two are never held in the other order).
// RX_VR_QUEUE=shared takes the second way on a PC that has two queues, for tests and to compare.

/// Held for one call that uses a shared queue; nothing when the queue is the headset's own
struct SharedQueueHold {
    // (the recorder thread's parts: a submit of the headset's waits on the timeline for the frame it shows, which the GPU has
    // reached, so it needs none of the parts handed over since: the lock is taken without waiting for them)
    ::mkwvk::rec::Settled settled;
    std::unique_lock<QueueMutex> lk;
    SharedQueueHold() {
        if (s.queue_shared) lk = std::unique_lock(dev.present_mu);
    }
};

/// The headset's own queue, held for a whole frame (nothing when it is shared)
std::unique_lock<std::mutex> own_queue_hold() {
    return s.queue_shared ? std::unique_lock<std::mutex>() : std::unique_lock(s.queue_mu);
}

// (shared) the runtime's calls that may use the queue, each under the lock: these stand in for the loaded ones
#define XR_QUEUE_CALLS(X)                                                                                                      \
    X(xrBeginFrame, (XrSession a, const XrFrameBeginInfo* b), (a, b))                                                          \
    X(xrEndFrame, (XrSession a, const XrFrameEndInfo* b), (a, b))                                                              \
    X(xrAcquireSwapchainImage, (XrSwapchain a, const XrSwapchainImageAcquireInfo* b, uint32_t* c), (a, b, c))                  \
    X(xrReleaseSwapchainImage, (XrSwapchain a, const XrSwapchainImageReleaseInfo* b), (a, b))                                  \
    X(xrCreateSwapchain, (XrSession a, const XrSwapchainCreateInfo* b, XrSwapchain* c), (a, b, c))                             \
    X(xrDestroySwapchain, (XrSwapchain a), (a))                                                                               \
    X(xrCreateSession, (XrInstance a, const XrSessionCreateInfo* b, XrSession* c), (a, b, c))                                  \
    X(xrDestroySession, (XrSession a), (a))                                                                                   \
    X(xrBeginSession, (XrSession a, const XrSessionBeginInfo* b), (a, b))                                                      \
    X(xrEndSession, (XrSession a), (a))
#define XR_QUEUE_CALL(f, params, args)                                                                                         \
    PFN_##f f##_runtime = nullptr;                                                                                             \
    XRAPI_ATTR XrResult XRAPI_CALL f##_held params {                                                                           \
        SharedQueueHold hold;                                                                                                  \
        return f##_runtime args;                                                                                               \
    }
XR_QUEUE_CALLS(XR_QUEUE_CALL)
#undef XR_QUEUE_CALL

/// Before the session: the runtime's queue calls held, when the queue is shared
void hold_runtime_calls() {
    if (!s.queue_shared) return;
#define XR_QUEUE_HOLD(f, params, args) f##_runtime = f, f = f##_held;
    XR_QUEUE_CALLS(XR_QUEUE_HOLD)
#undef XR_QUEUE_HOLD
}
