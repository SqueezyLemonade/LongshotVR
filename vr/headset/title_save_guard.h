/* (OoT VR, the 3D title: vr/headset/bridges_host.c hos_vr_title_save_guard) the save guard's decision, from its state alone (tested
   by tests/test_title_save_guard.py). Holds a slot commit only inside the window of our title map's arrival: from the title's
   screen first up in this title's phase (open) to 4 s after its view first held (view), or 10 s after open if it never holds.
   Never with Link in play (updated in the last 2 s), the pause menu up in the last 2 s, or before the
   window opens (the player's own saves: the pause menu's, Return to Title's). why: the reason, held or passed (empty in play) */
#pragma once
#include <stdint.h>
#include <stdio.h>

static inline int vr_title_guard_decide(int phase, int entered, int64_t now, int64_t link, int64_t game, int64_t open, int64_t view,
                                        char *why, size_t cap) {
    why[0] = 0;
    if (!phase) return 0;   /* (play: nothing said) */
    if (link && now - link < 2000000000LL) return snprintf(why, cap, "Link in play"), 0;
    if (game && now - game < 2000000000LL) return snprintf(why, cap, "the pause menu %.1f s ago", (now - game) / 1e9), 0;
    if (!entered || !open) return snprintf(why, cap, "before the title's map (the player's own)"), 0;
    if (view ? now - view > 4000000000LL : now - open > 10000000000LL)
        return snprintf(why, cap, "after the title's arrival (%.1f s since its %s)", (now - (view ? view : open)) / 1e9,
                        view ? "view held" : "screen"), 0;
    return snprintf(why, cap, "the title's map arriving (%.1f s since its screen, %s)", (now - open) / 1e9,
                    view ? "its view held" : "its view not yet held"), 1;
}
