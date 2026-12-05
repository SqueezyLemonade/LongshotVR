// LongshotVR: the headset's picture, as the renderer sees it: OpenXR on the back end's own Vulkan device. All the renderer needs
// to put its picture in a headset is here, and none of the game's: the Vulkan instance and device take the runtime's extensions,
// the device makes the headset a queue (or shares the game's), and each game frame's recording copies the scene's depth and the
// finished picture into a ring. A thread of its own runs the headset at its rate (vr/headset/). Off unless asked for at the start:
// then nothing here does more than a plain read (vr::on).
//
// Where each call is made: gpu/vk/vk_main.cpp (instance, device, queues, start, close), vk_draw.cpp (note_scene_draw, scene_done),
// vk_replay.cpp (present, queue_mutex, present_signal).
#pragma once

#include <cstdint>
#include <mutex>
#include <vector>
#ifdef _WIN32   // (as gpu/vk/vk_loader.h: vulkan.h with the Win32 surface, whichever of the two a file includes first)
#define VK_USE_PLATFORM_WIN32_KHR
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near   // (windows.h's empty 16-bit pointer macros: the VR code's near and far are distances)
#undef far
#endif
#include <vulkan/vulkan.h>

namespace mkwvk {
struct Texture;
namespace vr {

/// VR was asked for and the runtime answered (decided before the Vulkan instance: instance_extensions)
bool wanted();
/// VR's code in the draw replay runs at all: set once, before the device is made, when VR is asked for (or a research switch that
/// needs it). A plain read: with VR off every draw, buffer and texture passes our hooks by this one test (thread-locals and calls
/// there cost the replay 2-12% with VR off, measured on the Longshot port)
extern bool on_flag;
inline bool on() { return __builtin_expect(on_flag, 0); }
/// Before vkCreateInstance: the runtime's instance extensions added (false: no VR this run)
void instance_extensions(std::vector<const char*>& exts);
/// After the physical device is picked: whether the runtime drives this one (else no VR this run)
bool device_matches(VkPhysicalDevice physical);
/// The device's extensions: the runtime's added, when the GPU has them
void device_extensions(std::vector<const char*>& want, const std::vector<VkExtensionProperties>& have);
/// How many queues of the game's family to make: 2 with VR (the headset's is index 1) when the family has them, else 1, shared
/// with the replay (vr/headset/headset_queue.inc)
uint32_t queue_count(uint32_t family_queues);
/// The device is made (with the queues queue_count asked for): the headset's session
void device_created();
/// The device's own start-up submits are done (they take no lock: vk_coopmat.cpp): the headset thread starts
void start();
/// The headset's own queue (index 1 of the game's family; nothing to do with a shared one): held by the headset thread while it
/// and the OpenXR runtime submit to it (a frame, from xrBeginFrame to xrEndFrame), and by the renderer's vkDeviceWaitIdle
/// (vk_replay.cpp device_wait_idle_locked), which needs every queue of the device to itself
std::mutex& queue_mutex();
/// The headset is running: the copies below are wanted
bool active();
/// The game quits (vk_main.cpp mkwvk_close_asked): the session ended and destroyed, then the instance, 2 s at most
void close();
/// A draw into the scene's colour (vk_draw.cpp, beside the temporal upscalers' note): its camera and depth
void note_scene_draw(const Texture* color0, uint32_t width, uint32_t height, Texture* depth, uint64_t camera,
                     uint64_t camera_size);
/// The gameplay upscale's dispatch: the world is in the depth now. Its copy is recorded into cmd
void scene_done(VkCommandBuffer cmd);

/// The present of one of the game's frames (not a made one): the picture copied into the next slot, recorded into the frame's own
/// recording, whose submit signals the replay's timeline at value. src_eyes: src's texture has the right eye's layer (true stereo)
void present(VkCommandBuffer cmd, VkImage src, uint32_t sw, uint32_t sh, bool src_eyes, const int crop[4], uint64_t value);
/// The window's present's submit: the menu quads' timeline signal to add (false: none this present)
bool present_signal(VkSemaphoreSubmitInfo& out);

} // namespace vr
} // namespace mkwvk
