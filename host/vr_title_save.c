/* VR HOOK (Hookshot VR, the 3D title's "Last save" scene: vr/camera/view_host.c, which uses only its map: a preset of that
   map's area) Where the newest save stands, read from the player's own save files, read only: nothing is ever written, and no
   save is loaded into the game.

   Fable's read (docs/vr-knowledge/research/title-3d.md, "Last save scene", 1 Dec): each slot is
   <user>/save/<uid>/slot_NN/{progress,caption}.sav; a file is the magic 04 03 02 01, then from 0x20 pairs of (murmur3 hash
   of the key's full name, value) u32; a pair with hash 0 opens the next type's section (its value the type: 0 Bool, 2 Int,
   4 Float, 10 Vector3 (the value the file offset of 3 floats), 16 String64 (the offset of 64 bytes), 20 UInt). The newest
   slot by CaptionData.Date (Year..Second; ties: the later slot), then from its progress.sav: Sequence_CurrentBanc (the map's
   GameBancParam name), PlayerStatus.SavePos, PlayerStatus.SavePosRadY, the child flag (cea220d3, as host/hos_main.c reads
   it) and the time (UInt 3f8d9d86: minutes since midnight, I). Logged once. */
#include "hos.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

extern const char *hos_user_dir;   /* nn_fs.c */

typedef struct {
    char map[64];
    float pos[3], yaw;
    int child, minutes, slot, autosave;
    char place[64];   /* (the caption's place name, CaptionData f74e0e8e: "TimeTemple" on Market_Child; empty: none) */
} VrTitleSave;

enum { SAVE_MAX = 4 << 20 };
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static uint8_t *save_read(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *b = NULL;
    long size = 0;
    if (!fseek(f, 0, SEEK_END) && (size = ftell(f)) > 0x20 && size <= SAVE_MAX && !fseek(f, 0, SEEK_SET) &&
        (b = (uint8_t *)malloc((size_t)size)) && fread(b, 1, (size_t)size, f) != (size_t)size)
        free(b), b = NULL;
    fclose(f);
    if (b) *n = (size_t)size;
    return b;
}
/* a key's (type, value): 1 found. The pairs from 0x20; their table ends where the first offset value points */
static int save_find(const uint8_t *b, size_t n, uint32_t hash, int *type, uint32_t *value) {
    if (n < 0x28 || rd32(b) != 0x01020304u) return 0;
    size_t end = n;
    int t = -1;
    for (size_t o = 0x20; o + 8 <= end; o += 8) {
        const uint32_t h = rd32(b + o), v = rd32(b + o + 4);
        if (!h) { t = (int)v; continue; }
        if ((t == 10 || t == 16) && v > o && v < end) end = v;   /* (the data after the table) */
        if (h == hash) { *type = t, *value = v; return 1; }
    }
    return 0;
}
static int save_int(const uint8_t *b, size_t n, uint32_t hash, int *out) {
    int t; uint32_t v;
    if (!save_find(b, n, hash, &t, &v) || (t != 0 && t != 2 && t != 20)) return 0;
    *out = (int)v;
    return 1;
}

/* the newest save's place; 0 (and why) when there is none to use */
int hos_vr_title_save_read(VrTitleSave *s, const char **why) {
    memset(s, 0, sizeof *s);
    s->child = -1;
    *why = "no user folder";
    if (!hos_user_dir) return 0;
    char dir[1024], uid[1024] = "";
    snprintf(dir, sizeof dir, "%s/save/*", hos_user_dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(dir, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != '.')
                snprintf(uid, sizeof uid, "%s/save/%s", hos_user_dir, fd.cFileName);
        } while (!uid[0] && FindNextFileA(h, &fd));
        FindClose(h);
    }
    *why = "no save folder";
    if (!uid[0]) return 0;
    static const uint32_t kDate[6] = {0x9811a3f7u, 0xdfd840d3u, 0xbd46f485u, 0x23f3d75eu, 0x27853bf7u, 0x5ee50bedu};
    long long best = -1;
    int slot = -1, autosave = 0;
    for (int k = 0; k < 16; k++) {
        char path[1100];
        snprintf(path, sizeof path, "%s/slot_%02d/caption.sav", uid, k);
        size_t n = 0;
        uint8_t *b = save_read(path, &n);
        if (!b) continue;
        int d[6] = {0}, ok = 1;
        for (int i = 0; i < 6 && ok; i++) ok = save_int(b, n, kDate[i], &d[i]);
        int a = 0;
        save_int(b, n, 0x25f03caau, &a);   /* (CaptionData.IsAutoSave) */
        char place[64] = "";
        int pt;
        uint32_t pv;
        if (save_find(b, n, 0xf74e0e8eu, &pt, &pv) && pt == 16 && pv + 64 <= n) {   /* (the place name, as the file select shows it) */
            memcpy(place, b + pv, 63);
            for (char *c = place; *c; c++) if (!((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_')) { *c = 0; break; }
        }
        free(b);
        if (!ok) continue;
        const long long when = ((((d[0] * 13LL + d[1]) * 32 + d[2]) * 24 + d[3]) * 60 + d[4]) * 60 + d[5];
        if (when >= best) best = when, slot = k, autosave = a, snprintf(s->place, sizeof s->place, "%s", place);
    }
    *why = "no slot with a date";
    if (slot < 0) return 0;
    char path[1100];
    snprintf(path, sizeof path, "%s/slot_%02d/progress.sav", uid, slot);
    size_t n = 0;
    uint8_t *b = save_read(path, &n);
    *why = "its progress.sav unreadable";
    if (!b) return 0;
    int t;
    uint32_t v;
    *why = "no map in it";
    if (save_find(b, n, 0x1d6189dau, &t, &v) && t == 16 && v + 64 <= n) {   /* (Sequence_CurrentBanc) */
        memcpy(s->map, b + v, 63);
        s->map[63] = 0;
        for (char *c = s->map; *c; c++) if (!((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '_')) { *c = 0; break; }
    }
    int ok = s->map[0] != 0;
    if (ok && !(save_find(b, n, 0xc884818du, &t, &v) && t == 10 && v + 12 <= n)) ok = 0, *why = "no position in it";   /* (PlayerStatus.SavePos) */
    if (ok) memcpy(s->pos, b + v, 12);
    if (ok && save_find(b, n, 0x1ea93bd8u, &t, &v) && t == 4) memcpy(&s->yaw, &v, 4);   /* (PlayerStatus.SavePosRadY) */
    /* (the age: the map's _Child / _Adult; else (a dungeon's map) not known, -1: only an either-age spot fits it. Sequence_IsChildhood,
       cea220d3, read 1 on all six of the user's saves; two progress flags that split those six by age (5065c00d, 5bdbec4f) read
       adult for a child teleported to the Ice Cavern by the debug tools, rtt-icecavern-1dec: neither is the age) */
    const size_t ml = strlen(s->map);
    if (ml > 6 && !strcmp(s->map + ml - 6, "_Child")) s->child = 1;
    else if (strstr(s->map, "_Adult")) s->child = 0;
    s->minutes = -1;
    if (save_find(b, n, 0x3f8d9d86u, &t, &v) && t == 20 && v < 1440) s->minutes = (int)v;
    free(b);
    s->slot = slot, s->autosave = autosave;
    if (ok) *why = NULL;
    return ok;
}
