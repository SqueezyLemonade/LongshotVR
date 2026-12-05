// system.h's settings, folders, builder and game: the same on every platform (what differs is platform.h's).
#include "system.h"
#include "update.h"
#include "picture_size.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <algorithm>
#include <atomic>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace sys {

// (UTF-8 in and out of std::filesystem: a plain std::string is the ANSI code page's on Windows)
static fs::path P(const std::string &s) { return fs::u8path(s); }
static std::string S(const fs::path &p) { return p.u8string(); }

double now_seconds() { return plat::now_seconds(); }

// ---- paths ----
std::string home() { return plat::home(); }
std::string data_dir() { return plat::data_dir(); }
std::string exe_dir() { return plat::exe_dir(); }
std::string config_path() { return join(plat::config_dir(), "launcher.ini"); }
std::string join(const std::string &a, const std::string &b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    char s = plat::sep();
    return a.back() == '/' || a.back() == s ? a + b : a + s + b;
}
std::string parent(const std::string &p) { return S(P(p).parent_path()); }
std::string base_name(const std::string &p) { return S(P(p).filename()); }
bool exists(const std::string &p) {
    std::error_code e;
    return !p.empty() && fs::exists(P(p), e);
}
bool is_dir(const std::string &p) {
    std::error_code e;
    return !p.empty() && fs::is_directory(P(p), e);
}
bool make_dirs(const std::string &p) {
    std::error_code e;
    if (p.empty() || is_dir(p)) return true;
    fs::create_directories(P(p), e);
    return is_dir(p);
}
double free_gb(const std::string &start) {
    fs::path p = P(start);
    while (!p.empty() && !is_dir(S(p)) && p != p.parent_path()) p = p.parent_path();
    return p.empty() ? -1 : plat::free_gb(S(p));
}
void open_folder(const std::string &p) {
    make_dirs(p);
    plat::open(p);
}
std::string pretty(const std::string &p) {
    std::string h = home();
    return !h.empty() && p.compare(0, h.size(), h) == 0 && (p.size() == h.size() || p[h.size()] == '/' || p[h.size()] == plat::sep())
               ? "~" + p.substr(h.size())
               : p;
}
std::string read_file(const std::string &p) {
    std::ifstream f(P(p), std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
bool copy_file(const std::string &from, const std::string &to) {
    std::error_code e;
    return fs::copy_file(P(from), P(to), fs::copy_options::overwrite_existing, e);
}
bool remove_tree(const std::string &p) {
    if (p.empty() || P(p) == P(p).root_path() || P(p) == P(home())) return false;
    std::error_code e;
    fs::remove_all(P(p), e);
    return !e;
}

static std::string first_line(const std::string &file) {
    std::string t = read_file(file);
    t = t.substr(0, t.find_first_of("\r\n"));
    while (!t.empty() && t.back() == ' ') t.pop_back();
    return t;
}
std::string source_stamp(const std::string &repo) { return repo.empty() ? "" : first_line(join(repo, "GAME_STAMP")); }
std::string game_stamp(const std::string &game) { return game.empty() ? "" : first_line(join(game, ".longshotvr_stamp")); }

static bool is_builder(const std::string &b) { return plat::is_exe(plat::builder_python(b)); }
static bool is_repo(const std::string &d) { return exists(join(d, "nx2/make_game.py")) && is_dir(join(d, "vr/launcher")); }

std::string find_repo() {
    // (the release archive's source beside the launcher; in a checkout, the launcher's own folder upwards: vr/launcher/build/)
    std::string here = exe_dir();
    for (const char *beside : {"LongshotVR", "source"})
        if (is_repo(join(here, beside))) return join(here, beside);
    std::string d = here;
    for (int i = 0; i < 6 && !d.empty(); i++) {
        if (is_repo(d)) return d;
        std::string up = parent(d);
        if (up == d) break;
        d = up;
    }
    return "";
}

std::string find_longshot() {
    // (the release archive: builder/ beside the launcher, or beside the launcher's folder)
    std::string here = exe_dir();
    for (const std::string &d : {here, parent(here)})
        if (is_builder(join(d, "builder"))) return d;
    return "";
}

static std::string builder_tag(const std::string &builder) {
    // (the builder's parts list: its first line, "tag v2.1.0")
    for (const char *list : {"longshot-linux.txt", "longshot-windows.txt"}) {
        std::string t = read_file(join(builder, list));
        if (t.compare(0, 4, "tag ") == 0) return t.substr(4, t.find_first_of("\r\n") - 4);
    }
    return "";
}

Paths paths(const Config &c) {
    Paths p;
    p.longshot = c.longshot.empty() ? find_longshot() : c.longshot;
    p.repo = c.longshotvr.empty() ? find_repo() : c.longshotvr;
    p.builder = join(p.longshot, "builder");
    p.python = plat::builder_python(p.builder);
    p.game = join(p.longshot, c.game_folder.empty() ? "main-game" : c.game_folder);
    p.work = join(p.longshot, "main-work");
    p.make_game = join(p.repo, "nx2/make_game.py");
    p.game_bin = p.longshot.empty() ? "" : plat::game_bin(p.game);
    p.logs = c.logs.empty() ? join(data_dir(), "logs") : c.logs;
    p.crashes = join(p.logs, "crashes");
    std::string xdg_cache = plat::env("XDG_CACHE_HOME");
    p.cache = !xdg_cache.empty() ? xdg_cache : p.longshot.empty() ? "" : join(p.longshot, "cache");
    p.builder_ok = !p.longshot.empty() && is_builder(p.builder);
    if (p.builder_ok) p.builder_tag = builder_tag(p.builder);
    p.repo_ok = !p.repo.empty() && exists(p.make_game);
    p.game_built = !p.game_bin.empty();
    return p;
}

// ---- settings ----
static const char *kRuntimeKeys[kRuntimeKinds] = {"system", "wivrn", "steamvr", "monado", "custom"};
const char *runtime_key(int kind) { return kind >= 0 && kind < kRuntimeKinds ? kRuntimeKeys[kind] : "system"; }

static void load_config_file(Config &c, const std::string &path) {
    std::ifstream f(P(path));
    std::string line;
    while (std::getline(f, line)) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "mode") c.mode = v == "desktop" ? "desktop" : "vr";
        else if (k == "remember") c.remember = v != "0";
        else if (k == "on_game_start") c.on_start = v == "keep" ? kKeepLauncher : kCloseLauncher;
        else if (k == "updates") c.updates = v == "auto" ? kUpdatesAuto : v == "off" ? kUpdatesOff : kUpdatesNotify;
        else if (k == "vr_runtime") {
            c.runtime = kRuntimeSystem;
            for (int i = 0; i < kRuntimeKinds; i++)
                if (v == kRuntimeKeys[i]) c.runtime = i;
        }
        else if (k == "vr_runtime_json") c.runtime_json = v;
        else if (k == "start_with") c.start_with = v;
        else if (k == "longshot_folder") c.longshot = v;
        else if (k == "longshotvr_folder") c.longshotvr = v;
        else if (k == "game_folder") c.game_folder = v.empty() ? "main-game" : v;
        else if (k == "logs_folder") c.logs = v;
        else if (k == "game_file") c.game_file = v;
        else if (k == "dlss") c.dlss = v == "1";
        else if (k == "nvidia_license") c.nvidia_license = v;
        else if (k == "asked_copy") c.asked_copy = v == "1";
        else if (k == "asked_shortcut") c.asked_shortcut = v == "1";
        else if (k == "auto_output_res") c.auto_output_res = v;
        else if (k == "build_output_res") c.build_output_res = v;
    }
}
void load_config(Config &c) { load_config_file(c, config_path()); }
// (a value of one line: one with a line break, a dialog's warning taken with its answer (4 Dec), broke the file's lines;
// refused, said, and left empty)
static std::string one_line(const char *key, const std::string &v) {
    if (v.find_first_of("\r\n") == std::string::npos) return v;
    fprintf(stderr, "launcher: %s not saved: its value has a line break\n", key);
    return "";
}
void save_config(const Config &c) {
    std::string path = config_path();
    make_dirs(parent(path));
    std::string tmp = path + ".new";
    {
        std::ofstream f(P(tmp));
        f << "# LongshotVR Launcher\n"
          << "mode=" << c.mode << "\n"
          << "remember=" << (c.remember ? 1 : 0) << "\n"
          << "on_game_start=" << (c.on_start == kKeepLauncher ? "keep" : "close") << "\n"
          << "updates=" << (c.updates == kUpdatesAuto ? "auto" : c.updates == kUpdatesOff ? "off" : "notify") << "\n"
          << "vr_runtime=" << runtime_key(c.runtime) << "\n"
          << "vr_runtime_json=" << one_line("vr_runtime_json", c.runtime_json) << "\n"
          << "start_with=" << one_line("start_with", c.start_with) << "\n"
          << "longshot_folder=" << one_line("longshot_folder", c.longshot) << "\n"
          << "longshotvr_folder=" << one_line("longshotvr_folder", c.longshotvr) << "\n"
          << "game_folder=" << one_line("game_folder", c.game_folder) << "\n"
          << "logs_folder=" << one_line("logs_folder", c.logs) << "\n"
          << "game_file=" << one_line("game_file", c.game_file) << "\n"
          << "dlss=" << (c.dlss ? 1 : 0) << "\n"
          << "nvidia_license=" << one_line("nvidia_license", c.nvidia_license) << "\n"
          << "asked_copy=" << (c.asked_copy ? 1 : 0) << "\n"
          << "asked_shortcut=" << (c.asked_shortcut ? 1 : 0) << "\n"
          << "auto_output_res=" << one_line("auto_output_res", c.auto_output_res) << "\n"
          << "build_output_res=" << one_line("build_output_res", c.build_output_res) << "\n";
        if (!f) return;
    }
    std::error_code e;
    fs::rename(P(tmp), P(path), e);   // (whole or not at all: a kill mid-write leaves the old file)
}

// ---- processes ----
static void read_lines(Proc p, std::function<void(const std::string &)> each) {
    std::string pending;
    char buf[8192];
    long n;
    while ((n = plat::read_out(p, buf, sizeof buf)) > 0) {
        pending.append(buf, (size_t)n);
        size_t nl;
        while ((nl = pending.find_first_of("\r\n")) != std::string::npos) {
            if (nl) each(pending.substr(0, nl));
            pending.erase(0, nl + 1);
        }
    }
    if (!pending.empty()) each(pending);
    plat::close_out(p);
}

std::string run(const std::vector<std::string> &argv, const std::string &cwd, int *code) {
    Proc p = plat::spawn(argv, {}, cwd, plat::Out::Pipe);
    std::string out;
    if (!p.ok()) {
        if (code) *code = -1;
        return out;
    }
    char buf[4096];
    long n;
    while ((n = plat::read_out(p, buf, sizeof buf)) > 0) out.append(buf, (size_t)n);
    plat::close_out(p);
    int c = plat::wait(p);
    if (code) *code = c;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
    return out;
}

// ---- dialogs: plat::pick on a thread ----
namespace {
std::mutex dlg_mu;
std::function<void(std::string)> dlg_done;
std::string dlg_result;
std::atomic<bool> dlg_busy{false}, dlg_ready{false};

void dialog(bool folder, const std::string &title, const std::string &start, const std::string &filter_name,
            const std::vector<std::string> &patterns, std::function<void(std::string)> done) {
    if (dlg_busy.exchange(true)) return;
    {
        std::lock_guard<std::mutex> l(dlg_mu);
        dlg_done = std::move(done);
    }
    std::thread([=] {
        std::string r = plat::pick(folder, title, start, filter_name, patterns);
        std::lock_guard<std::mutex> l(dlg_mu);
        dlg_result = r;
        dlg_ready = true;
    }).detach();
}
}  // namespace

void choose_folder(const std::string &title, const std::string &start, std::function<void(std::string)> done) {
    dialog(true, title, start, "", {}, std::move(done));
}
void choose_file(const std::string &title, const std::string &start, const std::string &filter_name,
                 const std::vector<std::string> &patterns, std::function<void(std::string)> done) {
    dialog(false, title, start, filter_name, patterns, std::move(done));
}
bool dialog_open() { return dlg_busy; }
void poll_dialogs() {
    if (!dlg_ready) return;
    std::function<void(std::string)> done;
    std::string r;
    {
        std::lock_guard<std::mutex> l(dlg_mu);
        done.swap(dlg_done);
        r = dlg_result;
        dlg_ready = false;
        dlg_busy = false;
    }
    if (done) done(r);
}

// ---- the builder ----
namespace {
std::mutex b_mu;
std::deque<std::string> b_lines;
Proc b_proc;   // (under b_mu)
std::string b_stamp;   // (under b_mu: the source's game stamp, for the folder once built)
std::atomic<bool> b_eof{false}, b_cancel{false};

std::mutex c_mu;
bool c_done = false, c_ok = false;
std::string c_text;
}  // namespace

// The builder's environment, as vr/tools/build.sh gives it: the toolchain of the unpacked Longshot builder and the LongshotVR
// source as Longshot's tools. Not build.sh's LONGSHOT_KEEP_BUILD_FILES: a player's build lets the translated code go once the
// game is built (1.5 GB) and keeps its compiled objects, so an update compiles only what changed (make_game.py)
static Env tools_env(const Paths &p, const std::string &repo) {
    Env e = plat::builder_env(p.builder);
    e["LONGSHOT_TOOLS"] = repo;
    if (!p.cache.empty()) e["XDG_CACHE_HOME"] = p.cache;
    e["PYTHONUNBUFFERED"] = "1";
    // (temporary files in the work folder, on the Longshot Folder's drive: not the system drive's %TEMP%, nor a /tmp in RAM)
    if (!p.work.empty() && make_dirs(join(p.work, "tmp")))
        for (const char *t : {"TMPDIR", "TEMP", "TMP"}) e[t] = join(p.work, "tmp");
    return e;
}

// ---- NVIDIA DLSS ----
DlssSdk dlss_sdk(const std::string &repo) {
    DlssSdk d;
    std::string t = repo.empty() ? "" : read_file(join(repo, "scripts/fetch.py"));
    auto quoted = [&](size_t at) {   // (the next "..." from at)
        size_t a = at == std::string::npos ? at : t.find('"', at), b = a == std::string::npos ? a : t.find('"', a + 1);
        return b == std::string::npos ? std::string() : t.substr(a + 1, b - a - 1);
    };
    auto hex = [](const std::string &s, size_t n) { return s.size() == n && s.find_first_not_of("0123456789abcdef") == std::string::npos; };
    static const std::string kFile = "(\"LICENSE.txt\",";
    size_t table = t.find("\nDLSS = Dlss("), file = table == std::string::npos ? table : t.find(kFile, table);
    std::string commit = quoted(t.find("\nDLSS_COMMIT = ")), license = file == std::string::npos ? "" : quoted(file + kFile.size());
    if (hex(commit, 40) && hex(license, 64)) d.license = license, d.page = "https://github.com/NVIDIA/DLSS/blob/" + commit + "/LICENSE.txt";
    return d;
}
bool dlss_card(const std::vector<std::string> &names) {
    for (auto &n : names)
        if (n.find("NVIDIA") != std::string::npos && n.find("RTX") != std::string::npos) return true;
    return false;
}
bool dlss_shown(const Paths &p, const Config &c) {
    if (!kDlssOffered) return false;
    static const bool card = dlss_card(plat::gpu_names());
    return !dlss_sdk(p.repo).license.empty() && (card || c.dlss || dlss_built(p.game));
}
bool dlss_built(const std::string &game) {
    std::error_code e;
    for (auto &f : fs::directory_iterator(P(join(game, "ngx")), e)) {
        std::string n = S(f.path().filename());
        if (n == "nvngx_dlss.dll" || n.compare(0, 22, "libnvidia-ngx-dlss.so.") == 0) return true;
    }
    return false;
}
bool dlss_on(const Paths &p, const Config &c) {
    if (!kDlssOffered) return false;   // (a dlss=1 kept, never built: kDlssOffered)
    const std::string license = dlss_sdk(p.repo).license;
    return c.dlss && !license.empty() && c.nvidia_license == license;
}
bool dlss_change(const Paths &p, const Config &c) { return p.game_built && p.builder_ok && p.repo_ok && dlss_on(p, c) != dlss_built(p.game); }

static std::vector<std::string> make_game_cmd(const Paths &p, const std::string &repo, const std::string &fake) {
    if (!fake.empty()) return {"python3", "-I", fake};
    return {p.python, "-I", join(repo, "nx2/make_game.py")};
}

BuildJob first_build(const Paths &p, const Config &c) {
    BuildJob j;
    j.repo = p.repo, j.game_file = c.game_file, j.out = p.game, j.work = p.work, j.log = join(p.logs, "build.log");
    j.dlss = dlss_on(p, c);
    return j;
}

bool build_start(const Paths &p, const BuildJob &j, const std::string &fake) {
    {
        std::lock_guard<std::mutex> l(b_mu);
        if (b_proc.ok()) return false;
    }
    std::vector<std::string> argv = make_game_cmd(p, j.repo, fake);
    if (!j.update.empty()) argv.insert(argv.end(), {"--update", j.update});
    else if (!j.from_game.empty())
        argv.insert(argv.end(), {"--romfs", join(j.from_game, "romfs"), "--exefs", join(j.from_game, ".longshot_exefs"), "--out", j.out});
    else argv.insert(argv.end(), {"--game", j.game_file, "--out", j.out});
    if (!j.log.empty()) make_dirs(parent(j.log));
    argv.insert(argv.end(), {"--work", j.work});
    if (!j.log.empty()) argv.insert(argv.end(), {"--log", j.log});
    // (NVIDIA's SDK is kept in the work folder, which every build shares: the source beside the launcher goes with an update.
    // Off: one named outside the launcher is not taken either)
    Env env = tools_env(p, j.repo);
    if (j.dlss) {
        argv.insert(argv.end(), {"--fetch-ngx-sdk", "--accept-nvidia-license"});
        env["LONGSHOT_NGX_SDK"] = join(j.work, "ngx-sdk");
    } else {
        env["LONGSHOT_NGX_SDK"] = std::nullopt;
    }
    Proc pr = plat::spawn(argv, env, j.repo, plat::Out::Pipe);
    if (!pr.ok()) return false;
    {
        std::lock_guard<std::mutex> l(b_mu);
        b_lines.clear();
        b_lines.push_back("@@stage read");
        b_proc = pr;
        b_stamp = source_stamp(j.repo);
    }
    b_eof = false, b_cancel = false;
    std::thread([pr] {
        read_lines(pr, [](const std::string &line) {
            std::lock_guard<std::mutex> l(b_mu);
            b_lines.push_back(line);
        });
        b_eof = true;
    }).detach();
    return true;
}

static Step step_of(const std::string &stage) {
    if (stage == "lift") return Step::Translate;
    if (stage == "compile" || stage == "finish") return Step::Compile;
    if (stage == "shaders") return Step::Shaders;
    return Step::Check;
}

void build_poll(BuildState &s) {
    std::deque<std::string> lines;
    {
        std::lock_guard<std::mutex> l(b_mu);
        lines.swap(b_lines);
    }
    for (auto &line : lines) {
        if (!line.compare(0, 8, "@@stage ")) {
            size_t sp = line.find(' ', 8);
            Step st = step_of(line.substr(8, sp == std::string::npos ? std::string::npos : sp - 8));
            if (st != s.step || s.step_started == 0) s.step_started = now_seconds();
            s.step = st, s.fraction = 0, s.eta = -1;
        } else if (!line.compare(0, 11, "@@progress ")) {
            s.fraction = atof(line.c_str() + 11);
        } else if (!line.compare(0, 6, "@@eta ")) {
            s.eta = atof(line.c_str() + 6);
        } else if (!line.compare(0, 7, "@@done ")) {
            s.folder = line.substr(7);
        } else if (!line.compare(0, 8, "@@error ")) {
            s.error = line.substr(8);
        }
    }
    if (!b_eof) return;
    std::lock_guard<std::mutex> l(b_mu);
    int code = -1;
    if (b_proc.ok() && plat::exited(b_proc, &code)) {
        b_proc = Proc();
        s.running = false, s.finished = true;
        s.cancelled = b_cancel;
        s.ok = code == 0 && !s.folder.empty() && !b_cancel;
        if (s.ok) s.fraction = 1;
        // (what the game was built from, so an update knows whether it must be built again: update.h)
        std::string stamp = join(s.folder, ".longshotvr_stamp");
        if (s.ok && !b_stamp.empty()) {
            std::ofstream f(P(stamp));
            f << b_stamp << "\n";
        } else if (s.ok) {
            std::error_code e;
            fs::remove(P(stamp), e);   // (a checkout's source: nothing known)
        }
    }
}

void build_cancel() {
    std::lock_guard<std::mutex> l(b_mu);
    if (!b_proc.ok()) return;
    b_cancel = true;
    plat::kill_tree(b_proc);
}

void check_game_file(const Paths &p, const std::string &file, const std::string &fake) {
    {
        std::lock_guard<std::mutex> l(c_mu);
        c_done = false;
    }
    std::vector<std::string> argv = make_game_cmd(p, p.repo, fake);
    // (--work: make_game.py's default is the system drive's (%LOCALAPPDATA%\\LongshotBuilder on Windows), where the check
    // unpacks the game's code to look at it; the Longshot Folder's work folder keeps it on the drive the game is built on)
    argv.insert(argv.end(), {"--check", "--game", file, "--work", p.work});
    Env env = tools_env(p, p.repo);
    std::string cwd = p.repo;
    std::thread([argv, env, cwd] {
        Proc pr = plat::spawn(argv, env, cwd, plat::Out::Pipe);
        bool ok = false;
        std::string text;
        if (pr.ok()) {
            read_lines(pr, [&](const std::string &line) {
                if (!line.compare(0, 11, "@@check ok ")) ok = true, text = line.substr(11);
                else if (!line.compare(0, 12, "@@check bad ")) ok = false, text = line.substr(12);
                else if (!line.compare(0, 8, "@@error ") && text.empty()) text = line.substr(8);
            });
            plat::wait(pr);
        }
        std::lock_guard<std::mutex> l(c_mu);
        c_done = true, c_ok = ok, c_text = text;
    }).detach();
}

bool poll_check(bool *ok, std::string *text) {
    std::lock_guard<std::mutex> l(c_mu);
    if (!c_done) return false;
    c_done = false;
    *ok = c_ok, *text = c_text;
    return true;
}

// ---- the game ----
static bool has_line(const std::string &file, const char *start) {
    std::ifstream f(P(file));
    std::string line;
    while (std::getline(f, line))
        if (line.rfind(start, 0) == 0) return true;
    return false;
}

// (v1.0.2) The game's View, as the VR menu's View card stores it (vr/menu/vr_menu.inc vrm_set): view= 1 first person, 0 third
// person, with window_view= 1 for the Window. The settings file the game reads: the user folder's, else (before the game's
// first start with --user) the game folder's, which the game carries over
static std::string user_options_file() {
    bool pass = false;
    const std::string user = join(plat::game_user_dir(&pass), "longshot_options.ini");
    return pass ? user : "";
}
static std::string options_file(const Paths &p) {
    const std::string user = user_options_file();
    return !user.empty() && exists(user) ? user : join(p.game, "longshot_options.ini");
}
// One option's value in it, -1 when not set
int read_option(const Paths &p, const char *key) {
    std::ifstream f(P(options_file(p)));
    const std::string start = std::string(key) + "=";
    std::string line;
    int v = -1;
    while (std::getline(f, line))
        if (line.rfind(start, 0) == 0) v = atoi(line.c_str() + start.size());
    return v;
}
// One option's text in a settings file, empty when not set
static std::string option_text_in(const std::string &path, const char *key) {
    std::ifstream f(P(path));
    const std::string start = std::string(key) + "=";
    std::string line, v;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind(start, 0) == 0) v = line.substr(start.size());
    }
    return v;
}
static std::string read_option_text(const Paths &p, const char *key) { return option_text_in(options_file(p), key); }
static bool write_options_text(const Paths &p, const std::vector<std::pair<std::string, std::string>> &set);
// Options set in it, every other line kept as it is (one whole write)
bool write_options(const Paths &p, const std::vector<std::pair<std::string, int>> &set) {
    std::vector<std::pair<std::string, std::string>> text;
    for (auto &kv : set) text.push_back({kv.first, std::to_string(kv.second)});
    return write_options_text(p, text);
}
static bool write_options_text(const Paths &p, const std::vector<std::pair<std::string, std::string>> &set) {
    const std::string path = options_file(p);
    if (!is_dir(parent(path))) return false;
    std::ifstream in(P(path));
    std::string line, out;
    std::vector<bool> done(set.size());
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        for (size_t i = 0; i < set.size(); i++)
            if (line.rfind(set[i].first + "=", 0) == 0) line = set[i].first + "=" + set[i].second, done[i] = true;
        out += line + "\n";
    }
    in.close();
    for (size_t i = 0; i < set.size(); i++)
        if (!done[i]) out += set[i].first + "=" + set[i].second + "\n";
    const std::string tmp = path + ".new";
    {
        std::ofstream f(P(tmp), std::ios::binary);
        f << out;
        if (!f) return false;
    }
    std::error_code e;
    fs::rename(P(tmp), P(path), e);   // (whole or not at all, as the game's own save)
    return !e;
}
int read_view(const Paths &p) {
    const int view = read_option(p, "view");
    if (view < 0) return -1;
    return view == 1 ? kViewFirst : read_option(p, "window_view") > 0 ? kViewWindow : kViewThird;
}
bool write_view(const Paths &p, int v) {
    return write_options(p, {{"view", v == kViewFirst ? 1 : 0}, {"window_view", v == kViewWindow ? 1 : 0}});
}
int read_3d(const Paths &p) {   // (not set: the game's default)
    int v = read_option(p, "3d");
    v = GameVrOptions::vr_3d_of(v < 0 ? GameVrOptions().vr_stereo : v);
    return v == 4 ? k3dStereo : v == 1 ? k3dFromDepth : k3dMono;
}
bool write_3d(const Paths &p, int v) { return write_options(p, {{"3d", v == k3dStereo ? 4 : v == k3dFromDepth ? 1 : 0}}); }
int read_menu_button(const Paths &p) {   // (not set: the game's default; held to its range as the game's own reading is)
    const int v = read_option(p, "vr_menu_button");
    return (v < 0 ? GameVrOptions().vr_menu_button : v) > 0 ? kMenuSticks : kMenuY;
}
bool write_menu_button(const Paths &p, int v) { return write_options(p, {{"vr_menu_button", v == kMenuSticks ? 1 : 0}}); }

// ---- HookshotVR's saves and settings (the game's user folder: the same for plain Hookshot), copied once when asked ----
// Only copied: nothing of theirs is moved or changed, and nothing of LongshotVR's is overwritten
bool game_running() { return plat::process_running("longshot") || plat::process_running("hookshot"); }

static std::string new_user() {
    bool pass = false;
    return plat::game_user_dir(&pass);
}
static std::string old_user() { return join(parent(new_user()), base_name(new_user()) == "Longshot" ? "Hookshot" : "hookshot"); }
static std::string old_config() { return join(parent(plat::config_dir()), "HookshotVR/launcher.ini"); }

static bool empty_or_missing(const std::string &dir) {
    std::error_code e;
    return !fs::exists(P(dir), e) || (is_dir(dir) && fs::is_empty(P(dir), e));
}
static bool saves_to_copy() { return is_dir(join(old_user(), "save")) && !empty_or_missing(join(old_user(), "save")) && empty_or_missing(join(new_user(), "save")); }
static bool options_to_copy() { return exists(join(old_user(), "hookshot_options.ini")) && !exists(join(new_user(), "longshot_options.ini")); }
bool old_found() { return saves_to_copy() || options_to_copy(); }

// (host/nn_fs.c: a save the game was stopped in the middle of, which its next start finishes)
bool old_save_unfinished() {
    std::error_code e;
    if (!saves_to_copy()) return false;
    for (auto &d : fs::directory_iterator(P(join(old_user(), "save-work")), e))
        if (d.path().extension() == ".journal") return true;
    return false;
}

bool copy_old(Config *c) {
    std::error_code e;
    const std::string from = old_user(), to = new_user();
    if (!make_dirs(to)) return false;
    if (saves_to_copy()) {
        // (beside first, then renamed: whole or not at all)
        const std::string tmp = join(to, "save.copying");
        remove_tree(tmp);
        fs::copy(P(join(from, "save")), P(tmp), fs::copy_options::recursive, e);
        if (!e) fs::remove(P(join(to, "save")), e);   // (an empty folder only: it fails on anything else)
        if (!e) fs::rename(P(tmp), P(join(to, "save")), e);
        if (e) {
            remove_tree(tmp);
            return false;
        }
    }
    if (options_to_copy()) {
        const std::string tmp = join(to, "longshot_options.ini.copying");
        fs::copy_file(P(join(from, "hookshot_options.ini")), P(tmp), fs::copy_options::overwrite_existing, e);
        if (!e) fs::rename(P(tmp), P(join(to, "longshot_options.ini")), e);
        if (e) {
            fs::remove(P(tmp), e);
            return false;
        }
    }
    // The launcher's choices and the game file, not its folders (LongshotVR has its own)
    if (exists(old_config())) {
        Config old = *c;
        load_config_file(old, old_config());
        old.longshot = c->longshot, old.longshotvr = c->longshotvr, old.game_folder = c->game_folder, old.logs = c->logs;
        old.asked_copy = c->asked_copy, old.asked_shortcut = c->asked_shortcut;
        if (!c->game_file.empty()) old.game_file = c->game_file;
        *c = old;
    }
    return true;
}

// ---- save backups: Longshot's game makes none of its own, and desktop and VR play the same saves ----
// <data folder>/save-backups/<YYYYmmdd-HHMMSS>, one before a start when a save is newer than the last copy; the newest kept
static fs::file_time_type newest_file(const std::string &dir) {
    std::error_code e;
    fs::file_time_type t = fs::file_time_type::min();
    for (auto &d : fs::recursive_directory_iterator(P(dir), e))
        if (d.is_regular_file(e)) t = std::max(t, d.last_write_time(e));
    return t;
}
bool backup_saves() {
    const std::string from = join(new_user(), "save"), root = join(data_dir(), "save-backups");
    if (empty_or_missing(from)) return true;
    std::error_code e;
    if (!make_dirs(root)) return false;
    std::vector<std::string> kept;   // (dated names: oldest first when sorted)
    for (auto &d : fs::directory_iterator(P(root), e)) {
        const std::string n = d.path().filename().u8string();
        if (n.size() == 15 && n[8] == '-' && d.is_directory(e)) kept.push_back(n);
    }
    std::sort(kept.begin(), kept.end());
    if (!kept.empty() && newest_file(from) <= newest_file(join(root, kept.back()))) return true;
    char name[32];
    time_t now = time(nullptr);
    strftime(name, sizeof name, "%Y%m%d-%H%M%S", localtime(&now));
    const std::string tmp = join(root, "copying");
    remove_tree(tmp);
    fs::copy(P(from), P(tmp), fs::copy_options::recursive, e);
    if (!e) fs::rename(P(tmp), P(join(root, name)), e);
    if (e) {
        remove_tree(tmp);
        return false;
    }
    kept.push_back(name);
    for (size_t i = 0; i + kSaveBackups < kept.size(); i++) remove_tree(join(root, kept[i]));
    return true;
}

Env game_env(const Paths &p, const Config &c, bool vr, const Runtime &r) {
    // What the game needs from its launcher, the reasons kept short. No VRAM budget (RX_VK_VRAM_MB): every card gets
    // Longshot's own
    Env e{
        {"HOS_INPUT_BACKGROUND", "1"},                 // (controllers keep working while another window has the focus)
        {"SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1"},
        {"RX_VK_PRECOMPILE", "0"},                     // (the build prepared the shaders: the disk caches, not again)
        // (said either way: the game reads it before the ini's vr= (vr/headset/runtime_loader.inc), so Longshot's Desktop
        // Mode is never turned into VR by an inherited HOOKSHOT_VR or the ini)
        {"HOOKSHOT_VR", vr ? "1" : "0"},
    };
    if (vr) {
        // (a ceiling, not the headset's rate: the game's own frame limiter (60) is lifted to 120 so it never holds the game
        // below the headset, and the runtime paces the frames (xrWaitFrame) at whatever rate the headset runs. A 144 Hz
        // headset is held to 120)
        e["HOS_FPS_TARGET"] = "120";
        e["RX_VK_IMMEDIATE"] = "1";    // (the desktop window without vsync: fifo held the game to a 60 Hz monitor)
        // (the VR Runtime setting. System: as the launcher was started, so the loader picks its own; the VR checks set the
        // launcher's for their probe)
        e["XR_RUNTIME_JSON"] = r.set_env.empty() ? inherited_runtime_json() : std::optional<std::string>(r.set_env);
    }
    // (the shader caches the build prepared its pipelines into, under its XDG_CACHE_HOME, not the user's: NVIDIA's and Mesa's)
    if (!p.cache.empty() && is_dir(join(p.cache, "nvidia"))) {
        e["__GL_SHADER_DISK_CACHE_PATH"] = join(p.cache, "nvidia");
        e["__GL_SHADER_DISK_CACHE_SKIP_CLEANUP"] = "1";
    }
    if (!p.cache.empty() && (is_dir(join(p.cache, "mesa_shader_cache")) || is_dir(join(p.cache, "mesa_shader_cache_db"))))
        e["MESA_SHADER_CACHE_DIR"] = p.cache;
    // (the VR tab's GPU profile row: the GPU's passes timed this run. The settings file is in the user folder, or still
    // beside the game before its first start)
    bool pass = false;
    std::string user = plat::game_user_dir(&pass);
    if (has_line(join(user, "longshot_options.ini"), "gpu_profile=1") || has_line(join(p.game, "longshot_options.ini"), "gpu_profile=1"))
        e["RX_VK_PASS_TIMING"] = "1";
    return e;
}

std::vector<std::string> game_args(const Paths &) {
    bool pass = false;
    std::string user = plat::game_user_dir(&pass);
    if (pass) return {"--user", user};   // (the saves and settings outside the game folder, so a new build keeps them)
    return {};
}

// <logs>/last-run.log kept as last-run.1.log, the ones before as .2 to .5 (kRunsKept in all), the oldest dropped; a free
// number takes its neighbour, so none is dropped before they are all in use. A log that cannot be moved (Windows: still
// open) moves none of the others
static void keep_run_logs(const std::string &logs) {
    auto name = [&](int n) { return join(logs, n ? "last-run." + std::to_string(n) + ".log" : "last-run.log"); };
    const std::string moving = join(logs, "last-run.moving.log");
    std::error_code ec;
    if (!exists(name(0))) return;
    fs::rename(P(name(0)), P(moving), ec);
    if (ec) return;
    int last = 1;
    while (last < kRunsKept - 1 && exists(name(last))) last++;
    for (int n = last; n > 1; n--) fs::rename(P(name(n - 1)), P(name(n)), ec);
    fs::rename(P(moving), P(name(1)), ec);
}

// The log's first line: which launcher started the game and with which VR Runtime. No paths: the logs are sent as they are
static std::string started_by(const Config &c, bool vr, const Runtime &r) {
    std::string line = std::string("launcher: LongshotVR ") + upd::kVersionName + ", ";
    if (!vr) return line + "VR off\n";
    line += std::string("VR on, VR Runtime ") + runtime_key(c.runtime) + ": " + (r.found ? r.name.empty() ? "no name" : r.name : "not found");
    if (r.set_env.empty() && inherited_runtime_json()) line += " (XR_RUNTIME_JSON set outside the launcher)";
    return line + "\n";
}

std::string headset_picture(const Paths &p, Config *c, const Runtime &r, int wait_ms) {
    uint32_t ew = 0, eh = 0, w = 0, h = 0;
    std::string why, headset;
    if (headset_eye_size(r, &ew, &eh, &why, wait_ms) && pic::for_eye(ew, eh, &w, &h)) headset = pic::text(w, h);
    else if (why.empty()) why = "no valid size for its eye of " + pic::text(ew, eh);
    const pic::Decision d = pic::decide(read_option_text(p, "output_res"), c->auto_output_res, c->build_output_res, headset);
    std::string line = "launcher: headset picture: ";
    if (headset.empty()) line += why + "; Output resolution left as it is";
    else {
        line += "eye " + pic::text(ew, eh) + " recommended, picture " + headset + "; " + d.why;
        if (d.write && !write_options_text(p, {{"output_res", d.value}})) line += " (the settings file could not be written)";
        else if (d.write) c->auto_output_res = d.value, c->build_output_res.clear();
    }
    fprintf(stderr, "%s\n", line.c_str());
    return line + "\n";
}

void note_build_picture(const std::string &game_dir, Config *c) {
    const std::string user = user_options_file();
    c->build_output_res = !user.empty() && exists(user) ? "" : option_text_in(join(game_dir, "longshot_options.ini"), "output_res");
    if (!c->build_output_res.empty()) fprintf(stderr, "launcher: the build's own Output resolution: %s\n", c->build_output_res.c_str());
}

bool launch_game(const Paths &p, const Config &c, bool vr, const Runtime &r, Proc *game, std::string *err, const std::string &note) {
    if (!p.game_built) {
        if (err) *err = "Not built";
        return false;
    }
    make_dirs(p.logs);
    if (!plat::prepare_game(p.game_bin, err)) return false;
    keep_run_logs(p.logs);
    const std::string log = join(p.logs, "last-run.log");
    std::ofstream(P(log), std::ios::binary) << started_by(c, vr, r) << note;   // (made new; the game's output is added to it)
    std::vector<std::string> argv{p.game_bin};
    for (auto &a : game_args(p)) argv.push_back(a);
    Proc pr = plat::spawn(argv, game_env(p, c, vr, r), p.game, plat::Out::File, log);
    if (!pr.ok()) {
        if (err) *err = strerror(errno);
        return false;
    }
    if (game) *game = pr;
    return true;
}

bool game_exited(Proc &game, int *code) { return plat::exited(game, code); }

std::string app_name(const std::string &app) {
    std::string name = base_name(app);
    if (name.size() > 8 && name.compare(name.size() - 8, 8, ".desktop") == 0) {
        std::stringstream f(read_file(app));
        std::string line;
        while (std::getline(f, line))
            if (line.rfind("Name=", 0) == 0) return line.substr(5);
    }
    size_t dot = name.rfind('.');
    return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

int collect_crashes(const Paths &p) {
    std::error_code e;
    int n = 0;
    for (auto &f : fs::directory_iterator(P(join(p.game, "bug-reports/pending")), e)) {
        std::string name = S(f.path().filename());
        if (name.rfind("report-", 0) != 0 || name.size() < 12 || name.compare(name.size() - 4, 4, ".txt")) continue;
        std::string to = join(p.crashes, name);
        if (exists(to)) continue;
        make_dirs(p.crashes);
        if (copy_file(S(f.path()), to)) n++;
    }
    return n;
}

}  // namespace sys
