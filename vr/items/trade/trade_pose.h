/* Hookshot VR: where a VR hand holds a trade item (Weird Egg 31 to Claim Check 44). Shared by the game side
   (vr/items/trade/trade_host.c, which places the item's actor there) and the renderer (vr/items/trade/held_trade.inc,
   which draws its model there at draw time, and vr/body/arms_and_pose.inc, which closes the fingers on it), so all put it
   in the same place.

   The hand is the controller's grip, as hookshot_vr_hands_world gives it (bottle_pose.h), in the drawn hand's own terms
   (vr/body/arms_and_pose.inc: its fingers wrap along the grip's -y, its wrist 7.5 cm along +y): its position; its x axis,
   the palm's normal (+x the left hand's palm, -x the right's); up, out of the thumb's end of the fist (-z: held naturally
   it points up and a little ahead); forward, toward the fingers (-y); and the wrist the other way (+y: back toward you).
   Headset 26 Nov: with +y taken for "up out of the fist" the Letter stood toward the wrist ("stuck in my wrist"); the
   stand-in hand of the headless runs points the thumb straight ahead, where that did not show. Each item is held one of three ways, the hand on an edge or an end of the model, never in its middle:
   - on the palm (the eggs, the cuccos, the Odd Potion, the Eyeball Frog): the middle of the model's underside on the palm's
     surface, the model's up out of the palm: turn the palm up and it sits on it;
   - in the fist (the Odd Mushroom by its stem, the saw and the broken sword by their handles, the Eye Drops' flask low
     down): that part through the fist, the rest out of the thumb's end;
   - pinched (Zelda's Letter, the Prescription, the Claim Check): the middle of the sheet's bottom edge at the top of the
     fist, the sheet standing up from it, its front to the player.
   Sizes (m) are in the model's own space (for a rigid model, its first palette matrix's: vr/tools/generate/trade_items.py),
   from the models' bounds (names and sizes only, read 26 Nov from the player's files); where the hand holds each, and
   how it is turned there, is the row's spot and turn, for the headset pass to tune. Plain C, no state. */
#ifndef HOOKSHOT_VR_TRADE_POSE_H
#define HOOKSHOT_VR_TRADE_POSE_H
#include <math.h>

#define kVrTradeFirst 31          /* (the trade items: AssignableItem 31 WeirdEgg .. 44 ClaimCheck) */
#define kVrTradeLast 44

enum { kVrTradeOnPalm = 0, kVrTradeInFist = 1, kVrTradePinched = 2 };
/* A model axis in the grip's terms: 1 the palm's side (the grip's +x for the left hand, -x for the right), 2 toward the
   wrist (+y), 3 out of the little finger's end (+z); negative the other way: -2 toward the fingers, -3 out of the thumb's
   end (up, held naturally) */
enum { kVrTradePalmSide = 1, kVrTradeWrist = 2, kVrTradePinky = 3, kVrTradeFingers = -2, kVrTradeThumb = -3 };

/* The models (vr/tools/generate/trade_items.py MODELS, in that order) */
enum { kVrTradeEgg = 0, kVrTradeCucco, kVrTradeLetter, kVrTradeMushroom, kVrTradePowder, kVrTradeSaw, kVrTradeSword,
       kVrTradePrescription, kVrTradeFrog, kVrTradeEyeDrop, kVrTradeClaimCheck, kVrTradeModels };

typedef struct {
    int model, kind;
    int y, z;           /* (where the model's y and z axes go, in the grip's terms; its x is y x z) */
    float hold[3];      /* (the model's point that goes to the hand spot) */
    float radius;       /* (in the fist or pinched: the part's half thickness, where the fingers close; 0 the hand open) */
    float scale;        /* (the size it is drawn at, of the game's: the papers are shown at the game's show size, half a metre) */
    float spot[3];      /* (the hand spot, m from the grip: to the palm's side, up (out of the thumb), forward (toward the
                           fingers); the user's "a bit forward") */
    float turn[3];      /* (then turned about the spot, degrees: about the side (the palm's normal), the up, the forward;
                           mirrored for the right hand) */
} VrTradeHold;

/* One row per item: say "item X a bit forward" and its spot's third number grows. The rows marked "the user's tuning" are the
   user's own poses from the headset (30 Nov), tuned item by item with Debug rows since removed. The spots: on the palm, its surface
   (3 cm from the grip) a little toward the fingers, the model's up out of the palm, its front toward the fingertips; in
   the fist, the grip itself, the part's radius out from the palm, along the fist out of the thumb's end; pinched, at the
   top of the fist where the thumb meets the first finger, the sheet standing out of it, its front toward you (the wrist) */
static const VrTradeHold kVrTradeHolds[kVrTradeLast - kVrTradeFirst + 1] = {
    /* model, kind, y, z, hold (model, m), radius, scale, spot (side, up, forward), turn (deg) */
    /* 31 WeirdEgg: its underside (the egg: x +-0.13, y -0.10 to 0.13); the user's tuning, 30 Nov */
    {kVrTradeEgg, kVrTradeOnPalm, kVrTradePalmSide, kVrTradeFingers, {0.0f, -0.101f, 0.005f}, 0, 1.0f, {0.13f, -0.025f, 0.02f}, {-30, 0, -90}},
    /* 32 AlarmCucco: its feet (y 0 to 0.36, z -0.11 to 0.20, the beak +z); the user's tuning, 30 Nov */
    {kVrTradeCucco, kVrTradeOnPalm, kVrTradePalmSide, kVrTradeFingers, {0.0f, 0.0f, 0.04f}, 0, 1.0f, {0.055f, -0.08f, -0.005f}, {-165, 10, -70}},
    /* 33 ZeldaLetter: the middle of its bottom edge (x +-0.13, y 0 to 0.22), pinched */
    {kVrTradeLetter, kVrTradePinched, kVrTradeThumb, kVrTradeWrist, {0.0f, 0.0f, 0.0f}, 0.012f, 1.0f, {0.055f, 0.075f, -0.01f}, {-95, -5, 0}},
    /* 34 PocketEgg, 35 PocketCucco, 36 CojiroCucco: the same models as 31 and 32, with the user's tuning of those from the
       headset, 30 Nov (Weird Egg: hold 100, -25, 0 mm, turn -30, 0, -90 deg; Cucco: 25, -80, -25 mm, -165, 10, -70 deg) */
    {kVrTradeEgg, kVrTradeOnPalm, kVrTradePalmSide, kVrTradeFingers, {0.0f, -0.101f, 0.005f}, 0, 1.0f, {0.13f, -0.025f, 0.02f}, {-30, 0, -90}},
    {kVrTradeCucco, kVrTradeOnPalm, kVrTradePalmSide, kVrTradeFingers, {0.0f, 0.0f, 0.04f}, 0, 1.0f, {0.055f, -0.08f, -0.005f}, {-165, 10, -70}},
    {kVrTradeCucco, kVrTradeOnPalm, kVrTradePalmSide, kVrTradeFingers, {0.0f, 0.0f, 0.04f}, 0, 1.0f, {0.055f, -0.08f, -0.005f}, {-165, 10, -70}},
    /* 37 OddMushroom: its stem (y -0.13 to 0, x +-0.08), the cap out of the thumb's end */
    {kVrTradeMushroom, kVrTradeInFist, kVrTradeThumb, kVrTradeWrist, {0.0f, -0.07f, 0.01f}, 0.06f, 1.0f, {0.09f, 0.0f, 0.0f}, {0, 0, 0}},
    /* 38 OddPowder: the packet's underside (x, z +-0.16, y -0.01 to 0.09); the user's tuning, 30 Nov: 0, 5, 25 mm, 0, 0, 15 deg */
    {kVrTradePowder, kVrTradeOnPalm, kVrTradePalmSide, kVrTradeFingers, {0.0f, -0.009f, 0.0f}, 0, 1.0f, {0.03f, 0.005f, 0.045f}, {0, 0, 15}},
    /* 39 PoacherSaw: its handle (the grip's rod, x +-0.03, z -0.33 to -0.08), the blade out of the thumb's end ; the user's tuning, 30 Nov */
    {kVrTradeSaw, kVrTradeInFist, kVrTradePalmSide, kVrTradeThumb, {0.0f, 0.0f, -0.2f}, 0.03f, 1.0f, {0.06f, 0.035f, 0.025f}, {-15, 0, 5}},
    /* 40 BrokenSword: its hilt (from the pommel at z -0.55 to the guard about 0), the blade out of the thumb's end ; the user's tuning, 30 Nov */
    {kVrTradeSword, kVrTradeInFist, kVrTradePalmSide, kVrTradeThumb, {0.0f, 0.0f, -0.15f}, 0.03f, 1.0f, {0.06f, 0.07f, 0.02f}, {-10, 5, 5}},
    /* 41 Prescription: the middle of its bottom edge (x +-0.17, y -0.21 to 0.23), pinched ; the user's tuning, 30 Nov */
    {kVrTradePrescription, kVrTradePinched, kVrTradeThumb, kVrTradeWrist, {0.0f, -0.21f, 0.0f}, 0.012f, 0.7f, {0.145f, 0.0f, 0.025f}, {-15, -5, 0}},
    /* 42 EyeballFrog: its underside (y -0.11 to 0.13) ; the user's tuning, 30 Nov */
    {kVrTradeFrog, kVrTradeOnPalm, kVrTradePalmSide, kVrTradeFingers, {0.0f, -0.112f, 0.0f}, 0, 1.0f, {0.125f, -0.1f, 0.02f}, {-165, 25, -65}},
    /* 43 EyeDrop: the flask's lower part (y -0.11 to 0.15, its cork to 0.23; flat: z +-0.08 through the palm), the cork
       out of the thumb's end ; the user's tuning, 30 Nov */
    {kVrTradeEyeDrop, kVrTradeInFist, kVrTradeThumb, kVrTradePalmSide, {0.0f, -0.05f, 0.0f}, 0.084f, 1.0f, {0.124f, 0.02f, -0.005f}, {-15, -80, -10}},
    /* 44 ClaimCheck: the middle of its bottom edge (x +-0.28, y -0.23 to 0.21), pinched ; the user's tuning, 30 Nov */
    {kVrTradeClaimCheck, kVrTradePinched, kVrTradeThumb, kVrTradeWrist, {0.0f, -0.225f, 0.0f}, 0.012f, 0.5f, {0.14f, 0.015f, 0.005f}, {-45, 10, 0}},
};

/* item's row, or 0 for an item that is not a trade item */
static inline const VrTradeHold *vr_trade_hold(int item) {
    return item >= kVrTradeFirst && item <= kVrTradeLast ? &kVrTradeHolds[item - kVrTradeFirst] : 0;
}

/* the grip's y (z x x) */
static inline void vr_trade_grip_y(const float gx[3], const float gz[3], float gy[3]) {
    gy[0] = gz[1] * gx[2] - gz[2] * gx[1], gy[1] = gz[2] * gx[0] - gz[0] * gx[2], gy[2] = gz[0] * gx[1] - gz[1] * gx[0];
}

/* one of the codes above as a world direction; side: 0 the left hand, 1 the right */
static inline void vr_trade_axis(int code, int side, const float gx[3], const float gy[3], const float gz[3], float out[3]) {
    const int a = code < 0 ? -code : code;
    float s = code < 0 ? -1.0f : 1.0f;
    if (a == kVrTradePalmSide && side) s = -s;
    const float *v = a == kVrTradePalmSide ? gx : a == kVrTradeWrist ? gy : gz;
    for (int k = 0; k < 3; k++) out[k] = s * v[k];
}

/* the hand spot (world): where the item's hold point goes and the fingers close; *radius: the part's half thickness
   there (0 on the palm: the hand stays open) */
static inline void vr_trade_hand_point(const VrTradeHold *h, int side, const float grip[3], const float gx[3],
                                       const float gz[3], float at[3], float *radius) {
    float gy[3], palm[3];
    vr_trade_grip_y(gx, gz, gy);
    vr_trade_axis(kVrTradePalmSide, side, gx, gy, gz, palm);
    for (int k = 0; k < 3; k++) at[k] = grip[k] + palm[k] * h->spot[0] - gz[k] * h->spot[1] - gy[k] * h->spot[2];   /* (up -z, forward -y) */
    *radius = h->kind == kVrTradeOnPalm ? 0.0f : h->radius;
}

/* v turned by deg about the unit axis a (Rodrigues) */
static inline void vr_trade_turn(float v[3], const float a[3], float deg) {
    if (deg == 0.0f) return;
    const float t = deg * 0.017453293f, c = cosf(t), s = sinf(t);
    const float d = a[0] * v[0] + a[1] * v[1] + a[2] * v[2];
    const float x[3] = {a[1] * v[2] - a[2] * v[1], a[2] * v[0] - a[0] * v[2], a[0] * v[1] - a[1] * v[0]};
    for (int k = 0; k < 3; k++) v[k] = v[k] * c + x[k] * s + a[k] * d * (1.0f - c);
}

/* item's model place for a grip: origin[3], rot[9] (rot[3 * k + c]: column c is the model's x, y, z axis, unit length:
   the renderer draws it scale times the game's size about origin); gx: the grip's x, gz: its z (both unit length). 0 when
   item is not a trade item. The row's turn is mirrored for the right hand: about the grip's x as for the left, about its
   y and z the other way round */
static inline int vr_trade_pose_of(const VrTradeHold *h, int side, const float grip[3], const float gx[3], const float gz[3],
                                   float origin[3], float rot[9]) {
    if (!h) return 0;
    float gy[3], x[3], y[3], z[3], at[3], radius, up[3], forward[3];
    vr_trade_grip_y(gx, gz, gy);
    vr_trade_axis(h->y, side, gx, gy, gz, y);
    vr_trade_axis(h->z, side, gx, gy, gz, z);
    for (int k = 0; k < 3; k++) up[k] = -gz[k], forward[k] = -gy[k];
    const float m = side ? -1.0f : 1.0f;
    vr_trade_turn(y, gx, h->turn[0]), vr_trade_turn(z, gx, h->turn[0]);
    vr_trade_turn(y, up, m * h->turn[1]), vr_trade_turn(z, up, m * h->turn[1]);
    vr_trade_turn(y, forward, m * h->turn[2]), vr_trade_turn(z, forward, m * h->turn[2]);
    x[0] = y[1] * z[2] - y[2] * z[1], x[1] = y[2] * z[0] - y[0] * z[2], x[2] = y[0] * z[1] - y[1] * z[0];   /* (y x z) */
    vr_trade_hand_point(h, side, grip, gx, gz, at, &radius);
    for (int k = 0; k < 3; k++) {
        rot[3 * k + 0] = x[k], rot[3 * k + 1] = y[k], rot[3 * k + 2] = z[k];
        origin[k] = at[k] - h->scale * (x[k] * h->hold[0] + y[k] * h->hold[1] + z[k] * h->hold[2]);
    }
    return 1;
}
static inline int vr_trade_pose(int item, int side, const float grip[3], const float gx[3], const float gz[3],
                                float origin[3], float rot[9]) {
    return vr_trade_pose_of(vr_trade_hold(item), side, grip, gx, gz, origin, rot);
}

#endif
