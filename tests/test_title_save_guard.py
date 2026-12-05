"""(OoT VR, the 3D title) vr/headset/title_save_guard.h: the save guard holds a slot commit only while our title's map arrives.

The user, 1 Dec (rtt-dmt-1dec.log): saved at Death Mountain Trail, quit to the title, started at Zora's River again. The old
guard held every slot commit from the pause menu's close (2 s, Link not back) to Link in play, so the player's own save, made
2 s after the pause menu closed, was left out. The cases below are that log's timeline and the other ways a save comes, in
seconds: each decides held or passed and gives a reason. Built with the host's C compiler (skipped without one).

    python -I -B tests/test_title_save_guard.py [--cc cc]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

RUN_ALL_ARGS = ["--cc", "{cc}"]

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = 1000000000

# (name, phase, entered, now, link, game, open, view, held): times in s (None: never)
CASES = (
    ("in play (Link updated)", 0, 1, 100.0, 99.9, 50.0, None, None, 0),
    ("rtt-dmt: the pause menu's save, 2.1 s after it closed, Link not back", 1, 0, 128.1, 120.0, 126.0, None, None, 0),
    ("the pause menu just up", 1, 0, 128.1, 120.0, 127.0, None, None, 0),
    ("Return to Title's own save, the title's screen not up yet", 1, 0, 140.0, 120.0, 126.0, None, None, 0),
    ("the title's map arriving, its view not yet held", 1, 1, 150.5, 120.0, 126.0, 150.0, None, 1),
    ("2 s after the title's view held", 1, 1, 153.0, 120.0, 126.0, 150.0, 151.0, 1),
    ("the file select's copy, 9 s after the view held", 1, 1, 160.0, 120.0, 126.0, 150.0, 151.0, 0),
    ("the view never held, 11 s after the screen", 1, 1, 161.0, 120.0, 126.0, 150.0, None, 0),
    ("Link in play after a load from the title", 1, 1, 200.0, 199.5, 126.0, 150.0, 151.0, 0),
    ("launch: the map arriving", 1, 1, 6.0, None, None, 5.0, 5.5, 1),
    ("launch: the file select, 12 s on", 1, 1, 17.0, None, None, 5.0, 5.5, 0),
)

DRIVER = r'''
#include "title_save_guard.h"
#include <stdlib.h>
int main(int argc, char **argv) {
    if (argc < 8) return 2;
    long long a[7];
    for (int i = 0; i < 7; i++) a[i] = atoll(argv[1 + i]);
    char why[96];
    const int held = vr_title_guard_decide((int)a[0], (int)a[1], a[2], a[3], a[4], a[5], a[6], why, sizeof why);
    printf("%d %s\n", held, why);
    return 0;
}
'''


def ns(t):
    return 0 if t is None else int(round(t * S))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cc", default=os.environ.get("CC", "cc"))
    cc = shutil.which(ap.parse_args().cc)
    if not cc:
        print("title save guard: SKIP (no C compiler)")
        return 0
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = os.path.join(tmp, "guard.c"), os.path.join(tmp, "guard")
        with open(src, "w") as f:
            f.write(DRIVER)
        subprocess.run([cc, "-O1", "-Wall", "-Werror", "-I", os.path.join(ROOT, "vr/headset"), src, "-o", exe], check=True)
        bad = 0
        for name, phase, entered, now, link, game, open_, view, want in CASES:
            out = subprocess.run([exe] + [str(v) for v in (phase, entered, ns(now), ns(link), ns(game), ns(open_), ns(view))],
                                 capture_output=True, text=True, check=True).stdout.strip()
            held, why = out.split(" ", 1) if " " in out else (out, "")
            ok = int(held) == want and (why or not phase)
            print("%s  %-6s %s: %s" % ("ok  " if ok else "FAIL", "held" if int(held) else "passed", name, why or "(nothing said)"))
            bad += not ok
    if bad:
        raise SystemExit("title save guard: FAIL: %d case%s" % (bad, "" if bad == 1 else "s"))
    print("title save guard: ok (%d cases)" % len(CASES))
    return 0


if __name__ == "__main__":
    sys.exit(main())
