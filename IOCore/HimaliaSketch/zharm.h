//
//  Himalia ocarina: Zelda-style harmony for the melody generator
//
//  Every 32-step tune gets a chord progression (one chord per 4 steps) built
//  from the turns that make Zelda music sound like Zelda music, without
//  quoting any piece:
//    - modal mixture: bVI - bVII - I cadences, minor iv in a major key
//    - chromatic mediants: I - bIII, I - bVI
//    - the Lydian lift: I - II (major II, the raised fourth)
//    - minor keys: i - bVII - bVI - bVII, a major I (Picardy) at the very end
//  The melody follows the chord: in the major scale each chord brings its
//  own mode (Ionian, Aeolian for borrowed chords, Lydian, Mixolydian); in the
//  ocarina 5-note scale notes a semitone off a chord tone move onto it
//  (in major only on the strong steps).
//
//  Key changes: at the start of a tune the key may move by a "Zelda" interval
//  (up a minor third, down a major third, up a tone, to the fourth) and later
//  come home. Coming home is the moment for the "secret" sparkle.
//  SPREAD (change) 0 = locked: one progression, home key, no changes.
//
//  Plain C++, tested in tests/ocarina_smoke.cpp.
//
#pragma once
#include <stdint.h>

enum { ZM_ION = 0, ZM_AEO, ZM_LYD, ZM_MIX, ZM_DOR };
static const int8_t ZH_MODES[5][7] = {
  { 0, 2, 4, 5, 7, 9, 11 },     // Ionian
  { 0, 2, 3, 5, 7, 8, 10 },     // Aeolian (borrowed chords)
  { 0, 2, 4, 6, 7, 9, 11 },     // Lydian (major II)
  { 0, 2, 4, 5, 7, 9, 10 },     // Mixolydian (bVII)
  { 0, 2, 3, 5, 7, 9, 10 },     // Dorian (minor tonic)
};

struct ZChord { int8_t root; bool minor; uint8_t mode; };
enum { ZC_I = 0, ZC_ii, ZC_II, ZC_bIII, ZC_IV, ZC_iv, ZC_V, ZC_bVI, ZC_vi, ZC_bVII,
       ZC_i, ZC_PIC, ZC_COUNT };
static const ZChord ZH_CHORDS[ZC_COUNT] = {
  { 0, false, ZM_ION },   // I
  { 2, true,  ZM_ION },   // ii
  { 2, false, ZM_LYD },   // II  (Lydian lift)
  { 3, false, ZM_AEO },   // bIII (chromatic mediant)
  { 5, false, ZM_ION },   // IV
  { 5, true,  ZM_AEO },   // iv  (borrowed)
  { 7, false, ZM_ION },   // V
  { 8, false, ZM_AEO },   // bVI (borrowed)
  { 9, true,  ZM_ION },   // vi
  { 10, false, ZM_MIX },  // bVII
  { 0, true,  ZM_DOR },   // i   (minor tonic)
  { 0, false, ZM_ION },   // I   (Picardy, after minor)
};

#define ZH_PROGS 4
static const uint8_t ZH_PROG_MAJ[ZH_PROGS][8] = {
  { ZC_I, ZC_I,    ZC_IV, ZC_I,  ZC_bVI, ZC_bVII, ZC_I, ZC_I },
  { ZC_I, ZC_bIII, ZC_IV, ZC_I,  ZC_IV,  ZC_iv,   ZC_I, ZC_I },
  { ZC_I, ZC_II,   ZC_I,  ZC_II, ZC_bVI, ZC_bVII, ZC_I, ZC_I },
  { ZC_I, ZC_vi,   ZC_IV, ZC_V,  ZC_IV,  ZC_iv,   ZC_I, ZC_I },
};
static const uint8_t ZH_PROG_MIN[ZH_PROGS][8] = {
  { ZC_i, ZC_i,    ZC_bVII, ZC_i,  ZC_bVI, ZC_bVII, ZC_i,   ZC_i },
  { ZC_i, ZC_iv,   ZC_i,    ZC_bVII, ZC_bVI, ZC_bVII, ZC_i, ZC_i },
  { ZC_i, ZC_bIII, ZC_bVII, ZC_i,  ZC_iv,  ZC_bVI,  ZC_bVII, ZC_i },
  { ZC_i, ZC_bVI,  ZC_i,    ZC_bVII, ZC_bVI, ZC_bVII, ZC_PIC, ZC_PIC },
};

// key moves (semitones) and how often a moved key comes home
static const int8_t ZH_MOVES[5] = { 3, -4, 2, 5, -2 };

struct ZHarm {
  int      prog;          // progression of this tune
  int      key_off;       // current key offset (semitones)
  int      away;          // tunes spent away from home
  int      tunes;         // tunes played
  bool     came_home;     // this tune: the key just returned home
  uint32_t rng;
};

static inline uint32_t zhRand(ZHarm &h) {
  h.rng ^= h.rng << 13; h.rng ^= h.rng >> 17; h.rng ^= h.rng << 5;
  return h.rng;
}
static inline float zhRand01(ZHarm &h) { return (float)(zhRand(h) & 0xFFFF) * (1.0f / 65536.0f); }

static void zhInit(ZHarm &h) {
  h.rng = 0x9E3779B9u; h.prog = 0; h.key_off = 0; h.away = 0; h.tunes = 0; h.came_home = false;
}

// call at step 0 of every tune
static void zhTuneStart(ZHarm &h, float change) {
  h.tunes++;
  h.came_home = false;
  if (change <= 0.0f) {                 // locked: one tune, home key
    if (h.key_off != 0) { h.key_off = 0; h.came_home = true; }
    h.away = 0;
    return;
  }
  if (zhRand01(h) < change * 0.7f) h.prog = (int)(zhRand(h) % ZH_PROGS);
  if (h.key_off != 0) {
    h.away++;
    // come home after one or two tunes away (sooner with less change)
    if (h.away >= 2 || zhRand01(h) > change) { h.key_off = 0; h.away = 0; h.came_home = true; }
  } else if (h.tunes >= 2 && zhRand01(h) < change * 0.6f) {
    h.key_off = ZH_MOVES[zhRand(h) % 5];
    h.away = 0;
  }
}

static inline const ZChord &zhChord(const ZHarm &h, int pos, bool major) {
  const int c = (pos >> 2) & 7;
  return ZH_CHORDS[major ? ZH_PROG_MAJ[h.prog][c] : ZH_PROG_MIN[h.prog][c]];
}

static inline int zhMod12(int x) { x %= 12; return x < 0 ? x + 12 : x; }

// chord tone i (0 root, 1 third, 2 fifth) in semitones above the key
static inline int zhChordTone(const ZChord &c, int i) {
  static const int8_t maj[3] = { 0, 4, 7 }, mnr[3] = { 0, 3, 7 };
  return c.root + (c.minor ? mnr[i] : maj[i]);
}

static inline bool zhIsChordTone(const ZChord &c, int semis) {
  const int pc = zhMod12(semis);
  for (int i = 0; i < 3; i++) if (zhMod12(zhChordTone(c, i)) == pc) return true;
  return false;
}

// melody degree -> semitones above the key, following the chord
//   major: the chord's mode (on strong steps, the first of every 4, a note a
//   semitone off a chord tone moves onto it: passing notes only in between);
//   5-note: 1 b3 5 6, notes a semitone off a chord tone always snap onto it
static inline int zhMelSemis(int degree, const ZChord &c, bool major, bool strong) {
  const int n = major ? 7 : 4;
  const int oct = degree >= 0 ? degree / n : -((-degree + n - 1) / n);
  const int idx = degree - oct * n;
  static const int8_t five[4] = { 0, 3, 7, 9 };
  int s = oct * 12 + (major ? ZH_MODES[c.mode][idx] : five[idx]);
  if ((!major || strong) && !zhIsChordTone(c, s)) {
    if (zhIsChordTone(c, s + 1)) s += 1;
    else if (zhIsChordTone(c, s - 1)) s -= 1;
  }
  return s;
}

// nearest chord tone strictly below a melody note (duet second voice)
static inline int zhChordToneBelow(const ZChord &c, int semis) {
  for (int d = 1; d <= 12; d++) if (zhIsChordTone(c, semis - d) && d >= 3) return semis - d;
  return semis - 5;
}

// harmonize a played note (external mode): the first diatonic triad of the
// major key that holds it, in the order I, IV, V, vi, ii; a note outside the
// key gets a major chord on itself (a chromatic-mediant colour)
static inline ZChord zhHarmonize(int rel) {
  static const uint8_t order[5] = { ZC_I, ZC_IV, ZC_V, ZC_vi, ZC_ii };
  for (int i = 0; i < 5; i++) {
    const ZChord &c = ZH_CHORDS[order[i]];
    if (zhIsChordTone(c, rel)) return c;
  }
  ZChord c = { (int8_t)zhMod12(rel), false, ZM_ION };
  return c;
}
