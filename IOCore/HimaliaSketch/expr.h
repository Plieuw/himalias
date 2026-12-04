//
//  Himalia ocarina: adaptive playing (interpretation of gate + note)
//
//  Reads the plain gate / note stream (from the jacks or from the melody
//  generator) the way an ocarina player in the game would shape it with the
//  control stick, and turns it into small pitch gestures. Deterministic: the
//  same phrase is always played the same way ("natural default").
//
//  Tempo and character come from the gates only (no clock input):
//    pace     = running average of the time between note starts
//    legato   = gate length / time between notes
//    E        = expressiveness 0 ... 1: slow, legato playing -> lots,
//               fast runs -> almost none
//  Gestures:
//    scoop    upward leap of a fourth or more: start below and bend into the
//             note (35 ... 105 cent, 40 ... 130 ms); a slurred leap slides
//    flick    first note of every other phrase, when expressive: a quick
//             whole-tone grace from above (30 ... 50 ms)
//    wobble   held notes get a pitch vibrato on top of the breath vibrato,
//             12 ... 40 cent, after ~0.3 s (the stick wiggle)
//    fall     a long last note (longer than the pace) falls off at the
//             release, 40 ... 150 cent over 90 ... 210 ms
//  It also keeps a pitch-class histogram to find the key (major, Krumhansl-
//  Kessler profile), used for the duet's diatonic third and for the sparkle
//  at a phrase that ends on the tonic.
//
//  Times in milliseconds (uint32, wrap safe). Plain C++, tested on a computer.
//
#pragma once
#include <stdint.h>

struct ExprNote { float scoop_cents, scoop_ms, grace_cents, grace_ms, wobble_cents; };
struct ExprFall { float cents, ms; };

struct OcExpr {
  uint32_t last_on, last_off;
  float    pace, legato, E;          // seconds, ratio, 0 ... 1
  float    last_note;
  bool     has_last, gate, phrase_open, force_start;
  int      phrase_notes, phrases;
  int      max_up_leap;               // largest upward leap in the phrase
  float    hist[12];
  int      key;                       // 0 ... 11 (major key root, pitch class)
  uint32_t last_sparkle;
  bool     sparkle_ok;
};

static inline float exprClamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static inline int   exprPc(float midi) { int n = (int)(midi + 0.5f + 1200.0f); return n % 12; }

static void exprInit(OcExpr &x) {
  x.last_on = x.last_off = 0; x.pace = 0.4f; x.legato = 0.7f; x.E = 0.5f;
  x.last_note = 0; x.has_last = false; x.gate = false; x.phrase_open = false; x.force_start = false;
  x.phrase_notes = 0; x.phrases = 0; x.max_up_leap = 0;
  for (int i = 0; i < 12; i++) x.hist[i] = 0;
  x.key = 0; x.last_sparkle = 0; x.sparkle_ok = true;
}

static void exprKey(OcExpr &x) {
  static const float prof[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
  float best = -1e9f, cur = 0; int bk = x.key;
  for (int k = 0; k < 12; k++) {
    float s = 0;
    for (int i = 0; i < 12; i++) s += x.hist[(i + k) % 12] * prof[i];
    if (k == x.key) cur = s;
    if (s > best) { best = s; bk = k; }
  }
  if (bk != x.key && best > cur * 1.08f) x.key = bk;     // a little hysteresis
}

// rest long enough to count as the end of a phrase
static inline bool exprIsPhraseGap(const OcExpr &x, uint32_t gap_ms) {
  return (float)gap_ms * 0.001f > 1.2f * x.pace + 0.05f;
}

// a new note (tongued, or slurred = pitch change while the gate is held)
static ExprNote exprNoteOn(OcExpr &x, uint32_t now, float midi, bool slur) {
  ExprNote o = { 0, 0, 0, 0, 0 };
  bool phrase_start = !x.has_last || x.force_start;
  x.force_start = false;
  if (x.has_last && !slur) {
    const float ioi = (float)(now - x.last_on) * 0.001f;
    if (ioi > 0.03f && ioi < 3.0f) {
      x.pace += (ioi - x.pace) * 0.25f;
      // gate length of the last note (no release seen = full legato)
      const float gl = ((int32_t)(x.last_off - x.last_on) > 0) ? (float)(x.last_off - x.last_on) * 0.001f : ioi;
      x.legato += (exprClamp01(gl / ioi) - x.legato) * 0.25f;
    }
    if (!x.gate && exprIsPhraseGap(x, now - x.last_off)) phrase_start = true;
    if (ioi >= 3.0f) phrase_start = true;
  }
  x.E = exprClamp01((x.pace - 0.14f) * 2.0f) * (0.6f + 0.4f * x.legato);
  const float E = x.E;
  if (phrase_start) {
    if (x.phrase_open) x.phrases++;
    x.phrase_open = true; x.phrase_notes = 0; x.max_up_leap = 0;
  }
  const float leap = x.has_last ? midi - x.last_note : 0.0f;
  if (leap > x.max_up_leap) x.max_up_leap = (int)leap;
  if (slur && leap >= 3.0f) {                           // legato slide upwards
    o.scoop_cents = -(25.0f + 40.0f * E);
    o.scoop_ms = 35.0f + 50.0f * E;
  } else if (leap >= 5.0f && E > 0.15f) {               // scoop into a leap
    float s = leap / 12.0f + 0.5f; if (s > 1.0f) s = 1.0f;
    o.scoop_cents = -(35.0f + 70.0f * E) * s;
    o.scoop_ms = 40.0f + 90.0f * E;
  } else if (leap <= -7.0f && E > 0.5f) {                // drop from slightly above
    o.scoop_cents = 30.0f; o.scoop_ms = 40.0f;
  }
  if (phrase_start && E > 0.45f && (x.phrases & 1) && o.scoop_cents == 0.0f && !slur) {
    o.grace_cents = 200.0f;                              // flick from a tone above
    o.grace_ms = 30.0f + 20.0f * E;
  }
  o.wobble_cents = 12.0f + 28.0f * E;
  // key histogram (longer, more recent notes weigh more)
  for (int i = 0; i < 12; i++) x.hist[i] *= 0.92f;
  x.hist[exprPc(midi)] += 1.0f;
  exprKey(x);
  x.last_note = midi; x.has_last = true;
  if (!slur) x.last_on = now;
  x.gate = true;
  x.phrase_notes++;
  return o;
}

static ExprFall exprNoteOff(OcExpr &x, uint32_t now) {
  ExprFall f = { 0, 0 };
  const float held = (float)(now - x.last_on) * 0.001f;
  x.last_off = now;
  x.gate = false;
  if (x.E > 0.3f && held > 0.5f && held > 1.6f * x.pace) {
    f.cents = -(40.0f + 110.0f * x.E);
    f.ms = 90.0f + 120.0f * x.E;
  }
  return f;
}

// phrase end: true once when a phrase ended on the tonic after a real phrase
// (8+ notes with a leap of a fifth or more), at most every 20 s
static inline bool exprClosePhrase(OcExpr &x, uint32_t now) {
  if (!x.phrase_open || !x.has_last) return false;
  x.phrase_open = false;
  x.phrases++;
  const bool tonic = exprPc(x.last_note) == x.key;
  if (tonic && x.phrase_notes >= 8 && x.max_up_leap >= 7 && x.E > 0.2f &&
      (x.sparkle_ok || now - x.last_sparkle > 20000u)) {
    x.last_sparkle = now; x.sparkle_ok = false;
    return true;
  }
  return false;
}

// call regularly: closes the phrase after a rest
static bool exprSparkle(OcExpr &x, uint32_t now) {
  if (x.gate || !x.phrase_open || !x.has_last) return false;
  if (!exprIsPhraseGap(x, now - x.last_off)) return false;
  return exprClosePhrase(x, now);
}

// PHRASE trigger (digital noise trigger in): the phrase ends here, the next
// note starts a new one. Returns true when the ending earns the sparkle.
static inline bool exprPhrase(OcExpr &x, uint32_t now) {
  x.force_start = true;
  return exprClosePhrase(x, now);
}

// duet: the diatonic third below a note in the found key
static float exprThirdBelow(const OcExpr &x, float midi) {
  static const int8_t maj[7] = { 0, 2, 4, 5, 7, 9, 11 };
  const int n = (int)(midi + 0.5f + 1200.0f) - 1200;
  const int rel = ((n - x.key) % 12 + 12) % 12;
  for (int d = 0; d < 7; d++) if (maj[d] == rel) {
    const int below = (d + 5) % 7;                       // two scale steps down
    int iv = rel - maj[below]; if (iv <= 0) iv += 12;
    return midi - (float)iv;
  }
  return midi - 4.0f;
}
