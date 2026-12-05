"""The LongshotVR downloads' source (scripts/longshotvr_release.py source) leaves out what only developers and CI use
(DEV_ONLY: the agents' skills in .claude/, .github/'s CI, AGENTS.md, the release automation's config), and the builder parts
keep their packages' files but not their CI (bundled: the Vulkan headers' .github/). The first archives carried .claude/ and
.github/.

Exports HEAD the way a release does (git archive, into a temporary folder) and checks: no DEV_ONLY path in it, each DEV_ONLY
entry still names something tracked (a renamed folder would slip through), the build's entry points and the licences are
there, and nothing the build runs (nx2/, host/, gpu/, native/, vr/ but its dev tools, the launcher) opens a DEV_ONLY path.

The game stamp (game_stamp: what the launcher's update compares to build the game again or not): the same for a change in
the launcher, the docs, the tests or VERSION, another for a change in the build's code or another builder; nothing the build
runs opens a NOT_GAME path; and SHA256SUMS.txt / GAME_STAMPS.txt keep one line a file when a platform is made again.

No custom map in v1.0.0 (the user, 4 Dec): no vr/devmap file, nor docs/devmap.md, is tracked or in the export, and no
tracked file names them or the dev map's hooks (DEVMAP, the mark, the test map VrTestStage). The Dungeon Creator keeps its
own copy on its branch.

No cheats or debug in a player's VR menu (the user, 4 Dec: "hide cheats and debug for now"): read as a player build
compiles it (HOOKSHOT_VR_RESEARCH unset), the VR menu shows no Cheats or Debug tab whatever HOOKSHOT_VR_DEBUG says, and
Show hands draws nothing. The rows and their ini keys stay (a research build shows them).

The changelog: vr/launcher/CHANGELOG.txt's newest version has at most the 6 lines the launcher shows, the same as the
"In short" list of that version's full notes (release-notes-v<version>.md, the release page's text; HookshotVR's own
are release-notes-hookshotvr-v*.md), which
has New, Improved, Fixed, Not tested yet and Known issues, and names no Dungeon Creator, dev map or research work. Both
launcher builds map the repository's path out of the binary (-ffile-prefix-map: no path of the PC that built it ships).
The export's README.md is ours, Longshot's own is kept as docs/longshot-readme.md, and every relative link and #anchor in
them resolves.

    python -I -B tests/test_longshotvr_release.py
"""
import importlib.util
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# (the dev map's paths and hooks: none of them ships; this file is the one that names them)
DEVMAP = re.compile(r"vr/devmap|devmap\.md|devmap_host|hos_vr_devmap|DEVMAP|VrTestStage")
NEEDED = ("nx2/make_game.py", "nx2/build.py", "vr/vk_vr.h", "vr/launcher/src/main.cpp", "host/hos_main.c", "LICENSE", "NOTICE",
          "README.md", "assets/vr/panel_frame.png", "VERSION")


def release():
    spec = importlib.util.spec_from_file_location("longshotvr_release", os.path.join(ROOT, "scripts", "longshotvr_release.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def player_build(text):
    """the text a player build compiles: each #ifdef HOOKSHOT_VR_RESEARCH block left out (its #else part kept)"""
    out, stack = [], []
    for line in text.splitlines(keepends=True):
        s = line.strip()
        if s.startswith("#if"):
            stack.append(s.startswith("#ifdef HOOKSHOT_VR_RESEARCH"))
            if stack[-1]:
                continue
        elif s.startswith("#else") and stack and stack[-1] is not None:
            if stack[-1]:
                stack[-1] = None   # (the research block's #else: kept from here)
                continue
        elif s.startswith("#endif") and stack:
            if stack.pop() is not False:
                continue
        if not any(stack):   # (inside a research block (True): left out)
            out.append(line)
    return "".join(out)


def player_menu():
    """what a player build's VR menu shows: [] when it holds, else what is wrong"""
    bad = []
    with open(os.path.join(ROOT, "vr", "menu", "vr_menu.inc"), encoding="utf-8") as fh:
        menu = player_build(fh.read())
    tabs = re.findall(r'\{"(\w+)", vrm_\w+, VRM_N\(vrm_\w+\)\}', menu[menu.index("const VrmTab vrm_tabs[] = {"):menu.index("constexpr int kVrmTabs")])
    count = menu[menu.index("int vrm_tab_count() {"):menu.index("\n}\n", menu.index("int vrm_tab_count() {"))]
    if tabs[-2:] != ["Cheats", "Debug"]:
        bad.append("the VR menu's last two tabs are not Cheats and Debug: %s" % tabs)
    if "static const int n = kVrmTabs - 2;" not in count or "HOOKSHOT_VR_DEBUG" in count or "?" in count:
        bad.append("a player build's VR menu can show its Cheats or Debug tab: %s" % count.strip())
    for use in re.findall(r"[^\n]*kVrmTabs[^\n]*", menu):   # (only arrays sized by it; the tabs walked by vrm_tab_count())
        if not re.search(r"\[kVrmTabs\]|constexpr int kVrmTabs = |static const int n = kVrmTabs - 2;", use):
            bad.append("kVrmTabs walks or draws the tabs (Cheats and Debug would show): %s" % use.strip())
    with open(os.path.join(ROOT, "vr", "headset", "markers.inc"), encoding="utf-8") as fh:
        if "static const bool debug_tab = false;" not in player_build(fh.read()):
            bad.append("Show hands can draw in a player build (vr/headset/markers.inc)")
    return bad


def changelog():
    """the launcher's changelog and the release notes agree: [] when they do, else what is wrong"""
    bad = []
    with open(os.path.join(ROOT, "vr", "launcher", "CHANGELOG.txt"), encoding="utf-8") as fh:
        log = [line.rstrip() for line in fh]
    heads = [i for i, line in enumerate(log) if re.match(r"v\d", line)]
    if not heads:
        return ["CHANGELOG.txt has no vX.Y.Z line"]
    version = log[heads[0]]
    lines = [line for line in log[heads[0] + 1:heads[1] if len(heads) > 1 else len(log)] if line]
    if not 1 <= len(lines) <= 6:
        bad.append("CHANGELOG.txt's %s has %d lines: the launcher shows 6" % (version, len(lines)))
    path = os.path.join(ROOT, "release-notes-%s.md" % version)
    if not os.path.exists(path):
        return bad + ["no full notes for %s: %s" % (version, os.path.basename(path))]
    with open(path, encoding="utf-8") as fh:
        notes = fh.read()
    short = notes[notes.index("## In short"):notes.index("\n## ", notes.index("## In short") + 3)] if "## In short" in notes else ""
    if [m for m in re.findall(r"^- (.+)$", short, re.M)] != lines:
        bad.append("the notes' In short list is not CHANGELOG.txt's %s lines" % version)
    for head in ("## New", "## Improved", "## Fixed", "## Not tested yet", "## Known issues"):
        if "\n%s\n" % head not in notes:
            bad.append("the notes have no %s" % head)
    for word in re.findall(r"(?i)dungeon creator|dungeon maker|dev map|devmap|\bsaria\b|\blune\b|research|cheats?\b|debug", notes):
        bad.append("the notes name %r: not in this release" % word)
    return bad


def launcher_paths():
    """both launcher builds map the repository's path out of __FILE__ and debug info: [] when they do"""
    bad = []
    for rel in ("vr/launcher/build.sh", "vr/launcher/build-windows.sh"):
        with open(os.path.join(ROOT, rel), encoding="utf-8") as fh:
            text = fh.read()
        flags = text[text.index("FLAGS=("):text.index(")", text.index("FLAGS=("))]
        if '-ffile-prefix-map="$REPO/"=' not in flags:
            bad.append("%s builds without -ffile-prefix-map: the launcher would carry the building PC's paths" % rel)
    return bad


def readme_links(t):
    """the export's README.md (ours, from docs/vr-readme.md) and docs/longshot-readme.md (Longshot's own, kept): every
    relative link names a file in the export, and every #anchor of README.md one of its headings; [] when they do"""
    import urllib.parse
    bad = []
    if not os.path.exists(os.path.join(t, "docs", "longshot-readme.md")):
        bad.append("Longshot's own README is not kept as docs/longshot-readme.md")
    if os.path.exists(os.path.join(t, "docs", "vr-readme.md")):
        bad.append("docs/vr-readme.md left in the export beside README.md")
    for rel in ("README.md", "docs/longshot-readme.md"):
        path = os.path.join(t, rel)
        if not os.path.exists(path):
            continue
        with open(path, encoding="utf-8") as fh:
            text = fh.read()
        if rel == "README.md" and "<h1 align=\"center\">LongshotVR</h1>" not in text:
            bad.append("README.md is not LongshotVR's")
        heads = {re.sub(r"[^a-z0-9 -]", "", h.strip().lower()).replace(" ", "-") for h in re.findall(r"^#+ (.+)$", text, re.M)}
        for link in re.findall(r'\]\(([^)\s]+)\)|(?:src|href)="([^"]+)"', text):
            link = link[0] or link[1]
            if re.match(r"https?:|mailto:", link):
                continue
            target, _, anchor = link.partition("#")
            if not target:
                if rel == "README.md" and anchor not in heads:
                    bad.append("%s: #%s is no heading" % (rel, anchor))
                continue
            if not os.path.exists(os.path.normpath(os.path.join(os.path.dirname(path), urllib.parse.unquote(target)))):
                bad.append("%s: %s names nothing in the export" % (rel, link))
    return bad


def tracked():
    r = subprocess.run(["git", "ls-files", "-z"], cwd=ROOT, check=True, stdout=subprocess.PIPE)
    return [f for f in r.stdout.decode("utf-8").split("\0") if f]


def main():
    m = release()
    bad = player_menu() + changelog() + launcher_paths()
    files = tracked()
    for d in m.DEV_ONLY:
        if not any(m.dev_only(f) and (f == d or f.startswith(d)) for f in files):
            bad.append("DEV_ONLY names %s, which nothing tracked is: renamed? (then name it again)" % d)
    # (the builder parts' packages: their own CI left out, their headers kept)
    for rel, want in (("vulkanheaders/v1.4.345/.github/workflows/ci.yml", False), ("vulkanheaders/v1.4.345/include/vulkan/vulkan.h", True),
                      ("bin/clang.exe", True), (".github", True)):
        if m.bundled(rel) != want:
            bad.append("bundled(%r) is %s" % (rel, not want))
    for need in (".claude/", ".forgejo/", "AGENTS.md"):
        if need not in m.DEV_ONLY:
            bad.append("DEV_ONLY no longer has %s" % need)
    # (the build's code must not read them: a player's source has none)
    pattern = re.compile(r"""["'/](\.claude|\.github|\.forgejo)/|AGENTS\.md""")
    for f in files:
        top = f.split("/")[0]
        if top not in ("nx2", "host", "gpu", "native", "vr") or f.startswith("vr/tools/") or not f.endswith(
                (".py", ".c", ".cpp", ".h", ".inc", ".sh")):
            continue
        with open(os.path.join(ROOT, f), encoding="utf-8", errors="replace") as fh:
            for n, line in enumerate(fh, 1):
                if pattern.search(line) and "://" not in line:   # (a web link names .github/ISSUE_TEMPLATE: not a read)
                    bad.append("%s:%d reads a developer-only path: %s" % (f, n, line.strip()[:100]))
    # (no custom map in this release: no dev map file, and nothing names it or its hooks)
    me = os.path.relpath(os.path.abspath(__file__), ROOT).replace(os.sep, "/")
    for f in files:
        if DEVMAP.search(f):
            bad.append("a dev map file is tracked: %s" % f)
        elif f != me and f.endswith((".py", ".c", ".cpp", ".h", ".inc", ".def", ".sh", ".md", ".txt", ".json", ".js", ".html")):
            with open(os.path.join(ROOT, f), encoding="utf-8", errors="replace") as fh:
                for n, line in enumerate(fh, 1):
                    if DEVMAP.search(line):
                        bad.append("%s:%d names the dev map: %s" % (f, n, line.strip()[:100]))
                        break
    for d in m.NOT_GAME:
        if d not in ("VERSION", "GAME_STAMP") and not any(m.not_game(f) and (f == d or f.startswith(d)) for f in files):
            bad.append("NOT_GAME names %s, which nothing tracked is: renamed? (then name it again)" % d)
    reads = re.compile(r"""join\((ROOT|root|REPO|TOOLS)\s*,\s*["'](docs|tests|website)["']|["']vr/launcher/|["']vr["']\s*,\s*["']launcher["']""")
    for f in files:
        top = f.split("/")[0]
        if top not in ("nx2", "host", "gpu", "native", "vr") or f.startswith(("vr/tools/", "vr/launcher/")) or not f.endswith(
                (".py", ".c", ".cpp", ".h", ".inc", ".sh")):
            continue
        with open(os.path.join(ROOT, f), encoding="utf-8", errors="replace") as fh:
            for n, line in enumerate(fh, 1):
                code = line.split("#", 1)[0] if f.endswith((".py", ".sh")) else line.split("//", 1)[0]
                if reads.search(code):
                    bad.append("%s:%d reads a path the game stamp leaves out (NOT_GAME): %s" % (f, n, line.strip()[:100]))
    with tempfile.TemporaryDirectory() as t:
        m.source(t, "HEAD", "Alpha v0.0.0")
        bad += readme_links(t)
        stamp = m.game_stamp(t, "tag v2.1.0")
        with open(os.path.join(t, "GAME_STAMP"), encoding="utf-8") as fh:
            if fh.read() != stamp + "\n":
                bad.append("GAME_STAMP does not hold the stamp")
        if m.game_stamp(t, "tag v2.1.0") != stamp:
            bad.append("the game stamp changed with nothing changed (GAME_STAMP itself is in it?)")

        def edit(rel, same):
            p = os.path.join(t, rel)
            with open(p, "ab") as fh:
                fh.write(b"\n# changed\n")
            got = m.game_stamp(t, "tag v2.1.0")
            if (got == stamp) != same:
                bad.append("a change in %s %s the game stamp" % (rel, "changed" if same else "did not change"))
            return got
        for rel in ("vr/launcher/src/main.cpp", "vr/launcher/CHANGELOG.txt", "docs/vr-troubleshooting.md", "VERSION", "README.md"):
            edit(rel, True)
        if m.game_stamp(t, "tag v2.2.0") == stamp:
            bad.append("another builder did not change the game stamp")
        stamp = edit("nx2/build.py", False)
        edit("vr/body/" + sorted(os.listdir(os.path.join(t, "vr", "body")))[0], False)
        os.remove(os.path.join(t, "GAME_STAMP"))
        got = []
        for d, ds, fs in os.walk(t):
            got += [os.path.relpath(os.path.join(d, x), t).replace(os.sep, "/") for x in fs]
        for f in got:
            if m.dev_only(f):
                bad.append("in the export: %s" % f)
            if DEVMAP.search(f):
                bad.append("a dev map file in the export: %s" % f)
        for f in NEEDED:
            if f not in got:
                bad.append("not in the export: %s" % f)
        extra = sorted(set(got) - set(files) - {"VERSION", "GAME_STAMP", "docs/longshot-readme.md"})
        if extra:
            bad.append("in the export but not tracked: %s" % extra[:5])
    with tempfile.TemporaryDirectory() as t:
        p = os.path.join(t, "SHA256SUMS.txt")
        m.listing(p, {"a.zip": "1" * 64, "b.tar.gz": "2" * 64})
        m.listing(p, {"a.zip": "3" * 64})
        with open(p, encoding="utf-8") as fh:
            if fh.read() != "%s  b.tar.gz\n%s  a.zip\n" % ("2" * 64, "3" * 64):
                bad.append("listing() did not replace a.zip's line and keep b.tar.gz's")
    for b in bad:
        print("FAIL: " + b)
    print("longshotvr release source: %s (%d files tracked, %d developer-only left out)"
          % ("FAILED" if bad else "ok", len(files), sum(1 for f in files if m.dev_only(f))))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
