// The steps that bring LongshotVR into Longshot. Edit by hand, keep the quotes.
// Write every line for a reader who has never seen the project.
//
// state:  "done" | "doing" | "todo"       (Done, In progress, Not started)
//         Done means merged into Longshot.
//         a step can also be "wait"       (Needs a decision)
// items:  parts are the steps of one change, as [name, state]. issues are
//         short lines. ref is a small label beside the name: the team
//         checklist's VR and FIX numbers, or Longshot's own number once merged.
window.longshotRoadmap = {
  "asOf": "2026-12-13",
  "areas": [
    {"name": "Launcher", "items": [
      {"name": "Start one play session in VR", "text": "Longshot can run a single session in VR without changing your saved settings.", "state": "doing", "ref": "VR-1",
       "parts": [["Written for Longshot", "done"], ["Automatic checks pass", "done"], ["Tested in a headset", "doing"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Play LongshotVR button in the launcher", "text": "One click in Longshot’s launcher starts the game in your headset.", "state": "doing", "ref": "VR-2",
       "parts": [["Written for Longshot", "done"], ["Automatic checks pass", "done"], ["Tested in a headset", "doing"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]}
    ]},
    {"name": "Display", "items": [
      {"name": "The game on a screen inside the headset", "text": "The first VR support in Longshot.", "state": "done", "ref": "#2595"},
      {"name": "Picture shapes for a headset", "text": "Taller, narrower pictures than a monitor uses, with the HUD kept in view.", "state": "todo", "ref": "VR-3",
       "parts": [["Written for Longshot", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Picture size taken from the headset", "text": "The game draws at the size your headset asks for.", "state": "doing", "ref": "VR-4",
       "parts": [["Works in LongshotVR", "done"], ["Where it runs in Longshot’s new renderer", "wait"], ["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Screen effects in the headset picture", "text": "", "state": "todo"},
      {"name": "Passthrough for Mixed Reality", "text": "See your room behind the game.", "state": "todo"}
    ]},
    {"name": "Head tracking", "items": [
      {"name": "Look around with your head", "text": "Head tracking, with a setting to choose a screen in the room or third person.", "state": "doing", "ref": "VR-5",
       "parts": [["Works in LongshotVR", "done"], ["How it fits Longshot’s new renderer", "wait"], ["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Detail stays steady as you turn", "text": "Models and shadows do not pop when your head moves.", "state": "doing", "ref": "VR-6",
       "parts": [["Works in LongshotVR", "doing"], ["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]}
    ]},
    {"name": "3D rendering", "items": [
      {"name": "Both eyes drawn together", "text": "Each eye gets its own picture, drawn in one pass.", "state": "doing", "ref": "VR-7",
       "parts": [["Works in LongshotVR", "done"], ["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Shadows, mist and particles in 3D", "text": "Effects line up correctly in each eye.", "state": "doing", "ref": "VR-8",
       "parts": [["Works in LongshotVR", "doing"], ["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]],
       "issues": ["Highlights and character shadows: two open bugs"]},
      {"name": "3D shaders prepared ahead of time", "text": "Less stutter the first time you see a place.", "state": "doing", "ref": "VR-9",
       "parts": [["Works in LongshotVR", "done"], ["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "DLSS and FSR for each eye", "text": "Upscaling stays sharp in 3D.", "state": "doing", "ref": "VR-10",
       "parts": [["Works in LongshotVR", "done"], ["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]}
    ]},
    {"name": "Controllers", "items": [
      {"name": "VR controllers work as a gamepad", "text": "Play with your headset’s controllers, and aim by moving them.", "state": "doing", "ref": "VR-11",
       "parts": [["Works in LongshotVR", "done"], ["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Long-press and combination buttons", "text": "For every controller, not only VR ones.", "state": "doing", "ref": "VR-12",
       "parts": [["Design agreed with Longshot", "done"], ["Written for Longshot", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]}
    ]},
    {"name": "Mod support", "items": [
      {"name": "Mods can hide parts of a character", "text": "Used to hide Link’s head in first person.", "state": "done", "ref": "#3868"},
      {"name": "Head and hand positions for mods", "text": "Other mods can read the headset and controllers, and make each controller vibrate.", "state": "todo", "ref": "VR-13",
       "parts": [["Written for Longshot", "todo"], ["Tested in a headset", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Mods can load a song", "text": "", "state": "doing", "ref": "FIX-5",
       "parts": [["Written", "done"], ["Checked against Longshot’s newest code", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Mod menus on a panel in the room", "text": "", "state": "todo"}
    ]},
    {"name": "Engine fixes", "items": [
      {"name": "Graphics cache keeps one copy of each shader", "text": "", "state": "done", "ref": "#3870"},
      {"name": "Texture memory limit follows the graphics driver", "text": "", "state": "doing", "ref": "FIX-1",
       "parts": [["Written", "done"], ["Checked against Longshot’s newest code", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Cleaner sun shadows on slopes", "text": "", "state": "doing", "ref": "FIX-2",
       "parts": [["Written", "done"], ["Checked against Longshot’s newest code", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Game files read before the shader cache at start", "text": "", "state": "doing", "ref": "FIX-3",
       "parts": [["Written", "done"], ["Checked against Longshot’s newest code", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Small renderer fixes", "text": "", "state": "doing", "ref": "FIX-4",
       "parts": [["Written", "done"], ["Checked against Longshot’s newest code", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]},
      {"name": "Memory tool works when the game runs under a wrapper", "text": "", "state": "doing", "ref": "FIX-6",
       "parts": [["Written", "done"], ["Checked against Longshot’s newest code", "todo"], ["Sent to Longshot", "todo"], ["Merged", "todo"]]}
    ]}
  ]
}
