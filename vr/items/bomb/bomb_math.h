/* Hookshot VR: the bombs' aiming arithmetic, with no game in it (vr/items/bomb/bomb_host.c uses it; vr/tools/test.py
   checks it on its own).

   - The throw arc (Bomb aim: Arc): where a bomb thrown from a point with a velocity is after t seconds under gravity g
     (m/s2, down), when it comes down to a height, and where it meets the world: followed in short straight pieces, each
     asked of a line check (the game's own, in bomb_host.c; the tester's flat floor and step).
   - The throw at a let-go: the way it leaves, from the arm's path (bomb_release_velocity).
   - The throw onto a target: the velocity that lands a bomb on a point, leaving at an angle near the one asked for.
   - The gravity pull: which bomb a hand points at, inside a cone and a reach.

   Everything is in the game world: metres, y up. Plain C, included by bomb_host.c (and by the tester). */
#ifndef VR_BOMB_MATH_H
#define VR_BOMB_MATH_H

#include <math.h>

#define BOMB_ARC_MAX_S 3.0f          /* (s) an arc is followed at most this long: past that it has left the map */
#define BOMB_ARC_LOWEST_DEG 10.0f    /* (degrees) a throw onto a target leaves at least this far above level... */
#define BOMB_ARC_HIGHEST_DEG 75.0f   /* ...and at most this far: steeper is a lob straight up */

/* where the bomb is t seconds after leaving from with velocity v under gravity g */
static inline void bomb_arc_at(const float from[3], const float v[3], float g, float t, float out[3]) {
    out[0] = from[0] + v[0] * t;
    out[1] = from[1] + v[1] * t - 0.5f * g * t * t;
    out[2] = from[2] + v[2] * t;
}

/* when the arc comes down through height y (its later crossing: on the way down), or -1 if it never does before
   BOMB_ARC_MAX_S. A throw from below y that rises past it lands on the way down too. */
static inline float bomb_arc_land_time(const float from[3], const float v[3], float g, float y) {
    if (!(g > 0)) return -1;
    /* from[1] + v[1] t - g t^2 / 2 = y  ->  (g/2) t^2 - v[1] t + (y - from[1]) = 0 */
    const float a = 0.5f * g, b = -v[1], c = y - from[1];
    const float disc = b * b - 4 * a * c;
    if (disc < 0) return -1;   /* (it never reaches that height: thrown from below it, too slowly) */
    const float t = (-b + sqrtf(disc)) / (2 * a);
    return t > 0 && t <= BOMB_ARC_MAX_S ? t : -1;
}

/* Where an arc meets the world, in straight pieces of BOMB_ARC_STEP_S (a chord of the arc sits at most g dt^2 / 8 below
   it: under 3 cm), each asked of line(ctx, a, b, hit, normal): 1 the piece hits something (hit and its surface's normal),
   0 it does not, -1 the world cannot be asked. Followed for BOMB_ARC_FOLLOW_S at most, or until BOMB_ARC_DEEP below where
   it left (a pit). Returns 1 with land, normal (unit) and *t (when it lands) set; 0 when it meets nothing in that reach
   (*t: how long it was followed); -1 when the world could not be asked. */
#define BOMB_ARC_STEP_S 0.15f        /* (s) a piece of the arc asked at once */
#define BOMB_ARC_FOLLOW_S 2.4f       /* (s) an arc is followed this long at most (16 pieces) */
#define BOMB_ARC_DEEP 25.0f          /* (m) or until this far below where it left */
typedef int (*BombLineFn)(void *ctx, const float a[3], const float b[3], float hit[3], float normal[3]);
static inline int bomb_arc_land(const float from[3], const float v[3], float g, BombLineFn line, void *ctx,
                                float land[3], float normal[3], float *t) {
    float a[3] = {from[0], from[1], from[2]};
    *t = 0;
    const int pieces = (int)(BOMB_ARC_FOLLOW_S / BOMB_ARC_STEP_S + 0.5f);
    for (int i = 1; i <= pieces; i++) {
        const float t1 = i * BOMB_ARC_STEP_S;
        float b[3], hit[3], n[3] = {0, 1, 0};
        bomb_arc_at(from, v, g, t1, b);
        const int r = line(ctx, a, b, hit, n);
        if (r < 0) return -1;
        if (r > 0) {
            const float ab = sqrtf((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]) + (b[2] - a[2]) * (b[2] - a[2]));
            const float ah = sqrtf((hit[0] - a[0]) * (hit[0] - a[0]) + (hit[1] - a[1]) * (hit[1] - a[1]) + (hit[2] - a[2]) * (hit[2] - a[2]));
            const float f = ab > 1e-6f ? (ah < ab ? ah / ab : 1) : 0;
            const float nn = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            for (int k = 0; k < 3; k++) land[k] = hit[k], normal[k] = nn > 0.5f && nn < 2 ? n[k] / nn : k == 1;
            *t = t1 - BOMB_ARC_STEP_S + f * BOMB_ARC_STEP_S;
            return 1;
        }
        *t = t1;
        if (b[1] < from[1] - BOMB_ARC_DEEP) return 0;
        a[0] = b[0], a[1] = b[1], a[2] = b[2];
    }
    return 0;
}

/* The launch speed (m/s) for a throw at angle `pitch` (radians above level) that passes through a point `ahead` metres
   away level and `up` metres higher (negative: lower), or -1 if no speed at that angle can reach it (aimed below it). */
static inline float bomb_arc_speed_for(float ahead, float up, float pitch, float g) {
    const float c = cosf(pitch), below = ahead * tanf(pitch) - up;
    if (!(ahead > 0.01f) || !(c > 0.01f) || !(below > 0.001f) || !(g > 0)) return -1;
    return sqrtf(g * ahead * ahead / (2 * c * c * below));
}

/* The velocity that lands a bomb leaving `from` on `target`, leaving as near as it can to angle `pitch` (radians above
   level), and no faster than max_speed. It tries the asked angle first, then steeper ones (up to BOMB_ARC_HIGHEST_DEG),
   then shallower ones (down to BOMB_ARC_LOWEST_DEG). Returns 1 with v set, or 0 when the target is out of reach. A target
   nearly straight below (within 10 cm level) is a drop: the velocity is zero. */
static inline int bomb_arc_onto(const float from[3], const float target[3], float pitch, float g, float max_speed, float v[3]) {
    const float dx = target[0] - from[0], dz = target[2] - from[2], up = target[1] - from[1];
    const float ahead = sqrtf(dx * dx + dz * dz);
    if (ahead < 0.1f) { v[0] = v[1] = v[2] = 0; return up <= 0; }
    const float lowest = BOMB_ARC_LOWEST_DEG * 0.0174533f, highest = BOMB_ARC_HIGHEST_DEG * 0.0174533f;
    float p = pitch < lowest ? lowest : pitch > highest ? highest : pitch;
    const float step = 2.5f * 0.0174533f;
    for (int i = 0; i < 64; i++) {   /* (the asked angle, then alternately steeper and shallower ones) */
        const int k = (i + 1) / 2;
        const float tryp = p + (i % 2 ? 1.0f : -1.0f) * k * step;
        if (tryp < lowest - 1e-4f || tryp > highest + 1e-4f) continue;
        const float s = bomb_arc_speed_for(ahead, up, tryp, g);
        if (s > 0 && s <= max_speed) {
            v[0] = dx / ahead * s * cosf(tryp), v[2] = dz / ahead * s * cosf(tryp), v[1] = s * sinf(tryp);
            return 1;
        }
    }
    return 0;
}

/* ---- the throw at a let-go ----------------------------------------------------------------------------------------------
   A throw leaves the way the arm moved, not the way the hand turned at the end. The last few frames before a let-go are
   the arm already slowing and curling in, and a natural wrist roll there turns the held bomb opposite ways for the two
   hands (its offset from the grip times the hand's spin): averaged over only those frames, a playtester's throws went
   left from the left hand and right from the right (4 Dec). So the way it leaves is the hand's own path over the fastest
   part of the throw (the frames of the last BOMB_THROW_WINDOW_S near its peak speed and up to it, weighted by how near), and the wrist's
   flick adds speed along that way only, never sideways. Its speed is the hand's own peak speed in that window, plus the
   flick's part along the way when that is positive, but never more than the last frames' speed (the way it left
   before): a wrist twist at the let-go slows the hand's last frames but not the throw (headset 4 Dec: twisted throws
   left at 3.4 m/s, a third of what was meant). A let-go slower than BOMB_THROW_DROP_SPEED is a drop: the hand's own
   velocity at the let-go, as before. */
#define BOMB_THROW_WINDOW_S 0.12f      /* (s) the arm's path over this long before the let-go gives the way it leaves */
#define BOMB_THROW_DROP_SPEED 1.0f     /* (m/s) a hand slower than this all through it drops the bomb */
#define BOMB_THROW_FAST 0.8f          /* (a frame at least this share of the peak speed counts toward the way) */
#define BOMB_THROW_SAMPLES 32          /* (frames kept per hand: a third of a second at 90 a second) */

typedef struct {
    float t;          /* (s) when, on any clock that counts up */
    float v[3];       /* the hand's (grip's) own velocity (m/s) */
    float flick[3];   /* the held bomb's speed from the hand's spin: angular velocity x the bomb's offset from the grip */
} BombHandSample;

/* The velocity a bomb leaves with when the hand lets go, from that hand's samples (n of them, oldest first, the newest
   last), before the Bomb throw strength and Link's own velocity. raw: what it was before 4 Dec (the last 3 frames of the
   hand and its flick, averaged), for the log. Returns 1 for a throw (the way from the arm's path), 0 for a drop (out = raw). */
static inline int bomb_release_velocity(const BombHandSample *s, int n, float out[3], float raw[3]) {
    out[0] = out[1] = out[2] = raw[0] = raw[1] = raw[2] = 0;
    if (n <= 0) return 0;
    const int last3 = n < 3 ? n : 3;
    float lin[3] = {0, 0, 0}, flick[3] = {0, 0, 0};
    for (int i = n - last3; i < n; i++)
        for (int k = 0; k < 3; k++) lin[k] += s[i].v[k] / last3, flick[k] += s[i].flick[k] / last3;
    for (int k = 0; k < 3; k++) raw[k] = out[k] = lin[k] + flick[k];
    /* the fastest part of the throw: the peak in the window, and the frames up to it at least BOMB_THROW_FAST of it, weighted
       to it (after the peak the arm slows and curls in: the follow-through, not the throw) */
    const float since = s[n - 1].t - BOMB_THROW_WINDOW_S;
    float peak = 0;
    int at_peak = n - 1;
    for (int i = 0; i < n; i++) {
        if (s[i].t < since - 1e-4f) continue;
        const float sp = sqrtf(s[i].v[0] * s[i].v[0] + s[i].v[1] * s[i].v[1] + s[i].v[2] * s[i].v[2]);
        if (sp > peak) peak = sp, at_peak = i;
    }
    if (!(peak >= BOMB_THROW_DROP_SPEED)) return 0;
    float way[3] = {0, 0, 0};
    for (int i = 0; i <= at_peak; i++) {
        if (s[i].t < since - 1e-4f) continue;
        const float sp = sqrtf(s[i].v[0] * s[i].v[0] + s[i].v[1] * s[i].v[1] + s[i].v[2] * s[i].v[2]);
        if (!(sp >= BOMB_THROW_FAST * peak)) continue;
        const float r = sp / peak, w = r * r * r * r / sp;   /* (its unit direction, weighted by (speed / peak)^4) */
        for (int k = 0; k < 3; k++) way[k] += s[i].v[k] * w;
    }
    const float wn = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    if (!(wn > 1e-6f)) return 0;
    for (int k = 0; k < 3; k++) way[k] /= wn;
    const float along = flick[0] * way[0] + flick[1] * way[1] + flick[2] * way[2];
    const float before = sqrtf(raw[0] * raw[0] + raw[1] * raw[1] + raw[2] * raw[2]);
    float speed = peak + (along > 0 ? along : 0);
    if (speed > before) speed = before;
    for (int k = 0; k < 3; k++) out[k] = way[k] * speed;
    return 1;
}

/* The gravity pull's choice: how well a hand pointing from `origin` along unit `dir` points at a ball of radius r centred
   at `centre`. Returns the angle (radians) between the pointing line and the ball's centre, less the angle the ball itself
   covers (so a near bomb is as easy to point at as its size makes it), or -1 when it is outside the cone (cone_rad either
   side of the line), nearer than near_m or further than reach_m, or behind the hand. Smaller is better. */
static inline float bomb_pull_aim(const float origin[3], const float dir[3], const float centre[3], float r,
                                  float near_m, float reach_m, float cone_rad) {
    const float d[3] = {centre[0] - origin[0], centre[1] - origin[1], centre[2] - origin[2]};
    const float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!(dist > 1e-3f) || dist < near_m || dist > reach_m) return -1;
    float along = (d[0] * dir[0] + d[1] * dir[1] + d[2] * dir[2]) / dist;
    if (along <= 0) return -1;   /* (behind the hand) */
    along = along > 1 ? 1 : along;
    float off = acosf(along) - atanf(r / dist);
    if (off < 0) off = 0;
    return off <= cone_rad ? off : -1;
}

#endif
