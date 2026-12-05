// The launcher's system side without a window: the build's @@ lines, Cancel, the game file's check, the VR runtime choice,
// two launches of a stand-in game, Start With, and the update against a stand-in GitHub (tools/fake_release_server.py):
// offline and rate-limited (quiet), a launcher-only release (no rebuild), a game release (rebuilt), a bad checksum (refused)
// and a rebuild that fails. Never the real builder, game or GitHub.
// HOME, XDG_CONFIG_HOME and XDG_DATA_HOME point into the scratch folder, so nothing of this PC's is read or written.
//
//   vr/launcher/build.sh test
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include "../src/system.h"
#include "../src/update.h"

static int fails;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static sys::BuildState run_build(const sys::Paths &p, const std::string &fake, bool cancel_midway) {
    sys::BuildState s;
    s.running = true;
    EXPECT(sys::build_start(p, sys::first_build(p, sys::Config()), fake));
    int last = -1;
    for (int i = 0; i < 400 && !s.finished; i++) {
        usleep(50000);
        sys::build_poll(s);
        if ((int)s.step != last) printf("  step %d\n", last = (int)s.step);
        if (cancel_midway && s.step == sys::Step::Translate) sys::build_cancel();
    }
    return s;
}

static void write(const std::string &path, const std::string &text) {
    sys::make_dirs(sys::parent(path));
    std::ofstream f(path);
    f << text;
}
static std::string manifest(const char *name, const char *lib) {
    return std::string("{\"file_format_version\": \"1.0.0\", \"runtime\": {\"name\": \"") + name + "\", \"library_path\": \"" + lib + "\"}}\n";
}

// The stand-in game's output (its environment, one variable a line)
static std::string launch(const sys::Paths &p, const sys::Config &c, bool vr) {
    sys::Proc game;
    std::string err;
    EXPECT(sys::launch_game(p, c, vr, sys::find_runtime(c), &game, &err));
    int code = -1;
    for (int i = 0; i < 100 && !sys::game_exited(game, &code); i++) usleep(20000);
    return "\n" + sys::read_file(sys::join(c.logs, "last-run.log"));
}
static bool has(const std::string &out, const std::string &line) { return out.find("\n" + line + "\n") != std::string::npos; }

// ---- the update's stand-ins ----
static void source_at(const std::string &d, const std::string &stamp) {
    write(sys::join(d, "nx2/make_game.py"), "# stand-in\n");
    write(sys::join(d, "vr/launcher/README.md"), "stand-in\n");
    write(sys::join(d, "GAME_STAMP"), stamp + "\n");
}
static void game_at(const std::string &d, const std::string &stamp) {
    write(sys::join(d, "longshot"), "#!/bin/sh\necho cwd=$(pwd)\nenv | sort\n");
    chmod(sys::join(d, "longshot").c_str(), 0755);
    sys::make_dirs(sys::join(d, "romfs"));
    write(sys::join(d, "longshot_env.txt"), "# the player's own\n");
    write(sys::join(d, ".longshotvr_stamp"), stamp + "\n");
}
static std::string shell(const std::string &cmd) {
    std::string out;
    if (FILE *f = popen(cmd.c_str(), "r")) {
        char buf[512];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
        pclose(f);
    }
    return out;
}
static std::string q(const std::string &s) { return "'" + s + "'"; }   // (the scratch paths have no quote in them)
// One release on the stand-in GitHub: its archive (a launcher saying the tag, CHANGELOG.txt, the source with its stamp, a
// builder), SHA256SUMS.txt (made by sha256sum; bad: one digit changed), GAME_STAMPS.txt, CHANGELOG.txt at the tag, and the
// releases list, newest first
static void make_release(const std::string &dir, const std::string &srv, const std::string &tag, const std::string &stamp, bool good,
                         std::vector<std::string> *tags, const std::string &extra = "") {
    std::string st = sys::join(dir, "stage-" + tag), top = sys::join(st, "LongshotVR");
    std::string log = tag + "\nWhat is new in " + tag + "\n\nv1.0.1\nThis one\n";
    write(sys::join(top, plat::launcher_file()), "#!/bin/sh\necho " + tag + "\n");
    chmod(sys::join(top, plat::launcher_file()).c_str(), 0755);
    write(sys::join(top, "CHANGELOG.txt"), log);
    write(sys::join(top, "fonts/x.ttf"), "font\n");
    if (!extra.empty()) write(sys::join(top, extra + "/file"), "new\n");
    source_at(sys::join(top, "LongshotVR"), stamp);
    sys::make_dirs(sys::join(top, "builder/usr/python/bin"));
    if (symlink("/usr/bin/python3", sys::join(top, "builder/usr/python/bin/python3").c_str()) != 0) perror("symlink");
    std::string name = "LongshotVR-Alpha-" + tag + plat::release_suffix();
    std::string files = sys::join(srv, "site/SqueezyLemonade/LongshotVR/releases/download/" + tag);
    sys::make_dirs(files);
    shell("tar -czf " + q(sys::join(files, name)) + " -C " + q(st) + " LongshotVR");
    std::string sum = shell("cd " + q(files) + " && sha256sum " + q(name));
    if (!good) sum[0] = sum[0] == '0' ? '1' : '0';
    write(sys::join(files, "SHA256SUMS.txt"), sum);
    write(sys::join(files, "GAME_STAMPS.txt"), stamp + "  " + name + "\n");
    write(sys::join(srv, "raw/SqueezyLemonade/LongshotVR/" + tag + "/vr/launcher/CHANGELOG.txt"), log);
    tags->insert(tags->begin(), tag);
    std::string json = "[";
    for (auto &t : *tags) {
        std::string n = "LongshotVR-Alpha-" + t + plat::release_suffix();
        long size = (long)sys::read_file(sys::join(srv, "site/SqueezyLemonade/LongshotVR/releases/download/" + t + "/" + n)).size();
        json += std::string(json.size() > 1 ? "," : "") + "{\"tag_name\": \"" + t + "\", \"draft\": false, \"prerelease\": true, " +
                "\"body\": \"# LongshotVR " + t + "\\r\\n\\r\\n- A **change**\", \"assets\": [" +
                "{\"name\": \"" + n + "\", \"size\": " + std::to_string(size) + "}, {\"name\": \"SHA256SUMS.txt\", \"size\": 100}, " +
                "{\"name\": \"GAME_STAMPS.txt\", \"size\": 80}, {\"name\": \"LongshotVR-Alpha-" + t + "-windows-x64.zip\", \"size\": 5}]}";
    }
    json += ",{\"tag_name\": \"v99.0.0\", \"draft\": true, \"assets\": []}]";   // (a draft: never offered)
    write(sys::join(srv, "api/repos/SqueezyLemonade/LongshotVR/releases"), json);
}
static int closed_port() {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET, a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t n = sizeof a;
    bind(s, (sockaddr *)&a, n);
    getsockname(s, (sockaddr *)&a, &n);
    close(s);   // (nobody listens there now: a connection is refused, as offline)
    return ntohs(a.sin_port);
}
static sys::Proc start_server(const std::string &script, const std::string &folder, std::string *base) {
    sys::Proc pr = plat::spawn({"python3", "-I", script, folder}, {}, "", plat::Out::Pipe);
    std::string line;
    char c;
    while (pr.ok() && plat::read_out(pr, &c, 1) == 1 && c != '\n') line += c;
    if (line.compare(0, 5, "port ") == 0) *base = "http://127.0.0.1:" + line.substr(5);
    return pr;
}
// A new start's check, waited for: true when it found a release newer than this launcher
static bool checked_and_found(const sys::Paths &p, const sys::Config &c, upd::Release *r) {
    upd::forget_check();
    upd::check(p, c);
    for (int i = 0; i < 600 && !upd::checked(); i++) usleep(50000);
    EXPECT(upd::checked());
    return upd::available(r);
}
static upd::Progress run_update(const sys::Paths &p, const sys::Config &c0, const upd::Release &r, const std::string &fake) {
    sys::Config &c = const_cast<sys::Config &>(c0);
    sys::BuildState b;
    upd::Progress u;
    EXPECT(upd::start(p, c, r, fake));
    for (int i = 0; i < 1200; i++) {
        u = upd::tick(c, b);
        if (u.stage == upd::Stage::Done || u.stage == upd::Stage::Failed || u.stage == upd::Stage::Restart) break;
        usleep(25000);
    }
    return u;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "selftest <scratch folder> <fake_make_game.py>\n");
        return 2;
    }
    std::string dir = argv[1], fake = argv[2];
    setenv("FAKE_SPEED", "8", 1);
    setenv("HOME", sys::join(dir, "home").c_str(), 1);
    setenv("XDG_CONFIG_HOME", sys::join(dir, "config").c_str(), 1);
    setenv("XDG_DATA_HOME", sys::join(dir, "data").c_str(), 1);
    unsetenv("XDG_CACHE_HOME");
    // A Longshot Folder of stand-ins: builder/'s python, and main-game/longshot printing its environment
    std::string hs = sys::join(dir, "longshot");
    sys::make_dirs(sys::join(hs, "builder/usr/python/bin"));
    if (symlink("/usr/bin/python3", sys::join(hs, "builder/usr/python/bin/python3").c_str()) != 0) perror("symlink");
    write(sys::join(hs, "main-game/longshot"), "#!/bin/sh\necho cwd=$(pwd)\nenv | sort\n");
    chmod(sys::join(hs, "main-game/longshot").c_str(), 0755);
    write(sys::join(hs, "main-game/longshot_env.txt"), "# the player's own\n");
    sys::make_dirs(sys::join(hs, "cache/nvidia"));
    sys::Config c;
    c.longshot = hs;
    c.logs = sys::join(dir, "logs");
    sys::Paths p = sys::paths(c);
    printf("repo %s builder %d repo %d built %d\n", p.repo.c_str(), p.builder_ok, p.repo_ok, p.game_built);
    EXPECT(p.builder_ok && p.repo_ok && p.game_built);

    printf("view\n");   // (the game's settings file: beside the game before its first start, then the user folder's)
    EXPECT(sys::read_view(p) == -1 && sys::read_3d(p) == sys::k3dMono && sys::k3dModes == 2);   // (3D not set: Mono)
    write(sys::join(p.game, "longshot_options.ini"), "vr=1\r\nview=0\r\nwindow_view=1\r\n3d=1\r\n");
    EXPECT(sys::read_view(p) == sys::kViewWindow && sys::read_3d(p) == sys::k3dMono);   // (a saved From depth: Mono)
    EXPECT(sys::write_view(p, sys::kViewFirst) && sys::read_view(p) == sys::kViewFirst);
    EXPECT(sys::read_file(sys::join(p.game, "longshot_options.ini")) == "vr=1\nview=1\nwindow_view=0\n3d=1\n");
    const std::string user_ini = sys::join(sys::join(dir, "data"), "longshot/longshot_options.ini");
    write(user_ini, "3d=4\n");
    EXPECT(sys::read_view(p) == -1 && sys::write_view(p, sys::kViewThird) && sys::read_view(p) == sys::kViewThird);
    EXPECT(sys::read_file(user_ini) == "3d=4\nview=0\nwindow_view=0\n");
    EXPECT(sys::read_3d(p) == sys::k3dStereo && sys::write_3d(p, sys::k3dMono) && sys::read_3d(p) == sys::k3dMono);
    EXPECT(sys::write_3d(p, sys::k3dStereo) && sys::read_file(user_ini) == "3d=4\nview=0\nwindow_view=0\n");
    EXPECT(sys::read_menu_button(p) == sys::kMenuY);   // (Menu button not set: Menu or Y; any other line kept)
    EXPECT(sys::write_menu_button(p, sys::kMenuSticks) && sys::read_menu_button(p) == sys::kMenuSticks);
    EXPECT(sys::read_file(user_ini) == "3d=4\nview=0\nwindow_view=0\nvr_menu_button=1\n");
    EXPECT(sys::write_menu_button(p, sys::kMenuY) && sys::read_menu_button(p) == sys::kMenuY);
    write(user_ini, "vr_menu_button=7\n");
    EXPECT(sys::read_menu_button(p) == sys::kMenuSticks);   // (as the game holds it to its range)
    unlink(user_ini.c_str()), unlink(sys::join(p.game, "longshot_options.ini").c_str());

    printf("build\n");
    sys::BuildState s = run_build(p, fake, false);
    EXPECT(s.finished && s.ok && s.step == sys::Step::Shaders && s.folder == p.game);
    printf("build that fails\n");
    setenv("FAKE_FAIL", "1", 1);
    s = run_build(p, fake, false);
    unsetenv("FAKE_FAIL");
    EXPECT(s.finished && !s.ok && s.error == "The compiler stopped." && s.step == sys::Step::Compile);
    printf("cancel\n");
    s = run_build(p, fake, true);
    EXPECT(s.finished && !s.ok && s.cancelled);

    printf("check\n");
    sys::check_game_file(p, "/nowhere/game.nup", fake);
    bool ok = false;
    std::string text;
    for (int i = 0; i < 100 && !sys::poll_check(&ok, &text); i++) usleep(50000);
    EXPECT(ok && text == "Ocarina of Time 1.1.1");

    printf("runtimes\n");
    std::string active = sys::join(dir, "config/openxr/1/active_runtime.json");
    std::string steam = sys::join(dir, "home/.local/share/Steam/steamapps/common/SteamVR/steamxr_linux64.json");
    std::string custom = sys::join(dir, "elsewhere/my_runtime.json");
    write(active, manifest("WiVRn", "libopenxr_wivrn.so"));
    write(steam, manifest("SteamVR/OpenXR", "bin/linux64/vrclient.so"));
    write(custom, manifest("Some Runtime", "libsome.so"));
    for (auto &r : sys::installed_runtimes()) printf("  installed %d '%s' %s\n", r.is, r.name.c_str(), r.json.c_str());
    sys::Runtime r = sys::find_runtime(c);
    EXPECT(r.found && r.json == active && r.name == "WiVRn" && r.is == sys::kRuntimeWiVRn && r.set_env.empty());
    c.runtime = sys::kRuntimeSteamVR;
    r = sys::find_runtime(c);
    EXPECT(r.found && r.json == steam && r.is == sys::kRuntimeSteamVR && r.set_env == steam);
    c.runtime = sys::kRuntimeWiVRn;
    r = sys::find_runtime(c);
    EXPECT(r.found && r.json == active && r.set_env == active);   // (the active one, being WiVRn)
    c.runtime = sys::kRuntimeCustom, c.runtime_json = custom;
    r = sys::find_runtime(c);
    EXPECT(r.found && r.json == custom && r.name == "Some Runtime" && r.is == sys::kRuntimeCustom && r.set_env == custom);
    c.runtime_json = sys::join(dir, "missing.json");
    EXPECT(!sys::find_runtime(c).found);
    EXPECT(sys::runtime_kind_of("/opt/x/openxr_monado.json", "Monado") == sys::kRuntimeMonado);

    printf("launch in VR on SteamVR, with HOOKSHOT_VR=0 and RX_VK_VRAM_MB unset\n");
    c.runtime = sys::kRuntimeSteamVR;
    setenv("HOOKSHOT_VR", "0", 1);
    unsetenv("RX_VK_VRAM_MB");
    std::string out = launch(p, c, true);
    for (const char *want : {"HOOKSHOT_VR=1", "HOS_FPS_TARGET=120", "RX_VK_IMMEDIATE=1", "HOS_INPUT_BACKGROUND=1",
                             "SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1", "RX_VK_PRECOMPILE=0", "__GL_SHADER_DISK_CACHE_SKIP_CLEANUP=1"}) {
        if (!has(out, want)) printf("  missing %s\n", want);
        EXPECT(has(out, want));
    }
    EXPECT(has(out, "XR_RUNTIME_JSON=" + steam));
    EXPECT(has(out, "__GL_SHADER_DISK_CACHE_PATH=" + sys::join(hs, "cache/nvidia")));
    EXPECT(out.find("RX_VK_VRAM_MB=") == std::string::npos);   // (the RTX 4070's alone: not for every card)
    EXPECT(out.find("cwd=" + p.game) != std::string::npos);
    {   // (the saves' folder said, so the settings live there and not beside the build)
        std::vector<std::string> args = sys::game_args(p), want{"--user", sys::join(dir, "data/longshot")};
        EXPECT(args == want);
    }
    printf("launch in VR on System, XR_RUNTIME_JSON set in the launcher by a probe\n");
    c.runtime = sys::kRuntimeSystem;
    setenv("XR_RUNTIME_JSON", custom.c_str(), 1);
    out = launch(p, c, true);
    EXPECT(out.find("XR_RUNTIME_JSON=") == std::string::npos);   // (as the launcher was started: unset)
    unsetenv("XR_RUNTIME_JSON");
    printf("desktop launch, with HOOKSHOT_VR=1 inherited\n");
    setenv("HOOKSHOT_VR", "1", 1);
    out = launch(p, c, false);
    EXPECT(has(out, "HOOKSHOT_VR=0") && !has(out, "HOOKSHOT_VR=1"));
    EXPECT(out.find("HOS_FPS_TARGET=") == std::string::npos);
    EXPECT(out.rfind(std::string("\nlauncher: LongshotVR ") + upd::kVersionName + ", VR off\n", 0) == 0);
    EXPECT(sys::exists(sys::join(c.logs, "last-run.1.log")));

    printf("HookshotVR's saves and settings\n");   // (copied into nothing, never over anything, the old ones left as they are)
    {
        std::string data = sys::join(dir, "data"), was = sys::join(data, "hookshot"), now = sys::join(data, "longshot");
        EXPECT(!sys::old_found());
        write(sys::join(was, "save/1/slot_00/progress.sav"), "old");
        write(sys::join(was, "hookshot_options.ini"), "view=1\n");
        write(sys::join(dir, "config/HookshotVR/launcher.ini"), "mode=desktop\ngame_file=/g.nup\nhookshot_folder=/old\ngame_folder=v1.0.2-game\n");
        write(sys::join(was, "save-work/1.journal"), "x");
        EXPECT(sys::old_found() && sys::old_save_unfinished());
        sys::remove_tree(sys::join(was, "save-work"));
        EXPECT(!sys::old_save_unfinished());
        sys::make_dirs(sys::join(now, "save"));
        sys::Config n;
        n.longshot = "/mine";
        EXPECT(sys::copy_old(&n) && !sys::old_found());
        EXPECT(sys::read_file(sys::join(now, "save/1/slot_00/progress.sav")) == "old" && sys::read_file(sys::join(now, "longshot_options.ini")) == "view=1\n");
        EXPECT(sys::read_file(sys::join(was, "save/1/slot_00/progress.sav")) == "old" && !sys::exists(sys::join(now, "save.copying")));
        EXPECT(n.mode == "desktop" && n.game_file == "/g.nup" && n.longshot == "/mine" && n.game_folder == "main-game");
        write(sys::join(now, "save/1/slot_00/progress.sav"), "new"), write(sys::join(now, "longshot_options.ini"), "view=0\n");
        EXPECT(!sys::old_found() && sys::copy_old(&n));
        EXPECT(sys::read_file(sys::join(now, "save/1/slot_00/progress.sav")) == "new" && sys::read_file(sys::join(now, "longshot_options.ini")) == "view=0\n");
        std::string backups = sys::join(data, "LongshotVR/save-backups");
        auto count = [&] { int n = 0; for (auto &d : std::filesystem::directory_iterator(backups)) (void)d, n++; return n; };
        EXPECT(sys::backup_saves() && count() == 1);
        EXPECT(sys::backup_saves() && count() == 1);   // (nothing newer)
        for (int i = 0; i < 12; i++) sys::make_dirs(sys::join(backups, "20200101-0000" + std::to_string(10 + i)));
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        write(sys::join(now, "save/1/slot_00/progress.sav"), "newer");
        EXPECT(sys::backup_saves() && count() == sys::kSaveBackups);
        sys::remove_tree(was), sys::remove_tree(now);
    }

    printf("run logs\n");   // (the last six runs, the oldest dropped; each starts with what started it, without a path)
    {
        auto log = [&](int n) { return sys::join(c.logs, n ? "last-run." + std::to_string(n) + ".log" : "last-run.log"); };
        for (int n = 0; n < 9; n++) sys::remove_tree(log(n));
        for (int run = 1; run <= 8; run++) {
            setenv("RUN", std::to_string(run).c_str(), 1);
            EXPECT(has(launch(p, c, false), "RUN=" + std::to_string(run)));
            for (int n = 0; n < 9; n++) {
                const bool kept = n < sys::kRunsKept && run - n > 0;
                EXPECT(sys::exists(log(n)) == kept && (!kept || has("\n" + sys::read_file(log(n)), "RUN=" + std::to_string(run - n))));
            }
        }
        sys::remove_tree(log(3));   // (one the player took away: only those before it move up, the oldest stays)
        setenv("RUN", "9", 1), launch(p, c, false), unsetenv("RUN");
        for (int n = 0; n < sys::kRunsKept; n++)
            EXPECT(has("\n" + sys::read_file(log(n)), "RUN=" + std::to_string(n < 4 ? 9 - n : 8 - n)));
        EXPECT(sys::kRunsKept == 6 && !sys::exists(sys::join(c.logs, "last-run.moving.log")));
        c.runtime = sys::kRuntimeCustom, c.runtime_json = custom;
        EXPECT(launch(p, c, true).rfind(std::string("\nlauncher: LongshotVR ") + upd::kVersionName + ", VR on, VR Runtime custom: Some Runtime\n", 0) == 0);
        c.runtime_json = sys::join(dir, "missing.json");
        EXPECT(has(launch(p, c, true), std::string("launcher: LongshotVR ") + upd::kVersionName + ", VR on, VR Runtime custom: not found"));
        c.runtime = sys::kRuntimeSystem;
    }

    printf("start with\n");
    std::string mark = sys::join(dir, "started");
    write(sys::join(dir, "app.desktop"), "[Desktop Entry]\nName=Some Dashboard\nExec=touch \"" + mark + "\" %U\n[Desktop Action x]\nExec=false\n");
    c.start_with = sys::join(dir, "app.desktop");
    EXPECT(sys::app_name(c.start_with) == "Some Dashboard");
    EXPECT(sys::start_with(c));
    for (int i = 0; i < 100 && !sys::exists(mark); i++) usleep(20000);
    EXPECT(sys::exists(mark));
    c.start_with.clear();
    EXPECT(!sys::start_with(c));

    printf("desktop entry\n");
    {
        // (the menu's and the desktop's, both in the scratch HOME; a file of that name the launcher did not write is kept)
        std::string desk = sys::join(dir, "home/Desktop"), mine = sys::join(desk, "LongshotVR.desktop");
        std::string menu = sys::join(dir, "data/applications/longshotvr.desktop");
        sys::make_dirs(desk);
        write(mine, "[Desktop Entry]\nName=mine\n");
        std::string exe = sys::join(dir, "My Games/100% \"VR\"/longshotvr-launcher"), err;
        std::vector<std::string> wrote;
        EXPECT(!plat::install_shortcut("LongshotVR", exe, "/x/longshotvr.png", &wrote, &err) && !err.empty());
        EXPECT(wrote.size() == 1 && sys::read_file(mine) == "[Desktop Entry]\nName=mine\n");
        std::string m = "\n" + sys::read_file(menu);
        EXPECT(has(m, "Terminal=false") && has(m, "Name=LongshotVR") && has(m, "Icon=/x/longshotvr.png"));
        EXPECT(has(m, "Exec=\"" + dir + "/My Games/100%% \\\\\"VR\\\\\"/longshotvr-launcher\""));
        sys::remove_tree(mine);
        wrote.clear(), err.clear();
        EXPECT(plat::install_shortcut("LongshotVR", exe, "/x/longshotvr.png", &wrote, &err) && wrote.size() == 2 && err.empty());
        EXPECT(plat::is_exe(mine) && sys::read_file(mine) == sys::read_file(menu));
        EXPECT(plat::install_shortcut("LongshotVR", exe, "/x/longshotvr.png", nullptr, nullptr));   // (its own again: replaced)
    }

    printf("update\n");
    {   // (the launcher's folder as it was started: the update renames the running exe aside, and /proc/self/exe follows it)
        std::string here = plat::exe_dir(), self = sys::join(here, "selftest"), aside = self + ".aside";
        EXPECT(rename(self.c_str(), aside.c_str()) == 0);
        EXPECT(plat::exe_dir() == here);
        EXPECT(rename(aside.c_str(), self.c_str()) == 0);
    }
    setenv("FAKE_GAME", "1", 1);
    {
        // A release's folder as a player unpacked it (the launcher, its CHANGELOG.txt, the source with its GAME_STAMP, the
        // builder) with a game built from that source, and a stand-in GitHub serving newer releases
        std::string R = sys::join(dir, "install"), srv = sys::join(dir, "releases");
        write(sys::join(R, plat::launcher_file()), "#!/bin/sh\necho v1.0.1\n");
        chmod(sys::join(R, plat::launcher_file()).c_str(), 0755);
        write(sys::join(R, "CHANGELOG.txt"), "v1.0.1\nThis one\n");
        source_at(sys::join(R, "LongshotVR"), "stamp-A");
        sys::make_dirs(sys::join(R, "builder/usr/python/bin"));
        if (symlink("/usr/bin/python3", sys::join(R, "builder/usr/python/bin/python3").c_str()) != 0) perror("symlink");
        game_at(sys::join(R, "main-game"), "stamp-A");
        upd::set_install_root(R);
        sys::Config uc;
        uc.longshot = R, uc.longshotvr = sys::join(R, "LongshotVR"), uc.logs = sys::join(dir, "logs");
        sys::Paths up = sys::paths(uc);
        EXPECT(up.game_built && up.builder_ok && up.repo_ok && sys::game_stamp(up.game) == "stamp-A");
        EXPECT(!upd::pending(up, uc, nullptr));

        printf("  a game without a stamp (v1.0.0's, this release unpacked over it): its rebuild offered\n");
        remove(sys::join(R, "main-game/.longshotvr_stamp").c_str());
        upd::Release old;
        EXPECT(sys::game_stamp(up.game).empty() && upd::pending(up, uc, &old) && old.rebuild && !old.launcher && old.stamp == "stamp-A");
        write(sys::join(R, "main-game/.longshotvr_stamp"), "stamp-A\n");
        EXPECT(!upd::pending(up, uc, nullptr));

        printf("  offline\n");
        setenv("LONGSHOTVR_DEV_RELEASES", ("http://127.0.0.1:" + std::to_string(closed_port())).c_str(), 1);
        upd::Release got;
        EXPECT(!checked_and_found(up, uc, &got));

        printf("  rate-limited\n");
        sys::make_dirs(srv);
        std::string base;
        sys::Proc server = start_server(sys::join(sys::parent(fake), "fake_release_server.py"), srv, &base);
        EXPECT(server.ok() && !base.empty());
        setenv("LONGSHOTVR_DEV_RELEASES", base.c_str(), 1);
        std::vector<std::string> tags;
        make_release(dir, srv, "v9.0.0", "stamp-A", true, &tags);   // (listed, but GitHub says no)
        write(sys::join(srv, ".ratelimited"), "");
        EXPECT(!checked_and_found(up, uc, &got));
        sys::remove_tree(sys::join(srv, ".ratelimited"));

        printf("  launcher-only update\n");
        EXPECT(checked_and_found(up, uc, &got));
        EXPECT(got.version == "v9.0.0" && got.launcher && !got.rebuild && !got.downloaded && got.stamp == "stamp-A");
        EXPECT(got.archive == std::string("LongshotVR-Alpha-v9.0.0") + plat::release_suffix());
        EXPECT(got.changes.size() == 1 && got.changes[0] == "What is new in v9.0.0");
        EXPECT(got.page == base + "/site/SqueezyLemonade/LongshotVR/releases/tag/v9.0.0");
        upd::Progress u = run_update(up, uc, got, fake);
        printf("    stage %d %s\n", (int)u.stage, u.error.c_str());
        EXPECT(u.stage == upd::Stage::Restart && !u.rebuild && u.restart == sys::join(R, plat::launcher_file()));
        EXPECT(sys::read_file(sys::join(R, plat::launcher_file())) == "#!/bin/sh\necho v9.0.0\n" && plat::is_exe(sys::join(R, plat::launcher_file())));
        EXPECT(sys::read_file(sys::join(R, ".update/old/" + std::string(plat::launcher_file()))) == "#!/bin/sh\necho v1.0.1\n");
        EXPECT(sys::read_file(sys::join(R, "CHANGELOG.txt")).compare(0, 7, "v9.0.0\n") == 0);
        EXPECT(!sys::exists(sys::join(R, ".update/new")));
        // (the game kept as it was: not built, the same folder, the player's file in it)
        EXPECT(uc.game_folder == "main-game" && sys::game_stamp(sys::join(R, "main-game")) == "stamp-A");
        EXPECT(sys::exists(sys::join(R, "main-game/longshot_env.txt")) && !sys::exists(sys::join(uc.logs, "build-v9.0.0.log")));
        // (the new launcher starts: its version is the newest release's, so no banner; it clears what the update left)
        upd::set_version("v9.0.0");
        up = sys::paths(uc);
        upd::tidy(up, uc);
        for (int i = 0; i < 100 && sys::exists(sys::join(R, ".update")); i++) usleep(50000);
        EXPECT(!sys::exists(sys::join(R, ".update")));
        EXPECT(!checked_and_found(up, uc, &got) && !upd::pending(up, uc, nullptr));

        printf("  game update (Automatic: downloaded with the check)\n");
        make_release(dir, srv, "v9.1.0", "stamp-B", true, &tags);
        uc.updates = sys::kUpdatesAuto;
        EXPECT(checked_and_found(up, uc, &got));
        EXPECT(got.version == "v9.1.0" && got.rebuild && got.downloaded && upd::needed_gb(got) > 60);
        u = run_update(up, uc, got, fake);
        EXPECT(u.stage == upd::Stage::Restart && u.rebuild);
        EXPECT(sys::source_stamp(sys::join(R, "LongshotVR")) == "stamp-B" && sys::game_stamp(sys::join(R, "main-game")) == "stamp-A");
        upd::set_version("v9.1.0");
        up = sys::paths(uc);
        upd::tidy(up, uc);
        upd::Release again;
        EXPECT(upd::pending(up, uc, &again) && again.rebuild && !again.launcher && again.version == "v9.1.0");
        u = run_update(up, uc, again, fake);   // (the new launcher's --after-update)
        printf("    stage %d %s\n", (int)u.stage, u.error.c_str());
        EXPECT(u.stage == upd::Stage::Done);
        EXPECT(uc.game_folder == "v9.1.0-game" && sys::game_stamp(sys::join(R, "v9.1.0-game")) == "stamp-B");
        EXPECT(sys::exists(sys::join(R, "v9.1.0-game/longshot_env.txt")) && !sys::exists(sys::join(R, "main-game")));
        sys::Config saved;
        sys::load_config(saved);
        EXPECT(saved.game_folder == "v9.1.0-game");
        up = sys::paths(uc);
        EXPECT(up.game_built && !upd::pending(up, uc, nullptr));
        uc.updates = sys::kUpdatesNotify;
        for (int i = 0; i < 100 && sys::exists(sys::join(R, ".update")); i++) usleep(50000);
        EXPECT(!checked_and_found(up, uc, &got));

        printf("  bad checksum\n");
        make_release(dir, srv, "v9.2.0", "stamp-B", false, &tags);
        EXPECT(checked_and_found(up, uc, &got) && got.version == "v9.2.0" && !got.rebuild);
        u = run_update(up, uc, got, fake);
        EXPECT(u.stage == upd::Stage::Failed && u.error == "Bad download");
        EXPECT(sys::read_file(sys::join(R, plat::launcher_file())) == "#!/bin/sh\necho v9.1.0\n");
        EXPECT(!sys::exists(sys::join(R, ".update/new")) && !sys::exists(sys::join(R, ".update/download/v9.2.0/" + got.archive)));
        EXPECT(uc.game_folder == "v9.1.0-game");

        printf("  install that fails midway (rolled back)\n");
        {
            // (zzz, last in the archive: the folder there cannot be moved away, its own permission taken off)
            std::string zzz = sys::join(R, "zzz");
            write(sys::join(zzz, "file"), "old\n");
            chmod(zzz.c_str(), 0555);
            make_release(dir, srv, "v9.3.0", "stamp-B", true, &tags, "zzz");
            EXPECT(checked_and_found(up, uc, &got) && got.version == "v9.3.0");
            u = run_update(up, uc, got, fake);
            printf("    stage %d %s\n", (int)u.stage, u.error.c_str());
            EXPECT(u.stage == upd::Stage::Failed && u.error == "Install failed");
            EXPECT(sys::read_file(sys::join(R, plat::launcher_file())) == "#!/bin/sh\necho v9.1.0\n");
            EXPECT(sys::read_file(sys::join(R, "CHANGELOG.txt")).compare(0, 7, "v9.1.0\n") == 0);
            EXPECT(sys::exists(sys::join(R, "LongshotVR/nx2/make_game.py")) && sys::exists(sys::join(R, "builder/usr/python/bin/python3")));
            EXPECT(sys::read_file(sys::join(zzz, "file")) == "old\n" && !sys::exists(sys::join(R, ".update/new")));
            chmod(zzz.c_str(), 0755);
            sys::remove_tree(zzz);
        }

        printf("  rebuild that fails\n");
        write(sys::join(R, "LongshotVR/GAME_STAMP"), "stamp-C\n");
        up = sys::paths(uc);
        EXPECT(upd::pending(up, uc, &again));
        setenv("FAKE_FAIL", "1", 1);
        u = run_update(up, uc, again, fake);
        unsetenv("FAKE_FAIL");
        EXPECT(u.stage == upd::Stage::Failed && u.error == "The compiler stopped.");
        EXPECT(uc.game_folder == "v9.1.0-game" && sys::paths(uc).game_built && !sys::exists(sys::join(R, "v9.1.0.1-game")));
        EXPECT(upd::pending(sys::paths(uc), uc, nullptr));   // (still offered)

        printf("  NVIDIA DLSS\n");
        write(sys::join(R, "LongshotVR/GAME_STAMP"), "stamp-B\n");
        up = sys::paths(uc);
        const std::string commit(40, 'a'), lic(64, 'b'), fetch = sys::join(R, "LongshotVR/scripts/fetch.py");
        EXPECT(sys::dlss_sdk(up.repo).license.empty() && !sys::dlss_shown(up, uc));   // (a source without it: no option)
        write(fetch, "\nDLSS_COMMIT = \"" + commit + "\"   # (x)\nFSR = 1\n    (\"LICENSE.txt\", \"no\")\nDLSS = Dlss(\n        (\"LICENSE.txt\", \"" + lic + "\"),\n");
        sys::DlssSdk sdk = sys::dlss_sdk(up.repo);
        EXPECT(sdk.license == lic && sdk.page == "https://github.com/NVIDIA/DLSS/blob/" + commit + "/LICENSE.txt");
        EXPECT(sys::dlss_card({"Intel(R) UHD Graphics", "NVIDIA GeForce RTX 3060 Ti"}) && sys::dlss_card({" NVIDIA RTX A2000"}));
        EXPECT(!sys::dlss_card({}) && !sys::dlss_card({"NVIDIA GeForce GTX 1660", "AMD Radeon RX 7800 XT", "NVIDIA GeForce MX450"}));
        if (sys::kDlssOffered) {   // (the option offered: chosen, its license accepted, built with it and again without)
            EXPECT(!uc.dlss && !sys::dlss_on(up, uc) && !upd::pending(up, uc, nullptr));   // (off: nothing asked for)
            uc.dlss = true, uc.nvidia_license = "another";   // (not this license: not accepted, not built, and still shown)
            EXPECT(!sys::dlss_on(up, uc) && !upd::pending(up, uc, nullptr) && sys::dlss_shown(up, uc) && !sys::first_build(up, uc).dlss);
            uc.nvidia_license = lic;
            sys::save_config(uc);
            sys::Config kept_dlss;
            sys::load_config(kept_dlss);
            EXPECT(kept_dlss.dlss && kept_dlss.nvidia_license == lic);
            EXPECT(sys::dlss_on(up, uc) && sys::first_build(up, uc).dlss && upd::pending(up, uc, &again) && again.rebuild && !again.launcher);
            const std::string args_file = sys::join(dir, "dlss-args");
            setenv("FAKE_ARGS", args_file.c_str(), 1);
            setenv("LONGSHOT_NGX_SDK", "/someone/elses", 1);   // (one set on the PC is never taken)
            u = run_update(up, uc, again, fake);
            std::string fake_args = "\n" + sys::read_file(args_file);
            EXPECT(u.stage == upd::Stage::Done && uc.game_folder == "v9.1.0.1-game" && sys::dlss_built(sys::join(R, uc.game_folder)));
            EXPECT(has(fake_args, "--fetch-ngx-sdk") && has(fake_args, "--accept-nvidia-license") &&
                   has(fake_args, "LONGSHOT_NGX_SDK=" + sys::join(sys::join(R, "main-work"), "ngx-sdk")));
            up = sys::paths(uc);
            EXPECT(!upd::pending(up, uc, nullptr));
            uc.dlss = false;   // (off again: built again without it, and the old one offered nothing of it)
            EXPECT(upd::pending(up, uc, &again));
            u = run_update(up, uc, again, fake);
            fake_args = "\n" + sys::read_file(args_file);
            EXPECT(u.stage == upd::Stage::Done && uc.game_folder == "v9.1.0-game" && !sys::dlss_built(sys::join(R, uc.game_folder)));
            EXPECT(fake_args.find("ngx-sdk") == std::string::npos && fake_args.find("nvidia") == std::string::npos && has(fake_args, "LONGSHOT_NGX_SDK="));
            unsetenv("FAKE_ARGS"), unsetenv("LONGSHOT_NGX_SDK");
        } else {   // (v1.0.0: hidden on every PC; a saved dlss=1 with its license accepted kept in launcher.ini, never built)
            uc.dlss = true, uc.nvidia_license = lic;
            sys::save_config(uc);
            sys::Config kept_dlss;
            sys::load_config(kept_dlss);
            EXPECT(kept_dlss.dlss && kept_dlss.nvidia_license == lic);   // (kept: the row comes back as it was)
            EXPECT(!sys::dlss_shown(up, uc) && !sys::dlss_on(up, uc) && !upd::pending(up, uc, nullptr));
            const sys::BuildJob j = sys::first_build(up, uc);
            EXPECT(!j.dlss);
            const std::string args_file = sys::join(dir, "dlss-args");
            setenv("FAKE_ARGS", args_file.c_str(), 1);
            sys::BuildState s;
            s.running = true;
            EXPECT(sys::build_start(up, j, fake));
            for (int i = 0; i < 400 && !s.finished; i++) usleep(50000), sys::build_poll(s);
            const std::string fake_args = "\n" + sys::read_file(args_file);
            EXPECT(s.finished && fake_args.find("--fetch-ngx-sdk") == std::string::npos &&
                   fake_args.find("--accept-nvidia-license") == std::string::npos);
            unsetenv("FAKE_ARGS");
            uc.dlss = false, uc.nvidia_license.clear();
        }
        // (the option's own source, this repository's: what it pins is found)
        const std::string real = sys::parent(sys::parent(sys::parent(sys::parent(fake))));
        EXPECT(sys::dlss_sdk(real).license.size() == 64);

        printf("  tidy\n");
        sys::make_dirs(sys::join(R, "v9.9.9-game"));
        sys::make_dirs(sys::join(sys::data_dir(), "versions/v9.9.9/LongshotVR"));
        upd::tidy(sys::paths(uc), uc);
        EXPECT(!sys::exists(sys::join(R, "v9.9.9-game")) && !sys::exists(sys::join(sys::data_dir(), "versions/v9.9.9")));
        EXPECT(sys::exists(sys::join(R, "v9.1.0-game")));
        plat::kill_tree(server);
        plat::wait(server);
        unsetenv("LONGSHOTVR_DEV_RELEASES");
    }
    {   // (Play in VR: the headset picture. A runtime that does not answer changes nothing and stops nothing; the launcher's
        // own size is kept in its settings, its marker, so it follows the headset and the player's own is never touched)
        printf("headset picture at Play\n");
        const std::string ini = sys::join(dir, "data/longshot/longshot_options.ini");
        const bool had = sys::exists(ini);
        const std::string was = had ? sys::read_file(ini) : "";
        write(ini, "view=1\n");
        sys::Runtime none;
        none.set_env = sys::join(dir, "missing.json");
        sys::Config pc;
        std::string line = sys::headset_picture(p, &pc, none, 1500);
        EXPECT(line.find("Output resolution left as it is") != std::string::npos && line.find("launcher: headset picture: ") == 0);
        EXPECT(sys::read_file(ini) == "view=1\n" && pc.auto_output_res.empty());
        unsetenv("XR_RUNTIME_JSON");
        pc.auto_output_res = "2872x2296";
        sys::save_config(pc);
        sys::Config back;
        sys::load_config(back);
        EXPECT(back.auto_output_res == "2872x2296");
        back.auto_output_res.clear();
        sys::save_config(back);
        // (the build's own value: recorded only while the player has no settings file, which the game then fills from the
        // game folder's; with theirs there it is never the build's)
        const std::string built = sys::join(p.game, "longshot_options.ini");
        const bool had_built = sys::exists(built);
        const std::string was_built = had_built ? sys::read_file(built) : "";
        write(built, "compile_shaders=0\noutput_res=2560x1440\n");
        sys::Config bc;
        sys::note_build_picture(p.game, &bc);
        EXPECT(bc.build_output_res.empty());   // (the player's file is there: view=1)
        std::remove(ini.c_str());
        sys::note_build_picture(p.game, &bc);
        EXPECT(bc.build_output_res == "2560x1440");
        sys::save_config(bc);
        sys::Config bback;
        sys::load_config(bback);
        EXPECT(bback.build_output_res == "2560x1440");
        line = sys::headset_picture(p, &bback, none, 1500);   // (no headset: the build's record stays, nothing written)
        unsetenv("XR_RUNTIME_JSON");
        EXPECT(bback.build_output_res == "2560x1440" && sys::read_file(built) == "compile_shaders=0\noutput_res=2560x1440\n");
        bback.build_output_res.clear();
        sys::save_config(bback);
        if (had_built) write(built, was_built);
        else std::remove(built.c_str());
        if (had) write(ini, was);
        else std::remove(ini.c_str());
    }
    {   // (the file dialog: its answer is its stdout's last line, a file that is there. A toolkit's warning on stderr, or a line
        // of it on stdout, is not taken: zenity's GTK warning went into the game file and broke launcher.ini, 4 Dec)
        printf("file dialog\n");
        const std::string bin = sys::join(dir, "fakebin"), game = sys::join(dir, "Ocarina of Time 1.1.1.nup");
        write(game, "x");
        write(sys::join(bin, "zenity"),
              "#!/bin/sh\necho '(zenity:528564): dbind-WARNING **: Couldn'\\''t connect to accessibility bus' >&2\nprintf '%s\\n' \"$FAKE_PICK\"\n"
              "echo '(zenity:528564): Gtk-WARNING **: closing' >&2\n");   // (warnings before and after its answer, on stderr)
        chmod(sys::join(bin, "zenity").c_str(), 0755);
        const std::string path_was = plat::env("PATH");
        setenv("PATH", (bin + ":" + path_was).c_str(), 1);
        setenv("FAKE_PICK", game.c_str(), 1);
        EXPECT(plat::pick(false, "Game file", dir, "Game", {"*.nup"}) == game);   // (the warning on stderr: left out)
        setenv("FAKE_PICK", ("Gtk-Message: 17:27:18: Failed to load module\n" + game).c_str(), 1);
        EXPECT(plat::pick(false, "Game file", dir, "Game", {"*.nup"}) == game);   // (a warning on stdout: the last line taken)
        setenv("FAKE_PICK", sys::join(dir, "nowhere.nup").c_str(), 1);
        EXPECT(plat::pick(false, "Game file", dir, "Game", {"*.nup"}).empty());   // (no such file: nothing)
        setenv("FAKE_PICK", dir.c_str(), 1);
        EXPECT(plat::pick(false, "Game file", dir, "Game", {"*.nup"}).empty() && plat::pick(true, "Folder", dir, "", {}) == dir);
        setenv("PATH", path_was.c_str(), 1);
        unsetenv("FAKE_PICK");
        // (launcher.ini: a line that is no key=value, as the broken one had, is left out when read and gone once saved; a value
        // with a line break is never written)
        printf("launcher.ini with a broken line\n");
        write(sys::config_path(), "mode=desktop\ngame_file=\n(zenity:528564): dbind-WARNING **: Couldn't connect\n" + game +
                                      "\nasked_copy=1\n");
        sys::Config broken;
        sys::load_config(broken);
        EXPECT(broken.mode == "desktop" && broken.game_file.empty() && broken.asked_copy);
        broken.longshot = "/somewhere\nelse";
        sys::save_config(broken);
        const std::string saved = sys::read_file(sys::config_path());
        EXPECT(saved.find("zenity") == std::string::npos && saved.find(game) == std::string::npos);
        EXPECT(saved.find("\nlongshot_folder=\n") != std::string::npos && saved.find("else") == std::string::npos);
        sys::Config again;
        sys::load_config(again);
        EXPECT(again.mode == "desktop" && again.asked_copy && again.longshot.empty());
        std::remove(sys::config_path().c_str());
    }
    EXPECT(upd::newer("v0.10.0", "v0.9.1") && !upd::newer("v0.1.0", "v0.1.0"));
    {   // (SHA-256 against FIPS 180-4's examples)
        std::string f = sys::join(dir, "abc.txt");
        write(f, "abc");
        EXPECT(upd::sha256_file(f) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        write(f, "");
        EXPECT(upd::sha256_file(f) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
        write(f, "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");
        EXPECT(upd::sha256_file(f) == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    }
    {   // (the game file's check runs in the Longshot Folder's work folder, not the builder's default on the system drive)
        std::string args = sys::join(dir, "check-args.txt");
        setenv("FAKE_ARGS", args.c_str(), 1);
        sys::check_game_file(p, "/nowhere/game.nup", fake);
        bool ok2 = false;
        std::string t2;
        for (int i = 0; i < 100 && !sys::poll_check(&ok2, &t2); i++) usleep(50000);
        unsetenv("FAKE_ARGS");
        std::string a = "\n" + sys::read_file(args);
        EXPECT(a.find("\n--work\n" + p.work + "\n") != std::string::npos);
        EXPECT(a.find("\nTMPDIR=" + sys::join(p.work, "tmp") + "\n") != std::string::npos);
    }

    printf(fails ? "%d failed\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
