//
//  Himalia ocarina melody generator
//
//  Plays its own little tunes, one step per clock (trigger). A tune is four
//  phrases of eight steps in the classic folk shape  A  A'  B  A'':
//    A    a motif from the library below
//    A'   the same motif, ending open (not on the root)
//    B    another motif, a step or two higher
//    A''  the first motif again, ending on the root
//  Every step is a note, a hold (the note goes on) or a rest (breath).
//
//  The motifs are written for this firmware (no existing tunes). To keep
//  clear of the well-known two-times-three-note game melodies, the generator
//  never plays the same three-note cell twice in a row.
//
//  CHANGE (SPREAD knob): 0 = locked, the tune repeats exactly every 32 steps;
//  turning it up rewrites notes and swaps motifs, Turing-machine style: the
//  changes are written back, so a small setting slowly evolves the tune.
//
//  Degrees are scale steps (the scale itself is applied by the caller).
//  Plain C++, tested on a computer in tests/ocarina_smoke.cpp.
//
#pragma once
#include <stdint.h>

enum { MEL_NOTE = 0, MEL_HOLD, MEL_REST };
#define MEL_H        100
#define MEL_R        101
#define MEL_DEG_MIN  (-3)
#define MEL_DEG_MAX  9
#define MEL_MOTIFS   12

struct MelStep { uint8_t type; int8_t degree; bool slur; bool phrase_start; };

static const int8_t MEL_LIB[MEL_MOTIFS][8] = {
  { 0, 1, 2, MEL_H, 1, 0, MEL_H, MEL_R },
  { 2, MEL_H, 3, 2, 1, MEL_H, 0, MEL_R },
  { 4, 3, MEL_H, 2, 3, 1, MEL_H, MEL_R },
  { 0, MEL_H, 2, 4, MEL_H, 3, 2, MEL_R },
  { 1, 2, 1, 0, -1, MEL_H, 0, MEL_R },
  { 3, MEL_H, MEL_H, 4, 2, MEL_H, 1, MEL_R },
  { 0, 2, 1, 3, 2, 4, MEL_H, MEL_R },
  { 4, MEL_H, 2, MEL_H, 3, 1, 0, MEL_R },
  { -1, 0, 2, MEL_H, 1, MEL_H, MEL_H, MEL_R },
  { 2, 1, 2, 4, MEL_H, 3, MEL_H, MEL_R },
  { 0, 0, 1, MEL_H, 3, 2, MEL_H, MEL_R },
  { 5, 4, 2, MEL_H, 0, 1, MEL_H, MEL_R },
};

struct Melody {
  int8_t  notes[4][8];     // the four phrases (written back when changing)
  uint8_t slur[4];         // slur bits per phrase
  int     pos;             // 0 ... 31
  int     hist[6];         // last notes played (for the cell guard)
  int     nhist;
  int     last_deg;
  bool    last_sounding;   // previous step was a note or a hold
  uint32_t rng;
};

static inline uint32_t melRand(Melody &m) {
  m.rng ^= m.rng << 13; m.rng ^= m.rng >> 17; m.rng ^= m.rng << 5;
  return m.rng;
}
static inline float melRand01(Melody &m) { return (float)(melRand(m) & 0xFFFF) * (1.0f / 65536.0f); }

static void melLoad(Melody &m, int slot, int motif, int transpose) {
  for (int i = 0; i < 8; i++) {
    const int8_t t = MEL_LIB[motif][i];
    m.notes[slot][i] = (t >= MEL_H) ? t : (int8_t)(t + transpose);
  }
  m.slur[slot] = (uint8_t)(melRand(m) & 0xFE);
}

static void melNewTune(Melody &m) {
  const int a = (int)(melRand(m) % MEL_MOTIFS);
  int b = (int)(melRand(m) % MEL_MOTIFS);
  if (b == a) b = (b + 5) % MEL_MOTIFS;
  melLoad(m, 0, a, 0);
  melLoad(m, 1, a, 0);
  m.slur[1] = m.slur[0];
  melLoad(m, 2, b, 1 + (int)(melRand(m) & 1));
  melLoad(m, 3, a, 0);
  m.slur[3] = m.slur[0];
}

static void melInit(Melody &m) {
  m.rng = 0x6D2B79F5u;
  m.pos = 0; m.nhist = 0; m.last_deg = 0; m.last_sounding = false;
  for (int i = 0; i < 6; i++) m.hist[i] = 0;
  melNewTune(m);
}

static inline int melClamp(int d) { return d < MEL_DEG_MIN ? MEL_DEG_MIN : (d > MEL_DEG_MAX ? MEL_DEG_MAX : d); }

// would degree d repeat the previous three-note cell?
static bool melCellRepeat(const Melody &m, int d) {
  if (m.nhist < 5) return false;
  const int a = m.hist[1], b = m.hist[0], c = d;          // new cell
  if (a == b && b == c) return false;                     // a held-on repeated note is no cell
  return m.hist[4] == a && m.hist[3] == b && m.hist[2] == c;
}

// one clock step. change = 0 (locked) ... 1 (always new); notes_per_oct =
// scale size (for the octave cadence).
static MelStep melStep(Melody &m, float change, int notes_per_oct) {
  const int slot = m.pos >> 3, i = m.pos & 7;
  MelStep s; s.slur = false; s.phrase_start = (i == 0); s.degree = (int8_t)m.last_deg;

  if (change < 0.02f) change = 0.0f;
  // new phrase: maybe swap this phrase's motif
  if (i == 0 && change > 0.0f) {
    if (melRand01(m) < change * 0.5f) {
      const int t = (slot == 2) ? 1 + (int)(melRand(m) & 1) : 0;
      melLoad(m, slot, (int)(melRand(m) % MEL_MOTIFS), t);
    }
  }
  // maybe rewrite this step (written back)
  int8_t &tok = m.notes[slot][i];
  if (change > 0.0f && i > 0 && i < 7) {
    const float r = melRand01(m);
    if (r < change * 0.30f) {
      if (tok < MEL_H) tok = (int8_t)melClamp(tok + ((melRand(m) & 1) ? 1 : -1));
      else if (tok == MEL_H) tok = (int8_t)melClamp(m.last_deg + ((melRand(m) & 1) ? 1 : -1));
    } else if (r < change * 0.38f && tok < MEL_H) {
      tok = MEL_H;
    }
  }

  int t = tok;
  // the hold right after a rest or at the start becomes a note
  if (t == MEL_H && !m.last_sounding) t = m.last_deg;
  if (t == MEL_R) {
    s.type = MEL_REST;
    m.last_sounding = false;
  } else if (t == MEL_H) {
    s.type = MEL_HOLD;
  } else {
    int d = t;
    // cadences: is this the last note of the phrase?
    bool last = true;
    for (int k = i + 1; k < 8; k++) if (m.notes[slot][k] < MEL_H) { last = false; break; }
    if (last && slot == 1 && (d % notes_per_oct) == 0) d += 1;                 // open ending
    if (last && slot == 3) d = (d > notes_per_oct / 2 + 1) ? notes_per_oct : 0; // home
    d = melClamp(d);
    if (melCellRepeat(m, d)) d = melClamp(d + 1);
    if (melCellRepeat(m, d)) d = melClamp(d - 2);
    s.type = MEL_NOTE;
    s.degree = (int8_t)d;
    const int step = d > m.last_deg ? d - m.last_deg : m.last_deg - d;
    s.slur = m.last_sounding && step > 0 && step <= 2 && ((m.slur[slot] >> i) & 1);
    for (int k = 5; k > 0; k--) m.hist[k] = m.hist[k - 1];
    m.hist[0] = d;
    if (m.nhist < 6) m.nhist++;
    m.last_deg = d;
    m.last_sounding = true;
  }
  m.pos = (m.pos + 1) & 31;
  return s;
}
