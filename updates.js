window.longshotUpdates = {
  "asOf": "2026-12-13",
  "features": [
    ["OpenXR integration", "The OpenXR support change has merged into Longshot’s mod API work.", "Merged"],
    ["Longshot integration", "Work continues on moving VR features into Longshot’s Rust mod system.", "In development"],
    ["First person", "Head tracking, motion controls and item interactions are available in the VR build.", "Available"],
    ["Third person", "Use the original game camera with a headset and optional gamepad.", "Available"],
    ["Mixed Reality", "The launcher lists this mode as Window.", "Beta"],
    ["Meta PC runtime", "More testing is needed to confirm how menus and the game display through Quest Link and Rift.", "Needs testing"]
  ],
  "notes": [
    {"date":"2026-12-12","tag":"Development build","title":"VR menu positioning","text":"With Fixed in world selected, the menu stays where you opened it when you move your head. Longshot settings are now available in the last tab of the VR menu."},
    {"date":"2026-12-11","tag":"Development build","title":"Stereo rendering at startup","text":"The renderer now records which stereo pipelines it used so it can prepare them at the next launch. The goal is to reduce interruptions when revisiting an area."}
  ]
}
