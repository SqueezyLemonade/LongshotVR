# LongshotVR Alpha v1.0.0

HookshotVR on Longshot v3.2.0. *Ocarina of Time* in your VR headset, on your PC, in first or third person. This list is
everything new since the last HookshotVR release, **HookshotVR Alpha v1.0.2** (24 Nov 2026).

> **Unofficial. Not affiliated with Nintendo, the Hookshot project or the Longshot project. Bring your own legally
> obtained copy of the game.** LongshotVR contains no game files. The launcher builds the game on your PC from your copy.

## In short

- Alpha v1.0.0: LongshotVR, HookshotVR on Longshot v3.2.0
- A 3D title screen at your last save, and a new VR HUD
- True shielding, the Mirror Shield and the Megaton Hammer
- Trade items, boots, masks and the Lens from the wheels
- Grip Hold or Press, reticle options, Longshot settings in VR
- Copies your HookshotVR saves and settings, when you say so

## New

- **3D title screen.** The title opens in the world where your newest save stands, at its time of day, with the music the
  game plays there. The logo and file select float on a panel in front of you: point and pull the trigger to choose.
  With no save yet, it opens in the Lost Woods. Events › Title Screen › Title: 3D (default) or 2D.
- **A new VR HUD** in front of you instead of on the wrist: hearts, magic, rupees, keys, your worn mask and the map.
  Tap X to show or hide the map. It shows for 5 seconds after a load and when something changes, or always.
  Four corners or Split, and Adjust to move and resize it. General › HUD.
- **True shielding.** With the shield out, it blocks whatever its face points at, from any side, with no Z-target.
  Deku Nuts bounce back off it. Items › Shield › Shield guard: Always (default) or Trigger (the old way).
- **The Mirror Shield works from your VR shield.** Beams, sunlight, rocks and Twinrova's magic reflect from the shield
  you hold.
- **The Megaton Hammer in your hand.** Take it in either hand and swing it. It hits like the sword, from its face or its
  spike. One hand for now. Items › Hammer.
- **Equipment from the right wheel:** Iron Boots, Hover Boots, the Lens of Truth, the masks and the Echo Gem. Choose to put
  on, choose again to take off.
- **Trade items in your hand.** Weird Egg to Claim Check, and the masks, are on the item wheel and show in your hand as
  their own models. Hold one out to the person who takes it.
- **Grip: Hold or Press to toggle**, for each item. On Press to toggle, one squeeze takes the item and the next lets it go.
- **Reticle options** (Comfort › Reticle): shape, color, opacity, Spin or Pulse, and depth, with a live preview. Near is
  easier on the eyes in Stereo.
- **Longshot's settings in the headset**, as a window you place in the room and use with the laser. General › Longshot
  Settings. Back, or holding the VR menu button, returns to the VR menu. Settings the headset overrides show locked.
- **Headset picture rows:** Sharpness, Saturation and Gamma, for the picture in the headset. Graphics › Headset Picture.
- **Sword: New re-hit** (an experiment, on by default): a new swing can hit the same enemy again. Items › Sword.
- **Your HookshotVR saves and settings:** on its first start the launcher offers to copy them. Nothing is copied unless
  you say so.
- **Save backups** are made before each start.
- **Pause on Y:** tap Y to pause (first person), hold Y for the VR menu. With Menu button at Both sticks, tap both sticks.
  For players whose runtime keeps the left Menu button (SteamVR).

## Improved

- **Built on Longshot v3.2.0** instead of Hookshot. Longshot's own improvements come with it, such as Sprint and faster
  shader preparation.
- **Stereo runs smoother.** Fewer stutters, and in a new place, objects missing while Stereo prepares come back within
  about a second instead of up to half a minute.
- **Stereo uses less GPU** at high refresh rates: when the game has no new frame, the headset shows the last one again.
- **Stereo draws particles and effects for each eye.**
- **Longshot's colour vision correction and ReShade presets** reach both eyes in the headset.
- **A tidier VR menu:** each item has its own section with its Grip row. The laser highlights tabs and sections, and
  long lists scroll by dragging the list or its scrollbar. Longshot Settings is at the end of General, and Title Screen
  is under Events.
- **A headset-shaped picture:** the launcher picks the game's picture size from your headset the first time you play in
  VR, unless you have set your own Output resolution. Checked on one headset (a Quest 3).
- **First-person height is now set separately for adult and child Link** (VR menu, **General**, **Headset**).
- **New defaults,** chosen in the headset: the item wheels open in front of you, the aim reticle is larger (600%) and
  spins, the sword's New re-hit is on, the HUD is closer (1.13 m), Adult height's Auto is 155 cm (was 160), a new
  install's Child height is 145 cm, Link's body sits 10 cm behind you, and each eye is drawn at the picture's full size.
  Settings you have already saved are kept.
- **The VR menu opens** even when the game's window is hidden or minimised.
- **The grips are never the game's L or R any more,** so squeezing both no longer opens the game's quick select. Open the
  item wheel with a left stick click.
- **In first person, the left X shows the map** and no longer swings an attack.
- **With VR off,** the game runs as plain Longshot.
- **Bug reports** go to LongshotVR's issues.

## Fixed

- **Gear stays on your VR body:** the sword, shield, sheath, Ocarina and Goron Bracelet no longer float at the game's
  Link or go through doors ahead of you. Boots sit on your VR feet. The Lens and masks are hidden in first person.
  Biggoron's Sword is held by the hilt. New row: Items › Ocarina › Belt side.
- **Text boxes in Stereo** sit at a comfortable distance in both eyes, not at infinity (no more cross-eyed reading).
- **Slingshot and bow in third person:** a crash while aiming is guarded.
- **Stereo:** the ground mist sits at the right depth in each eye, and Navi's shadow is no longer doubled.
- **Stereo:** a frame that loses the right eye's picture shows as Mono instead of a warped picture.
- **First person:** the Deku Tree's spike trap, and other models drawn after Link's hair, no longer vanish and come back.
- **Ocarina in events:** when an event asks you to play in first person, you keep the first-person ocarina.
- **Sword hits after a change of age:** the VR sword hit nothing until the game was restarted.
- **Adult shields:** with the hookshot selected, drawing the sword as adult no longer makes the shield vanish.
- **Doors and talks** no longer wait while you hold the sword or shield.
- **Boomerang:** it lands back in your hand after a catch on Press to toggle, can be taken again while it is put away,
  and a quick trigger right after taking it out aims it.
- **Held items through a lag spike:** a long frame no longer makes your VR hand drop the sword or an item.
- **Bow and Slingshot:** no delay when you let go of a drawn shot.
- **The 3D title fills the headset at any picture shape:** at a 16:9 picture (a 16:9 Output resolution, such as a 1080p
  monitor's) it showed a small window in a black void.
- **A new game's opening movie** plays on the screen in front of you; it was black with only its subtitles, then filled
  the view.
- **Bombs:** a throw now goes the way your arm moved; a wrist roll at the end no longer pulls it to that hand's side or
  cuts it short.
- **Item wheels:** letting go of the stick no longer selects the item next to the one you pointed at.
- **The blank picture** sent while nothing is shown is now an ordinary image, for runtimes that hung on the old one
  (reported with SteamVR and a Pico 4; not tested on those).

## Not tested yet

We test on one setup: **Linux, an NVIDIA RTX 4070, a Quest 3 through WiVRn.** Not tested yet:

- **AMD and Intel Arc graphics.**
- **Other headsets and controllers** (Index, Vive, Windows Mixed Reality, Pico, the Steam Frame and others). Held items
  are placed for Quest Touch controllers. The other controllers' buttons are set from their makers' button maps and not
  tried: if you use one, please send your log's `vr: controllers:` lines.
- **Windows Mixed Reality** headsets need SteamVR as their OpenXR runtime (WMR's own has no Vulkan support).
- **SteamVR and Monado on Linux.**
- **Windows** and its runtimes (SteamVR, Meta's PC runtime, Virtual Desktop and others). On Windows we checked that it
  builds and plays flat under Wine (load, save, the menu), not in VR.

If you play on any of these, a report helps a lot, good or bad: [how to send a log](docs/vr-troubleshooting.md#how-to-send-a-log).

## Known issues

- **Meta's PC runtime** (Quest Link, Air Link, Rift): the picture is not confirmed ([help us test](docs/vr-test-meta.md)).
- **Stereo** can show white or stuck materials, and it stutters in a new place while it prepares.
- **Stereo:** mist in some areas can look blocky in the first session after starting a new game. Restarting the game clears
  it.
- **The Megaton Hammer** is one-handed for now.
- **Silver and Golden Gauntlets** still use the older placement.
- **Left hand:** the Boomerang's aim reticle sits a little to the left.
- Putting on a mask right after turning the Lens off can play the Lens take-off animation (looks only).
- **GPU profile:** if you turned it on in an older version, it stays on, and its row is hidden now. To turn it off,
  delete the line `gpu_profile=1` from `longshot_options.ini` ([where it is](docs/vr-install.md#saves-and-settings)).

The whole list is in [known issues](docs/vr-known-issues.md).
