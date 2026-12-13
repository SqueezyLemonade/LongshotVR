// LongshotVR roadmap: what players can do. Edit by hand, keep the quotes.
// The steps into Longshot are in integration-data.js.
// Write every line for a reader who has never seen the project.
//
// state:  "done" | "doing" | "todo"       (Done, In progress, Not started)
//         a part can also be "wait"       (Needs a decision)
// mark:   "works" | "bugs" | "no" | "untested"
//
// tested: what is known about a setup, for every Done feature. A rule can
//         name an os, a runtime, a headset, or any mix. The most exact rule wins.
//         A setup no rule names shows as Untested.
// items:  parts are [name, state]. issues are short lines. setups are rules
//         like the ones in tested, for where one feature differs.
//         ref is a small label beside the name.
// group:  an entry with "group" and "items" in place of a name is a
//         drop-down that holds its own features. "open": true starts it open.
window.longshotRoadmap = {
  "asOf": "2026-12-13",
  "setup": {
    "os": ["Linux", "Windows"],
    "runtime": ["WiVRn", "SteamVR", "Monado", "Meta Quest Link", "Virtual Desktop"],
    "headset": ["Quest 3", "Quest 3S", "Quest 2", "Quest Pro", "Valve Index", "Steam Frame", "Pico 4", "HTC Vive", "Windows Mixed Reality", "Other"]
  },
  "tested": [
    {"os": "Linux", "runtime": "WiVRn", "headset": "Quest 3", "mark": "works", "note": "LongshotVR is built and tested on this setup."},
    {"os": "Windows", "mark": "untested", "note": "Builds and plays on the monitor. Not tried in a headset."},
    {"runtime": "Meta Quest Link", "mark": "untested", "note": "The picture in the headset is not confirmed."},
    {"runtime": "SteamVR", "headset": "Pico 4", "mark": "untested", "note": "A hang was reported. A fix is in, not confirmed."},
    {"headset": "Valve Index", "mark": "untested", "note": "Buttons come from the maker’s map. Held items are placed for Quest Touch."},
    {"headset": "Steam Frame", "mark": "untested", "note": "Buttons come from the maker’s map. Held items are placed for Quest Touch."},
    {"headset": "Pico 4", "mark": "untested", "note": "Buttons come from the maker’s map. Held items are placed for Quest Touch."},
    {"headset": "HTC Vive", "mark": "untested", "note": "Buttons come from the maker’s map. Held items are placed for Quest Touch."},
    {"headset": "Windows Mixed Reality", "mark": "untested", "note": "Needs SteamVR as its OpenXR runtime."}
  ],
  "areas": [
    {"name": "Views", "items": [
      {"name": "First Person", "text": "Your headset is the camera, with a full body and hands.", "state": "done",
       "parts": [["Head tracking", "done"], ["Full body", "done"], ["Hands follow the controllers", "done"], ["Room-scale walking", "todo"], ["Seated play", "todo"], ["Hand tracking without controllers", "todo"]],
       "issues": ["Body sinks on rolls and climbs", "Arms are too short", "View sits too high in crawl spaces"]},
      {"name": "Third Person", "text": "The game’s own camera in your headset.", "state": "done"},
      {"group": "Mixed Reality", "items": [
      {"name": "Window", "text": "Third person through a window in your room.", "state": "done",
       "parts": [["Move and place the window", "done"]],
       "issues": ["No aim reticle (fix in testing)"]},
      {"name": "Portal", "text": "A doorway from your room into the game’s world.", "state": "doing",
       "parts": [["Frame styles themed on dungeons", "todo"], ["Link walks in your room", "todo"]]},
      {"name": "Diorama", "text": "The world as a model in front of you.", "state": "doing",
       "parts": [["Zoom", "doing"], ["Round or square base", "doing"], ["Cut-away dungeons", "doing"], ["Roof cut-away slider", "doing"]]}
      ]},
      {"name": "3D title screen", "text": "The title opens in the world, where your newest save stands.", "state": "doing"}
    ]},
    {"name": "Camera and cutscenes", "items": [
      {"name": "First person camera", "text": "Walking direction and eye height follow you.", "state": "done",
       "issues": ["Turning around is slow", "Lock-on camera stops following", "View snaps when going through doors", "View faces the wrong way after cutscenes"]},
      {"name": "Recenter view", "text": "Face forward again from the VR menu.", "state": "done",
       "issues": ["Works only once (fix in testing)"]},
      {"name": "Cutscenes in VR", "text": "Choose how to watch them.", "state": "done",
       "parts": [["Viewing options", "done"], ["Steady lighting between shots", "done"], ["Fades instead of hard cuts", "todo"], ["Detail follows where you look", "todo"]]},
      {"name": "Conversations in 3D", "text": "Characters and text stay in the world.", "state": "done"},
      {"name": "Item pickup scenes", "text": "Finding an item, seen in VR.", "state": "done",
       "parts": [["Matching pose for child and adult", "todo"]]}
    ]},
    {"name": "Movement and comfort", "items": [
      {"name": "Turning and comfort vignettes", "text": "Snap or smooth turning, with optional vignettes.", "state": "done"},
      {"name": "Hand-directed movement", "text": "Walk where your hand points.", "state": "todo"},
      {"name": "Crawl spaces", "text": "Fade and move through, without the crawl.", "state": "todo"},
      {"name": "Climb with your hands", "text": "", "state": "todo"},
      {"name": "Lift and throw by hand", "text": "Pots, rocks and bushes.", "state": "todo"}
    ]},
    {"name": "Controls", "items": [
      {"name": "Motion controllers", "text": "Laid out for Quest Touch controllers. Others use their makers’ button layouts.", "state": "done"},
      {"name": "Gamepad in first person", "text": "", "state": "doing"},
      {"name": "Controller vibration", "text": "", "state": "done",
       "parts": [["Strength setting", "done"], ["Vibration on spin attacks and cutting grass", "doing"]]},
      {"name": "Item wheels", "text": "Pick items and equipment from two wheels.", "state": "done",
       "parts": [["Boots, Lens of Truth and masks on the wheel", "done"], ["Trade items on the wheel", "done"]]},
      {"name": "Grip style", "text": "Hold or press to grab, set for each item.", "state": "done"},
      {"name": "Controls guide in the headset", "text": "", "state": "doing"},
      {"name": "Button remapping", "text": "", "state": "todo"},
      {"name": "Left-handed mode", "text": "", "state": "todo"},
      {"name": "First-start tutorial", "text": "", "state": "todo"}
    ]},
    {"name": "Sword and shield", "items": [
      {"name": "Sword", "text": "Swing to attack.", "state": "doing",
       "parts": [["Master Sword in your hand", "done"], ["Repeated swings hit the same enemy", "done"], ["Draw the sword with a button", "todo"], ["Other swords", "todo"], ["Sword trail and glow effects", "todo"], ["Swing sensitivity setting", "todo"]],
       "issues": ["Swings register too easily", "One swing can hit several times"]},
      {"name": "Shield", "text": "Blocks whatever its face points at.", "state": "done",
       "parts": [["Blocks where it points", "done"], ["Deku Nuts bounce back", "done"], ["Shield without the sword", "todo"], ["Shield with the boomerang", "todo"]],
       "issues": ["Cannot block with the sword drawn", "Swinging the shield breaks pots"]},
      {"name": "Mirror Shield", "text": "Reflects light and magic from your arm.", "state": "done"},
      {"name": "Megaton Hammer", "text": "Take it in either hand and swing.", "state": "done",
       "parts": [["One-handed swing", "done"], ["Two-handed swing", "todo"]],
       "issues": ["Letting go starts an attack"]},
      {"name": "Deku Stick", "text": "", "state": "done"}
    ]},
    {"name": "Items", "items": [
      {"name": "Bow", "text": "Draw by the string.", "state": "done",
       "parts": [["Draw by the string", "done"], ["Cancel a shot by easing the string", "todo"], ["Fire, ice and light arrows", "todo"]],
       "issues": ["Two aim reticles show", "Shots land off target", "Arrow jumps aside at release"]},
      {"name": "Slingshot", "text": "Draw by the pouch.", "state": "done"},
      {"name": "Boomerang", "text": "Held in and caught by your hand.", "state": "done",
       "parts": [["Held in your hand", "done"], ["Throw with an arm motion", "todo"]],
       "issues": ["Left hand: the reticle sits a little to the left"]},
      {"name": "Bombs", "text": "Take one, light it, throw it with your arm.", "state": "done",
       "parts": [["Take out a bomb, or grab one nearby", "done"], ["Throw follows your arm", "done"], ["Arc preview for throws", "todo"], ["Visible bomb bag", "todo"], ["Bomb bag on either hip", "todo"], ["Put an unlit bomb away", "todo"]],
       "issues": ["Picked Bomb Flowers hang in the air", "Thrown bombs lose their texture"]},
      {"name": "Hookshot", "text": "", "state": "done",
       "parts": [["Aiming and firing options", "todo"]]},
      {"name": "Ocarina", "text": "Play the notes in first person.", "state": "done",
       "parts": [["Plays in first person", "done"], ["Choose which side of the belt", "done"], ["Returns to the belt after playing", "doing"], ["More places to wear it", "todo"]]},
      {"name": "Bottles", "text": "", "state": "done",
       "parts": [["Held in your hand", "done"], ["Catch things with a swing", "todo"], ["Contents visible in the bottle", "todo"]],
       "issues": ["Cork does not come off"]},
      {"name": "Trade items and masks", "text": "Shown in your hand.", "state": "done"},
      {"name": "Boots and Lens of Truth", "text": "Chosen from the equipment wheel.", "state": "done",
       "issues": ["Iron and Hover Boots flash black"]},
      {"name": "Aim reticle", "text": "", "state": "done",
       "parts": [["Color and shape", "done"], ["Size per item", "todo"]]},
      {"name": "Deku Nuts, Magic Beans and spells", "text": "Used from your hands.", "state": "todo"},
      {"name": "Rearrange items on your belt", "text": "", "state": "todo"}
    ]},
    {"name": "Menus and HUD", "items": [
      {"name": "VR menu", "text": "All VR settings inside the headset, with a laser pointer.", "state": "doing",
       "parts": [["Several ways to open it", "doing"], ["Stays where you opened it", "doing"], ["Longshot’s settings as a tab", "doing"], ["Cheats page", "todo"]],
       "issues": ["Some area names are missing"]},
      {"name": "VR HUD", "text": "Hearts, magic, rupees, keys and the map.", "state": "done",
       "parts": [["Distance setting", "done"], ["Remembers where you put it", "done"], ["HUD items worn on the body", "todo"]],
       "issues": ["Dragging a corner slips"]},
      {"name": "Dialogue boxes placed in the world", "text": "", "state": "todo"},
      {"name": "VR menus shown on the PC window", "text": "For streaming and recording.", "state": "doing"}
    ]},
    {"name": "Graphics and performance", "items": [
      {"name": "True 3D", "text": "Each eye gets its own picture, every frame.", "state": "doing",
       "parts": [["Lower GPU load at high refresh rates", "done"], ["Shaders prepared at startup", "doing"]],
       "issues": ["Some surfaces show white or frozen", "Stutter on first visiting an area"]},
      {"name": "PC window shows either eye, or both", "text": "For streaming and recording.", "state": "done"},
      {"name": "Ray tracing in VR", "text": "", "state": "todo"},
      {"name": "Performance guide", "text": "Recommended settings by GPU and CPU.", "state": "todo"}
    ]},
    {"name": "Platforms and testing", "items": [
      {"name": "Waiting for the headset at start", "text": "Started in VR without a headset, the game waits for it.", "state": "doing"},
      {"name": "Player guides", "text": "", "state": "doing"},
      {"name": "Windows in the headset", "text": "Needs testing.", "state": "todo"},
      {"name": "Meta’s PC runtime", "text": "Needs testing through Quest Link.", "state": "todo"},
      {"name": "AMD and Intel graphics", "text": "Needs testing.", "state": "todo"},
      {"name": "Native on the Quest", "text": "On hold.", "state": "todo"}
    ]}
  ]
}
