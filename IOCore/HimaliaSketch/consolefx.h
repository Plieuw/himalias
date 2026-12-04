//
//  Console reverbs for the ocarina: SNES, GameCube, Wii
//
//  All three run at 32 kHz like the consoles did (input averaged, output held
//  between 32 kHz samples, so the wet sound has the consoles' band limit and
//  a little of their grit). Nothing here is Nintendo code or game data:
//
//   SNES      emulation of the S-DSP echo unit as documented (SNESdev wiki,
//             SnesLab, fullsnes): echo buffer of EDL x 16 ms, an 8-tap FIR
//             (FIR0 on the oldest sample, sum on 16 bits, clamped), feedback
//             EFB, echo volume EVOL, 15-bit buffer samples. Preset values are
//             our own, set by ear for an "A Link to the Past" kind of echo.
//   GAMECUBE  a reverb in the style of the GameCube SDK reverbs: pre-delay,
//             early reflections, 4 damped combs, 2 allpasses. Presets: open
//             and bright, a "Wind Waker" sea air.
//   WII       a richer, modulated reverb: input diffusion + a 4-line feedback
//             delay network (Householder), damped per line. Presets: large and
//             dark ("Twilight Princess") or large and airy ("Skyward Sword").
//
//  Plain C++ (only <math.h>), tested in tests/ocarina_smoke.cpp.
//
#pragma once
#include <math.h>
#include <stdint.h>

#define FX_SR      32000.0f
#define FX_POOL    12288          // shared delay memory (only one reverb runs at a time)

enum { FX_SNES = 0, FX_GC, FX_WII };

struct FxPreset {
  uint8_t algo;
  // SNES
  uint8_t edl;          // echo delay, x 16 ms
  int8_t  efb;          // feedback, signed /128
  int8_t  evol;         // echo volume, signed /128
  int8_t  fir[8];       // FIR0 ... FIR7
  // GameCube / Wii
  float   t60;          // s
  float   damp;         // 0 = bright ... 1 = dark
  float   pre_ms;       // pre-delay
  float   wet;          // output level
};

struct ConsoleFx {
  float    pool[FX_POOL];
  FxPreset p;
  volatile int want;    // preset index asked for (set in loop)
  int      cur;         // preset running
  // 32 kHz clock
  float    acc, in_sum, hold;
  uint32_t in_n;
  // SNES
  uint32_t epos, elen;
  int32_t  hist[8];
  uint32_t hpos;
  // delay lines in the pool
  uint32_t off[10], len[10], idx[10];
  float    lp[8], g[8];
  float    mod_ph;
  float    wet, wet_target;
};

// ---------------------------------------------------------------- presets
// Our own 8-tap low-pass for the SNES echo (DC gain 113/128: the repeats get
// darker and a little softer, like most SNES game echoes).
#define FX_FIR_LP  { 6, 14, 22, 27, 22, 14, 6, 2 }
static const FxPreset FX_PRESETS[] = {
  // algo     edl efb  evol  fir         t60   damp  pre   wet
  { FX_SNES,  5,  96,  80,  FX_FIR_LP,   0,    0,    0,    1.0f },   // 0 SNES: long dungeon echo
  { FX_SNES,  3,  90,  80,  FX_FIR_LP,   0,    0,    0,    1.0f },   // 1 SNES: short room echo
  { FX_GC,    0,  0,   0,   {0},         1.8f, 0.15f, 25,  0.85f },  // 2 GameCube: open sea air
  { FX_GC,    0,  0,   0,   {0},         2.4f, 0.25f, 35,  0.85f },  // 3 GameCube: island hall
  { FX_WII,   0,  0,   0,   {0},         6.0f, 0.60f, 30,  0.80f },  // 4 Wii: dark twilight hall
  { FX_WII,   0,  0,   0,   {0},         3.0f, 0.20f, 20,  0.80f },  // 5 Wii: airy sky temple
  { FX_WII,   0,  0,   0,   {0},         4.0f, 0.50f, 25,  0.80f },  // 6 Wii: dark medium hall
};
#define FX_PRESET_COUNT 7

static const char *FX_NAMES[FX_PRESET_COUNT] = {
  "SNES echo long", "SNES echo short", "GameCube open", "GameCube hall",
  "Wii dark hall", "Wii sky temple", "Wii dark medium" };

// ---------------------------------------------------------------- setup
static void fxLoad(ConsoleFx &f, int preset) {
  f.p = FX_PRESETS[preset];
  f.cur = preset;
  for (int i = 0; i < FX_POOL; i++) f.pool[i] = 0;
  for (int i = 0; i < 8; i++) { f.hist[i] = 0; f.lp[i] = 0; f.g[i] = 0; }
  for (int i = 0; i < 10; i++) { f.off[i] = 0; f.len[i] = 1; f.idx[i] = 0; }
  f.epos = 0; f.hpos = 0; f.mod_ph = 0;
  f.acc = 0; f.in_sum = 0; f.in_n = 0; f.hold = 0;
  uint32_t o = 0;
  const FxPreset &p = f.p;
  if (p.algo == FX_SNES) {
    f.elen = (uint32_t)p.edl * 512u;                       // 16 ms at 32 kHz
    if (f.elen < 512) f.elen = 512;
    return;
  }
  if (p.algo == FX_GC) {
    // 0 pre-delay, 1..4 combs, 5..6 allpasses
    static const uint32_t L[7] = { 0, 1116, 1188, 1277, 1356, 556, 441 };
    f.len[0] = (uint32_t)(p.pre_ms * 32.0f) + 1;
    for (int i = 0; i < 7; i++) {
      if (i > 0) f.len[i] = L[i];
      f.off[i] = o; o += f.len[i];
    }
    for (int i = 1; i <= 4; i++)
      f.g[i - 1] = powf(10.0f, -3.0f * (float)f.len[i] / (p.t60 * FX_SR));
    return;
  }
  // WII: 0 pre-delay, 1..2 input allpasses, 3..6 FDN lines (+8 for modulation)
  static const uint32_t L[7] = { 0, 142, 379, 1201, 1559, 1913, 2311 };
  f.len[0] = (uint32_t)(p.pre_ms * 32.0f) + 1;
  for (int i = 0; i < 7; i++) {
    if (i > 0) f.len[i] = L[i] + (i >= 3 ? 8 : 0);
    f.off[i] = o; o += f.len[i];
  }
  for (int i = 3; i <= 6; i++)
    f.g[i - 3] = powf(10.0f, -3.0f * (float)L[i] / (p.t60 * FX_SR));
}

static void fxInit(ConsoleFx &f) {
  f.want = 0; f.wet = 0; f.wet_target = 0;
  fxLoad(f, 0);
}

// ---------------------------------------------------------------- one 32 kHz step
static inline float fxLine(ConsoleFx &f, int i) { return f.pool[f.off[i] + f.idx[i]]; }
static inline void  fxPush(ConsoleFx &f, int i, float x) {
  f.pool[f.off[i] + f.idx[i]] = x;
  if (++f.idx[i] >= f.len[i]) f.idx[i] = 0;
}
static inline float fxAllpass(ConsoleFx &f, int i, float x, float g) {
  const float d = fxLine(f, i);
  const float v = x + d * g;
  fxPush(f, i, v);
  return d - v * g;
}
static inline int32_t fxClamp16(int32_t v) { return v > 32767 ? 32767 : (v < -32768 ? -32768 : v); }

static float fxStep(ConsoleFx &f, float x) {
  const FxPreset &p = f.p;
  if (p.algo == FX_SNES) {
    // echo input: the voice at about half scale, as a 16-bit sample
    const int32_t in = fxClamp16((int32_t)(x * 16384.0f));
    // the oldest echo sample comes out of the buffer into the FIR history
    f.hist[f.hpos] = (int32_t)f.pool[f.epos];
    f.hpos = (f.hpos + 1) & 7;
    int32_t acc = 0;
    for (int k = 0; k < 8; k++)                            // FIR0 = oldest
      acc += (f.hist[(f.hpos + k) & 7] * p.fir[k]) >> 6;
    const int32_t fir = fxClamp16(acc >> 1);
    const int32_t out = (fir * p.evol) >> 7;
    const int32_t w = fxClamp16(in + ((fir * p.efb) >> 7)) & ~1;   // 15-bit buffer
    f.pool[f.epos] = (float)w;
    if (++f.epos >= f.elen) f.epos = 0;
    return (float)out * (1.0f / 16384.0f);
  }
  if (p.algo == FX_GC) {
    const float pre = fxLine(f, 0);
    fxPush(f, 0, x * 0.25f);
    // early reflections: three taps out of the pre-delay line
    const uint32_t L0 = f.len[0];
    float er = 0;
    {
      const uint32_t t1 = (f.idx[0] + L0 / 3) % L0, t2 = (f.idx[0] + L0 / 2) % L0, t3 = (f.idx[0] + (2 * L0) / 3) % L0;
      er = 0.5f * f.pool[f.off[0] + t1] - 0.35f * f.pool[f.off[0] + t2] + 0.25f * f.pool[f.off[0] + t3];
    }
    float s = 0;
    for (int k = 0; k < 4; k++) {
      const float y = fxLine(f, 1 + k);
      f.lp[k] = y + (f.lp[k] - y) * p.damp;
      fxPush(f, 1 + k, pre + f.lp[k] * f.g[k]);
      s += y;
    }
    s = fxAllpass(f, 5, s * 0.5f, 0.6f);
    s = fxAllpass(f, 6, s, 0.6f);
    return (s + er) * p.wet;
  }
  // WII
  float in = fxLine(f, 0);
  fxPush(f, 0, x * 0.25f);
  in = fxAllpass(f, 1, in, 0.7f);
  in = fxAllpass(f, 2, in, 0.65f);
  // slow modulation of two lines (lush, no metallic ring)
  f.mod_ph += 0.6f / FX_SR; if (f.mod_ph >= 1.0f) f.mod_ph -= 1.0f;
  const float xm = 2.0f * f.mod_ph - 1.0f;                // parabolic sine
  const float m = 4.0f - 14.0f * xm * (1.0f - (xm < 0 ? -xm : xm));
  float y[4];
  for (int k = 0; k < 4; k++) {
    const int i = 3 + k;
    float rd = (float)f.idx[i] - (float)(f.len[i] - 8);   // nominal length
    if (k == 1) rd -= m;
    if (k == 3) rd -= 8.0f - m;
    while (rd < 0) rd += (float)f.len[i];
    uint32_t a = (uint32_t)rd; const float fr = rd - (float)a;
    a %= f.len[i]; const uint32_t b = (a + 1) % f.len[i];
    y[k] = f.pool[f.off[i] + a] + (f.pool[f.off[i] + b] - f.pool[f.off[i] + a]) * fr;
    f.lp[k] = y[k] + (f.lp[k] - y[k]) * p.damp;
  }
  // Householder mix: x_k - 0.5 * sum
  const float sum = 0.5f * (f.lp[0] + f.lp[1] + f.lp[2] + f.lp[3]);
  for (int k = 0; k < 4; k++)
    fxPush(f, 3 + k, in + (f.lp[k] - sum) * f.g[k]);
  return (y[0] - y[1] + y[2] - y[3]) * 0.6f * p.wet;
}

// ---------------------------------------------------------------- audio rate (47.6 kHz)
static inline float fxTick(ConsoleFx &f, float x, float sr) {
  f.wet += (f.wet_target - f.wet) * 0.0005f;
  if (f.wet < 0.0005f && f.wet_target == 0.0f) return 0.0f;   // off: no CPU
  f.in_sum += x; f.in_n++;
  f.acc += FX_SR / sr;
  if (f.acc >= 1.0f) {
    f.acc -= 1.0f;
    f.hold = fxStep(f, f.in_sum / (float)f.in_n);
    f.in_sum = 0; f.in_n = 0;
  }
  return f.hold * f.wet;
}
