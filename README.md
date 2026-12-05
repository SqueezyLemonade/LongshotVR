<p align="center">
  <img src="docs/images/longshotvr-banner.png" alt="LongshotVR" width="640">
</p>

<h1 align="center">LongshotVR</h1>

**LongshotVR is being merged into official [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot).** This repository is
a separate fork for proof of concept and testing while the VR code is rewritten into Longshot's Rust mod system. The first
piece, [OpenXR support](https://git.magicbean.dev/MagicBeanDev/Longshot/pulls/2595), is merged into Longshot's mod API work.
When the rewrite is done, VR comes with Longshot itself, and this fork will point there.

<p align="center"><b>An Unofficial VR Compatible Fork of Longshot</b></p>

<p align="center"><b>Play <i>Ocarina of Time</i> in your VR headset, on your PC. Linux and Windows. Alpha v1.0.0.</b></p>

<p align="center">
  <a href="#download">Download</a> |
  <a href="#quick-start">Quick start</a> |
  <a href="#what-you-need">What you need</a> |
  <a href="#what-it-does">What it does</a> |
  <a href="#coming-from-hookshotvr">From HookshotVR</a> |
  <a href="#tested-and-not-tested-yet">Tested</a> |
  <a href="#reporting-a-problem">Report a problem</a> |
  <a href="#credits-and-licences">Credits</a>
</p>

> [!IMPORTANT]
> **Unofficial. Not affiliated with Nintendo, the Longshot project or the Hookshot project. Bring your own legally obtained
> copy of the game.** LongshotVR contains no game files and nothing made from them: the launcher builds the game on your
> PC from your own copy.

LongshotVR plays the game in a VR headset. It is a fork of [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot), the
static recompilation that runs the game natively on a PC, which continues [Hookshot](https://git.notrexed.dev/Hookshot/Hookshot).
It is built on Longshot v3.2.0 and carries on from HookshotVR. It adds a headset view, your hands and body, items you hold
and use by hand, a HUD in front of you, and a launcher that sets it all up. It works with any OpenXR runtime: WiVRn,
SteamVR, Monado, Meta's and others.

This is an **alpha**. Please try it and tell us how it went, good or bad.

## Download

Get the file for your system from the [latest release](https://github.com/SqueezyLemonade/LongshotVR/releases/latest):

- **Windows 10 / 11:** [`LongshotVR-Alpha-v1.0.0-windows-x64.zip`](https://github.com/SqueezyLemonade/LongshotVR/releases/download/v1.0.0/LongshotVR-Alpha-v1.0.0-windows-x64.zip)
- **Linux:** [`LongshotVR-Alpha-v1.0.0-linux-x86_64.tar.gz`](https://github.com/SqueezyLemonade/LongshotVR/releases/download/v1.0.0/LongshotVR-Alpha-v1.0.0-linux-x86_64.tar.gz)

One download holds everything: the launcher, LongshotVR's source, and the build tools. `SHA256SUMS.txt` on the release
page has the checksums.

## Quick start

1. Unpack the download anywhere (on Linux a folder in your home, on Windows one that does not need administrator rights)
   and start the launcher.
2. Press **Choose** under **Game file** and pick your copy of the game, then press **Build**. The launcher builds the
   game on your PC from that file. The first build takes from half an hour to a couple of hours. You do it once.
3. Start your VR runtime yourself (SteamVR, the WiVRn server, Quest Link...) and put the headset on. The launcher never
   starts one for you. Use **Settings** › **VR Runtime** if your PC has more than one.
4. Choose a card and press **Play**:
   - **LongshotVR** plays in the headset. Pick your **View** (**First person**, **Third person** or **Window**) in
     **Settings** first. If the launcher does not see the headset, it asks "Headset not found. Play anyway?" The first
     time, it sizes the game's picture for your headset, unless you have set an Output resolution yourself.
   - **Longshot** plays the same game flat on your monitor, with no VR. Both use the same saves.
5. In the game, hold the left Menu button, or **Y**, for half a second to open the VR menu.

The first start, and each new area the first time, stutters a little while shaders prepare. Later visits are smooth.

The whole guide: [Install and play](docs/vr-install.md).

## What you need

- **A PC VR headset with an OpenXR runtime:** WiVRn, SteamVR, Monado, Meta Quest Link and others.
- **Your own copy of the game**, at the version Longshot supports: 1.1.1 (program `0400486024DEC000`, update v131072,
  build `e0f3ccfa`). Other versions do not work. ([Longshot's requirements](docs/user/requirements.md).)
- **A graphics card with Vulkan 1.3 and mesh shaders:** NVIDIA RTX 20 series or newer, AMD RX 6000 or newer, Intel Arc.
  Resizable BAR turned on is recommended; VR can run out of graphics memory without it.
- **A CPU with AVX2**, 16 GB of RAM, and about 60 GB of free space while it builds.
- **Linux:** the OpenXR loader (`libopenxr-loader1` on Debian and Ubuntu, `openxr` on Fedora and Arch).
  **Windows:** 64-bit Windows 10 or 11.

We have no measured minimum or recommended specs yet beyond these. Our own setup is below, under
[Tested](#tested-and-not-tested-yet).

## What it does

- **Three views:** **First person** (you are Link: his body and hands are yours, every item used by hand), **Third
  person** (the game's camera, in the headset) and **Window** (beta: third person through a frame in your room).
- **3D:** **Mono** (the default, the lightest) or **Stereo** (each eye drawn: real depth, heavier).
- **Items by hand:** sword and shield, bow and slingshot, bombs, boomerang, hookshot, bottles, Deku Sticks, the
  Ocarina, the Megaton Hammer and the trade items. Two wheels pick items and equipment (click a stick).
- **True shielding:** the shield blocks whatever its face points at, and the Mirror Shield reflects from your hand.
- **A HUD in front of you:** hearts, magic, rupees, keys and the map.
- **A 3D title screen** at your newest save's place.
- **Comfort:** snap or smooth turning, and vignettes while you move.
- **The VR menu** has all of it, and Longshot's own settings as a window in the room.

The game's own menus, the file select and the movies show flat on a panel in front of you, in every view. That is on
purpose: the game is not stuck.

**Controls:** [the full table](docs/vr-install.md#controls). The VR menu opens with a half-second hold of the left Menu button
or **Y** (on Index, the left **B**), or **F2** on the keyboard. A tap of the left Menu button pauses the game, as does a tap
of **Y** in first person (SteamVR may keep the Menu button). A gamepad works too, in Third person.

## Coming from HookshotVR

LongshotVR is a new program, not an update of HookshotVR: unpack it into its own folder. The first time it starts, the
launcher asks "Copy saves and settings from HookshotVR?". **Yes** copies your saves, the game's settings, the launcher's
choices and where your game file is. Nothing of HookshotVR's is moved or changed, and saves LongshotVR already has are
never overwritten. [More](docs/vr-install.md#coming-from-hookshotvr).

New or better since HookshotVR Alpha v1.0.2:

- Built on **Longshot v3.2.0** instead of Hookshot, with Longshot's own improvements.
- A **3D title screen**, a **new VR HUD** in front of you, and **Longshot's settings** in the headset.
- **True shielding**, the **Mirror Shield** from your VR shield, and the **Megaton Hammer** in your hand.
- **Trade items**, **boots**, **masks**, the **Lens of Truth** and the **Echo Gem** from the wheels.
- **Grip: Hold or Press to toggle** for each item, and **reticle options**.
- **Stereo** is smoother, and its mist and Navi's shadow are right; text boxes read comfortably in Stereo.
- Gear stays on your VR body, and many fixes: [the full list](release-notes-v1.0.0.md).

## Tested and not tested yet

We test on one setup: **Linux, an NVIDIA RTX 4070, a Quest 3 through WiVRn.** Not tested yet:

- **AMD and Intel Arc graphics.**
- **Other headsets and controllers** (Index, Vive, Windows Mixed Reality, Pico, the Steam Frame and others). Held items
  are placed for Quest Touch controllers. The other controllers' buttons are set from their makers' button maps and not
  tried: if you use one, please send your log's `vr: controllers:` lines.
- **Windows Mixed Reality** headsets need SteamVR as their OpenXR runtime (WMR's own has no Vulkan support).
- **SteamVR and Monado on Linux.**
- **Windows** and its runtimes (SteamVR, Meta's PC runtime, Virtual Desktop and others). On Windows we checked that it
  builds and plays flat under Wine (load, save, the menu), not in VR.

If you play on any of these, a report helps a lot. What we know about: [known issues](docs/vr-known-issues.md).

## Reporting a problem

Open a [new issue](https://github.com/SqueezyLemonade/LongshotVR/issues/new/choose) and choose **Game problem** (or
**Build problem**). Attach your log: in the launcher, **Settings** › **Logs** › **Open**, then drag `last-run.log` into the
form (`build.log` for a build problem). The logs have your user name taken out, so they are safe to send. After a crash,
the crash window's **Report** copies a report you can paste in. More in
[how to send a log](docs/vr-troubleshooting.md#how-to-send-a-log).

## More help

- [Install and play](docs/vr-install.md): the full guide
- [Troubleshooting](docs/vr-troubleshooting.md): no runtime found, a black headset, SteamVR's menu button, controllers,
  Resizable BAR
- [Known issues](docs/vr-known-issues.md)
- [Longshot's own README](docs/longshot-readme.md) and its [player guide](docs/user/getting-started.md)
- [Contributing](CONTRIBUTING.md) and [START HERE](START%20HERE.md), if you want to help

## Credits and licences

LongshotVR is built on [Longshot](https://git.magicbean.dev/MagicBeanDev/Longshot) by MagicBeanDev and its contributors,
which continues [Hookshot](https://git.notrexed.dev/Hookshot/Hookshot) by NotRexed and its contributors. The
recompilation, the renderer and the builder are theirs, and we are grateful. Longshot's own credits and licences are in
[its README](docs/longshot-readme.md).

Thanks also to [OcarinaVR](https://github.com/ReTracedGames/OcarinaVR) by ReTracedGames for ideas we built on, to BetterVR,
to Khronos for OpenXR, and to the makers of WiVRn and Monado.

Parts we add: the OpenXR loader and headers (Khronos, Apache-2.0), SDL (zlib licence), Dear ImGui (MIT) and the EB
Garamond font (SIL Open Font License 1.1) in the launcher.

LongshotVR is free software under the [GNU General Public License, version 3 or later](LICENSE), like Longshot and
Hookshot. [NOTICE](NOTICE) says what this fork changed and lists the third-party parts with their licences.

"The Legend of Zelda" and "Ocarina of Time" are trademarks of Nintendo. This is an unofficial fan project, not affiliated
with or endorsed by Nintendo.
