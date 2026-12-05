// LongshotVR: every VR setting: its key in longshot_options.ini, the value it changes (opts.vr_...), its range and step, its
// value's words and its help. The Insert menu shows none of them: they are on a page no row opens ("vr"), so they are loaded,
// saved and answered over the control bridge as every row, and the VR menu (vr/menu/vr_menu.inc) lays them out under names of
// its own and shows this help. A key here is the line players' files hold (tests/test_menu_ini_keys.py): the name a row had in
// Hookshot VR, so it stays what it is when a row is renamed. Built-in switches have no row: vr/menu/vr_options.inc. VR itself
// has no row either: it is decided at the start (HOOKSHOT_VR, else vr= in the options file: vr/headset/runtime_loader.inc asked).
#include "menu_module.h"

#ifndef MENU_LAYOUT_ONLY
#include "vk_vr.h"   // (calibrate_wrists)
#include "vk_menu.h"   // (menu_inventory_toggle)
#endif

#include <algorithm>
#include <string>

namespace mkwvk {
// (VR menu, Debug: Trade) the trade items by their Inventory labels (gpu/vk/oot_cheat_items.h), AssignableItem 31 to 44
constexpr const char* kVrTradeLabels[14] = {"Weird Egg", "Cucco", "Zelda's Letter", "Pocket Egg", "Pocket Cucco", "Cojiro",
                                            "Odd Mushroom", "Odd Potion", "Poacher's Saw", "Broken Sword", "Prescription",
                                            "Eyeball Frog", "Eye Drops", "Claim Check"};

namespace {
#include "../../../vr/menu/vr_values_menu.inc"
} // namespace

/// (VR menu, HUD: Reset) Adjust's places back to their defaults (vr/menu/vr_options.inc)
static void vr_hud_reset() {
    for (int* v : {&opts.vr_hud_panel_yaw, &opts.vr_hud_panel_pitch, &opts.vr_hud_a_yaw, &opts.vr_hud_a_pitch, &opts.vr_hud_b_yaw, &opts.vr_hud_b_pitch}) *v = 0;
    opts.vr_hud_panel_distance = opts.vr_hud_a_distance = opts.vr_hud_b_distance = Options{}.vr_hud_panel_distance;
    opts.vr_hud_panel_size = opts.vr_hud_a_size = opts.vr_hud_b_size = 100;
}

MENU_MODULE(vr) {
    menu::page("vr")
        .row({.key = "view", .label = "View",
              .help = "Third person keeps the game's orbit camera. First person places the view at Link's eyes.",
              .value = &opts.vr_mode, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_mode(v)); }})
        .row({.key = "window_view", .label = "Window view",
              .help = "View's third choice: third person seen through a frame fixed in your room.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_window, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "window_background", .label = "Window background",
              .help = "Around the window: dark, or your room where the headset's runtime offers passthrough.",
              .value = &opts.vr_window_room, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_window_room(v)); }})
        .row({.key = "place_window", .label = "Place window",
              .help = "Places the window in front of you again.",
              .value = &opts.vr_window_place, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_recenter(v)); }})
        .row({.key = "window_width", .label = "Window width",
              .help = "The window's width.",
              .value = &opts.vr_window_width, .lo = 20, .hi = 300, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "window_16_by_9", .label = "Window 16 by 9",
              .help = "The window's height follows its width at 16:9. Off: set its height yourself.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_window_169, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "window_height", .label = "Window height",
              .help = "The window's height, with Keep 16:9 off.",
              .value = &opts.vr_window_height, .lo = 10, .hi = 200, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "window_roundness", .label = "Window roundness",
              .help = "Rounds the window's corners: none is a rectangle, all the way an oval (a circle when it is "
                      "square).",
              .value = &opts.vr_window_round, .lo = 0, .hi = 100, .step = 5, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "window_feather", .label = "Window feather",
              .help = "Softens the window's edge.",
              .value = &opts.vr_window_feather, .lo = 0, .hi = 100, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_mm(v)); }})
        .row({.key = "window_tilt", .label = "Window tilt",
              .help = "Tilts the window: more leans its top away from you.",
              .value = &opts.vr_window_tilt, .lo = -45, .hi = 45, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_degrees(v)); }})
        .row({.key = "window_distance", .label = "Window distance",
              .help = "How far ahead of you the window is placed.",
              .value = &opts.vr_window_distance, .lo = 40, .hi = 300, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "move_window", .label = "Move window",
              .help = "Point a controller's laser at the window, hold the trigger and drag it; the stick pushes it "
                      "away or pulls it closer. Its corner dots resize it, the dots inside them round it. B or Y ends.",
              .value = &opts.vr_window_move, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_recenter(v)); }})
        .row({.key = "window_eye_camera", .label = "Window eye camera",
              .help = "Experimental. The game's camera looks from where you are to the window's middle, so stepping "
                      "far to a side still shows the world through it, from that side. Off: the camera keeps the "
                      "window's own direction.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_window_eye_camera, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "window_back_panel", .label = "Window back panel",
              .help = "Behind the window: a dark panel where it is. Off: nothing there, the room or dark.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_window_back, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "movement_direction", .label = "Movement direction",
              .help = "First person only. Camera follows the right-stick heading; Headset moves Link where you are "
                      "looking.",
              .value = &opts.vr_move_head, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_move(v)); }})
        .row({.key = "first-person_height", .label = "First-person height",
              .help = "First person: adult Link's eye height (Auto: 155 cm). Adjust this if the view is too high or low.",
              .value = &opts.vr_height, .lo = 0, .hi = 220, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_height(v)); }})
        .row({.key = "first-person_height_child", .label = "First-person height child",
              .help = "First person: child Link's eye height. Auto: Adult height scaled to his size.",
              .value = &opts.vr_height_child, .lo = 0, .hi = 200, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_height(v)); }})
        .row({.key = "body_alignment", .label = "Body alignment",
              .help = "Moves Link's body ahead of or behind the headset in first person. Stand naturally, Recenter "
                      "view, then adjust until his torso is under you.",
              .value = &opts.vr_body_depth, .lo = -50, .hi = 50, .step = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_body_depth(v)); }})
        .row({.key = "recentre", .label = "Recentre",
              .help = "Makes the way you look now straight ahead.",
              .value = &opts.vr_recenter, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_recenter(v)); }})
        .row({.key = "3d", .label = "3D",
              .help = "Mono: both eyes see the same picture (no 3D, the lightest). Stereo: the game draws each eye in "
                      "every frame (exact 3D, heavier).",
              .value = &opts.vr_stereo, .lo = 0, .hi = 4, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_stereo(v)); },
              .on_change = [](int v) { opts.vr_stereo = opts.vr_3d_of(v); }})
        .row({.key = "3d_strength", .label = "3D strength",
              .help = "How far apart the eyes are in the game: 100% is your own. More makes the world look smaller.",
              .value = &opts.vr_depth_scale, .lo = 0, .hi = 300, .step = 10, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "near_depth", .label = "Near depth",
              .help = "From depth: how far things near you stand out. Low keeps the gaps beside your hands and sword "
                      "small; Full is all of it.",
              .value = &opts.vr_near_depth, .lo = 0, .hi = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_near_depth(v)); }})
        .row({.key = "3d_quality", .label = "3D quality",
              .help = "How finely each eye searches the depth: more is cleaner at edges and costs more of the GPU.",
              .value = &opts.vr_quality, .lo = 8, .hi = 64, .step = 8, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_steps(v)); }})
        .row({.key = "eye_resolution", .label = "Eye resolution",
              .help = "Each eye's image at most this tall: smaller costs less of the GPU.",
              .value = &opts.vr_eye_height, .lo = 0, .hi = 4320, .step = 360, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_eye(v)); }})
        .row({.key = "vr_sharpness", .label = "VR sharpness",
              .help = "", .value = &opts.vr_sharpness, .lo = 0, .hi = 100, .step = 5, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "vr_saturation", .label = "VR saturation",
              .help = "", .value = &opts.vr_saturation, .lo = 0, .hi = 200, .step = 5, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "vr_gamma", .label = "VR gamma",
              .help = "", .value = &opts.vr_gamma, .lo = 50, .hi = 150, .step = 5, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "detail_distance", .label = "Detail distance",
              .help = "How far models keep their detail. Switch 2 matches the console at every distance; High and "
                      "Ultra keep it about 1.5 and 2 times further, for more of the GPU.",
              .value = &opts.vr_detail, .lo = 0, .hi = 4, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_distance(v)); }})
        .row({.key = "foliage_distance", .label = "Foliage distance",
              .help = "How far grass, bushes and trees reach. Switch 2 matches the console; High and Ultra reach "
                      "further, for more of the GPU.",
              .value = &opts.vr_foliage, .lo = 0, .hi = 4, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_distance(v)); }})
        .row({.key = "show_hands", .label = "Show hands",
              .help = "A small square in each hand where the headset tracks the controllers: blue left, red right. A "
                      "test of the hands to check controller tracking independently of Link's arms.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_show_hands, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "trade_item", .label = "Trade item",
              .help = "Trade item to give or take",
              .value = &opts.vr_trade_pick, .lo = 0, .hi = 13, .preset_exempt = true,
              .text = [](int v) { return std::string(v >= 0 && v < 14 ? kVrTradeLabels[v] : ""); }})
        .row({.key = "toggle_item", .label = "Toggle item",
              .help = "Gives the trade item, or takes it",
              .value = &opts.vr_trade_toggle, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int) { return std::string("Toggle"); },
              .on_change = MENU_HOOK([](int) { menu_inventory_toggle(kVrTradeLabels[std::clamp(opts.vr_trade_pick, 0, 13)]); })})
        .row({.key = "arm_length", .label = "Arm length",
              .help = "Link's arms are shorter than most players'. Longer stretches his arms so his hands reach yours "
                      "at full stretch.",
              .value = &opts.vr_arm_length, .lo = 80, .hi = 160, .step = 5, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "calibrate_wrists", .label = "Calibrate wrists",
              .help = "Hold both hands ahead, palms facing each other and thumbs up, then press A. The captured "
                      "controller-to-wrist angles are saved and restored next time you play.",
              .value = &opts.vr_wrist_calibrate, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_calibrate(v)); },
              .on_change = MENU_HOOK([](int) { vr::calibrate_wrists(); })})
        .row({.key = "bow_size", .label = "Bow size",
              .help = "Scale of the held bow. Grip stays at the tracked controller.",
              .value = &opts.vr_bow_scale, .lo = 80, .hi = 200, .step = 5, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "bow_direction_preview", .label = "Bow reticle",
              .help = "First person: the hand-direction reticle while you hold the bow and its string (the game's own "
                      "reticle is always hidden then; not a ballistic impact predictor). Third person: while you aim "
                      "the slingshot, bow, hookshot or Boomerang, a reticle where the game's aim says the shot lands, "
                      "in place of the game's own.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_bow_preview, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "bow_string_hand_input", .label = "Bow string hand input",
              .help = "What grabs the string with the hand that is not holding the bow: its grip, its trigger, or "
                      "either. Independent of remapped game controls.",
              .value = &opts.vr_bow_string_trigger, .lo = 0, .hi = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_string_input(v)); }})
        .row({.key = "elemental_arrow_effects", .label = "Elemental arrow effects",
              .help = "First person: how strongly a fire, ice or light arrow's flames, frost and glow show on the "
                      "arrow on your VR string. 100: as the game draws them. 20 (the default): whole, with the target "
                      "still visible through them. 0: off.",
              .value = &opts.vr_arrow_fx_opacity, .lo = 0, .hi = 100, .step = 10, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "song_effects", .label = "Song effects",
              .help = "The game's effects when you play a song right (Saria's Song's leaves, ...), round you in first "
                      "person. Hidden: those within 4 m of you are left out while the song plays (other effects that "
                      "near too, for those seconds).",
              .value = &opts.vr_song_effects, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_shown(v)); }})
        .row({.key = "belt_side", .label = "Belt side",
              .help = "The ocarina's side of the VR belt",
              .value = &opts.vr_ocarina_side, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(v ? "Right" : "Left"); }})
        .row({.key = "boomerang_throw", .label = "Boomerang throw",
              .help = "Boomerang hand: hold the trigger of the hand that holds it to aim (the reticle along the "
                      "controller), let go to throw. Empty hand: point with the other hand; its trigger aims, letting "
                      "go throws. Headset: the holding hand's trigger aims where you look, letting go throws.",
              .value = &opts.vr_boomerang_throw, .lo = 0, .hi = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_boomerang_throw(v)); }})
        .row({.key = "bomb_throw", .label = "Bomb throw",
              .help = "Hold: a bomb is held while you squeeze, and thrown as you let go (best with wrist straps). "
                      "Press to toggle: a squeeze takes the bomb and it stays in your hand; the next squeeze throws it "
                      "with your arm's movement at that moment (squeeze with your hand still to drop it).",
              .value = &opts.vr_bomb_throw_mode, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_bomb_throw(v)); }})
        .row({.key = "bomb_aim", .label = "Bomb aim",
              .help = "Hand: throw bombs with your arm. Arc: while you hold a bomb, an arc from it shows where it would "
                      "land, and a ring lies on the ground there; point higher or lower to move it. Let go to throw it "
                      "along the arc. The trigger lights it, as with Hand.",
              .value = &opts.vr_bomb_aim, .lo = 0, .hi = 1, .preset_exempt = true,
              .shown = [] {   // (v1.0.0: research builds only, its ground ring unfinished; a player's is Hand)
#ifdef HOOKSHOT_VR_RESEARCH
                  return true;
#else
                  return false;
#endif
              },
              .text = [](int v) { return std::string(tx_vr_bomb_aim(v)); }})
        .row({.key = "sword_grip", .label = "Sword grip", .value = &opts.vr_grip_sword, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "deku_stick_grip", .label = "Deku Stick grip", .value = &opts.vr_grip_stick, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "boomerang_grip", .label = "Boomerang grip", .value = &opts.vr_grip_boomerang, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "hookshot_grip", .label = "Hookshot grip", .value = &opts.vr_grip_hookshot, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "bow_grip", .label = "Bow grip", .value = &opts.vr_grip_bow, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "slingshot_grip", .label = "Slingshot grip", .value = &opts.vr_grip_slingshot, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "bottle_grip", .label = "Bottle grip", .value = &opts.vr_grip_bottle, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "ocarina_grip", .label = "Ocarina grip", .value = &opts.vr_grip_ocarina, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "hammer_grip", .label = "Hammer grip", .value = &opts.vr_grip_hammer, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_grip(v)); }})   // (Hold, Press to toggle: openxr_controllers.inc grip_held)
        .row({.key = "bomb_size", .label = "Bomb size",
              .help = "How big bombs look. Your hand holds them by their drawn size; on the ground a resized bomb sits "
                      "slightly into or above it, as its collision keeps the game's size.",
              .value = &opts.vr_bomb_scale, .lo = 50, .hi = 150, .step = 5, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "bomb_throw_strength", .label = "Bomb throw strength",
              .help = "How fast a bomb leaves your hand: 100% is your hand's own speed. More throws further. Takes "
                      "effect at once.",
              .value = &opts.vr_bomb_throw, .lo = 50, .hi = 400, .step = 10, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "bomb_pull", .label = "Bomb pull",
              .help = "Hold an open hand out, its palm toward a bomb or a Bomb Flower out of reach: the one it faces "
                      "pulses. Squeeze the grip, and it flies into that hand. Bomb Flowers need the Goron's Bracelet, "
                      "and Link beside the plant.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_bomb_pull, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "bomb_pull_reach", .label = "Bomb pull reach",
              .help = "How far away a bomb can be pulled from.",
              .value = &opts.vr_bomb_pull_reach, .lo = 10, .hi = 80, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_decimetres(v)); }})
        .row({.key = "bomb_pull_aim", .label = "Bomb pull aim",
              .help = "How closely your palm must face a bomb to pull it: the angle either side of straight out of the "
                      "palm. Wider is easier to aim, narrower picks one bomb out of a group.",
              .value = &opts.vr_bomb_pull_cone, .lo = 3, .hi = 45, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cone(v)); }})
        .row({.key = "radial_menu_place", .label = "Radial menu place",
              .help = "Where the VR radial menu opens: At the hand, beside the controller you clicked; In front, in "
                      "front of you at chest height. Either way it stays where it opened while you look around.",
              .value = &opts.vr_radial_place, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_radial_place(v)); }})
        .row({.key = "swing_arc", .label = "Swing arc",
              .help = "First person, Sword hits on Blade: how far the tip of the blade must travel in one sweep for a "
                      "swing to count. More, only long swings hit; less, short flicks too.",
              .value = &opts.vr_swing_arc, .lo = 10, .hi = 60, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "swing_speed", .label = "Swing speed",
              .help = "First person, Sword hits on Blade: how fast the tip of the blade must move for a swing to "
                      "count. Your own motion in the room counts, not Link's running.",
              .value = &opts.vr_swing_speed, .lo = 10, .hi = 60, .step = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_tenths_ms(v)); }})
        .row({.key = "hammer_swing_arc", .label = "Hammer swing arc", .value = &opts.vr_hammer_arc, .lo = 10, .hi = 80, .step = 5,
              .preset_exempt = true, .text = [](int v) { return std::string(tx_vr_cm(v)); }})   // (vr/items/hammer/hammer_host.c)
        .row({.key = "hammer_swing_speed", .label = "Hammer swing speed", .value = &opts.vr_hammer_speed, .lo = 10, .hi = 60,
              .step = 2, .preset_exempt = true, .text = [](int v) { return std::string(tx_vr_tenths_ms(v)); }})
        .row({.key = "hit_buzz", .label = "Hit buzz",
              .help = "First person: a short buzz in the hand that holds the sword or the Deku Stick when it hits "
                      "something.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_hit_buzz, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "buzz_strength", .label = "Buzz strength",
              .help = "How strong the hit buzz is: 100% is the controller's strongest.",
              .value = &opts.vr_buzz_strength, .lo = 25, .hi = 100, .step = 25, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "new_re-hit", .label = "New re-hit",
              .help = "First person, Sword hits on Blade, an experiment: an enemy just hit can be hit again once the "
                      "blade has wound up, out and back, even inside the enemy. Off: hit again only after the blade has "
                      "left it.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_rehit, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "hit_point", .label = "Hit point",
              .help = "New re-hit: the point on the blade the wind-up is measured at.",
              .value = &opts.vr_rehit_point, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) {
                  static const char* const words[] = {"Tip", "Mid Blade", "Hilt", "Link's Hand"};
                  return std::string(words[v < 0 || v > 3 ? 1 : v]);
              }})
        .row({.key = "reset_distance", .label = "Reset distance",
              .help = "New re-hit: how far the Hit point must swing away from where it hit before it can hit again.",
              .value = &opts.vr_rehit_reset, .lo = 5, .hi = 60, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "register_distance", .label = "Register distance",
              .help = "New re-hit: once wound up, how far the Hit point must move again before the next hit counts.",
              .value = &opts.vr_rehit_register, .lo = 1, .hi = 20, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "hit_timer", .label = "Hit timer",
              .help = "New re-hit: the shortest time between two hits on the same enemy.",
              .value = &opts.vr_rehit_timer, .lo = 10, .hi = 100, .step = 5, .preset_exempt = true,
              .text = [](int v) {
                  char b[16];
                  snprintf(b, sizeof b, "%d.%02d s", v / 100, v % 100);
                  return std::string(b);
              }})
        .row({.key = "shield_guard", .label = "Shield guard",
              .value = &opts.vr_shield_guard, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_shield_guard(v)); }})
        .row({.key = "shield_when_guarding", .label = "Shield when guarding",
              .help = "First person, the shield in your hand: Arm, it stays along your forearm as Link wears it and "
                      "follows your hand; Guard turn, while you guard it turns in your fist to face where the fist "
                      "points; Fist, it faces where your fist points all the time.",
              .value = &opts.vr_shield_pose, .lo = 0, .hi = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_shield_pose(v)); }})
        // (the VR HUD, vr/menu/wrist_draw.inc: labels and values only, no help line, the user's own words in the VR menu. Wrist
        // HUD keeps the key it had as the wrist check HUD, on or off now; Wrist size is retired: Adjust sizes it)
        .row({.key = "wrist_hud", .label = "Wrist HUD", .help = "",   // (on or off: a Hookshot-era file's 2, Full, is on)
              .kind = menu::Kind::Toggle, .value = &opts.vr_wrist_hud, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "vr_hud_always", .label = "VR HUD always", .help = "",
              .kind = menu::Kind::Toggle, .value = &opts.vr_hud_always, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "vr_hud_on_value_change", .label = "VR HUD on value change", .help = "",
              .value = &opts.vr_hud_on_value_change, .lo = 0, .hi = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_hud_on_value_change(v)); }})
        .row({.key = "vr_hud_sword", .label = "VR HUD sword", .help = "",
              .kind = menu::Kind::Toggle, .value = &opts.vr_hud_sword, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "vr_hud_gear", .label = "VR HUD gear", .help = "",
              .kind = menu::Kind::Toggle, .value = &opts.vr_hud_gear, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "vr_hud_layout", .label = "VR HUD layout", .help = "",
              .value = &opts.vr_hud_layout, .lo = 0, .hi = 4, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_hud_layout(v)); },
              .on_change = [](int) { opts.vr_hud_panel_yaw = opts.vr_hud_panel_pitch = 0; }})   // (another corner: its own default spot)
        .row({.key = "vr_hud_adjust", .label = "VR HUD adjust", .help = "",
              .value = &opts.vr_hud_adjust, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_recenter(v)); }})
        .row({.key = "vr_hud_reset", .label = "VR HUD reset", .help = "",
              .value = &opts.vr_hud_reset, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_recenter(v)); },
              .on_change = [](int) { vr_hud_reset(); }})
        // (not in the VR menu: the map, turned on or off by the left X; Adjust's saved places, wrist_draw.inc hud_fields)
        .row({.key = "vr_hud_map", .label = "VR HUD map", .help = "",
              .value = &opts.vr_hud_map, .lo = 0, .hi = 1, .preset_exempt = true})
        .row({.key = "vr_hud_panel_yaw", .label = "VR HUD panel yaw", .help = "",
              .value = &opts.vr_hud_panel_yaw, .lo = -180, .hi = 180, .preset_exempt = true})
        .row({.key = "vr_hud_panel_pitch", .label = "VR HUD panel pitch", .help = "",
              .value = &opts.vr_hud_panel_pitch, .lo = -180, .hi = 180, .preset_exempt = true})
        .row({.key = "vr_hud_panel_distance", .label = "VR HUD panel distance", .help = "",
              .value = &opts.vr_hud_panel_distance, .lo = 30, .hi = 500, .preset_exempt = true})
        .row({.key = "vr_hud_panel_size", .label = "VR HUD panel size", .help = "",
              .value = &opts.vr_hud_panel_size, .lo = 30, .hi = 300, .preset_exempt = true})
        .row({.key = "vr_hud_split_a_yaw", .label = "VR HUD split A yaw", .help = "",
              .value = &opts.vr_hud_a_yaw, .lo = -180, .hi = 180, .preset_exempt = true})
        .row({.key = "vr_hud_split_a_pitch", .label = "VR HUD split A pitch", .help = "",
              .value = &opts.vr_hud_a_pitch, .lo = -180, .hi = 180, .preset_exempt = true})
        .row({.key = "vr_hud_split_a_distance", .label = "VR HUD split A distance", .help = "",
              .value = &opts.vr_hud_a_distance, .lo = 30, .hi = 500, .preset_exempt = true})
        .row({.key = "vr_hud_split_a_size", .label = "VR HUD split A size", .help = "",
              .value = &opts.vr_hud_a_size, .lo = 30, .hi = 300, .preset_exempt = true})
        .row({.key = "vr_hud_split_b_yaw", .label = "VR HUD split B yaw", .help = "",
              .value = &opts.vr_hud_b_yaw, .lo = -180, .hi = 180, .preset_exempt = true})
        .row({.key = "vr_hud_split_b_pitch", .label = "VR HUD split B pitch", .help = "",
              .value = &opts.vr_hud_b_pitch, .lo = -180, .hi = 180, .preset_exempt = true})
        .row({.key = "vr_hud_split_b_distance", .label = "VR HUD split B distance", .help = "",
              .value = &opts.vr_hud_b_distance, .lo = 30, .hi = 500, .preset_exempt = true})
        .row({.key = "vr_hud_split_b_size", .label = "VR HUD split B size", .help = "",
              .value = &opts.vr_hud_b_size, .lo = 30, .hi = 300, .preset_exempt = true})
        .row({.key = "hud_size", .label = "HUD size",
              .help = "The game's HUD, text boxes and menus, pulled toward the middle of your view: the picture fills "
                      "the whole headset view, and at 100% (as the game draws them) its edges are out of sight.",
              .value = &opts.vr_hud_size, .lo = 30, .hi = 100, .step = 5, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "sword_angle", .label = "Sword angle",
              .help = "First person: how far the Master Sword's blade leans forward from the game's own grip when held "
                      "in a VR hand. More points it ahead of the controller as you hold it naturally; less leans it "
                      "back toward your arm.",
              .value = &opts.vr_sword_angle, .lo = -45, .hi = 90, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_degrees(v)); }})
        .row({.key = "cutscene_view", .label = "Cutscene view",
              .help = "Talks, signs, Navi, chests, doors and arrivals stay in VR. In 3D: story cutscenes play in the "
                      "world around you, as 3D cutscenes says. Screen: on a screen in the room, where you faced when "
                      "they began. Flat: every event on the screen.",
              .value = &opts.vr_events, .lo = 0, .hi = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_events(v)); }})
        .row({.key = "3d_cutscenes", .label = "3D cutscenes",
              .help = "Story cutscenes In 3D, and a talk's shot of something far away: Director puts you at the game's "
                      "camera, with its cuts. Theatre seat keeps one place while the action stays near. Link's spot "
                      "keeps you where Link stood when it began. Follow Link keeps you in Link's eyes.",
              .value = &opts.vr_cinematic_view, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cinematic_view(v)); }})
        .row({.key = "cutscene_light", .label = "Cutscene light",
              .help = "Story cutscenes in 3D: the game lights each shot its own way. Auto keeps that at the game's "
                      "camera and holds the first shot's anywhere else; Every shot changes it at each cut; Held keeps "
                      "the first; Area's uses the place's own.",
              .value = &opts.vr_cinematic_light, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cinematic_light(v)); }})
        .row({.key = "screen_size", .label = "Screen size",
              .help = "How wide the screen for cutscenes, the title and menus is, where it opened.",
              .value = &opts.vr_cutscene_screen, .lo = 50, .hi = 110, .step = 10, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_width(v)); }})
        .row({.key = "re-align_after_events", .label = "Re-align after events",
              .help = "First person: when an event turns Link (talking, a door, a cutscene, arriving on a new map), "
                      "your view turns by as much, so Link still faces where you face and the stick moves him straight "
                      "ahead. Quick turn: a fast turn once the event is over; Snap at the end: at once; Follow Link: "
                      "your view turns with him during the event. After a flat cutscene or a load, and at a warp, it "
                      "is always at once. Off: your view keeps its heading (as before).",
              .value = &opts.vr_realign, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_realign(v)); }})
        .row({.key = "item_get_view", .label = "Item get view",
              .help = "First person: when you open a chest or pick up an item for the first time, the game turns Link "
                      "round to show it to its camera. Keep your view: your view does not turn with him (no 180 degree "
                      "snap). Turn with Link: as Re-align after events says, as before.",
              .value = &opts.vr_item_get_view, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_item_get_view(v)); }})
        .row({.key = "item_get", .label = "Item get",
              .help = "First person: the item you just got is shown in front of you, a little below your eyes, facing "
                      "you. Over your head: where the game holds it, over Link's head (yours in first person).",
              .value = &opts.vr_item_get, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_item_get(v)); }})
        .row({.key = "title", .label = "Title", .help = "",   // VR HOOK (the 3D title, vr/title3d: 3D or the game's 2D, at the next start)
              .value = &opts.vr_title, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_title(v)); }})
        .row({.key = "crawl_eye_height", .label = "Crawl eye height",
              .help = "First person: how high your view is while Link crawls, above the tunnel's floor. Auto: the "
                      "game's own (where its crawl camera sits, about 30 cm). Or a height: lower it if you see through "
                      "the tunnel's roof, raise it if you would rather look over Link's hands.",
              .value = &opts.vr_crawl_eye, .lo = 0, .hi = 60, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_height(v)); }})
        .row({.key = "bow_reticle_size", .label = "Bow reticle size",
              .help = "Size of the headset's aim reticles, first and third person (100% is the old size).",
              .value = &opts.vr_bow_reticle_size, .lo = 50, .hi = 600, .step = 25, .preset_exempt = true,
              .text = menu_text::percent})
        // (the aim reticles' look, vr/items/aim/reticle_art.inc: labels and values only, no help line)
        .row({.key = "reticle_shape", .label = "Reticle shape", .help = "",
              .value = &opts.vr_reticle_shape, .lo = 0, .hi = 4, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_reticle_shape(v)); }})
        .row({.key = "reticle_color", .label = "Reticle color", .help = "",
              .value = &opts.vr_reticle_colour, .lo = 0, .hi = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_reticle_colour(v)); }})
        .row({.key = "reticle_opacity", .label = "Reticle opacity", .help = "",
              .value = &opts.vr_reticle_opacity, .lo = 25, .hi = 100, .step = 25, .preset_exempt = true,
              .text = menu_text::percent})
        .row({.key = "reticle_animation", .label = "Reticle animation", .help = "",
              .value = &opts.vr_reticle_animation, .lo = 0, .hi = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_reticle_animation(v)); }})
        .row({.key = "reticle_depth", .label = "Reticle depth", .help = "",
              .value = &opts.vr_reticle_depth, .lo = 0, .hi = 2, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_reticle_depth(v)); }})
        .row({.key = "gpu_profile", .label = "GPU profile",
              .help = "Diagnostics: from the next start, the log names what the GPU spends each frame on (every 10 s). "
                      "Costs speed: it also makes the replay use one thread.",
              .kind = menu::Kind::Toggle, .value = &opts.vr_gpu_profile, .lo = 0, .hi = 1, .restart = true, .preset_exempt = true})
        .row({.key = "vr_menu_button", .label = "VR menu button",
              .help = "What opens and closes this menu, held half a second. Menu or Y: the left upper button, named Y "
                      "or B. Both sticks: both stick (or trackpad) clicks together. The left Menu button does it "
                      "either way, and F2 on the keyboard.",
              .value = &opts.vr_menu_button, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_menu_button(v)); }})
        .row({.key = "vr_menu_position", .label = "VR menu position",
              .help = "Where the VR menu floats. Fixed in world: where it opened, in front of you, and it stays there "
                      "while you look around or walk. Follows your head: it comes back in front of you once you turn "
                      "away from it.",
              .value = &opts.vr_menu_position, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_menu_position(v)); }})
        // (Longshot's own menu as a window in the room: where it opens, set by dragging it, vr/menu/settings_window.inc)
        .row({.key = "settings_window_width", .label = "Settings window width", .help = "",
              .value = &opts.vr_settings_width, .lo = 50, .hi = 300, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "settings_window_distance", .label = "Settings window distance", .help = "",
              .value = &opts.vr_settings_distance, .lo = 40, .hi = 300, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "settings_window_height", .label = "Settings window height", .help = "",
              .value = &opts.vr_settings_height, .lo = -100, .hi = 100, .step = 5, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_cm(v)); }})
        .row({.key = "menu_on_pc", .label = "Menu on PC", .help = "",   // VR HOOK (vr/headset/pc_mirror.inc)
              .value = &opts.vr_menu_on_pc, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(v ? "On" : "Off"); }})
        // (Comfort: labels and values only, no help line)
        .row({.key = "turn_style", .label = "Turn style",
              .value = &opts.vr_turn_style, .lo = 0, .hi = 1, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_turn_style(v)); }})
        .row({.key = "snap_angle", .label = "Snap angle",
              .value = &opts.vr_snap_angle, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_snap_angle(v)); }})
        .row({.key = "turn_speed", .label = "Turn speed",
              .value = &opts.vr_turn_speed, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_turn_speed(v)); }})
        .row({.key = "move_vignette", .label = "Move vignette",
              .value = &opts.vr_vignette_move, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_vignette(v)); }})
        .row({.key = "turn_vignette", .label = "Turn vignette",
              .value = &opts.vr_vignette_turn, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_vignette(v)); }})
        .row({.key = "air_vignette", .label = "Air vignette",
              .value = &opts.vr_vignette_air, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_vignette(v)); }})
        .row({.key = "carry_vignette", .label = "Carry vignette",
              .value = &opts.vr_vignette_carried, .lo = 0, .hi = 3, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_vignette(v)); }})
        .row({.key = "left_wrist_pitch", .label = "Left wrist pitch",
              .help = "Fine adjustment after wrist calibration.",
              .value = &opts.vr_wrist_l_pitch, .lo = -180, .hi = 180, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_degrees(v)); }})
        .row({.key = "left_wrist_yaw", .label = "Left wrist yaw",
              .help = "Fine adjustment after wrist calibration.",
              .value = &opts.vr_wrist_l_yaw, .lo = -180, .hi = 180, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_degrees(v)); }})
        .row({.key = "left_wrist_roll", .label = "Left wrist roll",
              .help = "Fine adjustment after wrist calibration.",
              .value = &opts.vr_wrist_l_roll, .lo = -180, .hi = 180, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_degrees(v)); }})
        .row({.key = "right_wrist_pitch", .label = "Right wrist pitch",
              .help = "Fine adjustment after wrist calibration.",
              .value = &opts.vr_wrist_r_pitch, .lo = -180, .hi = 180, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_degrees(v)); }})
        .row({.key = "right_wrist_yaw", .label = "Right wrist yaw",
              .help = "Fine adjustment after wrist calibration.",
              .value = &opts.vr_wrist_r_yaw, .lo = -180, .hi = 180, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_degrees(v)); }})
        .row({.key = "right_wrist_roll", .label = "Right wrist roll",
              .help = "Fine adjustment after wrist calibration.",
              .value = &opts.vr_wrist_r_roll, .lo = -180, .hi = 180, .preset_exempt = true,
              .text = [](int v) { return std::string(tx_vr_degrees(v)); }});
}

} // namespace mkwvk
