// What the launcher asks of the system: its settings file, the folders, the OpenXR runtime and the headset, Longshot's
// builder and the game. The same on every platform (system.cpp, runtime.cpp); what differs is behind platform.h.
#pragma once
#include <stdint.h>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "platform.h"

namespace sys {

using plat::Env;
using plat::Proc;

// ---- the launcher's settings: launcher.ini in the config folder (~/.config/LongshotVR on Linux) ----
enum OnStart { kCloseLauncher = 0, kKeepLauncher = 1 };
enum Updates { kUpdatesAuto = 0, kUpdatesNotify = 1, kUpdatesOff = 2 };
// The VR runtime the game is given (XR_RUNTIME_JSON). System: the one the OpenXR loader picks itself
enum RuntimeKind { kRuntimeSystem = 0, kRuntimeWiVRn, kRuntimeSteamVR, kRuntimeMonado, kRuntimeCustom, kRuntimeKinds };
struct Config {
    std::string mode = "vr";        // vr | desktop, the last choice
    bool remember = true;
    int on_start = kCloseLauncher;
    int updates = kUpdatesNotify;
    int runtime = kRuntimeSystem;
    std::string runtime_json;       // Custom's manifest
    std::string start_with;         // an app started before the game in VR (the WiVRn dashboard, ALVR, SteamVR); empty: none
    std::string longshot;           // Longshot Folder: holds builder/ (an unpacked Longshot builder) and the game it builds
    std::string longshotvr;         // LongshotVR Folder: the LongshotVR source the game is built from
    std::string game_folder = "main-game";   // the build in the Longshot Folder that Play starts (an update makes a new one)
    std::string logs;               // Logs: empty = the data folder's logs/
    std::string game_file;          // the .nup / .nx chosen at the first start
    bool dlss = false;              // NVIDIA DLSS in the build (off unless the player accepted NVIDIA's license)
    std::string nvidia_license;     // the license accepted (dlss_sdk's license); another one is asked again
    bool asked_copy = false;        // the first start's "Copy saves and settings from HookshotVR?" answered, either way
    bool asked_shortcut = false;    // (Linux) the first start's "Add to menu and desktop?" answered, either way
    std::string auto_output_res;    // the Output resolution the launcher itself last wrote for the headset (picture_size.h);
                                    // empty: none. The game's output_res= equal to it is the launcher's, so it follows the headset
    std::string build_output_res;   // the output_res= the build's own run (the shaders prepared, no --user) left in the game
                                    // folder's settings file, which the game's first start carries to the player's: the game's
                                    // default, never the player's choice. Recorded when a build finishes and the player has no
                                    // settings file yet (note_build_picture); empty: none, or the launcher has written its own
};
// The game's View in its settings file (longshot_options.ini's view= and window_view=), for the launcher's Settings: read
// back (-1: not set, the game's own default) and written before a launch, so it can be chosen without a controller
enum { kViewFirst = 0, kViewThird = 1, kViewWindow = 2 };
struct Paths;
bool game_running();          // LongshotVR's game, or Hookshot's (process names longshot, hookshot)
constexpr int kSaveBackups = 10;
bool backup_saves();          // the saves copied, dated, into save-backups beside the logs when newer than the last copy; false: failed
bool old_found();             // HookshotVR's saves or settings are there, and LongshotVR has none of its own yet
bool old_save_unfinished();   // the old game has to finish a save first (its next start does)
bool copy_old(Config *c);     // copies them, and the old launcher's choices into c; nothing is moved or overwritten
int read_view(const Paths &p);
bool write_view(const Paths &p, int view);
// The VR menu's 3D the same way (3d=), as the game takes it: its defaults and the modes it offers are the game's own file
struct GameVrOptions {
#include "../../menu/vr_options.inc"
};
enum { k3dMono = 0, k3dStereo = 1, k3dFromDepth = 2 };   // (From depth last: offered only with vr_from_depth)
constexpr int k3dModes = GameVrOptions::vr_from_depth ? 3 : 2;
int read_3d(const Paths &p);
bool write_3d(const Paths &p, int mode);
// The VR menu's Menu button the same way (vr_menu_button=): the left Menu button opens it in every choice
enum { kMenuY = 0, kMenuSticks = 1 };
int read_menu_button(const Paths &p);
bool write_menu_button(const Paths &p, int v);
std::string config_path();
void load_config(Config &c);
void save_config(const Config &c);
const char *runtime_key(int kind);   // (the ini's word for it)

// ---- paths (UTF-8) ----
std::string home();
std::string data_dir();
std::string exe_dir();
std::string join(const std::string &a, const std::string &b);
std::string parent(const std::string &p);
std::string base_name(const std::string &p);
bool exists(const std::string &p);
bool is_dir(const std::string &p);
bool make_dirs(const std::string &p);
double free_gb(const std::string &p);   // at p, or its nearest folder that exists; -1 unknown
void open_folder(const std::string &p);
std::string pretty(const std::string &p);   // (the home folder as ~)
std::string read_file(const std::string &p);
bool copy_file(const std::string &from, const std::string &to);
bool remove_tree(const std::string &p);
// The game stamp: a hash of everything the build reads (scripts/longshotvr_release.py game_stamp). The source's is its
// GAME_STAMP file (a release's; a checkout has none). A game folder's is the stamp of the source it was built from, written
// there after the build (.longshotvr_stamp). "" when none
std::string source_stamp(const std::string &repo);
std::string game_stamp(const std::string &game);
// The folders a configuration names, and what is in them
struct Paths {
    std::string longshot, builder, python, game, game_bin, repo, make_game, logs, crashes;
    std::string work;          // the translation the builds keep between them (main-work: every build's, an update's too)
    std::string cache;         // the build's XDG_CACHE_HOME: the shader caches it prepared
    std::string builder_tag;   // the builder's own version (builder/longshot-linux.txt's "tag" line)
    bool builder_ok = false, repo_ok = false, game_built = false;
};
Paths paths(const Config &c);
std::string find_repo();       // the LongshotVR source beside the launcher or above it; empty when none
std::string find_longshot();   // a Longshot Folder beside the launcher (the release archive's builder/); empty when none

// ---- NVIDIA DLSS: a build option, as Longshot's own builder has it (make_game.py --fetch-ngx-sdk --accept-nvidia-license) ----
// The build downloads NVIDIA's SDK from NVIDIA's GitHub into the work folder; nothing of NVIDIA's is in the launcher or the
// release. What the source pins (scripts/fetch.py DLSS): the license's SHA-256, and its page at that very commit
struct DlssSdk {
    std::string license, page;   // ("" when the source does not say: no option)
};
// (v1.0.0: the option hidden on every PC, and no build fetches NVIDIA's SDK: DLSS in the headset is locked in Stereo and
// untried in Mono, its VR work for a later release. A saved dlss=1 and the license are kept, never cleared, so the row
// comes back as it was. true brings it back)
constexpr bool kDlssOffered = false;
DlssSdk dlss_sdk(const std::string &repo);
bool dlss_card(const std::vector<std::string> &names);   // (one of them runs DLSS: NVIDIA's RTX cards)
bool dlss_shown(const Paths &p, const Config &c);        // the option's row: where it can run, or where it is on
bool dlss_built(const std::string &game);                // a game folder built with it (NVIDIA's runtime in its ngx folder)
bool dlss_on(const Paths &p, const Config &c);           // chosen, and this source's license accepted: what a build makes
bool dlss_change(const Paths &p, const Config &c);       // the build Play starts has it otherwise: built again (upd::pending)

// ---- choosing a file or a folder: the desktop's own dialog, on a thread ----
// done(path) runs on the next poll_dialogs() after the dialog closes; an empty path is a cancel.
void choose_folder(const std::string &title, const std::string &start, std::function<void(std::string)> done);
void choose_file(const std::string &title, const std::string &start, const std::string &filter_name,
                 const std::vector<std::string> &patterns, std::function<void(std::string)> done);
void poll_dialogs();
bool dialog_open();

// ---- the OpenXR runtime (runtime.cpp) ----
struct Runtime {
    int chosen = kRuntimeSystem;
    bool found = false;
    std::string json;          // its manifest
    std::string name;          // its own name ("runtime": {"name": ...})
    std::string set_env;       // XR_RUNTIME_JSON for the game; empty: the loader's own choice (System)
    int is = kRuntimeCustom;   // what the manifest is: WiVRn, SteamVR, Monado, or another (Custom)
};
int runtime_kind_of(const std::string &json, const std::string &name);
std::string runtime_name(const std::string &manifest_text);
Runtime find_runtime(const Config &c);
// Every runtime found at its usual install path, with what it is
std::vector<Runtime> installed_runtimes();
std::optional<std::string> inherited_runtime_json();   // (XR_RUNTIME_JSON as the launcher was started; nullopt: unset)
enum class Check { Unknown, Ok, Waiting, Bad };
struct VrState {
    Runtime runtime;
    Check session = Check::Unknown;   // the runtime's service running
    Check headset = Check::Unknown;
    bool can_start = false;           // Start With is set, and its app is not running yet
    bool none_installed = false;      // (not found: no runtime at any usual install path either)
    int servers = 0;                  // (WiVRn: its servers running; two or more, and D-Bus may answer for the wrong one)
};
// What the main screen calls the runtime: WiVRn, SteamVR, Monado, else its manifest's own name
std::string runtime_label(const Runtime &r);
void vr_watch(bool on, const Config &c);   // checks every 2 s on a thread while on (c: the runtime and Start With)
VrState vr_state();
// The Start With app, when one is set: the player's own choice, never a runtime the launcher picks. Never stopped
bool start_with(const Config &c);
std::string app_name(const std::string &app);   // (a desktop entry's Name=, else the file's name without its extension)

// ---- Longshot's builder: nx2/make_game.py, its @@ lines (make_game.py's docstring) ----
enum class Step { Check = 0, Translate, Compile, Shaders };
struct BuildState {
    bool running = false, finished = false, ok = false, cancelled = false;
    Step step = Step::Check;
    double fraction = 0;    // the step's @@progress
    double eta = -1;        // @@eta, seconds (the compile)
    double step_started = 0, started = 0;
    std::string error, folder;
};
// What one build makes, and from what: one of game_file (a first build from the player's .nup or .nx), from_game (a folder
// built before: its romfs and .longshot_exefs, into a new folder) or update (a folder built again in place)
struct BuildJob {
    std::string repo;   // the LongshotVR source: make_game.py and Longshot's tools (LONGSHOT_TOOLS)
    std::string game_file, from_game, update;
    std::string out, work, log;
    bool dlss = false;   // with NVIDIA DLSS
};
BuildJob first_build(const Paths &p, const Config &c);
bool build_start(const Paths &p, const BuildJob &j, const std::string &fake_script);
void build_poll(BuildState &s);
void build_cancel();
// (a build that finished records its source's game stamp in the folder it built)
// The game file's check (make_game.py --check, in the Longshot Folder's work folder): done(ok, text) from poll_check
void check_game_file(const Paths &p, const std::string &file, const std::string &fake_script);
bool poll_check(bool *ok, std::string *text);

// ---- the game ----
// The game's environment for the chosen mode (system.cpp, README.md's table)
Env game_env(const Paths &p, const Config &c, bool vr, const Runtime &r);
std::vector<std::string> game_args(const Paths &p);
// Starts the game in its folder, its output to <logs>/last-run.log (the runs before kept as last-run.1.log, the latest, to
// last-run.5.log), its first line which launcher and VR Runtime started it
constexpr int kRunsKept = 6;
bool launch_game(const Paths &p, const Config &c, bool vr, const Runtime &r, Proc *game, std::string *err,
                 const std::string &note = "");
// (Play, VR only) The game picture's size for the headset: the runtime asked for its recommended eye size (wait_ms at most),
// output_res= written where the player has chosen none (picture_size.h decide), c->auto_output_res kept as the marker. The
// line it returns says what came of it, for the launcher's log and last-run.log; nothing here ever stops Play
std::string headset_picture(const Paths &p, Config *c, const Runtime &r, int wait_ms = 2500);
// (a build finished into game_dir) c->build_output_res: the output_res= the build's run left in game_dir's settings file when
// the player has none of their own yet (the game carries that file to theirs at its first start), else empty (4 Dec: the build's
// 2560x1440 was taken for the player's choice, so a fresh install never got the headset's size)
void note_build_picture(const std::string &game_dir, Config *c);
// The headset's recommended eye size (runtime.cpp: an OpenXR instance of the launcher's, made and destroyed), wait_ms at most
bool headset_eye_size(const Runtime &r, uint32_t *w, uint32_t *h, std::string *why, int wait_ms);
bool game_exited(Proc &game, int *code);
// Crash records the game left (<game>/bug-reports/pending/report-*.txt), copied into <logs>/crashes
int collect_crashes(const Paths &p);

// A short command's output (git, for the update check), its exit code in *code
std::string run(const std::vector<std::string> &argv, const std::string &cwd, int *code);

double now_seconds();

}  // namespace sys
