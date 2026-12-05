/* VR HOOK (Hookshot VR, the 3D title: vr/title3d) The title's music, played by the host from the player's own files: each spot's own
   (the place's area BGM, its map's Scenery BGM, else its ambience: hos_vr_title_music), as the game would play it there.

   The files: <romfs>/Sound/Resource/Stream/<name>.bwav, read at run time (nothing of the game is in the build). A BWAV
   (Fable's read, research/title-3d.md, and this PC's files): "BWAV", BOM, version, a checksum, a prefetch flag, the channel
   count at +0xe, then 0x4c bytes a channel from +0x10: codec (+0: 0 DSP-ADPCM, 2 Opus), its speaker (+2: 0 FL, 1 FR, 2 FC,
   3 LFE, 4 RL, 5 RR), the rate (+4), the samples (+8), the samples' offset (+0x30). Opus channels are Nintendo's: an info
   chunk (0x80000001: channels +9, rate +0xc, the data chunk's offset +0x10, the pre-skip +0x1c), then the data chunk
   (0x80000004, its size at +4), packets of a big-endian length, a big-endian final range and the Opus bytes, decoded with
   libopus (third_party/opus, as host/nn_codec.c). Mixed to stereo as host/nn_audio.c mixes a 5.1 final mix to a stereo device:
   L = FL + 0.7071 FC + 0.5 LFE + 0.7071 RL, R = FR + 0.7071 FC + 0.5 LFE + 0.7071 RR.

   Decoded on a thread of its own when a title asks, mixed into the final mix before the player's volume and Mute in background
   (host/nn_audio.c). The level: what the title asks each frame (vr/camera/view_host.c: the world's fade-in, 0 once the title
   starts loading into play); asked for nothing for 300 ms (the title gone), it fades out over 1.5 s and stops. Never in play:
   only the title asks */
#include "hos.h"
#include <math.h>
#include <opus.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

extern const char *hos_romfs_dir;   /* nn_fs.c: the game's RomFS folder */

enum { THEME_RATE = 48000, THEME_MAX_FILE = 32 << 20 };
typedef struct { int16_t *pcm; int64_t frames, loop; } ThemeTrack;   /* (stereo, interleaved; loop: where its own loop starts) */
static volatile int64_t theme_asked_at;   /* (hos_now_ns of the title's last ask) */
static volatile float theme_want;         /* (its level, 0..1) */
static volatile int64_t theme_left_at;    /* (the title left by a load: faded out fast and stopped, asks ignored until the next title) */

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[3] | (uint32_t)p[2] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[0] << 24; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static uint8_t *theme_read(const char *name, size_t *n) {
    char path[1024];
    if (!hos_romfs_dir || snprintf(path, sizeof path, "%s/Sound/Resource/Stream/%s", hos_romfs_dir, name) >= (int)sizeof path)
        return NULL;
#ifdef _WIN32
    wchar_t wide[1024];
    FILE *f = MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1024) ? _wfopen(wide, L"rb") : NULL;
#else
    FILE *f = fopen(path, "rb");
#endif
    if (!f) return NULL;
    uint8_t *b = NULL;
    long size = 0;
    if (!fseek(f, 0, SEEK_END) && (size = ftell(f)) > 0x100 && size <= THEME_MAX_FILE && !fseek(f, 0, SEEK_SET) &&
        (b = (uint8_t *)malloc((size_t)size)) && fread(b, 1, (size_t)size, f) != (size_t)size)
        free(b), b = NULL;
    fclose(f);
    if (b) *n = (size_t)size;
    return b;
}

/* A stream's own loop (channel 0's info: +0x38 looping, +0x3c its end, +0x40 its start): the frames to keep and where the
   loop starts; none: all of it, from 0 */
static int64_t bwav_loop(const uint8_t *c, int64_t samples, int64_t *start) {
    const int64_t e = le32(c + 0x3c), s = le32(c + 0x40);
    *start = 0;
    if (le32(c + 0x38) != 1 || e <= s || e > samples || s >= e - THEME_RATE / 10) return samples;
    *start = s;
    return e;
}
static const float kSpeakerL[6] = {1.0f, 0.0f, 0.7071f, 0.5f, 0.7071f, 0.0f}, kSpeakerR[6] = {0.0f, 1.0f, 0.7071f, 0.5f, 0.0f, 0.7071f};
/* A DSP-ADPCM BWAV (codec 1: the areas' tracks, 2 or 4 channels) decoded to stereo, the channels in step: frames of 8 bytes, a
   header (predictor, scale) and 14 four-bit samples; the channel's 16 coefficients at its entry's +0x10, its first history
   at +0x46 and +0x48. One channel: both sides; more: by each one's speaker (+2), as the Opus mix */
static int dsp_decode(const uint8_t *b, size_t n, int nch, ThemeTrack *t, const char **why) {
    enum { MAX_CH = 6 };
    int16_t coef[MAX_CH][16], h1[MAX_CH], h2[MAX_CH];
    size_t at[MAX_CH];
    int speaker[MAX_CH];
    int64_t samples = -1;
    int rate = 0;
    for (int ch = 0; ch < nch; ch++) {
        const uint8_t *c = b + 0x10 + (size_t)ch * 0x4c;
        if (le16(c) != 1) return (*why = "its channels' codecs differ"), 0;
        const int r = (int)le32(c + 4);
        if (rate && r != rate) return (*why = "its channels' rates differ"), 0;
        rate = r;
        speaker[ch] = le16(c + 2);
        const int64_t sm = le32(c + 8);
        samples = samples < 0 || sm < samples ? sm : samples;
        for (int k = 0; k < 16; k++) coef[ch][k] = (int16_t)le16(c + 0x10 + 2 * k);
        h1[ch] = (int16_t)le16(c + 0x46), h2[ch] = (int16_t)le16(c + 0x48);
        at[ch] = le32(c + 0x30);
        if (at[ch] + (size_t)(sm / 14) * 8 + (sm % 14 ? 1 + (size_t)(sm % 14 + 1) / 2 : 0) > n)   /* (a short last frame) */
            return (*why = "its data past the file's end"), 0;
    }
    int64_t loop = 0;
    samples = bwav_loop(b + 0x10, samples, &loop);
    if (rate != THEME_RATE) return (*why = "not 48 kHz"), 0;
    if (samples < THEME_RATE) return (*why = "under a second"), 0;
    int16_t *pcm = (int16_t *)calloc((size_t)samples * 2, sizeof *pcm);
    if (!pcm) return (*why = "out of memory"), 0;
    for (int64_t f = 0; f * 14 < samples; f++) {
        float l[14] = {0}, r[14] = {0};
        for (int ch = 0; ch < nch; ch++) {
            const uint8_t *fr = b + at[ch] + (size_t)f * 8;
            const int pred = (fr[0] >> 4) & 7, scale = 1 << (fr[0] & 15);
            const int c1 = coef[ch][2 * pred], c2 = coef[ch][2 * pred + 1];
            const int sp = nch == 1 ? -1 : speaker[ch] >= 0 && speaker[ch] < 6 ? speaker[ch] : ch % 2;
            const int64_t left = samples - f * 14;
            for (int i = 0; i < 14 && i < left; i++) {
                int nib = (fr[1 + i / 2] >> ((i & 1) ? 0 : 4)) & 15;
                if (nib >= 8) nib -= 16;
                int v = ((nib * scale) << 11) + 1024 + c1 * h1[ch] + c2 * h2[ch];
                v >>= 11;
                v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
                h2[ch] = h1[ch], h1[ch] = (int16_t)v;
                const float x = v / 32768.0f;
                if (sp < 0) l[i] += x, r[i] += x;
                else l[i] += x * kSpeakerL[sp], r[i] += x * kSpeakerR[sp];
            }
        }
        for (int i = 0; i < 14 && f * 14 + i < samples; i++) {
            const float a = l[i] > 1 ? 1 : l[i] < -1 ? -1 : l[i], c = r[i] > 1 ? 1 : r[i] < -1 ? -1 : r[i];
            pcm[2 * (f * 14 + i)] = (int16_t)lrintf(a * 32767.0f), pcm[2 * (f * 14 + i) + 1] = (int16_t)lrintf(c * 32767.0f);
        }
    }
    t->pcm = pcm, t->frames = samples, t->loop = loop;
    *why = NULL;
    return 1;
}

/* One BWAV decoded to stereo; 0 and why on failure */
static int theme_decode(const uint8_t *b, size_t n, ThemeTrack *t, const char **why) {
    enum { MAX_CH = 6, MAX_PKT = 5760 };
    *why = "not a BWAV";
    if (n < 0x10 || memcmp(b, "BWAV", 4)) return 0;
    const int nch = le16(b + 0xe);
    if (nch < 1 || nch > MAX_CH || 0x10 + (size_t)nch * 0x4c > n) return (*why = "its channel count"), 0;
    size_t at[MAX_CH], end[MAX_CH];
    int speaker[MAX_CH], skip = 0;
    int64_t samples = -1;
    if (le16(b + 0x10) == 1) return dsp_decode(b, n, nch, t, why);   /* (DSP-ADPCM: the areas' tracks and loops) */
    for (int ch = 0; ch < nch; ch++) {
        const uint8_t *c = b + 0x10 + (size_t)ch * 0x4c;
        if (le16(c) != 2 || le32(c + 4) != THEME_RATE) return (*why = "not 48 kHz Opus or DSP-ADPCM"), 0;
        speaker[ch] = le16(c + 2);
        const int64_t s = le32(c + 8);
        samples = samples < 0 || s < samples ? s : samples;
        const size_t o = le32(c + 0x30);
        if (o + 0x28 > n || le32(b + o) != 0x80000001u || b[o + 9] != 1) return (*why = "its Opus info chunk"), 0;
        const size_t d = o + le32(b + o + 0x10);
        if (d + 8 > n || le32(b + d) != 0x80000004u) return (*why = "its Opus data chunk"), 0;
        at[ch] = d + 8, end[ch] = d + 8 + le32(b + d + 4);
        if (end[ch] > n) return (*why = "its data past the file's end"), 0;
        skip = le16(b + o + 0x1c);
    }
    if (samples <= 0) return (*why = "no samples"), 0;
    int64_t loop = 0;
    samples = bwav_loop(b + 0x10, samples, &loop);
    OpusDecoder *dec[MAX_CH] = {0};
    int err = 0;
    for (int ch = 0; ch < nch; ch++)
        if (!(dec[ch] = opus_decoder_create(THEME_RATE, 1, &err))) {
            for (int k = 0; k < ch; k++) opus_decoder_destroy(dec[k]);
            return (*why = "no Opus decoder"), 0;
        }
    int16_t *pcm = (int16_t *)calloc((size_t)samples * 2, sizeof *pcm);
    if (!pcm) {
        for (int ch = 0; ch < nch; ch++) opus_decoder_destroy(dec[ch]);
        return (*why = "out of memory"), 0;
    }
    static const float kL[6] = {1.0f, 0.0f, 0.7071f, 0.5f, 0.7071f, 0.0f}, kR[6] = {0.0f, 1.0f, 0.7071f, 0.5f, 0.0f, 0.7071f};
    float out[MAX_CH][MAX_PKT];
    int64_t made = 0, dropped = 0;
    *why = NULL;
    while (made < samples) {
        int got = MAX_PKT;
        for (int ch = 0; ch < nch && got > 0; ch++) {
            if (at[ch] + 8 > end[ch]) { got = 0; break; }
            const uint32_t len = be32(b + at[ch]);
            if (!len || at[ch] + 8 + len > end[ch]) { *why = "a packet past its chunk"; got = 0; break; }
            const int k = opus_decode_float(dec[ch], b + at[ch] + 8, (opus_int32)len, out[ch], MAX_PKT, 0);
            at[ch] += 8 + len;
            if (k <= 0) { *why = "a packet the decoder refused"; got = 0; break; }
            got = k < got ? k : got;
        }
        if (got <= 0) break;
        for (int i = 0; i < got; i++) {
            if (dropped < skip) { dropped++; continue; }   /* (the pre-skip) */
            if (made >= samples) break;
            float l = 0, r = 0;
            for (int ch = 0; ch < nch; ch++) {
                const int sp = speaker[ch] >= 0 && speaker[ch] < 6 ? speaker[ch] : ch % 2;
                if (nch == 1) l += out[ch][i], r += out[ch][i];   /* (one channel: both sides) */
                else l += out[ch][i] * kL[sp], r += out[ch][i] * kR[sp];
            }
            l = l > 1.0f ? 1.0f : l < -1.0f ? -1.0f : l;
            r = r > 1.0f ? 1.0f : r < -1.0f ? -1.0f : r;
            pcm[2 * made] = (int16_t)lrintf(l * 32767.0f), pcm[2 * made + 1] = (int16_t)lrintf(r * 32767.0f);
            made++;
        }
    }
    for (int ch = 0; ch < nch; ch++) opus_decoder_destroy(dec[ch]);
    if (made < THEME_RATE) { free(pcm); if (!*why) *why = "under a second decoded"; return 0; }
    t->pcm = pcm, t->frames = made, t->loop = loop < made ? loop : 0;
    return 1;
}

/* ---- a spot's own music (VR menu > Events > Title music: Spot, Theme, Area, Ambience; vr/camera/view_host.c asks) ----
   A piece: an intro played once, then its segments in turn, again and again; a segment may be layers played together (the
   Deku Tree's dungeon track is three). Its streams are found by name in the player's files (Sound/Resource/Stream), the
   names here and in the rules below: an area's track (BGM_<map>, its _Intro and _Loop or _Main, its time-of-day parts
   _Morning, _Daytime, _Evening, _Night with the age before them where it has one, numbered _01.. in turn) or its ambience
   loop (SE_Env_BaseEnv_<map>). A map with none of what is asked: the title theme, logged */
enum { PIECE_SEGS = 12, PIECE_LAYERS = 4 };
typedef struct {
    char intro[64];
    int n, layers[PIECE_SEGS];
    char seg[PIECE_SEGS][PIECE_LAYERS][64];
} PieceSpec;
static PieceSpec piece_spec;
static ThemeTrack piece_intro, piece_seg[PIECE_SEGS];
static volatile LONG piece_state;   /* (0 none: the theme; 1 decoding; 2 ready; 3 failed: the theme; 4 a new title's, not asked yet:
                                       silent, so the last title's track never comes back before this one's, the hub's rtt-well-b) */
static volatile int64_t piece_waiting_at;   /* (state 4's start: the theme after 3 s with no ask, a title shown flat) */
static volatile LONG piece_gen;     /* (a new choice: the mix starts it from its beginning) */
/* (the streams' own levels differ widely: offline, Zora's Domain's track at half the theme's loudness, the Water Temple's ambience
   at a twentieth. Each piece is brought to a level once decoded: its rms to the theme's (~0.034 at full) for a track, half of it
   for an ambience, its peak kept under 0.7, at most 6 times) */
static float piece_level = 1.0f;
static int piece_ambience;

static int stream_has(const char *name) {
    char path[1024];
    if (!hos_romfs_dir || snprintf(path, sizeof path, "%s/Sound/Resource/Stream/%s.bwav", hos_romfs_dir, name) >= (int)sizeof path)
        return 0;
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}
static int piece_single(PieceSpec *sp, const char *name) {
    if (!stream_has(name)) return 0;
    memset(sp, 0, sizeof *sp);
    snprintf(sp->seg[0][0], 64, "%s", name), sp->layers[0] = 1, sp->n = 1;
    return 1;
}
/* prefix, prefix_Intro + prefix_Loop or _Main, or prefix_01.. in turn (with prefix_Intro first) */
static int piece_family(PieceSpec *sp, const char *prefix) {
    char a[64], b[64];
    if (piece_single(sp, prefix)) return 1;
    memset(sp, 0, sizeof *sp);
    snprintf(a, sizeof a, "%s_Intro", prefix);
    const int intro = stream_has(a);
    static const char *const kLoops[] = {"_Loop", "_Main"};
    for (int k = 0; k < 2; k++) {
        snprintf(b, sizeof b, "%s%s", prefix, kLoops[k]);
        if (stream_has(b)) {
            if (intro) snprintf(sp->intro, 64, "%s", a);
            snprintf(sp->seg[0][0], 64, "%s", b), sp->layers[0] = 1, sp->n = 1;
            return 1;
        }
    }
    for (int i = 1; i <= 9 && sp->n < PIECE_SEGS; i++) {
        snprintf(b, sizeof b, "%s_%02d", prefix, i);
        if (!stream_has(b)) break;
        snprintf(sp->seg[sp->n][0], 64, "%s", b), sp->layers[sp->n] = 1, sp->n++;
    }
    if (sp->n && intro) snprintf(sp->intro, 64, "%s", a);
    return sp->n > 0;
}
static const char *tod_name(int hour, int k) {   /* (the hour's names, k-th spelling) */
    static const char *const kMorning[] = {"Morning", "EarlyMorning"}, *const kDay[] = {"Daytime", "DayTime"}, *const kEve[] = {"Evening", "Evening"},
                             *const kNight[] = {"Night", "Night"};
    const char *const *t = hour >= 5 && hour < 10 ? kMorning : hour >= 10 && hour < 17 ? kDay : hour >= 17 && hour < 20 ? kEve : kNight;
    return t[k & 1];
}
static int place_piece(PieceSpec *sp, const char *place, int child);
/* the area's track of a map (its GameBancParam name, the age's suffix taken off), at that hour */
static int area_piece(PieceSpec *sp, const char *map, int child, int hour, const char *place) {
    char base[64], p[96];
    snprintf(base, sizeof base, "%s", map);
    const size_t n = strlen(base);
    if (n > 6 && (!strcmp(base + n - 6, "_Child") || !strcmp(base + n - 6, "_Adult"))) child = !strcmp(base + n - 6, "_Child"), base[n - 6] = 0;
    /* (a place with its own music inside a larger map, by the place the spot stands in (the user, 1 Dec: the Temple of Time's,
       "too iconic"): the Temple's own theme, BGM_ShrineOfTime_Child / _Adult, 72.9 s, its own loop 0.1 to 72.9 s (the
       BGM_Dm_TimeTemple_* pieces are its cutscenes' cues, no loop points); Lon Lon Ranch's, BGM_LonLonRanch (127.1 s, its loop
       from 8.5 s), the adult's (IngoRanch) BGM_LonLonRanch_Adult_01 and _02 in turn. Lake Hylia and the field: the field's) */
    if (place_piece(sp, place, child)) return 1;
    if (!strcmp(base, "DarkLinkStage")) return piece_single(sp, "BGM_WaterTemple");   /* (its room is the Water Temple's) */
    if (!strcmp(base, "KokiriForest")) snprintf(base, sizeof base, "Kokiri");            /* (BGM_Kokiri_<hour>) */
    if (!strcmp(base, "Graveyard")) snprintf(base, sizeof base, "KakarikoVillage");      /* (the village's, as in the original) */
    if (!strcmp(base, "Market") && !child) return 0;   /* (the ruined Market: no track of its own; BGM_Market_* is the child's town) */
    if (!strcmp(base, "HyruleField")) {   /* (the field's in pieces, BGM_SEQ_FIELD*: its main RM0 first, then RA0 to RA11 in turn.
                                             The game's own order (it also has RS and RX pieces, and BGM_HyruleField_RA*_Garden /
                                             _ZoraFountain forms) not known: a pick, 1 Dec) */
        memset(sp, 0, sizeof *sp);
        if (stream_has("BGM_SEQ_FIELDRM0")) snprintf(sp->intro, sizeof sp->intro, "BGM_SEQ_FIELDRM0");
        for (int i = 0; i < 12 && sp->n < PIECE_SEGS; i++) {
            snprintf(p, sizeof p, "BGM_SEQ_FIELDRA%d", i);
            if (stream_has(p)) sp->layers[sp->n] = 1, snprintf(sp->seg[sp->n++][0], 64, "%s", p);
        }
        return sp->n > 0;
    }
    if (!strcmp(base, "InsideTheDekuTree")) {   /* (three layers a segment: Low, Melody, WoodenNoise; 01 to 03 in turn) */
        memset(sp, 0, sizeof *sp);
        for (int i = 1; i <= 3; i++) {
            static const char *const kLayers[] = {"Low", "Melody", "WoodenNoise"};
            for (int k = 0; k < 3; k++) {
                snprintf(p, sizeof p, "BGM_InsideTheDekuTree_%s_%02d", kLayers[k], i);
                if (stream_has(p)) snprintf(sp->seg[sp->n][sp->layers[sp->n]++], 64, "%s", p);
            }
            if (sp->layers[sp->n]) sp->n++;
        }
        return sp->n > 0;
    }
    snprintf(p, sizeof p, "BGM_%s", base);
    if (piece_single(sp, p)) return 1;
    for (int k = 0; k < 2; k++) {   /* (the hour's: with the age, then without; two spellings) */
        snprintf(p, sizeof p, "BGM_%s_%s_%s", base, child ? "Child" : "Adult", tod_name(hour, k));
        if (piece_family(sp, p)) return 1;
        snprintf(p, sizeof p, "BGM_%s_%s", base, tod_name(hour, k));
        if (piece_family(sp, p)) return 1;
    }
    snprintf(p, sizeof p, "BGM_%s", base);
    return piece_family(sp, p);
}
/* (the hub on d04215ea, 1 Dec: Goron City's music at Death Mountain Trail, from a table of guessed regions) Each map's own sound as
   the game gives it: vr/title3d/build_title3d.py title_music writes, from the player's files, one line a map: the map, its
   Scenery's label and name, its BgmName and its BaseAmbientSound (the mod's romfs/Sound/VrTitleMusic.txt) */
typedef struct { char label[96], scenery[64], bgm[64], amb[64]; } MapSound;
static int map_sound(const char *map, MapSound *out) {
    int hos_mods_romfs(const char *rel, char *out, size_t cap);
    static char *table;
    if (!table) {   /* (read at the first title that finds it: tried again each title until then) */
        char path[1024];
        const int served = hos_mods_romfs("Sound/VrTitleMusic.txt", path, sizeof path);
        for (char *ch = path; served && *ch; ch++) if (*ch == '\\') *ch = '/';   /* (the mods' host path: '\\' on Windows' form) */
        FILE *f = served ? fopen(path, "rb") : NULL;
        if (!f) hos_log("vr: title music: the maps' Scenery table %s", served ? "not opened" : "not in the mod (an older build)");
        if (f) {
            fseek(f, 0, SEEK_END);
            const long n = ftell(f);
            fseek(f, 0, SEEK_SET);
            table = n > 0 && n < (1 << 20) ? (char *)calloc((size_t)n + 1, 1) : NULL;
            if (table && fread(table, 1, (size_t)n, f) != (size_t)n) free(table), table = NULL;
            fclose(f);
        }
    }
    memset(out, 0, sizeof *out);
    const size_t len = strlen(map);
    for (const char *line = table; line && *line;) {
        const char *end = strchr(line, '\n');
        if (!end) end = line + strlen(line);
        if (!strncmp(line, map, len) && line[len] == '\t') {
            char *fields[4] = {out->label, out->scenery, out->bgm, out->amb};
            const size_t caps[4] = {sizeof out->label, sizeof out->scenery, sizeof out->bgm, sizeof out->amb};
            const char *s = line + len + 1;
            for (int k = 0; k < 4 && s <= end; k++) {
                const char *e = memchr(s, '\t', (size_t)(end - s));
                if (!e) e = end;
                snprintf(fields[k], caps[k], "%.*s", (int)(e - s), s);
                s = e + 1;
            }
            return 1;
        }
        line = *end ? end + 1 : end;
    }
    return 0;
}
/* a place's own area BGM inside a larger map (the game's AreaInfos and BgmBaseParam: the Temple of Time's BGM_ShrineOfTime, Lon
   Lon Ranch's and Ingo's ranch's BGM_LonLonRanch_Child / _Adult), by the place the spot stands in (the user, 1 Dec: the Temple of
   Time's, "too iconic"). The Temple's own theme, BGM_ShrineOfTime_Child / _Adult, 72.9 s, its own loop; the ranch's
   BGM_LonLonRanch (127.1 s, its loop from 8.5 s), the adult's BGM_LonLonRanch_Adult_01 and _02 in turn */
static int place_piece(PieceSpec *sp, const char *place, int child) {
    if (!place) return 0;
    if (!strcmp(place, "TimeTemple") && piece_single(sp, child ? "BGM_ShrineOfTime_Child" : "BGM_ShrineOfTime_Adult")) return 1;
    if (!strcmp(place, "LonLonRanch") && child && piece_single(sp, "BGM_LonLonRanch")) return 1;
    if ((!strcmp(place, "IngoRanch") || (!strcmp(place, "LonLonRanch") && !child)) && piece_family(sp, "BGM_LonLonRanch_Adult")) return 1;
    return 0;
}
/* the Scenery's BGM as the streams that make it: BGM_HyruleField the field's pieces (RM0, then RA0 to RA11), its forms
   BGM_HyruleField_<form> (the castle's Garden, Zora's Fountain's) the same pieces of that form; any other its family by the hour
   (area_piece on the name: BGM_GerudoFortress its hour's, BGM_KakarikoVillage_Child its age's and hour's). A BGM made of layers
   the game mixes (BGM_Dungeon, BGM_Common_Dungeon_Scene) has no stream of its own: none */
static int bgm_piece(PieceSpec *sp, const char *bgm, int child, int hour) {
    if (strncmp(bgm, "BGM_", 4)) return 0;
    if (!strcmp(bgm, "BGM_HyruleField")) return area_piece(sp, "HyruleField", child, hour, NULL);
    if (!strncmp(bgm, "BGM_HyruleField_", 16)) {
        const char *form = bgm + 16;
        char p[96];
        memset(sp, 0, sizeof *sp);
        snprintf(p, sizeof p, "BGM_HyruleField_RM0_%s", form);
        if (stream_has(p)) snprintf(sp->intro, sizeof sp->intro, "%s", p);
        for (int i = 0; i < 12 && sp->n < PIECE_SEGS; i++) {
            snprintf(p, sizeof p, "BGM_HyruleField_RA%d_%s", i, form);
            if (stream_has(p)) sp->layers[sp->n] = 1, snprintf(sp->seg[sp->n++][0], 64, "%s", p);
        }
        return sp->n > 0;
    }
    return area_piece(sp, bgm + 4, child, hour, NULL);
}
/* the ambience: the Scenery's BaseAmbientSound where a stream has its name (SE_Env_BaseEnv_<name>, its age taken off: the Fire
   Temple's, the Shadow Temple's, Goron City's, Zora's Fountain's), else the map's by the table below (the Scenery's names for
   the trail, the crater, the river and the valley have no stream of that name: the nearest the game has, a pick) */
static int ambience_piece(PieceSpec *sp, const char *map, const char *amb) {
    char base[64], p[96];
    if (amb && amb[0]) {
        snprintf(base, sizeof base, "%s", amb);
        const size_t an = strlen(base);
        if (an > 6 && (!strcmp(base + an - 6, "_Child") || !strcmp(base + an - 6, "_Adult"))) base[an - 6] = 0;
        snprintf(p, sizeof p, "SE_Env_BaseEnv_%s", base);
        if (piece_single(sp, p)) return 1;
    }
    snprintf(base, sizeof base, "%s", map);
    const size_t n = strlen(base);
    if (n > 6 && (!strcmp(base + n - 6, "_Child") || !strcmp(base + n - 6, "_Adult"))) base[n - 6] = 0;
    static const char *const kMaps[][2] = {{"DarkLinkStage", "WaterTemple"}, {"KokiriForest", "Forest"}, {"HyruleField", "HyruleField01"},
                                           {"ZoraDomain", "ZoraFountain"}, {"DesertColossus", "Desert"}, {"KakarikoVillage", "Field01"},
                                           {"LakeHylia", "Field01"}, {"GerudoValley", "Desert"}, {"HountedWasteland", "Desert"},
                                           {"DodongoCavern", "DungeonCave"}, {"GerudoTrainingGround", "DungeonIndoor"},
                                           {"DeathMountainTrail", "MountainMid"}, {"DeathMountainCrater", "FireTemple"},
                                           {"Graveyard", "Field01"}};   /* (the graveyard: no BGM in its Scenery, its ambience the
                                           village's beside it, a pick) */   /* (the crater: lava, as
                                           the Fire Temple's own; it has no track) */   /* (these two: no
                                           track of their own, the generic dungeon one is in layers not known together) */
    for (unsigned i = 0; i < sizeof kMaps / sizeof kMaps[0]; i++)
        if (!strcmp(base, kMaps[i][0])) snprintf(base, sizeof base, "%s", kMaps[i][1]);
    snprintf(p, sizeof p, "SE_Env_BaseEnv_%s", base);
    return piece_single(sp, p);
}
static DWORD WINAPI piece_thread(LPVOID unused) {
    (void)unused;
    const PieceSpec *sp = &piece_spec;
    int ok = 1;
    const char *why = NULL;
    for (int k = -1; k < sp->n && ok; k++) {
        if (k < 0 && !sp->intro[0]) continue;
        ThemeTrack *dst = k < 0 ? &piece_intro : &piece_seg[k];
        const int layers = k < 0 ? 1 : sp->layers[k];
        float *mix = NULL;
        int64_t frames = 0;
        for (int L = 0; L < layers && ok; L++) {   /* (the layers of a segment added: the longest's length) */
            size_t nb = 0;
            char file[80];
            snprintf(file, sizeof file, "%s.bwav", k < 0 ? sp->intro : sp->seg[k][L]);
            uint8_t *b = theme_read(file, &nb);
            ThemeTrack one = {0};
            why = "not found";
            ok = b && theme_decode(b, nb, &one, &why);
            free(b);
            if (!ok) { hos_log("vr: title music: %s not played (%s)", file, why); break; }
            if (one.frames > frames) {
                float *grown = (float *)realloc(mix, (size_t)one.frames * 2 * sizeof *mix);
                if (!grown) { free(one.pcm); ok = 0, why = "out of memory"; break; }
                memset(grown + frames * 2, 0, (size_t)(one.frames - frames) * 2 * sizeof *grown);
                mix = grown, frames = one.frames;
            }
            for (int64_t i = 0; i < one.frames * 2; i++) mix[i] += one.pcm[i] / 32768.0f;
            if (!L) dst->loop = one.loop;   /* (the first layer's own loop) */
            free(one.pcm);
        }
        if (ok) {
            dst->pcm = (int16_t *)malloc((size_t)frames * 2 * sizeof *dst->pcm);
            if (!dst->pcm) ok = 0;
            else {
                for (int64_t i = 0; i < frames * 2; i++) {
                    const float v = mix[i] > 1 ? 1 : mix[i] < -1 ? -1 : mix[i];
                    dst->pcm[i] = (int16_t)lrintf(v * 32767.0f);
                }
                dst->frames = frames;
                if (dst->loop >= frames) dst->loop = 0;
            }
        }
        free(mix);
    }
    if (ok) {
        double sum = 0, peak = 0;
        int64_t count = 0;
        for (int k = -1; k < sp->n; k++) {
            const ThemeTrack *t = k < 0 ? &piece_intro : &piece_seg[k];
            for (int64_t i = 0; t->pcm && i < t->frames * 2; i++) {
                const double v = t->pcm[i] / 32768.0;
                sum += v * v, count++;
                peak = fabs(v) > peak ? fabs(v) : peak;
            }
        }
        const double rms = count ? sqrt(sum / count) : 0, want = piece_ambience ? 0.017 : 0.034;
        double g = rms > 1e-5 ? want / rms : 1;
        g = g > 6 ? 6 : g;
        g = peak * g > 0.7 ? 0.7 / peak : g;
        piece_level = (float)g;
    }
    InterlockedExchange(&piece_state, ok ? 2 : 3);
    if (!ok) hos_log("vr: title music: the spot's track could not be made: silent");
    return 0;
}
/* (vr/camera/view_host.c, once a title, when its spot is known) choice: the Title music row (0 Spot, 1 Theme, 2 Area, 3
   Ambience); spot: the spot's own (0 the theme, 1 its area's track, 2 its ambience); the map, the age and the hour */
static int music_asked;   /* (once a title: hos_vr_title_theme_reset) */
int hos_vr_title_music(int choice, int spot, const char *map, int child, int hour, const char *place) {
    if (music_asked) return 1;   /* (once a title: hos_vr_title_theme_reset asks again) */
    if (InterlockedCompareExchange(&piece_state, 0, 0) == 1) return 0;   /* (the last title's still decoding: asked again next frame) */
    music_asked = 1;
    {   /* (the last title's piece: the mix stops reading it now (state 0), its buffers freed one title later, as the mix may be in
           the middle of one) */
        static ThemeTrack old[PIECE_SEGS + 1];
        InterlockedExchange(&piece_state, 0);
        for (int k = 0; k <= PIECE_SEGS; k++) {
            free(old[k].pcm);
            old[k] = k ? piece_seg[k - 1] : piece_intro;
            if (k) memset(&piece_seg[k - 1], 0, sizeof piece_seg[k - 1]);
            else memset(&piece_intro, 0, sizeof piece_intro);
        }
    }
    /* (VR menu > Events > Title music: 0 Spot (the spot's own rule), 1 Area, 2 Ambience; an older file's 3, Ambience then, is
       Ambience. No title theme any more (the user, 1 Dec): the place's area BGM, the map's Scenery's BGM, its ambience; else none) */
    const int row = choice < 0 ? 0 : choice > 2 ? 2 : choice;
    const int want = row == 1 ? 1 : row == 2 ? 2 : spot == 2 ? 2 : 1;
    PieceSpec sp;
    const char *what = "nothing";
    int found = 0, ambience = 0;
    /* (the game's own sound for the map, the hub on d04215ea: the place's area BGM, the Scenery's BGM, the Scenery's ambience. A
       map the table lacks (an older mod): its name's track, then its ambience. Never silent while anything exists: Area with no
       track takes the ambience, Ambience with none the track) */
    MapSound ms;
    const int known = map_sound(map, &ms);
    const int is_child = strstr(map, "_Child") ? 1 : strstr(map, "_Adult") ? 0 : child;
    for (int pass = 0; pass < 2 && !found; pass++) {
        if ((pass == 0) == (want == 1)) {   /* (the track) */
            found = place_piece(&sp, place, is_child) ? (what = "its place's area BGM", 1)
                  : known && ms.bgm[0] ? (bgm_piece(&sp, ms.bgm, is_child, hour) ? (what = "its Scenery's BGM", 1) : 0)
                  : known && !strcmp(map, "Market_Child") ? (area_piece(&sp, map, is_child, hour, NULL) ? (what = "the town's area BGM (BGM_Market)", 1) : 0)
                  : !known ? (area_piece(&sp, map, child, hour, place) ? (what = "its name's track", 1) : 0) : 0;
            if (found && pass) what = !strcmp(what, "its Scenery's BGM") ? "its Scenery's BGM (no ambience)" : what;
        } else {
            found = ambience = ambience_piece(&sp, map, known ? ms.amb : NULL) ? (what = pass ? "its ambience (no track)" : "its ambience", 1) : 0;
        }
    }
    static const char *const kChoice[] = {"Spot", "Area", "Ambience"};
    if (!found) {   /* (silent: the mix plays only a spot's track) */
        InterlockedExchange(&piece_state, 3);
        hos_log("vr: title music (%s) for %s at %02d:00: no stream of its place, Scenery or ambience: silent", kChoice[row], map, hour);
        return 1;
    }
    (void)what;
    piece_spec = sp, piece_ambience = ambience;
    InterlockedExchange(&piece_state, 1);
    InterlockedIncrement(&piece_gen);
    HANDLE h = CreateThread(NULL, 0, piece_thread, NULL, 0, NULL);
    if (h) CloseHandle(h);
    else InterlockedExchange(&piece_state, 3), hos_log("vr: title music: its decoding thread could not start: silent");
    return 1;
}

/* (vr/camera/view_host.c, each frame at the 3D title) the music at this level (0..1) */
void hos_vr_title_theme_want(float level) {
    theme_want = level < 0 ? 0 : level > 1 ? 1 : level;
    __atomic_store_n(&theme_asked_at, hos_now_ns(), __ATOMIC_RELEASE);
}
/* (vr/camera/view_host.c) the title left by a load (the file select's start: its view no longer made): faded out over 0.4 s and
   stopped before play's music begins; the title's asks meanwhile change nothing, until hos_vr_title_theme_reset */
void hos_vr_title_theme_leave(int on) {   /* (0: the title's view made again after all: asked as before) */
    if (!__atomic_load_n(&theme_left_at, __ATOMIC_ACQUIRE) == !on) return;
    __atomic_store_n(&theme_left_at, on ? hos_now_ns() : 0, __ATOMIC_RELEASE);
}
/* (vr/camera/view_host.c) a new title (back from play, or a second one): the spot's music asked again */
void hos_vr_title_theme_reset(void) {
    __atomic_store_n(&theme_left_at, 0, __ATOMIC_RELEASE);
    music_asked = 0;
    if (InterlockedCompareExchange(&piece_state, 0, 0) != 1)   /* (the last title's track stopped now: this title's is asked next) */
        __atomic_store_n(&piece_waiting_at, hos_now_ns(), __ATOMIC_RELEASE), InterlockedExchange(&piece_state, 4), InterlockedIncrement(&piece_gen);
}

/* (host/nn_audio.c, the renderer's thread, each 5 ms frame) the spot's music added into the final mix's left and right: its
   intro, then its segments in turn, looped; silent until it is decoded, so a title never starts with a moment of another
   stream (the user, 1 Dec: "music starts for just a second") */
void hos_vr_title_theme_mix(float *l, float *r, int frames) {
    static float gain;
    static int seg = -2;
    static int64_t ppos;
    static LONG gen_seen = -1;
    const int64_t now = hos_now_ns(), asked = __atomic_load_n(&theme_asked_at, __ATOMIC_ACQUIRE);
    /* (not asked for 300 ms: faded out (the title's early frames make no views, so a shorter gap only pauses it); not asked for
       5 s, or the title left by a load: over, and the next title's starts from its beginning) */
    const int64_t left = __atomic_load_n(&theme_left_at, __ATOMIC_ACQUIRE);
    const int gone = !asked || now - asked > 300000000LL || left, over = !asked || now - asked > 5000000000LL || left;
    const float target = gone ? 0.0f : theme_want;
    const LONG state = InterlockedCompareExchange(&piece_state, 0, 0), gen = InterlockedCompareExchange(&piece_gen, 0, 0);
    if (gen != gen_seen) gen_seen = gen, seg = -2, ppos = 0;
    if (over && gain <= 0.0f) { seg = -2, ppos = 0; return; }
    if ((gain <= 0.0f && target <= 0.0f) || state != 2) return;   /* (silent: held where it is, heard from there as the world fades in) */
    /* (the level moves toward the asked one: up as the world fades in, down over 1.5 s once the title is over, 0.4 s at a load) */
    const float up = 1.0f / (THEME_RATE * 0.25f), down = 1.0f / (THEME_RATE * (left ? 0.4f : 1.5f));
    for (int i = 0; i < frames; i++) {
        if (gain < target) gain = gain + up > target ? target : gain + up;
        else if (gain > target) gain = gain - down < target ? target : gain - down;
        if (seg == -2) seg = piece_intro.pcm ? -1 : 0, ppos = 0;
        const ThemeTrack *t = seg < 0 ? &piece_intro : &piece_seg[seg];
        if (ppos >= t->frames) {   /* (the next segment; the same one again: from its own loop's start) */
            const int next = seg + 1 >= piece_spec.n ? 0 : seg + 1;
            ppos = next == seg ? piece_seg[seg].loop : 0, seg = next;
            t = &piece_seg[seg];
            if (!t->pcm || t->frames <= 0) return;
        }
        l[i] += t->pcm[2 * ppos] * (gain * piece_level / 32768.0f);
        r[i] += t->pcm[2 * ppos + 1] * (gain * piece_level / 32768.0f);
        ppos++;
    }
}
