//
//  Himalia ocarina voice
//
//  A vessel flute is a Helmholtz resonator (one resonance, no harmonic
//  overtones) driven by an air jet that flips in and out of the window at
//  the labium. The model follows that physics:
//
//    jet  : the cavity pressure reaches the jet after a travel time D,
//           D = half a period x sqrt(nominal breath / breath)
//           (a faster jet arrives earlier -> the note goes sharp)
//    flow : q = breath x tanh(G x (delayed pressure + labium offset + turbulence))
//    body : q (inverted) drives a band-pass resonator at the note, Q 5 ... 16
//
//  It oscillates by itself while there is breath. Pitch rises with breath the
//  way real ocarinas do (measured breath curves: low notes ~230 cent per
//  ln(pressure), high notes ~80, see OCARINA_BETA.md), the in-tune breath
//  rises ~2.3x over a 12-hole range (quiet low notes, loud high notes), and
//  the timbre stays nearly overtone-free with breath noise and a "chiff" on
//  tongued notes.
//
//  Models: soprano C, alto C, bass C (12-hole), double and triple alto C
//  (multi-chamber: every chamber is its own resonator), octave consort
//  (bass + alto + soprano) and duet (two altos in harmony + bass).
//
//  Plain C++ (only <math.h>), tested on a computer in tests/ocarina_smoke.cpp.
//
#pragma once
#include <math.h>
#include <stdint.h>

#define OC_SR        47619.0f
#define OC_JET_MAX   512           // jet delay line (lowest note A3: ~140 samples)
#define OC_VOICES    3
#define OC_G         12.0f         // jet gain (saturation)

enum { OC_SOPRANO = 0, OC_ALTO, OC_BASS, OC_DOUBLE, OC_TRIPLE, OC_CONSORT, OC_DUET, OC_MODELS };

// sounding ranges in MIDI notes (12-hole: three subholes below the C), all
// one octave above the real instruments (OC_SHIFT, v0.2: it sounded too low)
//   soprano C A5 ... F7, alto C A4 ... F6, bass C A3 ... F5  (+ OC_SHIFT)
//   double alto C: chamber 1 A4 ... D#6, chamber 2 E6 ... C7
//   triple alto C: + chamber 3 C#7 ... G7
#define OC_SHIFT 12.0f
struct OcRange { float lo, hi; };
static const OcRange OC_R_SOP  = { 81.0f + OC_SHIFT, 101.0f + OC_SHIFT };
static const OcRange OC_R_ALTO = { 69.0f + OC_SHIFT,  89.0f + OC_SHIFT };
static const OcRange OC_R_BASS = { 57.0f + OC_SHIFT,  77.0f + OC_SHIFT };
static const OcRange OC_R_CH1  = { 69.0f + OC_SHIFT,  87.0f + OC_SHIFT };
static const OcRange OC_R_CH2  = { 88.0f + OC_SHIFT,  96.0f + OC_SHIFT };
static const OcRange OC_R_CH3  = { 97.0f + OC_SHIFT, 103.0f + OC_SHIFT };

struct OcVoice {
  // ---- set by ocControl (loop)
  volatile float a1, a2, a3, k;     // band-pass (TPT state variable filter)
  volatile float half_T;            // half a period in samples (jet travel at nominal breath)
  volatile float bnom;              // in-tune breath for this note
  volatile float b_target;          // breath while the gate is held
  volatile float noise;             // turbulence
  volatile bool  gate;
  volatile uint32_t onset_req;      // count up = tongue a new note
  volatile float level;             // mix level
  volatile float vib_inc;           // vibrato phase increment
  volatile uint32_t onset_delay;    // ensemble: samples late after the tongue
  volatile float g, dg;             // filter g and dg per unit of frequency ratio (pitch bends)

  // ---- audio state
  float ic1, ic2;
  float jet[OC_JET_MAX];
  uint32_t w;
  float b_env, chiff, held, vib_ph, nz_lp, hp_x, hp_y;
  uint32_t onset_seen, wait;
  bool  gate_eff;
  // adaptive playing (expr.h): pitch gestures in cents
  float bend, bend_rate, pvib;
  uint32_t grace, slide_seen;
};

// the "secret" sparkle: a rising broken chord of small bells (own figure)
#define OC_SPARK_N 7
struct OcSparkle {
  volatile float hz[OC_SPARK_N];
  volatile uint32_t req;
  uint32_t seen, t;
  float ph[OC_SPARK_N], ph2[OC_SPARK_N], amp[OC_SPARK_N];
  bool on;
};

#include "consolefx.h"

// console reverb per model (A/B button on the sample side: on / off)
//   soprano GameCube open, alto SNES long echo, bass Wii dark hall,
//   double GameCube hall, triple Wii sky temple, consort SNES short echo,
//   duet Wii dark medium
static const uint8_t OC_FX_OF_MODEL[OC_MODELS] = { 2, 0, 4, 3, 5, 1, 6 };

struct Ocarina {
  // ---- controls (written in loop)
  volatile int   model;
  volatile float midi;          // played note (knob + CV, or root + melody)
  volatile float harm;          // duet: harmony interval in semitones (negative)
  volatile float dyn;           // breath knob 0 ... 1 (0.5 = in tune)
  volatile float timbre;        // 0 = sweet / pure ... 1 = airy / reedy
  volatile bool  gate;
  volatile uint32_t tongue;     // count up = tongued note (gate edge / melody)
  volatile float cv_mul;        // breath CV multiplier (0.6 ... 1), audio rate
  volatile bool  reverb;
  // ---- adaptive playing (set in loop just before a tongue / slide / release)
  volatile float x_scoop;       // start of the bend into a note (cent)
  volatile float x_scoop_rate;  // per sample
  volatile float x_grace;       // flick from above (cent) ...
  volatile uint32_t x_grace_n;  // ... for this many samples
  volatile float x_wobble;      // pitch vibrato on held notes (cent)
  volatile float x_fall;        // fall at the release (cent)
  volatile float x_fall_rate;   // per sample
  volatile float x_rel;         // release rate (per sample)
  volatile uint32_t slide;      // count up = slurred note with a slide (x_scoop)
  volatile float wind;          // wind modulation -1 ... 1 (also on the analog noise out)
  OcSparkle sp;
  // ---- internal
  OcVoice  v[OC_VOICES];
  int      chamber;             // multi-chamber: sounding chamber
  uint32_t tongue_seen;
  uint32_t rng;
  float    bias;                // labium offset (even harmonics)
  float    direct;              // jet sound straight from the window
  ConsoleFx rv;
};

// ------------------------------------------------------------------ helpers
static inline float ocNoise(Ocarina &o) {
  o.rng ^= o.rng << 13; o.rng ^= o.rng >> 17; o.rng ^= o.rng << 5;
  return (float)(int32_t)o.rng * (1.0f / 2147483648.0f);
}

static inline float ocTanh(float x) {
  if (x > 3.0f) return 1.0f;
  if (x < -3.0f) return -1.0f;
  const float x2 = x * x;
  return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// parabolic sine, phase 0 ... 1
static inline float ocSin(float ph) {
  const float x = 2.0f * ph - 1.0f;              // -1 ... 1
  return -4.0f * x * (1.0f - (x < 0 ? -x : x));
}

static inline float ocFold(float m, const OcRange &r) {
  while (m < r.lo - 0.5f) m += 12.0f;
  while (m > r.hi + 0.5f) m -= 12.0f;
  return m;
}

static inline float ocHz(float midi) { return 440.0f * exp2f((midi - 69.0f) * (1.0f / 12.0f)); }

static void ocVoiceInit(OcVoice &v) {
  v.a1 = 1; v.a2 = v.a3 = 0; v.k = 0.1f; v.half_T = 45; v.bnom = 0.5f; v.b_target = 0;
  v.noise = 0.01f; v.gate = false; v.onset_req = 0; v.level = 1; v.vib_inc = 5.2f / OC_SR;
  v.onset_delay = 0;
  v.ic1 = v.ic2 = 0;
  for (int i = 0; i < OC_JET_MAX; i++) v.jet[i] = 0;
  v.w = 0; v.b_env = v.chiff = v.held = v.vib_ph = v.nz_lp = v.hp_x = v.hp_y = 0;
  v.onset_seen = 0; v.wait = 0; v.gate_eff = false;
  v.g = 0.05f; v.dg = 0.05f;
  v.bend = 0; v.bend_rate = 0.001f; v.pvib = 0; v.grace = 0; v.slide_seen = 0;
}

static void ocInit(Ocarina &o) {
  o.model = OC_ALTO; o.midi = 72; o.harm = -7; o.dyn = 0.5f; o.timbre = 0.3f;
  o.gate = false; o.tongue = 0; o.cv_mul = 1.0f; o.reverb = false;
  o.chamber = 0; o.tongue_seen = 0; o.rng = 0x2545F491u; o.bias = 0.1f; o.direct = 0.0f;
  for (int i = 0; i < OC_VOICES; i++) ocVoiceInit(o.v[i]);
  o.v[1].vib_inc = 5.0f / OC_SR; o.v[2].vib_inc = 5.5f / OC_SR;
  o.x_scoop = 0; o.x_scoop_rate = 0.001f; o.x_grace = 0; o.x_grace_n = 0; o.x_wobble = 0;
  o.wind = 0;
  o.x_fall = 0; o.x_fall_rate = 0.001f; o.x_rel = 1.0f / (0.020f * OC_SR); o.slide = 0;
  for (int i = 0; i < OC_SPARK_N; i++) { o.sp.hz[i] = 1000; o.sp.ph[i] = o.sp.ph2[i] = o.sp.amp[i] = 0; }
  o.sp.req = 0; o.sp.seen = 0; o.sp.t = 0; o.sp.on = false;
  fxInit(o.rv);
  fxLoad(o.rv, OC_FX_OF_MODEL[OC_ALTO]);
}

// ------------------------------------------------------------------ control (loop)
// One note on one voice: resonator, jet, breath. pos = 0 ... 1 inside the
// chamber's range, used for the breath curve and the pitch sensitivity.
static void ocSetNote(Ocarina &o, OcVoice &v, float midi, const OcRange &r, float level,
                      float noise_mul, float detune_cents) {
  float pos = (midi - r.lo) / (r.hi - r.lo);
  if (pos < 0) pos = 0;
  if (pos > 1) pos = 1;
  // pitch sensitivity: ~230 cent / ln(p) at the bottom, ~80 at the top
  // -> resonator Q from cents/ln(p) = 2719 / (2Q + pi) (jet phase model)
  const float Q = 5.0f + 11.0f * pos;
  // in-tune breath: x2.3 over 17 semitones (measured), so ~x2.65 over 20
  const float semis = midi - r.lo;
  const float bnom = 0.30f * exp2f(semis * (1.2f / 20.0f));
  // breath knob: 0.6 ... 1.4 x the in-tune breath (1 at the centre), CV on top
  float m = (0.6f + 0.8f * o.dyn) * o.cv_mul;
  if (m < 0.2f) m = 0.2f;
  // the player shades ~70 % of the pitch error away (lip / half-holing)
  const float rr = 1.0f / sqrtf(m);
  const float delta = -3.14159265f * (rr - 1.0f) / (2.0f * Q + 3.14159265f * rr);
  const float ft = ocHz(midi + detune_cents * 0.01f);
  float f = ft / (1.0f + 0.7f * delta);
  if (f > 0.42f * OC_SR) f = 0.42f * OC_SR;
  const float g  = tanf(3.14159265f * f / OC_SR);
  const float k  = 1.0f / Q;
  const float a1 = 1.0f / (1.0f + g * (g + k));
  v.a1 = a1; v.a2 = g * a1; v.a3 = g * g * a1; v.k = k;
  v.g = g; v.dg = 3.14159265f * f / OC_SR * (1.0f + g * g);
  v.half_T = 0.5f * OC_SR / f;
  v.bnom = bnom;
  v.b_target = bnom * (0.6f + 0.8f * o.dyn);     // cv_mul goes on at audio rate
  v.noise = (0.004f + 0.05f * o.timbre) * noise_mul;
  v.level = level;
}

static void ocControl(Ocarina &o) {
  const float tb = o.timbre;
  o.bias = 0.05f + 0.45f * tb;            // labium offset: 2nd harmonic
  o.direct = 0.10f * tb * tb;             // jet edge tone from the window
  o.rv.wet_target = o.reverb ? 0.55f : 0.0f;
  const float m = o.midi;
  const bool g = o.gate;
  switch (o.model) {
    case OC_SOPRANO: case OC_ALTO: case OC_BASS: {
      const OcRange &r = o.model == OC_SOPRANO ? OC_R_SOP : (o.model == OC_ALTO ? OC_R_ALTO : OC_R_BASS);
      ocSetNote(o, o.v[0], ocFold(m, r), r, 1.0f, 1.0f, 0);
      o.v[0].gate = g; o.v[1].gate = false; o.v[2].gate = false;
      break;
    }
    case OC_DOUBLE: case OC_TRIPLE: {
      const bool tri = o.model == OC_TRIPLE;
      const OcRange whole = { OC_R_CH1.lo, tri ? OC_R_CH3.hi : OC_R_CH2.hi };
      const float n = ocFold(m, whole);
      int ch = 0;
      if (n > OC_R_CH1.hi + 0.5f) ch = 1;
      if (tri && n > OC_R_CH2.hi + 0.5f) ch = 2;
      const OcRange *rs[3] = { &OC_R_CH1, &OC_R_CH2, &OC_R_CH3 };
      if (ch != o.chamber) {
        o.chamber = ch;
        o.v[ch].onset_req++;               // moving to another chamber re-articulates
      }
      // smaller chambers: a little airier and a little louder
      ocSetNote(o, o.v[ch], n, *rs[ch], 1.0f + 0.15f * ch, 1.0f + 0.4f * ch, 0);
      for (int i = 0; i < 3; i++) o.v[i].gate = g && i == ch;
      break;
    }
    case OC_CONSORT: {
      ocSetNote(o, o.v[0], ocFold(m, OC_R_ALTO), OC_R_ALTO, 0.75f, 1.0f, 0);
      ocSetNote(o, o.v[1], ocFold(m - 12.0f, OC_R_BASS), OC_R_BASS, 0.75f, 1.0f, -4);
      ocSetNote(o, o.v[2], ocFold(m + 12.0f, OC_R_SOP), OC_R_SOP, 0.35f, 1.0f, 3);
      for (int i = 0; i < 3; i++) o.v[i].gate = g;
      break;
    }
    case OC_DUET: default: {
      const float a = ocFold(m, OC_R_ALTO);
      ocSetNote(o, o.v[0], a, OC_R_ALTO, 0.7f, 1.0f, 0);
      ocSetNote(o, o.v[1], ocFold(a + o.harm, OC_R_ALTO), OC_R_ALTO, 0.55f, 1.0f, -3);
      ocSetNote(o, o.v[2], ocFold(a - 12.0f, OC_R_BASS), OC_R_BASS, 0.5f, 1.0f, 2);
      for (int i = 0; i < 3; i++) o.v[i].gate = g;
      break;
    }
  }
  const bool ens = o.model >= OC_CONSORT;
  o.v[0].onset_delay = 0;
  o.v[1].onset_delay = ens ? (uint32_t)(0.009f * OC_SR) : 0;   // players are never together
  o.v[2].onset_delay = ens ? (uint32_t)(0.004f * OC_SR) : 0;
}

// ------------------------------------------------------------------ audio (interrupt)
#define OC_ATT    (1.0f / (0.006f * OC_SR))   // tongue "t": ~6 ms
#define OC_REL    (1.0f / (0.020f * OC_SR))   // breath stops: ~20 ms
#define OC_SWELL  (1.0f / (0.060f * OC_SR))   // breath changes while playing

static inline float ocVoiceTick(Ocarina &o, OcVoice &v, float n, float cv_mul, float gust) {
  // tongue: a short stop of the air, then a "t" with a chiff
  if (v.onset_req != v.onset_seen) {
    v.onset_seen = v.onset_req;
    v.wait = v.onset_delay;
    v.b_env *= 0.25f;
    v.chiff = 1.0f;
    v.held = 0;
    v.bend = o.x_scoop; v.bend_rate = o.x_scoop_rate;     // adaptive playing
    v.grace = o.x_grace_n; v.pvib = o.x_wobble;
  }
  if (o.slide != v.slide_seen) {                           // slurred leap: slide in
    v.slide_seen = o.slide;
    v.bend = o.x_scoop; v.bend_rate = o.x_scoop_rate;
    v.held = 0; v.pvib = o.x_wobble;
  }
  bool gate = v.gate;
  if (v.wait) { v.wait--; gate = false; }

  const float tgt = gate ? v.b_target * cv_mul : 0.0f;
  float rate = o.x_rel;
  if (tgt > v.b_env) rate = (v.b_env < 0.6f * tgt) ? OC_ATT : OC_SWELL;
  else if (gate)     rate = OC_SWELL;
  v.b_env += (tgt - v.b_env) * rate;

  // delayed vibrato on held notes (breath vibrato, ~5 Hz, +-10 % breath)
  if (gate) v.held += 1.0f / OC_SR; else v.held = 0;
  float vd = (v.held - 0.35f) * (1.0f / 0.6f);
  if (vd < 0) vd = 0;
  if (vd > 1) vd = 1;
  v.vib_ph += v.vib_inc; if (v.vib_ph >= 1.0f) v.vib_ph -= 1.0f;
  const float b = v.b_env * (1.0f + 0.10f * vd * ocSin(v.vib_ph)) * (1.0f + 0.03f * gust);

  v.chiff *= 0.9985f;                                  // ~14 ms

  // pitch gestures: scoop / slide into the note, fall at the release, flick,
  // and the stick-wobble vibrato on held notes
  if (gate) v.bend += (0.0f - v.bend) * v.bend_rate;
  else      v.bend += (o.x_fall - v.bend) * o.x_fall_rate;
  float wd = (v.held - 0.30f) * (1.0f / 0.5f);
  if (wd < 0) wd = 0;
  if (wd > 1) wd = 1;
  float cents = v.bend + v.pvib * wd * ocSin(v.vib_ph);
  if (v.grace) { v.grace--; cents += o.x_grace; }
  float a1 = v.a1, a2 = v.a2, a3 = v.a3, halfT = v.half_T;
  if (cents > 0.05f || cents < -0.05f) {
    if (cents > 300.0f) cents = 300.0f;
    if (cents < -300.0f) cents = -300.0f;
    const float xr = cents * 0.000577623f;               // ln 2 / 1200
    const float dl = xr + 0.5f * xr * xr;                // frequency ratio - 1
    const float g = v.g + v.dg * dl;
    a1 = 1.0f / (1.0f + g * (g + v.k)); a2 = g * a1; a3 = g * a2;
    halfT = v.half_T / (1.0f + dl);
  }

  // jet travel time follows the breath
  float r = (b > 0.01f) ? sqrtf(v.bnom / b) : 1.3f;
  if (r < 0.75f) r = 0.75f;
  if (r > 1.3f) r = 1.3f;
  float D = (r - 0.0102f) * halfT;      // -0.032 rad: measured loop phase lag
  if (D > OC_JET_MAX - 3) D = OC_JET_MAX - 3;
  if (D < 1.0f) D = 1.0f;
  float rp = (float)v.w - D;
  if (rp < 0) rp += OC_JET_MAX;
  uint32_t i0 = (uint32_t)rp;
  const float fr = rp - (float)i0;
  i0 &= OC_JET_MAX - 1;
  const uint32_t i1 = (i0 + 1) & (OC_JET_MAX - 1);
  const float j = v.jet[i0] + (v.jet[i1] - v.jet[i0]) * fr;

  // turbulence in the jet (more on the chiff)
  v.nz_lp += (n - v.nz_lp) * 0.35f;
  const float turb = v.nz_lp * (v.noise * (1.0f + gust) + 0.25f * v.chiff);
  const float q = b * ocTanh(OC_G * (j + turb) + o.bias);

  // Helmholtz body: band-pass, peak gain 1
  const float x  = -q;
  const float v3 = x - v.ic2;
  const float v1 = a1 * v.ic1 + a2 * v3;
  const float v2 = v.ic2 + a2 * v.ic1 + a3 * v3;
  v.ic1 = 2.0f * v1 - v.ic1;
  v.ic2 = 2.0f * v2 - v.ic2;
  float p = v.k * v1;
  if (p > 4.0f) p = 4.0f;
  if (p < -4.0f) p = -4.0f;
  v.jet[v.w] = p;
  v.w = (v.w + 1) & (OC_JET_MAX - 1);

  // sound: cavity + a little edge tone + breath noise (high-passed)
  v.hp_y = 0.93f * (v.hp_y + q - v.hp_x);
  v.hp_x = q;
  const float air = (n - v.nz_lp) * b * (0.15f * v.noise + 0.03f * v.chiff);   // high part of the noise
  return (p + o.direct * v.hp_y + air) * v.level;
}

static inline float ocSparkTick(OcSparkle &s) {
  if (s.req != s.seen) {
    s.seen = s.req; s.t = 0; s.on = true;
    for (int i = 0; i < OC_SPARK_N; i++) s.amp[i] = 0;
  }
  if (!s.on) return 0.0f;
  const uint32_t step = (uint32_t)(0.045f * OC_SR);       // one bell every 45 ms
  if (s.t % step == 0 && s.t / step < OC_SPARK_N) {
    const uint32_t k = s.t / step;
    s.amp[k] = 1.0f; s.ph[k] = 0; s.ph2[k] = 0;
  }
  float y = 0;
  for (int k = 0; k < OC_SPARK_N; k++) {
    if (s.amp[k] < 0.0005f) continue;
    s.ph[k] += s.hz[k] * (1.0f / OC_SR);         if (s.ph[k] >= 1.0f) s.ph[k] -= 1.0f;
    s.ph2[k] += 3.01f * s.hz[k] * (1.0f / OC_SR); if (s.ph2[k] >= 1.0f) s.ph2[k] -= 1.0f;
    y += s.amp[k] * (ocSin(s.ph[k]) + 0.3f * s.amp[k] * ocSin(s.ph2[k]));
    s.amp[k] *= 0.99996f;                                  // ~0.5 s bell
  }
  if (++s.t > step * OC_SPARK_N + (uint32_t)(4.0f * OC_SR)) s.on = false;
  return y * 0.09f;
}

static inline float ocTick(Ocarina &o) {
  if (o.tongue != o.tongue_seen) {                    // tongued note
    o.tongue_seen = o.tongue;
    for (int i = 0; i < OC_VOICES; i++) o.v[i].onset_req++;
  }
  const float n = ocNoise(o);
  const float cm = o.cv_mul;
  // wind: gusts on the breath noise (and a touch on the breath), more at the airy end
  float gust = o.wind * (0.3f + 0.7f * o.timbre);
  if (gust < -0.9f) gust = -0.9f;
  float out = 0;
  const int nv = (o.model <= OC_BASS) ? 1 : 3;
  for (int i = 0; i < nv; i++) out += ocVoiceTick(o, o.v[i], i == 0 ? n : ocNoise(o), cm, gust);
  out *= 1.2f;
  out += ocSparkTick(o.sp);
  out += fxTick(o.rv, out, OC_SR);
  if (out > 1.5f) out = 1.5f;
  if (out < -1.5f) out = -1.5f;
  return out - out * out * out * (1.0f / 6.75f);       // soft clip, +-1 at +-1.5
}

// breath envelope of the sounding voice(s), for the LED
static inline float ocLevel(const Ocarina &o) {
  float l = 0;
  for (int i = 0; i < OC_VOICES; i++) if (o.v[i].b_env > l) l = o.v[i].b_env;
  return l;
}

static inline void ocClear(Ocarina &o) {          // model change
  for (int i = 0; i < OC_VOICES; i++) {
    OcVoice &v = o.v[i];
    v.ic1 = v.ic2 = 0; v.b_env = 0; v.chiff = 0;
    for (int k = 0; k < OC_JET_MAX; k++) v.jet[k] = 0;
  }
  o.chamber = 0;
  const int m = o.model;
  fxLoad(o.rv, OC_FX_OF_MODEL[(m >= 0 && m < OC_MODELS) ? m : OC_ALTO]);
}
