//
//  Himalia Strings -- bowed-string physical model, version 2
//
//  Header-only, fixed memory, no samples, no heap. Plain C++ + <math.h>, so the
//  same code runs on the ATSAMD51 and in the host tests (tests/).
//
//  Per voice: a digital waveguide string with the bow at a real position
//  between bridge and nut (two delay segments), a bow/string friction junction
//  (stick-slip: the string sticks to the bow until the velocity difference
//  gets too big, then slips back -- Helmholtz motion), a lossy bridge
//  reflection and a rigid nut. The force at the bridge drives an instrument
//  body (modal resonances) per instrument family: violin, viola, cello, bass.
//
//  Ensemble: up to six voices from one pitch CV. Each voice has its own
//  intonation (static offset + slow drift), vibrato rate/depth/phase with a
//  delayed onset, bow speed and pressure differences and a small onset delay,
//  so a section sounds like players, not like a stack of oscillators.
//
//  Split in two halves:
//    stringsControl()  in loop(): pitch, instrument, layout, bow -> targets
//    stringsTick()     in the audio interrupt: one output sample
//
#pragma once
#include <math.h>
#include <stdint.h>

// v1.46: the firmware is built with -Os (small); the audio engine is built
// with -O2: ~10 % fewer instructions per sample on the Cortex-M4 (measured
// with tests/m4bench), for ~4 KB more flash
// (v1.53: back to the -Os build: smaller code, fits the 4 KB flash cache better)


#ifndef STR_SR
#define STR_SR 47619.0f
#endif

#define STR_BEAT_TARGET (60.0f / 128.0f)   // preferred beat: the tempo lands nearest 128 BPM
// v1.36 velocity: a wide dynamic range (pp ~ -19 dB against 1.0) and a
// strong accent for hard notes; 1.0 (no CV) is the reference
#define STR_VEL_LEV(x) (0.11f + 0.89f * strClampV(x))
#define STR_VEL_ACC(x) (0.10f + 0.90f * strClampV(x) * strClampV(x) + 0.0001f)
#define STR_HIST 1024          // v1.47: a player's recent sound (21 ms) for the doublers
#define STR_BLK 4            // v1.47: slow per-player maths every 4 steps
// v1.48: 1 - (1 - k)^(STR_BLK * h): a per-sample smoothing coefficient over
// one block of h-sample steps
static inline float strKn(float k, int h) {
  const float a = 1.0f - k, a2 = a * a, a4 = a2 * a2;
  return 1.0f - (h == 2 ? a4 * a4 : a4);
}
#define STR_SLIDE_MAX 12.0f  // v1.35: longest slide on one string (semitones)
#define STR_VEL_WIN 0.025f  // v1.34.1: velocity = peak of the first 25 ms of a note
#define STR_ONSETS 33       // gate starts kept for the rhythm analysis (32 intervals)
#define STR_VOICES     6
#define STR_NECK_LEN   2048          // nut side segment (lowest note ~ 23 Hz)
#define STR_BRIDGE_LEN 512           // bridge side segment (bow position <= 0.3)
#define STR_FAMILIES   4
#define STR_BODY_MODES 6
#ifndef STR_SL_MIN
#define STR_SL_MIN 0.6f
#endif
#define STR_AIR_DEFAULT 0.28f   // listener perspective: restrained upper-air layer
#ifndef STR_OUT_GAIN
#define STR_OUT_GAIN 0.50f      // v1.77: was 0.62 -- full velocity drove the safety net 4-7 dB
#endif
#ifndef STR_COMP_THR
#define STR_COMP_THR 0.45f      // v1.77 bus compressor: 2:1 above 2.25 V (slow, linked L/R)
#endif
#ifndef STR_DYN_COMP
#define STR_DYN_COMP 0.40f      // dynamic curve: above normal the level grows with exponent 0.6
#endif
#ifndef STR_LIM_CEIL
#define STR_LIM_CEIL 0.94f      // v1.77 safety net: max +-4.7 V (was 4.98 V; margin for output-stage tolerance), never clips
#endif
#define STR_LIM_LOOK 64         // look-ahead (samples, 1.3 ms); never clips, only moves the gain
#define STR_SYM_STRINGS 5       // sympathetic resonance: up to 5 open strings (5-string bass)
#define STR_SYM_LEN 1600        // delay per open string (bass B0 ~ 1540 samples)
#ifndef STR_SYM_LEVEL
#define STR_SYM_LEVEL 0.30f
#endif

enum StrFamily     : uint8_t { FAM_VIOLIN = 0, FAM_VIOLA, FAM_CELLO, FAM_BASS };
// base ensembles
enum StrInstrument : uint8_t { INS_SOLO_VIOLIN = 0, INS_SOLO_CELLO, INS_VIOLIN_SECTION,
                               INS_CELLO_SECTION, INS_FULL_STRINGS, INS_LOW_STRINGS,
                               INS_SOLO_VIOLA, INS_VIOLA_SECTION, INS_BASE_COUNT };
enum StrLayout     : uint8_t { LAY_UNISON = 0, LAY_OCTAVES, LAY_FIFTHS, LAY_MAJOR, LAY_MINOR,
                               LAY_DIVISI_MAJOR, LAY_DIVISI_MINOR, LAY_CLUSTER, LAY_COUNT };
// models on the RATCHET knob (v1.49), in style blocks:
//   classical  (all 7)   VL  VC  VL+ VA+ VC+ LOW TUT
//   romantic   (all 7)   VL  VC  VL+ VA+ VC+ LOW TUT
//   film       (4)       VL+ VC+ LOW TUT
//   soul       (3)       VL+ VC+ TUT
//   funk       (3)       VL (stab) VL+ TUT
// The style is how the players interpret the phrase (adaptive playing).
enum StrModel : uint8_t {
  MDL_SOLO_VIOLIN = 0, MDL_SOLO_CELLO, MDL_VIOLIN_SECTION, MDL_VIOLA_SECTION, MDL_CELLO_SECTION, MDL_LOW_STRINGS, MDL_FULL_STRINGS,
  MDL_SOLO_VIOLIN_ROM, MDL_SOLO_CELLO_ROM, MDL_VIOLIN_SECTION_ROM, MDL_VIOLA_SECTION_ROM, MDL_CELLO_SECTION_ROM, MDL_LOW_STRINGS_ROM, MDL_FULL_STRINGS_ROM,
  MDL_VIOLIN_SECTION_FILM, MDL_CELLO_SECTION_FILM, MDL_LOW_STRINGS_FILM, MDL_FULL_STRINGS_FILM,
  MDL_VIOLIN_SECTION_SOUL, MDL_CELLO_SECTION_SOUL, MDL_FULL_STRINGS_SOUL,
  MDL_SOLO_VIOLIN_FUNK, MDL_VIOLIN_SECTION_FUNK, MDL_FULL_STRINGS_FUNK,
  MDL_COUNT
};
enum StrCharacter : uint8_t { CHR_CLASSICAL = 0, CHR_ROMANTIC, CHR_FILM, CHR_SOUL, CHR_FUNK, CHR_COUNT };
// chord voicing per style (section chord layouts and divisi)
enum StrVoicing : uint8_t { VOI_TRAD = 0, VOI_OPEN, VOI_SOUL, VOI_FUNK, VOI_COUNT };
struct StrCharDef {
  float expr;     // phrase shaping depth (energy, attack, vibrato intention)
  float arc;      // depth of the long arc over 8 phrases
  float glide;    // shifts / portamento time (> 1 = slower, more audible)
  float attack;   // attack placement (> 1 = gentler)
  float beat;     // extra weight on heavy beats
  float laid;     // v1.49: laid-back timing (s) -- soul sits behind the beat
  float scoop;    // v1.49: long notes slide in from below (cents)
  float fall;     // v1.49: the end of a phrase falls off (semitones)
  int8_t shortB;  // v1.49: AUTO leans to longer (-1) / shorter (+1) strokes
  uint8_t back;   // v1.49: weight on the backbeat (2 and 4) instead of the 1
  uint8_t voi;    // v1.49: chord voicing
};
static const StrCharDef STR_CHAR[CHR_COUNT] = {
  // expr  arc   glide attack beat  laid     scoop  fall  short back voicing
  { 0.80f, 0.6f, 0.8f, 0.95f, 1.0f, 0.000f,  0.0f, 0.0f,  0,   0, VOI_TRAD },   // classical
  { 1.40f, 1.3f, 1.7f, 1.15f, 0.8f, 0.004f,  0.0f, 0.0f, -1,   0, VOI_TRAD },   // romantic: a little behind, singing
  { 1.20f, 1.8f, 1.1f, 1.05f, 2.0f, 0.000f,  0.0f, 0.0f,  0,   0, VOI_OPEN },   // film: broad, open chords
  { 1.25f, 1.0f, 1.4f, 1.10f, 0.8f, 0.009f, 35.0f, 2.0f, -1,   1, VOI_SOUL },   // soul: laid back, scoops, falls, lush
  { 0.90f, 0.5f, 0.6f, 0.80f, 1.2f, 0.000f,  0.0f, 3.0f,  1,   1, VOI_FUNK },   // funk: tight stabs on 2 and 4, falls (level: +2 dB over classical, by ear for short stabs)
};
#define INS_COUNT MDL_COUNT        // the RATCHET knob selects one of the models

// Articulations (SQUARES MAIN TUNE knob + CV), in playing order (v1.34):
// AUTO first (the gate length decides), then connected -> short -> plucked,
// then the tone colours from soft to harsh
enum StrArtic : uint8_t { ART_PORTAMENTO = 0, ART_LEGATO, ART_DETACHE, ART_MARTELE, ART_STACCATO,
                          ART_SPICCATO, ART_PIZZICATO, ART_FLAGEOLET, ART_TASTO, ART_PONTICELLO,
                          ART_COL_LEGNO, ART_COUNT };
#define ART_AUTO    ART_COUNT       // knob position 1: articulation from the gate length
#define ART_KNOB_STEPS (ART_COUNT + 1)
enum StrExcite : uint8_t { MODE_BOW = 0, MODE_PLUCK, MODE_STRIKE };

struct StrArticDef {
  uint8_t mode;        // bow / pluck (pizzicato) / strike (col legno)
  float beta;          // bow position (bridge = 0)
  float press;         // pressure multiplier
  float speed;         // bow speed multiplier
  float attack;        // articulation attack character (shapes natural attack time)
  float accent;        // extra bow speed at the start of a stroke
  float accentDecay;   // per sample
  float bite;          // extra pressure during the accent
  float stroke;        // max stroke length in seconds (0 = as long as the gate)
  float glide;         // pitch glide per sample while the gate is held
  float ring;          // ring-out time (s, -60 dB) once the bow is off / after a pluck
  int8_t semis;        // pitch offset (flageolet sounds an octave higher)
  bool  alternate;     // bow direction changes every note
  bool  legato;        // no new attack while the gate stays high
};

static const StrArticDef STR_ARTIC[ART_COUNT] = {
  //  mode        beta  press speed attack   accent decay     bite stroke glide    ring(s) st alt  leg
  { MODE_BOW,    0.11f, 1.0f, 1.0f, 0.0010f, 0.0f, 0.9990f,  0.0f, 0.0f,  0.00012f, 0.60f, 0, false, true  },  // portamento
  { MODE_BOW,    0.11f, 1.0f, 1.0f, 0.0015f, 0.0f, 0.9990f,  0.0f, 0.0f,  0.00045f,0.60f, 0, false, true  },  // legato: ~47 ms finger travel
  { MODE_BOW,    0.11f, 1.0f, 1.0f, 0.0030f, 0.35f,0.9993f,  0.3f, 0.0f,  0.0030f, 0.60f, 0, true,  false },  // detache
  { MODE_BOW,    0.10f, 1.1f, 1.0f, 0.0060f, 1.0f, 0.99965f, 1.0f, 0.0f,  0.0030f, 0.70f, 0, true,  false },  // martele / marcato
  { MODE_BOW,    0.11f, 1.0f, 1.0f, 0.0050f, 0.5f, 0.9993f,  0.5f, 0.12f, 0.0030f, 0.40f, 0, true,  false },  // staccato
  { MODE_BOW,    0.13f, 0.6f, 1.2f, 0.0080f, 0.6f, 0.9985f,  0.2f, 0.05f, 0.0030f, 0.30f, 0, true,  false },  // spiccato
  { MODE_PLUCK,  0.11f, 1.0f, 1.0f, 0.0f,    0.0f, 0.9990f,  0.0f, 0.0f,  0.0030f, 1.80f, 0, false, false },  // pizzicato: longer natural ring-out
  { MODE_BOW,    0.08f, 0.35f,0.9f, 0.0010f, 0.0f, 0.9990f,  0.0f, 0.0f,  0.0007f, 1.00f, 12, false, true },  // flageolet (harmonics)
  { MODE_BOW,    0.28f, 0.5f, 0.8f, 0.0008f, 0.0f, 0.9990f,  0.0f, 0.0f,  0.00045f,0.60f, 0, false, true  },  // sul tasto / flautando
  { MODE_BOW,    0.035f,1.1f, 1.0f, 0.0015f, 0.0f, 0.9990f,  0.0f, 0.0f,  0.00045f,0.60f, 0, false, true  },  // sul ponticello
  { MODE_STRIKE, 0.11f, 1.0f, 1.0f, 0.0f,    0.0f, 0.9990f,  0.0f, 0.0f,  0.0030f, 0.30f, 0, false, false },  // col legno battuto (v1.66: the struck string rings a little: 0.12 -> 0.30 s)
};

// ------------------------------------------------------------------ models
struct StrModelDef {
  uint8_t ins;        // base ensemble
  int8_t  artic;      // forced articulation, -1 = SQUARES MAIN TUNE knob
  int8_t  layout;     // forced layout, -1 = SPREAD knob
  int8_t  trem;       // 1 = always tremolo, 0 = never, -1 = BIT switch
  float   vibDepth;   // vibrato depth multiplier
  float   vibRate;    // vibrato rate multiplier
  float   swell;      // seconds for a note to swell to full bow (0 = off)
  float   accent;     // accent multiplier
  float   tight;      // onset spread multiplier (ensemble timing)
  float   ring;       // ring-out multiplier (short = punchy)
  float   gain;       // level (short low notes need more)
  uint8_t chr;        // playing character (adaptive playing)
};
static const StrModelDef STR_MODELS[MDL_COUNT] = {
  //  base               art layout trem vibD   vibR   swell accent tight  ring  gain    character
  { INS_SOLO_VIOLIN,     -1, -1,   -1, 0.85f, 1.00f, 0.0f, 1.00f, 0.80f, 1.0f, 0.850f, CHR_CLASSICAL },  // solo violin, classical
  { INS_SOLO_CELLO,      -1, -1,   -1, 0.85f, 1.00f, 0.0f, 1.00f, 0.80f, 1.0f, 1.013f, CHR_CLASSICAL },  // solo cello, classical
  { INS_VIOLIN_SECTION,  -1, -1,   -1, 0.85f, 1.00f, 0.0f, 1.00f, 0.80f, 1.0f, 0.974f, CHR_CLASSICAL },  // violin section, classical
  { INS_VIOLA_SECTION,   -1, -1,   -1, 0.85f, 1.00f, 0.0f, 1.00f, 0.80f, 1.0f, 1.042f, CHR_CLASSICAL },  // viola section, classical
  { INS_CELLO_SECTION,   -1, -1,   -1, 0.85f, 1.00f, 0.0f, 1.00f, 0.80f, 1.0f, 1.788f, CHR_CLASSICAL },  // cello section, classical
  { INS_LOW_STRINGS,     -1, -1,   -1, 0.85f, 1.00f, 0.0f, 1.00f, 0.80f, 1.0f, 1.542f, CHR_CLASSICAL },  // celli + basses, classical
  { INS_FULL_STRINGS,    -1, -1,   -1, 0.85f, 1.00f, 0.0f, 1.00f, 0.80f, 1.0f, 1.554f, CHR_CLASSICAL },  // full strings, classical
  { INS_SOLO_VIOLIN,     -1, -1,   -1, 1.35f, 0.92f, 0.4f, 0.85f, 1.15f, 1.0f, 0.947f, CHR_ROMANTIC },  // solo violin, romantic
  { INS_SOLO_CELLO,      -1, -1,   -1, 1.35f, 0.92f, 0.4f, 0.85f, 1.15f, 1.0f, 1.258f, CHR_ROMANTIC },  // solo cello, romantic
  { INS_VIOLIN_SECTION,  -1, -1,   -1, 1.35f, 0.92f, 0.4f, 0.85f, 1.15f, 1.0f, 1.052f, CHR_ROMANTIC },  // violin section, romantic
  { INS_VIOLA_SECTION,   -1, -1,   -1, 1.35f, 0.92f, 0.4f, 0.85f, 1.15f, 1.0f, 1.222f, CHR_ROMANTIC },  // viola section, romantic
  { INS_CELLO_SECTION,   -1, -1,   -1, 1.35f, 0.92f, 0.4f, 0.85f, 1.15f, 1.0f, 1.808f, CHR_ROMANTIC },  // cello section, romantic
  { INS_LOW_STRINGS,     -1, -1,   -1, 1.35f, 0.92f, 0.4f, 0.85f, 1.15f, 1.0f, 1.592f, CHR_ROMANTIC },  // celli + basses, romantic
  { INS_FULL_STRINGS,    -1, -1,   -1, 1.35f, 0.92f, 0.4f, 0.85f, 1.15f, 1.0f, 1.503f, CHR_ROMANTIC },  // full strings, romantic
  { INS_VIOLIN_SECTION,  -1, -1,   -1, 1.10f, 1.00f, 0.9f, 1.30f, 1.00f, 1.0f, 1.209f, CHR_FILM },  // violin section, film
  { INS_CELLO_SECTION,   -1, -1,   -1, 1.10f, 1.00f, 0.9f, 1.30f, 1.00f, 1.0f, 2.181f, CHR_FILM },  // cello section, film
  { INS_LOW_STRINGS,     -1, -1,   -1, 1.10f, 1.00f, 0.9f, 1.30f, 1.00f, 1.0f, 2.010f, CHR_FILM },  // celli + basses, film
  { INS_FULL_STRINGS,    -1, -1,   -1, 1.10f, 1.00f, 0.9f, 1.30f, 1.00f, 1.0f, 1.712f, CHR_FILM },  // full strings, film
  { INS_VIOLIN_SECTION,  -1, -1,   -1, 1.25f, 0.95f, 0.3f, 0.90f, 1.05f, 1.0f, 1.098f, CHR_SOUL },  // violin section, soul
  { INS_CELLO_SECTION,   -1, -1,   -1, 1.25f, 0.95f, 0.3f, 0.90f, 1.05f, 1.0f, 1.770f, CHR_SOUL },  // cello section, soul
  { INS_FULL_STRINGS,    -1, -1,   -1, 1.25f, 0.95f, 0.3f, 0.90f, 1.05f, 1.0f, 1.570f, CHR_SOUL },  // full strings, soul
  { INS_SOLO_VIOLIN,     -1, -1,   -1, 0.45f, 1.05f, 0.0f, 1.45f, 0.55f, 1.0f, 1.062f, CHR_FUNK },  // solo violin, funk
  { INS_VIOLIN_SECTION,  -1, -1,   -1, 0.45f, 1.05f, 0.0f, 1.45f, 0.55f, 1.0f, 1.218f, CHR_FUNK },  // violin section, funk
  { INS_FULL_STRINGS,    -1, -1,   -1, 0.45f, 1.05f, 0.0f, 1.45f, 0.55f, 1.0f, 1.943f, CHR_FUNK },  // full strings, funk
};

// noise transient per articulation: bow scratch at the start of a stroke,
// finger snap (pizzicato), wood click (col legno)
static const float STR_ARTIC_SCRATCH[ART_COUNT] = {
  0.35f,   // portamento
  0.35f,   // legato
  0.65f,   // detache
  1.00f,   // martele
  0.80f,   // staccato
  0.90f,   // spiccato
  0.80f,   // pizzicato
  0.30f,   // flageolet
  0.25f,   // sul tasto
  0.75f,   // sul ponticello
  1.20f,   // col legno
};

// lowest open string per family (Hz): notes below are played an octave up
static const float STR_FAMILY_LOW[STR_FAMILIES] = { 196.0f, 130.8f, 65.4f, 41.2f };
// highest notes in normal orchestral playing: violin G7, viola F#6, cello C6, bass G4
static const float STR_FAMILY_HIGH[STR_FAMILIES] = { 3136.0f, 1480.0f, 1046.5f, 392.0f };

// The SAMPLE TUNE knob spans the real range of the instrument (lead player's
// family): fully left = its lowest open string, fully right = its top note;
// the pitch CV adds 1 V/oct on top. Returns the lowest note and the octaves.
static inline void stringsPitchRange(uint8_t fam, float &lowHz, float &octaves) {
  if (fam >= STR_FAMILIES) fam = 0;
  lowHz = STR_FAMILY_LOW[fam];
  octaves = log2f(STR_FAMILY_HIGH[fam] / STR_FAMILY_LOW[fam]);
}

struct StrVoice {
  float neck[STR_NECK_LEN];
  float bridge[STR_BRIDGE_LEN];
  uint32_t nw, bw;                // write positions
  float len, lenTarget;           // loop length in samples (glides to target)
  float lp;                       // bridge loss filter state
  float env;                      // bow speed envelope (0 ... 1)
  float vs, vc;                   // vibrato oscillator (sin / cos)
  float vibK;                     // vibrato rate coefficient (2 pi f / sr)
  float vibAmt;                   // vibrato depth, fades in after the onset
  float vibDepth;                 // this player's depth
  float vibRateMul, vibDepthMul;  // this player's character
  // realistic vibrato: delayed start, slow-to-settle rate, cycle-to-cycle
  // wobble of rate and width, finger changes
  uint32_t vibDelay;              // samples before the vibrato starts
  float    vibGrowK;              // v1.37: vibrato growth speed (follows the note length)
  float vibWarm;                  // rate / width settle after the start (0.75 ... 1)
  float jitR, jitRT, jitD, jitDT; // rate / width wobble (current, target)
  float vibPrevS;                 // previous vibrato sine (cycle start detection)
  float fingerLen;                // stopped string length the finger is on
  float tremPh, tremInc;          // tremolo bow strokes
  float speedScale, pressOffs;    // this player's bow
  float panOff;                   // v1.45: place inside the section (-1 left ... +1 right, scaled)
  // v1.47 doublers: when the CPU cannot compute a player fully, it still
  // plays as a 'doubler': a delayed copy of a real player with its own
  // timing, intonation drift, level and place
  float hist[STR_HIST]; uint16_t hw;   // this player's sound (when real)
  bool  dbl;                           // this player is a doubler now
  uint8_t dblSrc;                      // ... of this real player
  int8_t semisNow;                     // the layout pitch it plays (semitones)
  uint8_t revoice;                     // v1.68: control ticks left of a divisi part change (a finger change, no slide)
  float glHum;                         // v1.68: this player's own shift speed (0.85 ... 1.15)
  uint8_t glMode;                      // v1.78 glide kind: 0 finger change, 1 legato, 2 portamento, 3 stroke
  float glW, glStroke, glCap;          // v1.78 weight (x character), stroke settling time, cap (s)
  bool glSolo, inHand;                 // v1.78: the move stays inside first position (a finger drop, no shift)
  uint16_t jumpWin;                    // v1.78: samples after a new (detached) note in which its pitch jumps in
  float dDel, dDelT, dMod, dblG, hum;  // delay (samples), its target, drift, fade, level
  float dGG;                           // v1.70: the doubler's gain (hum x fade), control rate
  // v1.47 block processing (every STR_BLK samples) and the per-sample ramps
  uint8_t blk; bool bowingB, restingB;
  float outCur, outPrev, o2, o3;  // v1.48: last step outputs (half-rate players are interpolated)
  float outHold;                  // ... the sample sent between two steps
  float bend, bendRate;           // v1.49: scoop into / fall off a note (cents, cents per sample)
  uint8_t seatDel;                // v1.49: distance to the listener (samples): each player's own phase
  float eqPrev;                   // ... high shelf state
  float Lcur, dL, bvCur, dBv, slB, betaB, rollB, liftB;
  float dynC, tiltC, vibC, bvC;   // v1.46: per-sample constants, refreshed when they change
  float slBase;                   // v1.39: friction slope without the accent (control rate)
  float detune;                   // static intonation (ratio)
  float drift, driftTarget;       // slow intonation drift (cents)
  // v1.38 humanize (ensembles): every player has a personality
  float hTime;                    // timing tendency: 0 = right with the leader, 1 = late
  float hRel;                     // release tendency: lets go early / late
  float hLev;                     // own level (a stronger / softer player)
  float hNote, hNoteT;            // this note's level (current, target)
  float hDrift, hDriftT;          // slow level drift: players lean in and back
  float gain;
  uint32_t onset;                 // samples until this player starts / stops
  uint32_t pluckN, pluckLen;      // pizzicato / col legno pulse
  float pluckAmp;
  uint32_t strokeN;               // samples since the stroke started
  float dir;                      // bow direction +1 / -1
  float accent;                   // stroke accent (decays)
  float swell;                    // note swell (0 ... 1)
  float tran;                     // noise transient envelope
  float tranHp;                   // highpass state for the radiated transient
  float tremPrev;                 // previous tremolo stroke sign
  float vel;                      // this note's velocity (from the dynamic gate)
  float prevB;                    // previous bridge output (brightness tilt)
  // bowing like a player: bow speed from the note length (tempo), bow
  // position and pressure follow it, long notes need bow changes
  float bowMul;                   // bow speed for this note (1 = normal)
  float bowGain;                  // level for this bow speed (slow softer, fast louder)
  float slMul;                    // grip for this note's bow speed
  float bowUsed;                  // part of the bow used (1 = at the tip / frog)
  float bowLen;                   // this player's bow (seconds at normal speed)
  float bowLenInv;                // 1 / (bowLen * sample rate)
  uint32_t turn;                  // samples left in a bow change
  float slip;                     // last friction state (0 = stick, 1 = slip)
  // note off: the released note keeps its pitch; the bow stops on the string
  // (short notes) or lifts off (long notes); later the finger lifts
  float lenNext, ringNext, openNext;   // targets for the next note (from control)
  float openLen;                  // open string under this note (finger lifted)
  float slideSemis;               // v1.35: size of the current finger move (semitones)
  float slideOpen;                // v1.35: the string the finger is on (its open length, 0 = lowest)
  float attackK;                  // smooth, instrument-aware bow attack coefficient
  float relRamp;                  // release: the bow starts to slow down gently (0 -> 1)
  float glideK;                   // finger travel speed (computed at control rate)
  // v1.60 finger travel as an S-curve (measured portamenti fit a logistic
  // curve: slow start, fastest in the middle, a clean landing), not an
  // exponential with a long sour tail
  float glideT;                   // duration of a move (samples)
  float slFrom, slTo, slLog, slPos;   // slLog: 1 = an audible move
  float slideAmt;                 // 0..1 while the finger travels (vibrato rests, bow lighter)
  float slDip;                    // how much lighter the bow gets on this move
  float dcLp, dcLp2, dcK;         // v1.65: the string's slow sideways push (below its own pitch), removed
  float pe, peT;                  // phrase bow energy (smoothed, target)
  float vibIntent;                // vibrato intention for this note
  float vibGrow;                  // vibrato grows while the note lasts (0 -> 1)
  float levComp;                  // dynamic curve: level growth above normal is gentler
  float swK;                      // v1.35: this note's swell speed (follows the note length)
  uint16_t velWin;                // v1.34.1: samples left to catch this note's velocity peak
  float at, atSl, atVib, atLev;   // aftertouch (v1.34): CV IN RATE change since the note start
  float relK;                     // smooth release speed of the bow
  uint32_t relN;                  // samples since the release
  bool relStop;                   // bow stops on the string (damped) instead of lifting
  float relHum;                   // v1.60: this release's own small deviation (-1 ... 1)
  bool fingerOff;
  float tBp1, tBp2;               // band-pass state for the radiated scratch
  uint32_t nrng;                  // own noise generator (bow / rosin noise)
  float ringLoss;                 // string loss per round trip once the bow is off
  float hz;                       // this player's note (for the square outputs)
  uint8_t family;
  bool active, gate, pluck;
};

struct StrMode { float a1, a2, g, y1, y2; };

// "air": the top octave a mix engineer would lift with a high shelf. The
// body filters it away, so it is taken from the strings themselves (bow hair,
// rosin, top harmonics): 4th order highpass at 9.5 kHz, added after the body
struct StrAir {
  float b0, b1, b2, a1, a2;
  float z[2][2][2];               // states (lead / divisi, stage 1 / 2)
};

// Sympathetic resonance: the open strings that are not played ring along
// through the bridge when the played note (or one of its overtones) fits
// them. One set for player 1, one for the divisi players (their main family).
struct StrSym {
  float buf[STR_SYM_STRINGS][STR_SYM_LEN];
  float len[STR_SYM_STRINGS];     // loop length (samples)
  uint16_t off[STR_SYM_STRINGS];  // v1.46: read offset and fraction, precomputed from len
  float fr[STR_SYM_STRINGS];
  float g[STR_SYM_STRINGS];       // loop gain (ring time)
  float lp[STR_SYM_STRINGS];      // loop lowpass state (highs die faster)
  float in, out;                  // input coupling, output level for this family
  uint16_t w;
  uint8_t fam;
  uint8_t n;                      // strings this instrument has
  uint32_t idle;                  // samples without input (rung out -> skipped)
  float acc, oPrev, oCur;         // v1.58: half rate (input pair average, output interpolation)
  uint8_t ph;
};

// ------------------------------------------------------------------ HAESE natural default
// Control Interpreter + Adaptive Playing Brain. Kept apart from the string
// physics: it only reads the gate / pitch history and hands per-note intentions
// to the players. Deterministic (no randomness): the same CV / gate phrase
// gives recognisably the same performance; the players' own small differences
// stay where they were.
struct StrBrain {
  // control interpreter: note history
  float    prevSemis;             // pitch of the previous note (semitones from A440)
  float    ioiAvg;                // typical time between notes (s)
  uint32_t onNow, offNow;         // sample time of the last gate start / end
  bool     haveOff;
  // phrase analysis
  uint8_t  idx;                   // note number in the phrase (0 = first)
  float    peak;                  // highest note so far in the phrase
  // intentions for the next note (read by the players at their stroke start)
  float    energy;                // bow energy (1 = neutral)
  float    attackMul;             // attack time (1 = neutral, > 1 = more gentle)
  float    vibIntent;             // vibrato intention (1 = neutral)
  bool     phraseStart;           // new phrase: down-bow, gentle placement
  bool     connected;             // tied to the previous note (no new bow)
  // v1.34: gate length, look-ahead, long-term arc, bow planning
  uint8_t  nHist;                 // notes with a known gate length (0 = none yet)
  float    dutyAvg;               // typical gate length / note interval
  float    predIoi, predGate;     // expected length of this note and of its gate (s)
  uint8_t  lenClass;              // 0 long (tied), 1 normal, 2 short, 3 fast/very short, 4 accented
  float    gapAvg;                // v1.37: usual silence between notes (s)
  uint8_t  gapN;
  bool     phraseEnd;             // v1.37: a rest follows this note (pattern look-ahead)
  uint8_t  phraseN;               // phrase number in the long arc (8 phrases)
  bool     downBow;               // this note falls on a heavy beat: down-bow
  uint8_t  density;               // v1.50: how many parts the section splits into (1 = unison ... 6)
  float    velAvg;                // v1.36: typical velocity in this music
  float    accent;                // v1.36: accent intention for this note (1 = neutral)
  uint8_t  velN;                  // v1.36: notes in velAvg
};

// v1.40 audio-rate modulation. An input is read every sample; its fast part
// (above ~30 Hz) modulates, but only while there really is an audio-rate
// signal (zero crossings in a 50 ms window), so sequencer steps and slow
// CV never leak into it -- they keep going through the normal control path
#define STR_FM_WIN 2381        // 50 ms
struct StrFm {
  float lp;                    // slow part (~30 Hz)
  float g;                     // modulation depth fade (0 ... 1)
  float hys;                   // zero-crossing hysteresis (input units)
  uint16_t n, cross, quiet;    // window counter, crossings, quiet windows
  bool  pos, on;
};
static inline float strFmRun(StrFm &f, float x) {
  f.lp += (x - f.lp) * 0.004f;                          // ~30 Hz
  const float h = x - f.lp;
  if (f.pos ? h < -f.hys : h > f.hys) { f.pos = !f.pos; f.cross++; }
  if (++f.n >= STR_FM_WIN) {
    if (f.cross >= 4) { f.on = true; f.quiet = 0; }      // >= 40 Hz for a whole window
    else if (f.cross < 2 && ++f.quiet >= 2) f.on = false;
    f.n = 0; f.cross = 0;
  }
  f.g += ((f.on ? 1.0f : 0.0f) - f.g) * 0.002f;          // ~10 ms fade in / out
  if (!f.on && f.g < 1e-4f) { f.g = 0.0f; return 0.0f; }  // off: no cost downstream
  return h * f.g;
}

struct StringsEngine {
  StrVoice v[STR_VOICES];
  // v1.69: desk partners. In an ensemble every family's players get a second
  // desk: two delayed copies of the whole family (own seat delays 4-14 ms,
  // own slow intonation drift, own level, the other side of the stage), so
  // 6 players sound like ~12 and every divisi part is played by more players.
  // Per family, not per player: one write and two reads (CPU)
  float fh[STR_FAMILIES][STR_HIST]; uint16_t fhw;
  float deskDel[STR_FAMILIES][2], deskDelT[STR_FAMILIES][2], deskMod[STR_FAMILIES][2], deskG[STR_FAMILIES][2];
  float deskGain;                 // 0 with a soloist, fades in with an ensemble
  uint32_t deskRng;               // its own random numbers (the players' stay as they were)
  StrMode body[STR_FAMILIES][STR_BODY_MODES];      // divisi players (2 ... 6)
  StrMode bodyLead[STR_FAMILIES][STR_BODY_MODES];  // player 1 (same resonances, own state)
  float famLpLead[STR_FAMILIES];
  float outDivisi;                // last sample of the RIGHT output (v1.45 stereo; DIVISI OUT jack)
  // v1.45 stereo seating: pan per family bus and player 1, width from the
  // players' places inside their section (side signal per family)
  float famPan[STR_FAMILIES], leadPan;
  float sideLp[STR_FAMILIES];
  float pkX1[STR_FAMILIES], pkX2[STR_FAMILIES], pkY1[STR_FAMILIES], pkY2[STR_FAMILIES];   // v1.48 presence peak
  float dc2x, dc2y;
  float bodyDirect[STR_FAMILIES];
  StrAir airF;
  StrSym sym[2];                  // sympathetic strings: player 1, divisi
  StrBrain brain;                 // HAESE: interpretation of the gate / pitch phrase
  // knobs a model does not need get a model-specific job (v1.33)
  float knobSpread;               // SPREAD knob + CV, 0 ... 1
  float expr;                     // expression depth: 0 neutral, 1 natural, 2 very expressive
  float glideMul;                 // playing character: shift / portamento time
  struct Lim { float d[STR_LIM_LOOK]; float pk, g; uint8_t w, hold; } lim[2];   // safety net
  float cEnv, cG;                 // v1.77 bus compressor (envelope, gain)
  float tuneRatio;                // how far the pitch CV sits from A = 440 (the open strings follow)
  // control (written from loop)
  float rootHz;
  float speed;                    // bow speed 0 ... 1
  float pressure;                 // bow pressure 0 ... 1
  float beta;                     // bow position: 0.04 ponticello ... 0.3 tasto
  float speedCV;                  // expression CV multiplier (1 = none)
  float bowBase;                  // bow speed from the knob (log scale)
  float swellK;                   // note swell speed (from the model)
  bool  pizz, vibrato, tremolo;   // pizz: kept for compatibility (= ART_PIZZICATO)
  bool  mute;                     // con sordino
  uint8_t artic;
  uint8_t maxVoices;              // CPU guard: the firmware lowers this when the audio interrupt gets too slow
  uint8_t realNow;                // v1.47: players computed fully now (fewer at once, more only at a new note)
  StrModelDef model;              // current model (copied by stringsControl)
  uint8_t articEff;               // articulation in use (model or knob)
  uint8_t instrument, layout;
  // divisi from the generative register
  uint8_t divisiMask;
  int8_t  divisiTone[STR_VOICES];
  // internal
  bool  gatePrev;
  float slope;                    // friction curve slope from the pressure
  float loss;                     // bridge reflection gain per round trip
  float bridgeK;                  // bridge lowpass coefficient
  float lenComp;                  // loop delay compensation (samples)
  float famLp[STR_FAMILIES];       // output lowpass per family (top end roll-off)
  float famLpK[STR_FAMILIES];
  float famLpKh[STR_FAMILIES];     // v1.67: the same at half rate
  float hpAh[STR_FAMILIES];       // v1.67: radiation highpass at half rate
  float fAcc[STR_FAMILIES], sAcc[STR_FAMILIES], dLp, dLc, dRp, dRc;   // v1.67: half-rate family chain
  uint8_t fph;
  float bowNoise;                 // rosin noise amount
  float transient;                // noise transient amount (1 = normal)
  float air;                      // "air" band amount (top octave lift)
  float velocity;                 // dynamic gate level (1 = normal), sampled per note
  float noteDur;                  // expected note length (s): time between the last gates
  float arcMul, attackChr, beatW;
  bool  backbeat;                 // v1.49: soul / funk weight on 2 and 4
  float laid, scoop, fall;        // v1.49: laid-back time (s), scoop (cents), phrase-end fall (semitones)  // v1.35: playing character (long arc, attack, heavy-beat weight)
  StrFm fmP, fmB;                 // v1.40: pitch FM (1V/OCT, volts), bow FM (VELOCITY, 0 ... 1)
  float fmRatio, fmInv;           // v1.40: this sample's frequency ratio (pitch FM); v1.67 its inverse
  float fmBow;                    // v1.40: this sample's bow-speed factor (bow FM)
  float fmPress;                  // v1.40: this sample's bow-force factor (bow FM)
  float fmPos;                    // v1.40: this sample's bow-position factor (bow FM)
  // v1.42 triggers: a pulse shorter than 8 ms is a strike without length;
  // the note is held for ~80 % of the expected note length
  uint32_t rawOn, trigHold;       // raw gate start, hold until (0 = no hold)
  bool     rawPrev, trigGap;      // raw gate last sample, one-sample gap to retrigger
  // v1.43 soft model change: the output fades out (~5 ms), the new model is
  // switched in, then it fades back in (~10 ms)
  uint8_t curModel;               // the model in use
  float   xf, xfTarget;           // output fade
  // v1.43 trigger out (DIV TRIG jack): set by the engine, cleared by the firmware
  uint8_t trigOut;                // 1 = heavy beat (short pulse), 2 = phrase end (long pulse)
  float halfCorr;                 // v1.48: half-rate loop delay correction (steps)
  float noteAhead;                // v1.34: this note's expected length (rhythm pattern look-ahead)
  bool  articLocked;              // v1.34: ARTIC CV patched -> no gate-length articulation
  // tempo from the gates: vibrato and tremolo lock to it
  uint32_t sinceGate;             // samples since the last gate start
  uint32_t clockPeriod;           // samples per beat (0 = no clock)
  // rhythm analysis: the last gate starts (time, velocity) -> pulse, pattern, beat
  uint32_t now;                   // sample counter
  uint32_t onT[STR_ONSETS];       // gate start times (ring)
  float    onV[STR_ONSETS];       // gate start velocities (accents)
  uint8_t  onW;                   // next write position
  uint8_t  onN;                   // valid onsets (0 ... STR_ONSETS)
  uint16_t onCount;               // counts every onset (the analysis runs on news)
  uint16_t onSeen;
  uint32_t pulse;                 // smallest grid in the rhythm (samples)
  uint8_t  patLen;                // pattern length in notes (0 = none found)
  uint8_t  patLast;               // v1.63: the last pattern length found (kept while it is lost)
  uint8_t  patPulses;             // pattern length in pulses (one bar of the ostinato)
  uint32_t beatCand;              // a new beat waits for a second opinion
  uint32_t onG[STR_ONSETS];       // v1.34: gate length per onset (samples)
  uint32_t beatAnchor;            // v1.34: time of a heavy beat (bar start / accent)
  uint8_t  barPulses;             // v1.34: heavy-beat spacing in pulses (0 = unknown)
  float vibHz, tremHz;            // current vibrato rate, tremolo cycle rate
  float dcx, dcy, level;
  float speedLev;                 // v1.72: level evening for the bow speed
  bool  atOn;                     // v1.74: the VELOCITY CV moves (envelope / LFO): aftertouch on
  float hpA[STR_FAMILIES];        // v1.59: radiation highpass per family (no attack plop)
  float hpS[STR_FAMILIES + 1][4]; // its states (x1, y1, x2, y2); [STR_FAMILIES] = the soloist
  uint8_t famUsed;                // bodies with players
  uint32_t rng;
};

// ------------------------------------------------------------------ helpers
static inline float strClampV(float x) { return x < 0.0f ? 0.0f : (x > 1.3f ? 1.3f : x); }
static inline float strRand(StringsEngine &s) {            // -1 ... 1
  s.rng ^= s.rng << 13; s.rng ^= s.rng >> 17; s.rng ^= s.rng << 5;
  return (float)(int32_t)s.rng * (1.0f / 2147483648.0f);
}
static inline float strNoise(uint32_t &state) {
  // Xorshift32: avoids the short-pattern spectral artefacts of the old LCG.
  state ^= state << 13; state ^= state >> 17; state ^= state << 5;
  return (float)(int32_t)state * (1.0f / 2147483648.0f);
}
static inline float strClamp(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

static inline void strMode(StrMode &m, float hz, float q, float gain, float fs = STR_SR) {
  if (hz < 20.0f || hz > 0.42f * fs) { m.a1 = m.a2 = m.g = 0; return; }
  const float w = 6.2831853f * hz / fs;
  const float r = expf(-3.14159265f * hz / (q * fs));       // bandwidth = hz / q
  m.a1 = 2.0f * r * cosf(w);
  m.a2 = r * r;
  m.g  = gain * (1.0f - r) * 2.0f * sinf(w);                 // peak gain ~ gain
}

// Body resonances per family (main air / wood modes, bridge hill).
// frequency (Hz), Q, gain
static const float STR_BODY[STR_FAMILIES][STR_BODY_MODES][3] = {
  //  A0 (air)          B1- (wood)          B1+ (wood)          mid               bridge hill        upper
  { { 275, 12, 0.78f }, { 470, 18, 1.02f }, { 550, 18, 0.96f }, { 1000, 6, 0.48f }, { 2500, 2.5f, 0.78f }, { 3300, 5, 0.32f } },  // violin
  { { 230, 11, 0.78f }, { 350, 17, 1.02f }, { 430, 17, 0.96f }, {  850, 6, 0.48f }, { 2000, 2.5f, 0.74f }, { 2700, 5, 0.30f } }, // viola
  { { 100, 8, 0.72f }, { 145, 14, 0.94f }, { 205, 14, 0.90f }, {  400, 6, 0.46f }, { 1300, 2.5f, 0.58f }, { 2000, 5, 0.25f } },  // cello
  { {  58, 7, 0.58f }, {  95, 11, 0.78f }, { 125, 11, 0.70f }, {  250, 5, 0.42f }, {  800, 2.5f, 0.42f }, { 1300, 5, 0.18f } },  // bass
};
static const float STR_BODY_DIRECT[STR_FAMILIES] = { 0.35f, 0.4f, 0.45f, 0.5f };
// open strings per family (Hz): violin G D A E, viola C G D A, cello C G D A,
// bass E A D G; how long they ring on their own (s) and how strongly the
// bridge couples them (lower instruments ring longer and more)
static const float STR_OPEN[STR_FAMILIES][STR_SYM_STRINGS] = {
  { 196.0f, 293.66f, 440.0f, 659.26f, 0 }, { 130.81f, 196.0f, 293.66f, 440.0f, 0 },
  { 65.41f, 98.0f, 146.83f, 220.0f, 0 },   { 30.87f, 41.2f, 55.0f, 73.42f, 98.0f } };
static const uint8_t STR_SYM_COUNT[STR_FAMILIES] = { 4, 4, 4, 5 };   // orchestral bass: 5 strings (low B)
static const float STR_SYM_RING[STR_FAMILIES]  = { 1.8f, 2.2f, 3.0f, 3.5f };
static const float STR_SYM_GAIN[STR_FAMILIES]  = { 1.0f, 1.1f, 1.3f, 1.4f };
// top end per family: the bodies radiate little above these (Hz)
static const float STR_FAMILY_TOP[STR_FAMILIES] = { 5500.0f, 4500.0f, 3500.0f, 2000.0f };
// vibrato per family: rate (Hz) and depth (relative pitch, 0.010 ~ +-17 cents)
// v1.61, checked against measurements: string vibrato 5.5-8 Hz, typically
// 6-7 Hz (violin soloists: mean 6.63 Hz, width 63 cents: Geringer et al.);
// string extent 20-35 cents (Seashore); lower instruments a little slower.
// Measured in the engine, v1.60: classical violin 5.4 Hz / 25 cents, cello
// 4.6-4.9 Hz -- too slow and on the narrow side. Now ~6.3 / ~33 cents
// (romantic ~5.7 Hz / ~65 cents), cello ~5.6 Hz.
static const float STR_VIB_RATE[STR_FAMILIES]  = { 6.6f, 6.3f, 6.0f, 5.6f };
static const float STR_VIB_DEPTH[STR_FAMILIES] = { 0.013f, 0.0135f, 0.0125f, 0.011f };

// ------------------------------------------------------------------ layouts
// semitones per voice. Sections use one family; full strings uses
// violin I, violin II, viola, cello, cello, bass.
static const int8_t STR_SECTION_LAYOUT[LAY_COUNT][STR_VOICES] = {
  { 0, 0, 0, 0, 0, 0 },          // unison
  { 0, 0, 12, 12, 0, -12 },      // octaves
  { 0, 0, 7, 7, 12, -5 },        // fifths
  { 0, 4, 7, 12, 16, 19 },       // major
  { 0, 3, 7, 12, 15, 19 },       // minor
  { 0, 0, 0, 0, 0, 0 },          // divisi (tones come from the register)
  { 0, 0, 0, 0, 0, 0 },
  { 0, 1, 2, -1, 3, -2 },        // cluster (semitones)
};
static const int8_t STR_FULL_LAYOUT[LAY_COUNT][STR_VOICES] = {
  { 0, 0, 0, -12, -12, -24 },    // unison: everybody on the note, in their register
  { 12, 0, 0, -12, -12, -24 },   // octaves
  { 7, 0, -5, -12, -17, -24 },   // fifths
  { 16, 7, 4, -12, -5, -24 },    // major
  { 15, 7, 3, -12, -5, -24 },    // minor
  { 0, 0, 0, -12, -12, -24 },    // divisi: register adds chord tones on top
  { 0, 0, 0, -12, -12, -24 },
  { 1, 0, -1, -12, -11, -24 },   // cluster
};
static const uint8_t STR_FULL_FAMILY[STR_VOICES] = { FAM_VIOLIN, FAM_VIOLIN, FAM_VIOLA, FAM_CELLO, FAM_CELLO, FAM_BASS };
// low strings: violas, cellos and basses in octaves
static const int8_t STR_LOW_LAYOUT[LAY_COUNT][STR_VOICES] = {
  { 0, 0, -12, -12, -24, -24 },  // unison
  { 0, 12, -12, 0, -24, -12 },   // octaves
  { 7, 0, -5, -12, -17, -24 },   // fifths
  { 4, 7, -12, -5, -24, -12 },   // major
  { 3, 7, -12, -5, -24, -12 },   // minor
  { 0, 0, -12, -12, -24, -24 },  // divisi
  { 0, 0, -12, -12, -24, -24 },
  { 0, 1, -12, -11, -24, -23 },  // cluster
};
static const uint8_t STR_LOW_FAMILY[STR_VOICES] = { FAM_VIOLA, FAM_VIOLA, FAM_CELLO, FAM_CELLO, FAM_BASS, FAM_BASS };

static const int8_t STR_DIVISI_MAJOR[8] = { 0, 4, 7, 12, 16, 19, -5, 24 };
static const int8_t STR_DIVISI_MINOR[8] = { 0, 3, 7, 12, 15, 19, -5, 24 };
// v1.49 chord voicings per style: the section's major / minor chord layouts
// and the divisi tone pools (traditional, open = film, soul = maj9 / m9
// close and warm, funk = dominant / minor 7 close stabs)
static const int8_t STR_VOI_MAJ[VOI_COUNT][STR_VOICES] = {
  { 0, 4, 7, 12, 16, 19 }, { -12, 0, 7, 12, 16, 19 }, { 0, 4, 7, 11, 14, 16 }, { 0, 4, 7, 10, 12, 14 } };
static const int8_t STR_VOI_MIN[VOI_COUNT][STR_VOICES] = {
  { 0, 3, 7, 12, 15, 19 }, { -12, 0, 7, 12, 15, 19 }, { 0, 3, 7, 10, 14, 15 }, { 0, 3, 7, 10, 12, 15 } };
static const int8_t STR_POOL_MAJ[VOI_COUNT][8] = {
  { 0, 4, 7, 12, 16, 19, -5, 24 }, { 0, 7, 12, 16, 19, 24, -12, -5 }, { 0, 4, 7, 9, 11, 14, 12, 16 }, { 0, 4, 7, 10, 14, 12, 16, -2 } };
static const int8_t STR_POOL_MIN[VOI_COUNT][8] = {
  { 0, 3, 7, 12, 15, 19, -5, 24 }, { 0, 7, 12, 15, 19, 24, -12, -5 }, { 0, 3, 7, 10, 14, 12, 15, 5 }, { 0, 3, 7, 10, 14, 12, 15, 5 } };

// ------------------------------------------------------------------ init
// v1.46: the parts of a player's per-sample maths that only change at note
// starts or at control rate, computed once there (same result, less work)
static inline void strVoiceConst(const StringsEngine &s, StrVoice &v) {
  const StrArticDef &A = STR_ARTIC[s.articEff < ART_COUNT ? s.articEff : (uint8_t)ART_LEGATO];
  v.dynC  = v.gain * v.bowGain * STR_VEL_LEV(v.vel) * v.levComp * v.atLev * s.speedLev;
  v.tiltC = 0.65f * (v.vel - 0.7f) + 0.25f * (v.bowMul - 1.0f);
  v.vibC  = v.vibDepth * (0.6f + 0.4f * s.speed) * (0.55f + 0.45f * strClamp(v.vel, 0.0f, 1.25f))   // v1.73: with the bow speed again (more bow, more vibrato)
          * (0.85f + 0.15f * s.pressure) * v.vibIntent * v.atVib;
  v.bvC   = s.bowBase * s.speedCV * A.speed * v.speedScale * v.bowMul;
}

// v1.40: feed this sample's audio-rate inputs (call before stringsTick).
// pitchV: 1V/OCT jack in volts; bowN: VELOCITY jack, 0 ... 1 of its range
static inline void stringsFmInput(StringsEngine &s, float pitchV, float bowN) {
  const float hp = strClamp(strFmRun(s.fmP, pitchV), -3.0f, 3.0f);   // 1 V = an octave, +-3 octaves
  s.fmRatio = hp == 0.0f ? 1.0f : exp2f(hp);
  s.fmInv = hp == 0.0f ? 1.0f : 1.0f / s.fmRatio;          // v1.67: one division per sample, not one per player
  const float hb = strFmRun(s.fmB, bowN);
  // the bow is pushed and pressed at audio rate: speed through zero (the
  // bow reverses) and force (the grip breaks up): growl, creak, sidebands
  s.fmBow = strClamp(1.0f + 1.2f * hb, -0.5f, 2.5f);
  s.fmPress = strClamp(1.0f - 1.5f * hb, 0.3f, 3.0f);
  s.fmPos = strClamp(1.0f + 1.0f * hb, 0.4f, 2.0f);          // the contact point moves: the spectrum sweeps
}

// v1.38: the section as a whole keeps its level: the players' own levels,
// note levels and drifts are spread around 1 (geometric mean = 1)
static inline void strHumanizeMean(StringsEngine &s, int which) {
  if (which != 0) {                                          // v1.47: cheap (runs in the audio interrupt): arithmetic mean
    float sum = 0.0f;
    for (int i = 0; i < STR_VOICES; i++) sum += which == 1 ? s.v[i].hNoteT : s.v[i].hDriftT;
    const float k = (float)STR_VOICES / sum;
    for (int i = 0; i < STR_VOICES; i++) { if (which == 1) s.v[i].hNoteT *= k; else s.v[i].hDriftT *= k; }
    return;
  }
  float lg = 0.0f;
  for (int i = 0; i < STR_VOICES; i++) {
    const StrVoice &v = s.v[i];
    lg += log2f(which == 0 ? v.hLev : (which == 1 ? v.hNoteT : v.hDriftT));
  }
  const float k = exp2f(-lg / STR_VOICES);
  for (int i = 0; i < STR_VOICES; i++) {
    StrVoice &v = s.v[i];
    if (which == 0) v.hLev *= k; else if (which == 1) v.hNoteT *= k; else v.hDriftT *= k;
  }
}

// v1.38: give the players their personalities (deterministic from power-up)
static inline void strHumanizeInit(StringsEngine &s) {
  for (int i = 0; i < STR_VOICES; i++) {
    StrVoice &v = s.v[i];
    v.hTime = i == 0 ? 0.0f : 0.25f + 0.75f * (0.5f + 0.5f * strRand(s));   // player 1 leads
    v.hRel  = 0.5f + 0.5f * strRand(s);
    v.hLev  = exp2f(0.25f * strRand(s));                     // +-1.5 dB
    static const float SEAT[STR_VOICES] = { 0.0f, 18.0f, 36.0f, 55.0f, 75.0f, 95.0f };   // desks, back to front (samples)
    v.seatDel = (uint8_t)(SEAT[i] * (0.7f + 0.6f * (0.5f + 0.5f * strRand(s))));   // v1.49: each player's phase
  }
  strHumanizeMean(s, 0);
}

static inline void stringsInit(StringsEngine &s) {
  s.rng = 0x2545F491u;
  for (int f = 0; f < STR_FAMILIES; f++) {
    for (int m = 0; m < STR_BODY_MODES; m++) {
      // v1.67: the section bodies run at half rate (CPU), the soloist's at full rate
      strMode(s.body[f][m], STR_BODY[f][m][0], STR_BODY[f][m][1], STR_BODY[f][m][2], 0.5f * STR_SR);
      s.body[f][m].y1 = s.body[f][m].y2 = 0;
      strMode(s.bodyLead[f][m], STR_BODY[f][m][0], STR_BODY[f][m][1], STR_BODY[f][m][2]);
      s.bodyLead[f][m].y1 = s.bodyLead[f][m].y2 = 0;
    }
    s.bodyDirect[f] = STR_BODY_DIRECT[f];
  }
  for (int i = 0; i < STR_VOICES; i++) {
    StrVoice &v = s.v[i];
    for (int k = 0; k < STR_NECK_LEN; k++) v.neck[k] = 0;
    for (int k = 0; k < STR_BRIDGE_LEN; k++) v.bridge[k] = 0;
    v.nw = v.bw = 0;
    v.len = v.lenTarget = STR_SR / 220.0f;
    v.lp = v.env = 0;
    {                                                         // vibrato starts at a random phase
      const float ph = 3.14159265f * strRand(s);
      v.vs = sinf(ph); v.vc = cosf(ph);
    }
    // every player gets their own vibrato rate, depth, bow and intonation
    v.vibRateMul = 0.9f + 0.2f * (0.5f + 0.5f * strRand(s));           // own rate, +-10%
    v.vibK = 6.2831853f * 5.5f * v.vibRateMul / STR_SR;
    v.vibAmt = 0;
    v.vibDepthMul = 0.75f + 0.5f * (0.5f + 0.5f * strRand(s));          // own depth
    v.vibDepth = 0.010f * v.vibDepthMul;
    v.tremPh = 0.5f * (0.5f + 0.5f * strRand(s));
    v.tremInc = (12.0f + 2.0f * strRand(s)) / STR_SR;
    v.speedScale = 1.0f + 0.10f * strRand(s);
    v.pressOffs = 0.06f * strRand(s);
    v.detune = exp2f((6.0f * strRand(s)) / 1200.0f);                    // +-6 cents
    v.drift = v.driftTarget = 0;
    v.hTime = v.hRel = 0.5f; v.hLev = v.hNote = v.hNoteT = v.hDrift = v.hDriftT = 1.0f;
    v.gain = 1.0f;
    v.onset = 0; v.pluckN = v.pluckLen = 0; v.pluckAmp = 0.5f;
    v.strokeN = 0; v.dir = 1.0f; v.accent = 0.0f; v.swell = 1.0f;
    v.tran = 0.0f; v.tranHp = 0.0f; v.tremPrev = 1.0f; v.vel = 1.0f; v.prevB = 0.0f;
    v.vibDelay = 0; v.vibWarm = 1.0f; v.jitR = v.jitRT = v.jitD = v.jitDT = 1.0f;
    v.vibPrevS = 0.0f; v.fingerLen = v.len;
    v.bowMul = 1.0f; v.bowGain = 1.0f; v.slMul = 1.0f; v.bowUsed = 0.0f; v.bowLen = 3.0f * (0.85f + 0.3f * (0.5f + 0.5f * strRand(s)));
    v.bowLenInv = 1.0f / (v.bowLen * STR_SR);
    v.turn = 0; v.slip = 0.0f; v.tBp1 = v.tBp2 = 0.0f;
    v.lenNext = v.len; v.ringNext = 0.99f; v.openNext = v.openLen = v.slideOpen = 0.0f; v.slideSemis = 0.0f;
    v.attackK = 1.0f / (0.075f * STR_SR);
    v.relRamp = 1.0f; v.glideK = 0.0005f; v.glideT = 0.01f * STR_SR; v.slFrom = v.slTo = v.len; v.slLog = 0.0f; v.slPos = 1e9f; v.slideAmt = 0.0f; v.slDip = 0.0f; v.dcLp = v.dcLp2 = 0.0f; v.dcK = 0.002f; v.pe = v.peT = 1.0f; v.vibIntent = 1.0f; v.vibGrow = 1.0f; v.vibGrowK = 1.0f / (1.4f * STR_SR); v.levComp = 1.0f; v.swK = 1.0f; v.velWin = 0; v.at = 0.0f; v.atSl = 1.0f; v.atVib = 1.0f; v.atLev = 1.0f; v.slBase = 1.0f; v.panOff = 0.0f; v.dynC = v.tiltC = v.vibC = v.bvC = 0.0f;
    for (int k = 0; k < STR_HIST; k++) v.hist[k] = 0.0f;
    v.glMode = 3; v.glSolo = true; v.inHand = false; v.jumpWin = 0; v.glW = 1.0f; v.glStroke = 0.01f; v.glCap = 1.0f;
    v.revoice = 0; v.glHum = 0.85f + 0.3f * (0.5f + 0.5f * strRand(s));
    v.hw = 0; v.dbl = false; v.dblSrc = 0; v.semisNow = 0; v.dDel = v.dDelT = 400.0f; v.dMod = 0.0f; v.dblG = 0.0f; v.hum = 1.0f; v.dGG = 0.0f;
    v.outCur = v.outPrev = v.o2 = v.o3 = v.outHold = v.eqPrev = 0.0f; v.bend = v.bendRate = 0.0f; v.seatDel = 0;
    v.blk = 0; v.bowingB = v.restingB = false; v.Lcur = v.len; v.dL = 0.0f; v.bvCur = v.dBv = 0.0f; v.slB = 1.0f; v.betaB = 0.1f; v.rollB = 0.0f; v.liftB = 1.0f;
    v.relK = 1.0f / (0.18f * STR_SR); v.relN = 0; v.relStop = false; v.fingerOff = false; v.relHum = 0.0f;
    v.nrng = 0x9E3779B9u * (uint32_t)(i + 1);
    v.ringLoss = 0.99f;
    v.hz = 220.0f;
    v.family = FAM_VIOLIN;
    v.active = (i == 0); v.gate = false; v.pluck = false;
  }
  s.rootHz = 220.0f; s.speed = 0.5f; s.pressure = 0.5f; s.beta = 0.12f; s.speedCV = 1.0f; s.bowBase = 0.113f; s.speedLev = 1.0f; s.atOn = true; s.swellK = 1.0f;
  s.pizz = false; s.vibrato = true; s.tremolo = false; s.mute = false; s.artic = ART_LEGATO;
  for (int f = 0; f < STR_FAMILIES; f++) { s.famLp[f] = 0; s.famLpLead[f] = 0; s.famLpK[f] = 0.5f; s.famLpKh[f] = 0.75f; s.fAcc[f] = s.sAcc[f] = 0.0f; }
  s.dLp = s.dLc = s.dRp = s.dRc = 0.0f; s.fph = 0;
  s.outDivisi = 0; s.dc2x = s.dc2y = 0;
  for (int f = 0; f < STR_FAMILIES; f++) { s.famPan[f] = 0.0f; s.sideLp[f] = 0.0f; s.pkX1[f] = s.pkX2[f] = s.pkY1[f] = s.pkY2[f] = 0.0f; }
  s.leadPan = 0.0f;
  for (int k = 0; k < 2; k++) { for (int n = 0; n < STR_LIM_LOOK; n++) s.lim[k].d[n] = 0.0f; s.lim[k].pk = 0.0f; s.lim[k].g = 1.0f; s.lim[k].w = 0; s.lim[k].hold = 0; }
  s.cEnv = 0.0f; s.cG = 1.0f;
  {
    StrBrain &b = s.brain;
    b.prevSemis = 0.0f; b.ioiAvg = 0.6f; b.onNow = b.offNow = 0; b.haveOff = false;
    b.idx = 0; b.peak = -99.0f;
    b.energy = 1.0f; b.accent = 1.0f; b.velAvg = 1.0f; b.velN = 0; b.density = 6; b.gapAvg = 0.0f; b.gapN = 0; b.phraseEnd = false; b.attackMul = 1.0f; b.vibIntent = 1.0f; b.phraseStart = true; b.connected = false;
  }
  s.bowNoise = 0.0f;
  s.transient = 1.0f;
  s.air = STR_AIR_DEFAULT;
  s.velocity = 1.0f;
  s.noteDur = 0.6f;                 // free playing: a normal bow
  s.sinceGate = (uint32_t)(5.0f * STR_SR); s.clockPeriod = 0;   // the first gate counts too
  s.now = 0; s.onW = 0; s.onN = 0; s.onCount = 0; s.onSeen = 0;
  s.fmP.lp = s.fmB.lp = 0.0f; s.fmP.g = s.fmB.g = 0.0f; s.fmP.hys = 0.15f; s.fmB.hys = 0.04f;   // v1.56: well above the ADC noise (0.02 V was ~4 counts: noise switched pitch FM on -> grain)
  s.fmP.n = s.fmB.n = s.fmP.cross = s.fmB.cross = s.fmP.quiet = s.fmB.quiet = 0;
  s.fmP.pos = s.fmB.pos = s.fmP.on = s.fmB.on = false; s.fmRatio = 1.0f; s.fmInv = 1.0f; s.fmBow = 1.0f; s.fmPress = 1.0f; s.fmPos = 1.0f;
  s.curModel = 0; s.xf = s.xfTarget = 1.0f; s.trigOut = 0;
  s.rawOn = 0; s.trigHold = 0; s.rawPrev = false; s.trigGap = false;
  s.noteAhead = 0.6f; s.articLocked = false; s.halfCorr = 0.0f; s.arcMul = s.attackChr = s.beatW = 1.0f; s.backbeat = false; s.laid = s.scoop = s.fall = 0.0f; s.beatAnchor = 0; s.barPulses = 0;
  for (int i = 0; i < STR_ONSETS; i++) s.onG[i] = 0;
  s.pulse = 0; s.patLen = 0; s.patLast = 0; s.patPulses = 0; s.beatCand = 0;
  strHumanizeInit(s); s.vibHz = 0; s.tremHz = 6.5f;
  s.instrument = MDL_SOLO_VIOLIN; s.layout = LAY_UNISON; s.maxVoices = STR_VOICES; s.realNow = STR_VOICES;
  s.model = STR_MODELS[0]; s.articEff = ART_LEGATO;
  s.knobSpread = 0.5f; s.expr = 1.0f;
  s.glideMul = 1.0f;
  s.divisiMask = 0x3F;
  s.tuneRatio = 1.0f;
  for (int k = 0; k < 2; k++) {
    StrSym &y = s.sym[k];
    for (int j = 0; j < STR_SYM_STRINGS; j++) {
      for (int n = 0; n < STR_SYM_LEN; n++) y.buf[j][n] = 0.0f;
      y.len[j] = 200.0f; y.off[j] = 200; y.fr[j] = 0.0f; y.g[j] = 0.0f; y.lp[j] = 0.0f;
    }
    y.in = y.out = 0.0f; y.w = 0; y.fam = FAM_VIOLIN; y.n = 4; y.idle = 0;
    y.acc = y.oPrev = y.oCur = 0.0f; y.ph = 0;
  }
  {                                                         // air band: 4th order highpass 9.5 kHz
    StrAir &a = s.airF;
    const float w = 6.2831853f * 9500.0f / STR_SR, al = sinf(w) / (2.0f * 0.707f), cw = cosf(w);
    const float a0 = 1.0f + al;
    a.b0 = (1.0f + cw) * 0.5f / a0; a.b1 = -(1.0f + cw) / a0; a.b2 = a.b0;
    a.a1 = -2.0f * cw / a0; a.a2 = (1.0f - al) / a0;
    for (int ch = 0; ch < 2; ch++) for (int st = 0; st < 2; st++) a.z[ch][st][0] = a.z[ch][st][1] = 0.0f;
  }
  for (int i = 0; i < STR_VOICES; i++) s.divisiTone[i] = 0;
  s.gatePrev = false;
  s.slope = 3.0f; s.loss = 0.95f; s.bridgeK = 0.7f; s.lenComp = 0.0f;
  s.dcx = s.dcy = 0; s.level = 1.0f; s.famUsed = 1;
  for (int f = 0; f < STR_FAMILIES; f++) {
    for (int k = 0; k < STR_HIST; k++) s.fh[f][k] = 0.0f;
    for (int j = 0; j < 2; j++) {
      s.deskDel[f][j] = s.deskDelT[f][j] = (j ? 0.011f : 0.0055f) * STR_SR * (0.9f + 0.05f * (float)(f + 1));
      s.deskMod[f][j] = 0.0f; s.deskG[f][j] = 0.92f + 0.05f * (float)((f * 3 + j) % 4);
    }
  }
  s.fhw = 0; s.deskGain = 0.0f; s.deskRng = 0x2545F491u;
  // v1.59: a body does not radiate below its lowest notes: the bow's
  // one-sided push at the attack (a bump of ~20 ms) came out as a plop.
  // 12 dB/oct at half the family's lowest open string (-1.9 dB on that note)
  for (int f = 0; f < STR_FAMILIES; f++) {
    s.hpA[f]  = 1.0f / (1.0f + 6.2832f * 0.5f * STR_FAMILY_LOW[f] / STR_SR);
    s.hpAh[f] = 1.0f / (1.0f + 6.2832f * 0.5f * STR_FAMILY_LOW[f] / (0.5f * STR_SR));
  }
  for (int f = 0; f <= STR_FAMILIES; f++) { for (int k = 0; k < 4; k++) s.hpS[f][k] = 0.0f; }
}

// phase delay (samples) of y += (x - y) * k at frequency f
static inline float strLpDelay(float k, float f) {
  const float w = 6.2831853f * f / STR_SR;
  const float a = 1.0f - k;
  return atan2f(a * sinf(w), 1.0f - a * cosf(w)) / w;
}

// ------------------------------------------------------------------ control (loop)
// ------------------------------------------------------------------ rhythm analysis (loop)
// Works on irregular rhythms (ostinati like 3+3+2, long-short-short, gallops):
//  1. pulse: the largest grid that all intervals are whole multiples of
//  2. pattern: the shortest repeating group of intervals (and accents)
//  3. beat: the accent spacing when the accents are regular, otherwise the
//     division of the pattern nearest 128 bpm (or a pulse multiple)
static inline void stringsTempo(StringsEngine &s) {
  if (s.onCount == s.onSeen) return;
  s.onSeen = s.onCount;
  int n = s.onN;
  if (n < 3) return;                                       // 2 intervals needed
  // tempo change: when the newest two intervals are off the current grid,
  // forget the older notes and start over from the new ones
  if (s.pulse && n > 3) {
    int off = 0;
    for (int b = 1; b <= 2; b++) {
      const int i1 = (s.onW + STR_ONSETS - b) % STR_ONSETS, i0 = (i1 + STR_ONSETS - 1) % STR_ONSETS;
      const float m = (float)(s.onT[i1] - s.onT[i0]) / (float)s.pulse;
      const float r = floorf(m + 0.5f);
      if (r < 1.0f || r > 12.0f || fabsf(m - r) > 0.1f) off++;
    }
    // v1.63: inside a known pattern, also compare each new interval with the
    // one at the same place one pattern earlier. A tempo change can keep
    // some intervals on the old grid (3+3+2 slowed by 3/4 -> 4+4+2.67 old
    // pulses): the grid test alone never fired and the old tempo stuck.
    if (s.patLen) s.patLast = s.patLen;
    if (off < 2 && s.patLast && n > (int)s.patLast + 3) {
      off = 0;
      for (int b = 1; b <= 2; b++) {
        const int i1 = (s.onW + STR_ONSETS - b) % STR_ONSETS, i0 = (i1 + STR_ONSETS - 1) % STR_ONSETS;
        const int j1 = (i1 + STR_ONSETS - s.patLast) % STR_ONSETS, j0 = (j1 + STR_ONSETS - 1) % STR_ONSETS;
        const float a1 = (float)(s.onT[i1] - s.onT[i0]), a0 = (float)(s.onT[j1] - s.onT[j0]);
        if (a0 > 0.0f && fabsf(a1 / a0 - 1.0f) > 0.12f) off++;
      }
    }
    if (off == 2) { n = 3; s.onN = 3; s.patLast = 0; s.beatAnchor = s.onT[(s.onW + STR_ONSETS - 3) % STR_ONSETS]; }
  }
  int ni = n - 1;
  uint32_t ioi[STR_ONSETS - 1];
  float vel[STR_ONSETS];
  const int start = (s.onW + STR_ONSETS - n) % STR_ONSETS;
  for (int i = 0; i < n; i++) vel[i] = s.onV[(start + i) % STR_ONSETS];
  for (int i = 0; i < ni; i++)
    ioi[i] = s.onT[(start + i + 1) % STR_ONSETS] - s.onT[(start + i) % STR_ONSETS];

  // 1. pulse: candidates are every interval / 1 ... 4; keep the largest that
  //    fits (nearly) all intervals as 1 ... 12 pulses
  const float minP = 0.055f * STR_SR, maxP = 2.0f * STR_SR;
  float best = 0.0f;
  for (int i = 0; i < ni; i++) {
    for (int k = 1; k <= 4; k++) {
      const float P = (float)ioi[i] / (float)k;
      if (P < minP || P > maxP || P <= best * 1.03f) continue;
      int fit = 0;
      for (int j = 0; j < ni; j++) {
        const float m = (float)ioi[j] / P;
        const float r = floorf(m + 0.5f);
        if (r >= 1.0f && r <= 12.0f && fabsf(m - r) < 0.09f * (r < 3.0f ? 1.0f : 3.0f / r) + 0.03f) fit++;
      }
      if (fit * 10 >= ni * 9) best = P;                    // 90 % of the intervals fit
    }
  }
  if (best <= 0.0f) return;                                // no grid (free playing): keep the old tempo
  // refine: least squares over the fitting intervals
  uint8_t u[STR_ONSETS - 1];
  {
    float sumI = 0, sumM = 0;
    for (int j = 0; j < ni; j++) {
      float r = floorf((float)ioi[j] / best + 0.5f);
      if (r < 1.0f) r = 1.0f;
      if (r > 12.0f) r = 12.0f;
      u[j] = (uint8_t)r;
      sumI += (float)ioi[j]; sumM += r;
    }
    best = sumI / sumM;
  }
  s.pulse = (uint32_t)best;

  // accents: only when the dynamic gate really varies
  float vmax = 0, vmin = 10, vsum = 0;
  for (int i = 0; i < n; i++) { vmax = fmaxf(vmax, vel[i]); vmin = fminf(vmin, vel[i]); vsum += vel[i]; }
  const bool accents = (vmax - vmin) > 0.15f;
  const float vThr = vmin + 0.6f * (vmax - vmin);
  bool acc[STR_ONSETS];
  for (int i = 0; i < n; i++) acc[i] = accents && vel[i] >= vThr;

  // 2. pattern: shortest L (notes) where intervals (and accents) repeat
  int L = 0;
  for (int l = 1; l <= 16 && l * 2 <= ni; l++) {
    bool ok = true;
    for (int j = l; j < ni && ok; j++) if (u[j] != u[j - l] || acc[j] != acc[j - l]) ok = false;
    if (ok) { L = l; break; }
  }
  int bar = 0;                                             // pattern length in pulses
  if (L) for (int j = ni - L; j < ni; j++) bar += u[j];
  s.patLen = (uint8_t)L; s.patPulses = (uint8_t)(bar > 255 ? 255 : bar);

  // 3. beat in pulses
  int beat = 0;
  bool accBar = false;                                     // v1.34: heavy beats from the accents
  if (accents) {                                           // regular accents = the beat
    int last = -1, sp = 0, pos = 0; bool regular = true; int cnt = 0;
    for (int i = 0; i < n; i++) {
      if (acc[i]) {
        if (last >= 0) { const int d = pos - last; if (sp && d != sp) regular = false; sp = d; cnt++; }
        last = pos;
      }
      if (i < ni) pos += u[i];
    }
    if (regular && cnt >= 2 && sp > 0) {
      // v1.34 bow planning: the accents are the heavy beats (down-bow)
      accBar = true;
      s.barPulses = (uint8_t)(sp > 255 ? 255 : sp);
      for (int i = n - 1; i >= 0; i--) if (acc[i]) { s.beatAnchor = s.onT[(start + i) % STR_ONSETS]; break; }
      // the accents mark the grid; the beat is the division of it nearest 128 bpm
      float d = 1e9f;
      for (int b = 1; b <= sp; b++) {
        if (sp % b) continue;
        const float e = fabsf(logf(b * best / (STR_BEAT_TARGET * STR_SR)));
        if (e < d) { d = e; beat = b; }
      }
    }
  }
  if (!beat) {
    // divisions of the pattern (or 1, 2, 4, 8 pulses) nearest 128 BPM
    float d = 1e9f;
    const int span = bar ? bar : 8;
    for (int b = 1; b <= span; b++) {
      if (bar ? (bar % b) != 0 : (b & (b - 1)) != 0) continue;
      const float e = fabsf(logf(b * best / (STR_BEAT_TARGET * STR_SR)));
      if (e < d) { d = e; beat = b; }
    }
  }
  if (!accBar) {
    // no accents: the bar is the ostinato (when it spans 2+ beats) or 4 beats,
    // counted from the first note of the rhythm
    const int bp = (beat && bar >= 2 * beat) ? bar : 4 * (beat ? beat : 1);
    s.barPulses = (uint8_t)(bp > 255 ? 255 : bp);
  }
  const uint32_t newBeat = (uint32_t)(beat * best);
  // follow small changes smoothly, take a jump only when it is confirmed
  const uint32_t old = s.clockPeriod;
  const float ratio = old ? (float)newBeat / (float)old : 0.0f;
  if (!old || (ratio > 0.9f && ratio < 1.1f)) {
    s.clockPeriod = old ? (old * 3 + newBeat) / 4 : newBeat;
    s.beatCand = 0;
  } else if (s.beatCand && fabsf((float)newBeat / (float)s.beatCand - 1.0f) < 0.1f) {
    s.clockPeriod = newBeat; s.beatCand = 0;
  } else {
    s.beatCand = newBeat;
  }
}

// v1.78: the time of a finger move from its interval (v1.75 interval law).
// Called by control and at once by strFingerMove when a new move starts, so
// a move never runs with the time of the previous interval (it did for one
// control tick: a 4-semitone drop could take the 7-semitone shift's time).
static inline void strGlideTime(StrVoice &v, bool solo) {
  const float iv = v.slideSemis;
  float t1090;
  v.slDip = 0.0f;
  if (v.glMode == 0) t1090 = 0.012f;                         // divisi part change = finger change
  else if (v.glMode == 3) t1090 = v.glStroke;                // the stroke's own pitch settling
  else {
    // research: time ~ interval^0.6 (semitone ~50 ms, fourth ~100 ms,
    // octave ~215 ms for portamento); legato: inside the hand (up to a
    // major third) the finger just drops (~12 ms), a shift slides
    // (iv / 12)^0.6 from a table per semitone (no powf: this also runs at a
    // gate edge for every player at once)
    static const float IVR[26] = { 0.073f, 0.225f, 0.341f, 0.435f, 0.517f, 0.592f, 0.660f, 0.724f, 0.785f,
                                   0.841f, 0.896f, 0.949f, 1.000f, 1.049f, 1.097f, 1.143f, 1.189f, 1.233f,
                                   1.275f, 1.318f, 1.359f, 1.399f, 1.438f, 1.477f, 1.516f, 1.516f };
    const float ic = strClamp(iv, 0.5f, 24.0f);
    const int ii = (int)ic;
    const float ivr = IVR[ii] + (IVR[ii + 1] - IVR[ii]) * (ic - (float)ii);
    if (v.glMode == 2)     t1090 = fmaxf(0.03f, 0.216f * ivr) * v.glW;
    else if (iv < 4.5f || v.inHand) t1090 = 0.012f;
    else                   t1090 = 0.095f * ivr * v.glW;
    if (v.glMode == 2 || (iv >= 4.5f && !v.inHand)) v.slDip = solo ? 0.11f : 0.07f;   // lighter bow on an audible shift
  }
  t1090 = fminf(t1090, v.glCap);                             // never more than ~a third of the note
  v.glideT = strClamp(t1090 / 0.61f, 0.006f, 0.6f) * STR_SR; // smoothstep: 10-90 % = 0.61 of it
}

// v1.35: a legato pitch change while the note sounds. A finger can only
// slide along ONE string: the new note has to lie on the string the finger
// is on (at or above its open pitch) and within an octave. Otherwise the
// player crosses to the string of the new note: the pitch changes at once
// (with a soft finger click), no slide across strings.
// v1.78 no impossible slides: the finger also stays within reach of the
// string it is on. Up to a fifth above the open string (first position,
// 4th finger) it may stay; higher only if the new note belongs to this
// string anyway (no higher string below it). Before, a legato line climbed
// one string for ever (G3 -> D4 -> A4 -> E5 all slid along the G string).
static inline void strFingerMove(StringsEngine &s, StrVoice &v, float newLen, float newOpen) {
  const float semis = 12.0f * log2f(strClamp(v.len, 1.0f, 1e5f) / strClamp(newLen, 1.0f, 1e5f));
  if (fabsf(semis) < 0.4f) { v.lenTarget = newLen; return; }            // drift, vibrato centre: nothing to decide
  bool onString = v.slideOpen <= 0.0f || newLen <= v.slideOpen * 1.01f;
  bool inHand = false;
  if (onString && v.slideOpen > 0.0f) {
    const float rNew = v.slideOpen / strClamp(newLen, 1.0f, 1e5f);   // the new note over the open string (> 1.5434 = a fifth+)
    const bool ownString = newOpen > 0.0f && fabsf(newOpen / v.slideOpen - 1.0f) < 0.02f;
    // the current note is the open pitch of the new note's string: the
    // player may as well be on that string already (open A4 -> E5: A string)
    const bool fromItsOpen = newOpen > 0.0f && fabsf(v.len / newOpen - 1.0f) < 0.02f;
    if (fromItsOpen) v.slideOpen = newOpen;
    else if (rNew > 1.5434f && !ownString) onString = false;             // out of reach: cross
    // both notes inside first position: the hand stays, a finger just drops
    // or lifts -- no audible shift. Reach above the open string: violin /
    // viola a fifth (4th finger), cello a major third (with extension),
    // bass a whole tone
    static const float REACH[STR_FAMILIES] = { 1.5434f, 1.5434f, 1.2968f, 1.1548f };   // 7.5 / 4.5 / 2.5 semitones
    const float rr = REACH[v.family < STR_FAMILIES ? v.family : 0];
    inHand = v.slideOpen < rr * strClamp(newLen, 1.0f, 1e5f) && v.slideOpen < rr * v.len;
  }
  if (onString && fabsf(semis) <= STR_SLIDE_MAX) {
    if (fabsf(newLen - v.lenTarget) > 0.01f * newLen) { v.slideSemis = fabsf(semis); v.inHand = inHand; strGlideTime(v, v.glSolo); }   // a new move (decided once, not again mid-slide)
    v.lenTarget = newLen;                                    // slide on the same string
    v.openLen = v.slideOpen > 0.0f ? v.slideOpen : newOpen;  // the finger stays on it
  } else {
    v.len = v.lenTarget = v.fingerLen = newLen;              // string crossing: no slide
    v.slFrom = v.slTo = newLen; v.slPos = 1e9f;
    v.openLen = v.slideOpen = newOpen;
    v.tran += 0.004f * (0.5f + 0.5f * strClamp(v.vel, 0.0f, 1.0f)) * (0.9f + 0.1f * strRand(s));
  }
}

// v1.34: the articulation in use. AUTO = from the gate length; the bowed
// strokes detache ... spiccato follow the gate length around the knob's
// choice (a long gate one step more connected, a short one shorter);
// legato, portamento, pizzicato and the tone colours stay as chosen, and so
// does everything when the ARTIC CV is patched (an explicit CV wins)
static const uint8_t STR_ART_BY_LEN[5][5] = {
  //  long          normal        short         very short / fast   accented
  { ART_LEGATO,   ART_DETACHE,  ART_STACCATO, ART_SPICCATO,        ART_MARTELE  },   // AUTO
  { ART_LEGATO,   ART_DETACHE,  ART_STACCATO, ART_SPICCATO,        ART_MARTELE  },   // detache
  { ART_MARTELE,  ART_MARTELE,  ART_STACCATO, ART_STACCATO,        ART_MARTELE  },   // martele
  { ART_DETACHE,  ART_STACCATO, ART_STACCATO, ART_SPICCATO,        ART_MARTELE  },   // staccato
  { ART_STACCATO, ART_SPICCATO, ART_SPICCATO, ART_SPICCATO,        ART_SPICCATO },   // spiccato
};
// v1.68: SPREAD offers per section only the layouts that fit it (the knob
// spreads them over its whole travel):
//  violins: unison, octaves, 3rds/6ths (major, minor), divisi major / minor
//  violas, celli: unison, octaves, open fifths, divisi major / minor
//  low strings (celli + basses): unison, octaves, fifths, major, minor
//  full strings: unison, octaves, major, minor, divisi major / minor, cluster
static const uint8_t STR_LAY_LIST[5][8] = {
  { LAY_UNISON, LAY_OCTAVES, LAY_MAJOR, LAY_MINOR, LAY_DIVISI_MAJOR, LAY_DIVISI_MINOR, 0, 0 },
  { LAY_UNISON, LAY_OCTAVES, LAY_FIFTHS, LAY_DIVISI_MAJOR, LAY_DIVISI_MINOR, 0, 0, 0 },
  { LAY_UNISON, LAY_OCTAVES, LAY_FIFTHS, LAY_MAJOR, LAY_MINOR, 0, 0, 0 },
  { LAY_UNISON, LAY_OCTAVES, LAY_MAJOR, LAY_MINOR, LAY_DIVISI_MAJOR, LAY_DIVISI_MINOR, LAY_CLUSTER, 0 },
  { LAY_UNISON, LAY_OCTAVES, LAY_FIFTHS, LAY_MAJOR, LAY_MINOR, LAY_DIVISI_MAJOR, LAY_DIVISI_MINOR, LAY_CLUSTER },
};
static const uint8_t STR_LAY_N[5] = { 6, 5, 5, 7, 8 };
static inline uint8_t strLayList(uint8_t model) {         // which list a model uses
  const uint8_t ins = STR_MODELS[model < MDL_COUNT ? model : 0].ins;
  if (ins == INS_VIOLIN_SECTION) return 0;
  if (ins == INS_VIOLA_SECTION || ins == INS_CELLO_SECTION) return 1;
  if (ins == INS_LOW_STRINGS) return 2;
  if (ins == INS_FULL_STRINGS) return 3;
  return 4;
}

static inline uint8_t strArticResolve(const StringsEngine &s) {
  const StrModelDef &M = s.model;
  if (s.pizz) return ART_PIZZICATO;
  if (M.artic >= 0) return (uint8_t)M.artic;
  uint8_t c = s.brain.lenClass < 5 ? s.brain.lenClass : 1;
  {                                                        // v1.49: the style leans longer / shorter
    const int8_t sb = STR_CHAR[M.chr < CHR_COUNT ? M.chr : 0].shortB;
    if (c == 1 && sb > 0) c = 2; else if (c == 1 && sb < 0) c = 0;
  }
  if (s.artic >= ART_COUNT) return STR_ART_BY_LEN[0][c];                  // AUTO
  // v1.72: only AUTO follows the gate length; a stroke chosen on the knob
  // (or the CV) stays exactly that stroke
  return s.artic;
}

static inline void stringsControl(StringsEngine &s) {
  stringsTempo(s);
  // v1.61: a note expected short (a stroke that stops by itself) whose gate
  // stays high well past that: the player hears it is a long note after all
  // and keeps bowing -- before, the stroke ended and the rest of the note was
  // silent until the rhythm analysis caught up at the next note
  if (s.gatePrev && s.onN && s.brain.lenClass >= 2 && s.brain.lenClass <= 3) {
    const uint32_t held = s.now - s.onT[(s.onW + STR_ONSETS - 1) % STR_ONSETS];
    const float expect = fmaxf(1.6f * s.brain.predGate, 0.15f);
    if ((float)held > expect * STR_SR) { s.brain.lenClass = 1; s.articEff = strArticResolve(s); }
  }
  {
    const uint8_t want = s.instrument < MDL_COUNT ? s.instrument : 0;
    bool quiet = true;
    for (int i = 0; i < STR_VOICES; i++) if (s.v[i].active && s.v[i].env > 0.002f) quiet = false;
    if (want != s.curModel && (quiet || s.xf < 0.01f)) s.curModel = want;   // switch while faded / silent
    s.xfTarget = want == s.curModel ? 1.0f : 0.0f;
  }
  const StrModelDef &M = STR_MODELS[s.curModel];
  const uint8_t ins = M.ins;
  const uint8_t lay = M.layout >= 0 ? (uint8_t)M.layout : (s.layout < LAY_COUNT ? s.layout : 0);
  const bool solo = (ins == INS_SOLO_VIOLIN || ins == INS_SOLO_VIOLA || ins == INS_SOLO_CELLO);
  const bool full = (ins == INS_FULL_STRINGS);
  const bool low  = (ins == INS_LOW_STRINGS);
  const bool divisi = (lay == LAY_DIVISI_MAJOR || lay == LAY_DIVISI_MINOR);
  const StrCharDef &CH = STR_CHAR[M.chr < CHR_COUNT ? M.chr : 0];   // v1.49 style
  const int8_t *pool = (lay == LAY_DIVISI_MAJOR) ? STR_POOL_MAJ[CH.voi] : STR_POOL_MIN[CH.voi];

  s.model = M;                                             // (the resolver reads it)
  const uint8_t art = strArticResolve(s);
  s.articEff = art;
  const StrArticDef &A = STR_ARTIC[art];
  // ---- SPREAD: on a soloist (no layout to choose) the expression depth;
  //      the character sets how the player interprets the phrase
  {
    const StrCharDef &C = STR_CHAR[M.chr < CHR_COUNT ? M.chr : 0];
    const float sp = strClamp(s.knobSpread, 0.0f, 1.0f);
    s.expr = (solo ? 2.0f * sp : 1.0f) * C.expr;
    s.arcMul = C.arc; s.attackChr = C.attack; s.beatW = C.beat;
    s.backbeat = C.back != 0; s.laid = C.laid; s.scoop = C.scoop; s.fall = C.fall;
    s.glideMul = C.glide;
  }
  // ---- v1.45 stereo seating (SAMPLE OUT = left, DIVISI OUT = right).
  //      Full strings in the orchestra seating (violins left, violas
  //      centre, cellos and basses right), celli + basses split, a single
  //      section centred and spread, a soloist in the middle
  {
    static const float SEAT_FULL[STR_FAMILIES] = { -0.50f, 0.20f, 0.45f, 0.65f };
    static const float SEAT_LOW[STR_FAMILIES] = { 0.0f, 0.0f, -0.30f, 0.45f };
    static const float SPREAD[STR_VOICES] = { -0.55f, 0.55f, -0.25f, 0.25f, -0.85f, 0.85f };   // player places
    const bool fullS = ins == INS_FULL_STRINGS, lowS = ins == INS_LOW_STRINGS;
    for (int f = 0; f < STR_FAMILIES; f++) s.famPan[f] = solo ? 0.0f : (fullS ? SEAT_FULL[f] : (lowS ? SEAT_LOW[f] : 0.0f));
    const float w = solo ? 0.0f : (fullS || lowS ? 0.30f : 0.75f);          // width inside a section
    for (int i = 0; i < STR_VOICES; i++) s.v[i].panOff = w * SPREAD[i];
    s.leadPan = solo ? 0.0f : s.famPan[s.v[0].family] + s.v[0].panOff;
  }
  // the PRESSURE knob is the playing zone, contact point and force together
  // like a player uses them: left = over the fingerboard with a light bow
  // (soft, dark), centre = the articulation's normal contact point, right =
  // close to the bridge with more force (loud, bright). The contact point
  // moves 2x either way from the articulation's own; the force stays inside
  // the clean (Helmholtz) window, from its light to its firm side
  const float zone = strClamp(s.pressure, 0.0f, 1.0f);
  // a fast bow cannot play right at the bridge (it needs more force than a
  // player has), so players move away from it: the closest point follows
  // the bow speed
  const float betaMin = 0.03f + 0.045f * strClamp(s.speed, 0.0f, 1.0f);
  s.beta = strClamp(A.beta * exp2f(1.0f - 2.0f * zone), betaMin, 0.30f);
  const float press = strClamp((0.35f + 0.3f * zone) * A.press, 0.0f, 1.0f);
  // the CLOCK RATE knob: bow speed on a log scale like real bow speeds,
  // ~9 cm/s (fully left) ... ~25 cm/s (centre) ... ~70 cm/s (fully right)
  s.bowBase = 0.04f * powf(8.0f, strClamp(s.speed, 0.0f, 1.0f));
  // v1.73: the bow speed is the continuous dynamics again (a sequencer sends
  // velocity per note only, no aftertouch: CLOCK RATE and its CV are the
  // crescendo / diminuendo); the v1.72 level evening is undone
  s.speedLev = 1.0f;
  s.swellK = M.swell > 0 ? 1.0f / (M.swell * STR_SR) : 1.0f;
  // the force is relative to the playable (Helmholtz) window, which moves
  // with the contact point and the bow speed like on a real instrument
  // (Schelleng): over the fingerboard a light bow, near the bridge more force
  {
    const float bb = strClamp(s.beta, 0.03f, 0.30f);
    // friction slope for a normal tone (measured): grows with the bow
    // distance, and a faster bow needs more grip (smaller slope)
    const float centre = 26.0f * powf(bb, 1.1f) * powf(s.bowBase * s.speedCV / 0.113f + 0.05f, -0.6f);
    s.slope = centre * powf(3.0f, 1.0f - 2.0f * press);
  }

  s.loss    = 0.95f;
  // string damping follows the bow position: near the bridge (ponticello) the
  // tone is glassy and bright, over the fingerboard (tasto) soft and dark
  const float b = strClamp(s.beta, 0.03f, 0.30f);
  s.bridgeK = (A.mode == MODE_PLUCK ? 0.55f : (A.mode == MODE_STRIKE ? 0.75f : 0.90f)) - 1.9f * (b - 0.04f);
  if (s.bridgeK > 0.95f) s.bridgeK = 0.95f;
  {
    // v1.48: half-rate strings -- the bridge lowpass delays the loop by a
    // different amount; correct the length so the pitch stays exact
    const float k = s.bridgeK < 0.05f ? 0.05f : s.bridgeK, k2 = 1.0f - (1.0f - k) * (1.0f - k);
    s.halfCorr = 0.5f * (1.0f - k) / k - (1.0f - k2) / k2;   // in half-rate steps
  }
  // rosin noise: more with pressure and close to the bridge
  s.bowNoise = 0.015f + 0.025f * press + 0.25f * (0.12f - strClamp(b, 0.03f, 0.12f));
  // top end per family, con sordino (mute) takes off more
  for (int f = 0; f < STR_FAMILIES; f++) {
    const float fc = STR_FAMILY_TOP[f] * (s.mute ? 0.45f : 1.0f);
    s.famLpK[f] = 1.0f - expf(-6.2831853f * fc / STR_SR);
    s.famLpKh[f] = 1.0f - expf(-6.2831853f * fc / (0.5f * STR_SR));
  }

  // Expressive modulation follows the player's actual gesture, not the detected beat.
  // Bow speed, pressure, dynamic level and note spacing shape the hand motion.
  const float adaptiveDrive = strClamp(0.45f * s.speed + 0.35f * s.pressure
                                      + 0.20f * strClamp(s.velocity / 1.25f, 0.0f, 1.0f), 0.0f, 1.0f);
  const float adaptiveNoteRate = sqrtf(strClamp(0.6f / strClamp(s.noteDur, 0.08f, 2.5f), 0.5f, 1.5f));
  // v1.47: fewer real players at once (CPU), more only when a note starts
  // (a doubler that becomes a real player would start silent mid-note)
  if (s.maxVoices < s.realNow || s.sinceGate < 256) s.realNow = s.maxVoices;
  int nActive = 0;
  for (int i = 0; i < STR_VOICES; i++) {
    StrVoice &v = s.v[i];
    bool on = solo ? (i == 0) : true;
    if (divisi && !solo) on = (i == 0) || ((s.divisiMask >> i) & 1);
    // v1.47: the CPU guard (maxVoices) decides how many players are computed
    // fully, in order of importance (full strings / celli + basses: one of
    // every family first); the others become doublers
    static const uint8_t RANK_FULL[STR_VOICES] = { 0, 4, 3, 1, 5, 2 };   // voice -> rank (vln I, vln II, vla, vc, vc, cb)
    static const uint8_t RANK_LOW[STR_VOICES]  = { 0, 3, 1, 4, 2, 5 };   // vla, vla, vc, vc, cb, cb
    const uint8_t rank = full ? RANK_FULL[i] : (low ? RANK_LOW[i] : (uint8_t)i);
    const bool real = on && rank < s.realNow;
    const bool wasDbl = v.dbl;
    v.dbl = on && !real;
    v.active = real;
    if (!on) continue;

    uint8_t fam;
    int semis;
    // v1.50: with fewer parts (phrase density) the extra players double a
    // lower part instead of taking a chord tone of their own
    const bool chordLay = lay == LAY_MAJOR || lay == LAY_MINOR || divisi;
    const int dens = s.brain.density < 1 ? 1 : s.brain.density;
    const int jj = (chordLay && !solo && i >= dens) ? i % dens : i;
    if (solo)      { fam = (ins == INS_SOLO_CELLO) ? FAM_CELLO : (ins == INS_SOLO_VIOLA ? FAM_VIOLA : FAM_VIOLIN); semis = 0; }
    else if (full) { fam = STR_FULL_FAMILY[i]; semis = STR_FULL_LAYOUT[lay][i]; }
    else if (low)  { fam = STR_LOW_FAMILY[i];  semis = STR_LOW_LAYOUT[lay][i]; }
    else           { fam = (ins == INS_CELLO_SECTION) ? FAM_CELLO : (ins == INS_VIOLA_SECTION ? FAM_VIOLA : FAM_VIOLIN);
                     semis = lay == LAY_MAJOR ? STR_VOI_MAJ[CH.voi][jj] : (lay == LAY_MINOR ? STR_VOI_MIN[CH.voi][jj] : STR_SECTION_LAYOUT[lay][i]); }
    if (divisi && !solo && jj > 0) semis += pool[s.divisiTone[jj] & 7];
    semis += A.semis;
    v.family = fam;
    // v1.68: a new divisi part (the phrase opens / closes the chord, a new
    // pool tone) is a finger change for that player, not a slide: before,
    // every re-voicing glided and the section smeared
    if (v.semisNow != (int8_t)semis && v.gate) v.revoice = 8;
    else if (v.revoice) v.revoice--;
    v.semisNow = (int8_t)semis;
    {
      // the player's level variation (humanize) also for a doubler
      float hum = 1.0f;
      if (!solo) hum = exp2f(log2f(v.hLev) * M.tight) * v.hNote * v.hDrift;
      v.hum = hum;
    }
    if (v.dbl) {
      if (!wasDbl) { v.dblG = 0.0f; v.dDel = v.dDelT; }
      // its own timing (late or early player), drifting a little: the
      // drift also bends the pitch a few cents (a player's intonation)
      v.dDelT = (0.003f + 0.011f * v.hTime) * M.tight * STR_SR;
      if (strRand(s) > 0.995f) v.dMod = 0.0010f * STR_SR * strRand(s);
      // v1.70: its delay and fade move slowly: set here once per control
      // tick, the same way as the desk partners (same speeds as before)
      v.dDel = strClamp(v.dDel + (v.dDelT + v.dMod - v.dDel) * 0.0102f, 2.0f, (float)(STR_HIST - 4));
      v.dblG += (1.0f - v.dblG) * 0.226f;
      v.dGG = v.hum * v.dblG * 0.86f;                        // a copy adds up more than a free player
      if (strRand(s) > 0.9985f) { v.hDriftT = exp2f(0.13f * M.tight * strRand(s)); strHumanizeMean(s, 2); }
      v.hDrift += (v.hDriftT - v.hDrift) * 0.004f;
      v.hNote  += (v.hNoteT - v.hNote) * 0.2f;
      nActive++;                                             // it is heard: counts for the level
      continue;
    }
    nActive++;
    // Vibrato rate follows expression and phrase length, with small player-to-player variation.
    // v1.61: higher on the string = faster and wider (cello / bass studies:
    // width and rate grow with the register); string players speed the
    // vibrato up ~15 % towards the end of a note (Prame)
    const float oct = strClamp(log2f(STR_SR / (strClamp(v.len, 8.0f, 4000.0f) * STR_FAMILY_LOW[fam])), 0.0f, 3.0f);
    const float prog = (float)v.strokeN / (strClamp(s.noteAhead, 0.1f, 4.0f) * STR_SR);
    // towards the expected end; a note held longer than expected settles back
    float endUp = prog < 0.6f ? 0.0f : (prog < 1.0f ? (prog - 0.6f) * 2.5f : 1.0f - (prog - 1.0f) * 2.0f);
    endUp = strClamp(endUp, 0.0f, 1.0f);
    const float vibRate = STR_VIB_RATE[fam] * M.vibRate * v.vibRateMul
                        * (0.86f + 0.24f * adaptiveDrive) * (0.96f + 0.08f * adaptiveNoteRate)
                        * (1.0f + 0.04f * oct) * (1.0f + 0.15f * endUp * endUp * (3.0f - 2.0f * endUp));
    v.vibK = 6.2831853f * vibRate / STR_SR;
    v.dcK = strClamp(2.0944f / strClamp(v.len, 8.0f, 4000.0f), 0.0003f, 0.05f);   // v1.65: 2 pi (f0/3) / SR
    // Tremolo bow strokes adapt to bow speed, pressure, dynamics and note spacing.
    // No beat subdivision or BPM locking: the hand's motion drives the rate.
    // v1.61: an unmeasured tremolo is played as fast as it goes and is
    // written as 32nd notes (8-16 strokes/s at usual tempi). v1.60 dropped to
    // 8.5 strokes/s on long notes; now ~11 ... 17 strokes/s, the note length
    // only nudges it
    const float tremRate = (5.0f + 3.0f * adaptiveDrive) * (0.9f + 0.39f * (adaptiveNoteRate - 0.707f)) * v.vibRateMul;
    v.tremInc = tremRate / STR_SR;
    v.vibDepth = STR_VIB_DEPTH[fam] * v.vibDepthMul * M.vibDepth * (0.4f + 0.6f * s.expr) * (1.0f + 0.08f * oct);
    // finger travel (was per sample): interval, phrase length and playing
    // energy shape the glide; the cello's finger has more weight
    {
      const StrArticDef &AA = STR_ARTIC[s.articEff < ART_COUNT ? s.articEff : (uint8_t)ART_LEGATO];
      // v1.35 realistic finger moves on one string (crossings jump, see
      // strFingerMove):
      //  - portamento: an audible slide, longer for bigger intervals
      //  - legato: inside the hand (up to a major third) the finger just
      //    drops, ~10 ms; a shift to another position is a short, light
      //    slide (~35-80 ms, the romantic player lets it be heard more)
      // v1.60 (checked against recordings / literature): times are the
      // audible 10-90 % part of the S-curve. Portamento ~0.12-0.22 s
      // (erhu / violin fits: tens to a few hundred ms), a shift ~50-95 ms,
      // a finger drop ~12 ms; the cello / bass hand travels further; the
      // romantic / film character lets shifts be heard (glideMul); a fast
      // tempo leaves less time (slides get steeper as tempo rises)
      // v1.68 per section: the further the hand travels the longer the
      // shift (violin 1, viola 1.08, cello 1.2, bass 1.35); a section hides
      // its shifts more than a soloist (x0.75) and no two players shift
      // alike (own speed +-15 %); the character's glideMul on audible moves
      static const float FAM_W[STR_FAMILIES] = { 1.0f, 1.08f, 1.2f, 1.35f };
      v.glMode = v.revoice ? 0 : (AA.legato && AA.glide > 0.0f ? (art == ART_PORTAMENTO ? 2 : 1) : 3);
      v.glW = FAM_W[fam < STR_FAMILIES ? fam : 0] * (solo ? 1.0f : 0.75f * v.glHum) * s.glideMul;
      v.glStroke = 2.2f / (strClamp(AA.glide, 0.00005f, 0.05f) * STR_SR);
      v.glCap = s.brain.nHist ? 0.3f * s.brain.predIoi : 1.0f;
      v.glSolo = solo;
      strGlideTime(v, solo);
      v.glideK = strClamp(AA.glide, 0.00005f, 0.05f);
    }
    // dynamic curve (HAESE P(D)): above normal playing the level grows ~30 %
    // as steeply (the tone still gets brighter and grippier), below normal it
    // is untouched, so soft stays soft and firm playing keeps its headroom
    {
      const float intensity = (s.bowBase * s.speedCV / 0.113f) * exp2f(2.2f * (strClamp(s.pressure, 0.0f, 1.0f) - 0.5f))
                            * STR_VEL_LEV(v.vel) * v.bowMul * v.pe;
      const float t = intensity > 1.0f ? powf(intensity, -STR_DYN_COMP) : 1.0f;
      v.levComp += (t - v.levComp) * 0.25f;
    }
    // v1.34 aftertouch: CV IN RATE pressed further than at the note start
    // = more bow weight (grip, brighter) and a wider vibrato; easing off =
    // lighter and calmer. Without CV the level never moves, so nothing changes
    {
      // only after the velocity is caught, with a small dead band against CV noise
      float d = (v.gate && !v.velWin && s.atOn) ? s.velocity - v.vel : 0.0f;   // v1.74: not from a stepping sequencer CV
      d = d > 0.04f ? d - 0.04f : (d < -0.04f ? d + 0.04f : 0.0f);
      d = strClamp(d, -0.8f, 0.8f);
      v.at += (d - v.at) * 0.3f;
      // v1.36 velocity colours the tone too: hard = more grip (bright,
      // biting), soft = lighter grip (round, dark); no CV (1.0) = unchanged
      v.atSl = exp2f(-2.0f * v.at - 0.6f * (strClamp(v.vel, 0.0f, 1.3f) - 1.0f));
      v.slBase = s.slope * v.slMul * v.atSl + v.pressOffs * 4.0f - 0.6f * (v.vel - 1.0f);   // per-sample friction uses this
      v.atLev = 1.0f + 0.35f * v.at;                        // ~+1.3 dB per volt-ish of pressing
      strVoiceConst(s, v);                                  // v1.46
      v.atVib = 1.0f + (v.at > 0.0f ? 0.9f * v.at : 0.4f * v.at);
    }

    // slow intonation drift: every player wanders a few cents
    if ((s.rng & 0xFF) < 2) v.driftTarget = 4.0f * strRand(s);
    strRand(s);
    v.drift += (v.driftTarget - v.drift) * 0.002f;

    float hz = s.rootHz * exp2f((float)semis / 12.0f);
    while (hz < STR_FAMILY_LOW[fam]) hz *= 2.0f;            // keep it on the instrument
    while (hz > STR_FAMILY_HIGH[fam] * 1.02f) hz *= 0.5f;
    if (!solo) hz *= v.detune;
    hz *= exp2f(v.drift / 1200.0f);
    v.hz = hz;
    // loop length minus the delay of the bridge filter and the junction
    float len = STR_SR / hz - strLpDelay(s.bridgeK, hz) - s.lenComp;
    v.lenNext = strClamp(len, 8.0f, (float)(STR_NECK_LEN - 8));
    float ringMul = 1.0f;
    {                                                        // the open string below this note
      static const float OPEN[STR_FAMILIES][4] = {
        { 196.0f, 293.66f, 440.0f, 659.26f }, { 130.81f, 196.0f, 293.66f, 440.0f },
        { 65.41f, 98.0f, 146.83f, 220.0f },   { 41.2f, 55.0f, 73.42f, 98.0f } };
      float oh = 0.0f; bool open = false;
      for (int k = 0; k < 4; k++) {
        const float o = OPEN[fam][k] * (solo ? 1.0f : v.detune);
        if (o <= hz * 0.97f) oh = o;
        if (fabsf(hz / o - 1.0f) < 0.006f) open = true;         // within ~10 cents: the open string itself
      }
      if (oh <= 0.0f) oh = OPEN[fam][0] * (solo ? 1.0f : v.detune);   // v1.78: the lowest string itself (was 0 = "any")
      v.openNext = oh > 0.0f ? strClamp(STR_SR / oh - strLpDelay(s.bridgeK, oh) - s.lenComp, 8.0f, (float)(STR_NECK_LEN - 8)) : 0.0f;
      // v1.66 decay (research: a stopped note loses energy into the
      // fingertip, open strings ring on much longer; shorter, higher-up
      // string lengths decay faster): open x2.2; a stopped note rings
      // shorter the further up the string it is (down to half an octave+ up)
      if (open) ringMul = 2.2f;
      else if (oh > 0.0f) ringMul = strClamp(0.45f + 0.55f * oh / hz, 0.5f, 1.0f);
    }
    // ring-out after the bow / pluck
    v.ringNext = powf(0.001f, 1.0f / (A.ring * M.ring * ringMul * (s.mute ? 0.6f : 1.0f) * hz));
    // while a note is released it keeps its pitch (a sequencer may already
    // be on the next note); the next gate takes the new one
    if (v.gate && v.jumpWin) {
      // v1.78: a new detached note whose pitch CV arrived just after the
      // gate (control runs in the main loop): it starts there, no scoop
      // from the previous note
      v.len = v.lenTarget = v.fingerLen = v.slFrom = v.slTo = v.lenNext; v.slPos = 1e9f;
      v.ringLoss = v.ringNext; v.openLen = v.slideOpen = v.openNext;
    } else if (v.gate && v.env > 0.05f && !v.fingerOff) {
      strFingerMove(s, v, v.lenNext, v.openNext); v.ringLoss = v.ringNext;   // pitch moves under a held note
    } else if (v.gate || v.relN > (uint32_t)(3.0f * STR_SR)) {
      v.lenTarget = v.lenNext; v.ringLoss = v.ringNext; v.openLen = v.slideOpen = v.openNext;
    }

    // family balance in the full section, at the same pitch
    v.gain = (fam == FAM_BASS) ? 0.85f : (fam == FAM_VIOLA ? 0.95f : (fam == FAM_CELLO ? 0.8f : 1.0f));
    // v1.38 humanize the ensemble's level: each player's own level, a small
    // difference per note and a slow drift (players lean in and back over a
    // few seconds); looser in the romantic character, tighter in classical
    if (!solo) {
      if (strRand(s) > 0.9985f) { v.hDriftT = exp2f(0.13f * M.tight * strRand(s)); strHumanizeMean(s, 2); }   // new drift every ~2 s, +-0.8 dB
      v.hDrift += (v.hDriftT - v.hDrift) * 0.004f;
      v.hNote  += (v.hNoteT - v.hNote) * 0.2f;
      v.gain *= exp2f(log2f(v.hLev) * M.tight) * v.hNote * v.hDrift;   // hLev^tight: mean stays 1
    }
    // No register compensation: v1.20 and earlier lifted everything above 2.5x
    // the lowest open string by up to 6 dB, which made the top of the violin
    // +6 dB, the viola +7 and the cello +9 dB against their own lowest note --
    // measured with tests/strings_level_report.cpp. A real instrument does not
    // get louder as it plays higher, so the lift is gone and the small loss the
    // short loop really has (-1.7 dB on the violin's top note) stands.
  }
  // keep the sum at a similar level for 1 ... 6 players
  s.level = 1.0f / sqrtf((float)(nActive > 0 ? nActive : 1));
  // v1.47: every doubler copies a real player -- the same family and pitch
  // when there is one, otherwise the same family; without a real player of
  // its family it stays silent (a doubler cannot change pitch)
  for (int i = 0; i < STR_VOICES; i++) {
    StrVoice &v = s.v[i];
    if (!v.dbl) continue;
    int best = -1;
    for (int j = 0; j < STR_VOICES; j++) {
      const StrVoice &r = s.v[j];
      if (!r.active || r.family != v.family) continue;
      if (r.semisNow == v.semisNow) { best = j; break; }
      if (best < 0) best = j;
    }
    if (best < 0) { v.dbl = false; if (nActive > 1) nActive--; s.level = 1.0f / sqrtf((float)nActive); }   // silent: not counted
    else v.dblSrc = (uint8_t)best;
  }
  // v1.69 desk partners: a slow intonation drift per desk; the ensemble's
  // level is shared with them (a copy adds up more than a free player)
  {
    for (int f = 0; f < STR_FAMILIES; f++) for (int j = 0; j < 1; j++) {
      s.deskRng = s.deskRng * 1664525u + 1013904223u;
      if ((s.deskRng >> 24) < 2u) {                         // ~1 in 128 control ticks: a new drift
        s.deskRng = s.deskRng * 1664525u + 1013904223u;
        s.deskMod[f][j] = 0.0010f * STR_SR * ((float)(s.deskRng >> 8) * (2.0f / 16777216.0f) - 1.0f);
      }
      s.deskDel[f][j] += (s.deskDelT[f][j] + s.deskMod[f][j] - s.deskDel[f][j]) * 0.0102f;
    }
    // with fewer real players (CPU guard) the copies are fuller (they replace what the doublers lack)
    const float deskT = solo ? 0.0f : 1.0f + 0.35f * (1.0f - (float)s.realNow / (float)STR_VOICES);
    s.deskGain += (deskT - s.deskGain) * 0.1f;
    if (!solo) s.level *= 0.90f;                          // more players, the same overall level (measured)
  }
  if (solo) s.level *= 1.3f;
  if (s.mute) s.level *= 0.75f;
  s.level *= M.gain;
  // which instrument bodies are in use
  uint8_t used = 0;
  for (int i = solo ? 1 : 0; i < STR_VOICES; i++)          // v1.47: in an ensemble player 1 uses its section's body
    if (s.v[i].active || s.v[i].dbl) used |= (uint8_t)(1 << s.v[i].family);
  s.famUsed = used;
  // sympathetic strings: tuned like the instrument, following the pitch CV's
  // offset from A = 440 (a player tunes to the ensemble)
  {
    const float semis = 12.0f * log2f(s.rootHz / 440.0f);
    const float frac = semis - floorf(semis + 0.5f);
    s.tuneRatio += (exp2f(frac / 12.0f) - s.tuneRatio) * 0.05f;
    uint8_t cnt[STR_FAMILIES] = { 0, 0, 0, 0 };
    for (int i = 1; i < STR_VOICES; i++) if (s.v[i].active) cnt[s.v[i].family]++;
    uint8_t dfam = s.v[0].family;
    for (int f = 0, best = 0; f < STR_FAMILIES; f++) if (cnt[f] > best) { best = cnt[f]; dfam = (uint8_t)f; }
    float dhz = s.v[0].hz;                                   // a divisi player's note of that family
    for (int i = 1; i < STR_VOICES; i++) if (s.v[i].active && s.v[i].family == dfam) { dhz = s.v[i].hz; break; }
    const uint8_t fams[2] = { s.v[0].family, dfam };
    const float notes[2] = { s.v[0].hz, dhz };
    for (int k = 0; k < 2; k++) {
      StrSym &y = s.sym[k];
      const uint8_t f = fams[k];
      y.fam = f;
      y.n = STR_SYM_COUNT[f];
      // the string the note is played on (highest open string at or below
      // it) is under the bow and the finger: it does not ring along
      int played = -1;
      for (int j = 0; j < y.n; j++) if (STR_OPEN[f][j] * s.tuneRatio <= notes[k] * 1.01f) played = j;
      for (int j = 0; j < y.n; j++) {
        const float hz = STR_OPEN[f][j] * s.tuneRatio;
        y.len[j] = strClamp(0.5f * STR_SR / hz - 0.19f, 8.0f, (float)(STR_SYM_LEN - 4));   // v1.58: half rate, minus the loop filter delay
        { const uint16_t li = (uint16_t)y.len[j]; const float lf = y.len[j] - (float)li;      // v1.46
          if (lf > 0.0f) { y.off[j] = (uint16_t)(li + 1); y.fr[j] = 1.0f - lf; } else { y.off[j] = li; y.fr[j] = 0.0f; } }
        y.g[j] = (j == played) ? 0.9f
               : powf(0.001f, 1.0f / (STR_SYM_RING[f] * (s.mute ? 0.5f : 1.0f) * hz));
      }
      y.in = 0.04f * STR_SYM_GAIN[f];   // v1.58: half rate: half the input samples, same resonance
      y.out = STR_SYM_LEVEL * (s.mute ? 0.5f : 1.0f);
    }
  }
}

// ------------------------------------------------------------------ audio (interrupt)
static inline __attribute__((always_inline)) float strRead(const float *buf, uint32_t mask, uint32_t w, float d) {
  float rp = (float)w - d;
  if (rp < 0.0f) rp += (float)(mask + 1);
  uint32_t i0 = (uint32_t)rp;
  const float fr = rp - (float)i0;
  i0 &= mask;
  const uint32_t i1 = (i0 + 1) & mask;
  return buf[i0] + (buf[i1] - buf[i0]) * fr;
}

// the open strings: feedback combs (all harmonics), highs damped in the loop
// v1.58: they run at half the sample rate (the CPU budget on the module was
// just too tight): a pair of input samples is averaged, the output is
// interpolated; the loop filter is retuned so they ring the same.
// v1.59: two one-pole highpasses in a row (12 dB/oct)
static inline float strHp2(float *z, float a, float x) {
  const float y1 = a * (z[1] + x - z[0]);    z[0] = x;  z[1] = y1;
  const float y2 = a * (z[3] + y1 - z[2]);   z[2] = y1; z[3] = y2;
  return y2;
}
static inline float strSymCore(StrSym &y, float x);
static inline float strSymTick(StrSym &y, float x) {
  if (!y.ph) { y.acc = x; y.ph = 1; return 0.5f * (y.oPrev + y.oCur); }
  y.ph = 0;
  y.oPrev = y.oCur;
  y.oCur = strSymCore(y, 0.5f * (y.acc + x));
  return y.oPrev;
}
static inline float strSymCore(StrSym &y, float x) {
  // nothing coming in for 4 s: the open strings have rung out, skip them
  if (x == 0.0f) { if (y.idle < (uint32_t)(2.0f * STR_SR)) y.idle++; else return 0.0f; }
  else y.idle = 0;
  const float in = x * y.in;
  float out = 0.0f;
  const uint16_t w = y.w;
  for (int j = 0; j < y.n; j++) {
    int i0 = (int)w - (int)y.off[j];                         // v1.46: integer read position
    if (i0 < 0) i0 += STR_SYM_LEN;
    const float fr = y.fr[j];
    const int i1 = (i0 + 1 >= STR_SYM_LEN) ? 0 : i0 + 1;
    const float r = y.buf[j][i0] + (y.buf[j][i1] - y.buf[j][i0]) * fr;
    y.lp[j] += (r - y.lp[j]) * 0.84f;                         // v1.58: 1 - 0.4^2: the full-rate 0.6 at half rate
    y.buf[j][w] = in + y.g[j] * y.lp[j];
    out += r;
  }
  y.w = (uint16_t)(w + 1 >= STR_SYM_LEN ? 0 : w + 1);
  return out * y.out;
}

// HAESE natural default: interpret the new note from the phrase so far.
// Called once per gate start. All rules are small and deterministic.
static inline void strBrainNote(StringsEngine &s) {
  StrBrain &b = s.brain;
  const float semis = 12.0f * log2f(strClamp(s.rootHz, 16.0f, 8000.0f) / 440.0f);
  const float ioi = s.noteDur;                              // time since the previous gate start
  const float gap = b.haveOff ? (float)(s.now - b.offNow) / STR_SR : 9.0f;   // silence before this note
  // phrase continuity: a real rest (long against the rhythm) or a long pause
  // starts a new phrase; a gate that hardly opened is a connected note
  // v1.37: a rest is a silence clearly longer than the usual silence
  // between notes -- in staccato every note has a gap, that is no rest
  const bool rest = gap > 0.25f && gap > 0.6f * b.ioiAvg && (b.gapN < 2 || gap > 1.7f * b.gapAvg + 0.05f);
  const bool newPhrase = (b.idx == 0 && b.peak < -90.0f) || rest || ioi > 2.4f * b.ioiAvg || gap > 1.2f;
  // tied: (almost) no silence, relative to the tempo
  b.connected = !newPhrase && gap < fminf(0.04f, 0.15f * ioi);
  if (gap < 3.0f) { b.gapAvg = b.gapN ? b.gapAvg + (gap - b.gapAvg) * 0.3f : gap; if (b.gapN < 255) b.gapN++; }
  if (s.onN <= 1) b.gapN = 0;
  const float interval = newPhrase ? 0.0f : semis - b.prevSemis;
  if (newPhrase) { b.idx = 0; b.peak = semis; b.phraseN = s.onN <= 1 ? 0 : (uint8_t)(b.phraseN + 1); }

  // ---- v1.34 gate length as information: the previous gate against its
  //      interval (the duty) -> how long the gates are in this music
  const uint8_t k  = (uint8_t)((s.onW + STR_ONSETS - 1) % STR_ONSETS);   // this note
  const uint8_t kp = (uint8_t)((k + STR_ONSETS - 1) % STR_ONSETS);       // the previous note
  if (s.onN <= 1) b.nHist = 0;                                            // a new rhythm
  else if (ioi < 3.0f) {
    const float g = (b.haveOff && b.offNow > b.onNow) ? (float)(b.offNow - b.onNow) / STR_SR : ioi;
    s.onG[kp] = (uint32_t)(strClamp(g, 0.0f, ioi) * STR_SR);
    const float d = strClamp(g / (ioi > 0.01f ? ioi : 0.01f), 0.0f, 1.0f);
    b.dutyAvg = b.nHist ? b.dutyAvg + (d - b.dutyAvg) * 0.5f : d;
    if (b.nHist < 255) b.nHist++;
  }
  // look-ahead: in a recognised pattern this note will be as long as the
  // same note one pattern ago; otherwise the typical note with the typical gate
  b.predIoi = b.nHist ? b.ioiAvg : 0.6f;
  b.predGate = b.dutyAvg * b.predIoi;
  {
    const int L = s.patLen;
    if (L && b.nHist && s.onN > L + 1) {
      const uint8_t a0 = (uint8_t)((k + STR_ONSETS - L) % STR_ONSETS), a1 = (uint8_t)((a0 + 1) % STR_ONSETS);
      b.predIoi  = (float)(s.onT[a1] - s.onT[a0]) / STR_SR;
      b.predGate = (float)s.onG[a0] / STR_SR;
    }
  }
  s.noteAhead = b.nHist ? strClamp(b.predIoi, 0.05f, 3.0f) : s.noteDur;
  // length class for the articulation
  {
    const float duty = b.predGate / (b.predIoi > 0.01f ? b.predIoi : 0.01f);
    // v1.37 tempo-aware, the way a player chooses the stroke:
    //  - tied or (almost) full gates: legato, also in fast runs (slurred)
    //  - very fast notes (< 0.11 s): the bow bounces by itself (spiccato /
    //    sautille), whatever the gate does
    //  - short gates: in a fast tempo (< 0.28 s per note) spiccato, slower
    //    a stopped staccato; a short gate on a long note (< 0.18 s) too
    //  - otherwise detache
    const bool fast = b.predIoi < 0.28f, veryFast = b.predIoi < 0.11f;
    b.lenClass = !b.nHist || b.connected || duty > 0.9f ? 0
               : veryFast ? 3
               : (duty < 0.55f || b.predGate < 0.18f) ? (fast ? 3 : 2)
               : 1;
    // a rest after this note (only known inside a recognised pattern)
    const float gapPred = b.predIoi - b.predGate;
    b.phraseEnd = s.patLen && b.nHist && gapPred > 0.25f && gapPred > 0.5f * b.predIoi;
  }
  s.articEff = strArticResolve(s);                          // takes effect on this very note
  // bow energy: a phrase opens a little gentler and grows over its first
  // notes; rising lines lean in, falling lines relax; a new high point of
  // the phrase gets a little more
  // v1.36: more energetic -- a wider build-up over the first notes, lines
  // that clearly lean in / relax, a new high point that really arrives
  float e = 0.86f + 0.18f * (float)(b.idx < 4 ? b.idx : 4) / 4.0f;
  e += 0.022f * strClamp(interval, -7.0f, 7.0f);
  float vib = 1.0f;
  float att = 1.0f;
  float acc = 1.0f;
  bool newHigh = false;
  if (!newPhrase && semis > b.peak + 0.5f) { e += 0.10f; vib += 0.20f; acc *= 1.2f; b.peak = semis; newHigh = true; }
  // v1.36 adaptive: the player listens to how it is being played --
  //  - a note harder than the music around it is meant: more bow, a sharper
  //    attack and a real accent; a softer one is taken back further
  //  - notes coming faster than before drive the line forward; slowing
  //    down broadens it (less bow pressure, more singing vibrato)
  //    (the velocity part runs 6 ms later, in strBrainVel: the CV may
  //    arrive a moment after the gate)
  {
    if (!newPhrase && b.nHist >= 3 && ioi < 3.0f && b.ioiAvg > 0.05f) {
      const float r = b.ioiAvg / (ioi > 0.05f ? ioi : 0.05f);   // > 1: faster than before
      if (r > 1.12f) { e += 0.08f * strClamp(r - 1.0f, 0.0f, 1.0f); att *= 0.9f; }
      if (r < 0.88f) { e -= 0.04f; vib += 0.25f * strClamp(1.0f - r, 0.0f, 0.6f); }
    }
  }
  // big leaps: a more deliberate placement and an expressive arrival
  const float leap = interval < 0 ? -interval : interval;
  if (leap >= 5.0f) { att *= 1.10f; vib += 0.10f; }
  // repeated notes: alternate bows feel different (down a little heavier)
  if (!newPhrase && leap < 0.5f) e *= (b.idx & 1) ? 0.97f : 1.02f;
  if (newPhrase) att *= 1.25f;                               // the bow is placed, not thrown
  att *= s.attackChr;                                        // v1.35 character
  // vibrato intention from the note lengths: quick notes hardly any, long
  // notes the full vibrato (it then still grows while the note lasts)
  const float len = strClamp(b.nHist ? b.predIoi : b.ioiAvg, 0.05f, 3.0f);
  vib *= len < 0.22f ? 0.35f : (len < 0.5f ? 0.35f + 0.65f * (len - 0.22f) / 0.28f : 1.0f);
  // v1.34 vibrato as a reaction: a soft, long note arrived at by a leap up
  // gets the most vibrato; quick passages almost none (above)
  if (interval >= 3.0f && b.predIoi > 0.6f && s.velocity < 0.8f) vib += 0.30f;
  // v1.34 long-term arc: over 8 phrases the playing builds up and settles
  // again, so a repeated sequence sounds different the 4th time (deterministic)
  {
    static const float ARC[8] = { 0.95f, 0.98f, 1.00f, 1.03f, 1.06f, 1.08f, 1.02f, 0.97f };
    const float arc = ARC[b.phraseN & 7];
    const float am = 1.0f + (arc - 1.0f) * s.arcMul;
    e *= am; vib += 1.5f * (am - 1.0f);
  }
  // v1.34 bow planning: heavy beats (bar start / accents) on a down-bow and
  // a little weight; the notes in between alternate (with a natural retake)
  b.downBow = false;
  if (s.pulse && s.barPulses && b.nHist) {
    const float m = (float)(s.now - s.beatAnchor) / (float)s.pulse;
    const int mi = (int)(m + 0.5f);
    if (fabsf(m - (float)mi) < 0.25f && mi % s.barPulses == 0) {
      b.downBow = true;
      if (!s.backbeat) { e *= 1.0f + 0.05f * s.beatW; acc *= 1.0f + 0.25f * s.beatW; }
    }
    // v1.49 soul / funk: the weight goes on the backbeat (2 and 4)
    if (s.backbeat && s.barPulses >= 4 && (s.barPulses & 3) == 0 && fabsf(m - (float)mi) < 0.25f) {
      const int bl = s.barPulses / 4, k = (mi % s.barPulses);
      if (k % bl == 0 && ((k / bl) & 1)) { e *= 1.0f + 0.06f * s.beatW; acc *= 1.0f + 0.35f * s.beatW; }
    }
  }
  // v1.37: a short or normal note on a heavy beat / phrase start, not in a
  // fast passage, gets a bitten martele stroke; a phrase-ending note eases
  if ((b.downBow || newPhrase) && b.nHist && (b.lenClass == 1 || b.lenClass == 2) && b.predIoi >= 0.2f) {
    b.lenClass = 4; s.articEff = strArticResolve(s);
  }
  if (b.phraseEnd) { e *= 0.95f; vib += 0.15f; }
  // v1.37 tempo: fast notes are attacked crisper, slow ones placed
  att *= strClamp(sqrtf((b.nHist ? b.predIoi : 0.6f) / 0.5f), 0.65f, 1.15f);
  // v1.50 divisi follows the phrase, the way an arranger writes it: a phrase
  // starts close (2 parts), opens up note by note (a leap to a new high one
  // part more), the last note before a rest closes back to unison. Film
  // opens faster, soul stays warm (3+ parts), funk stabs are always full.
  {
    const uint8_t chr = s.model.chr;
    int d = newPhrase ? 2 : (int)b.density + (chr == CHR_FILM ? 2 : 1);
    if (newHigh && interval >= 3.0f) d++;                   // a leap to a new high opens it further
    if (b.phraseEnd) d = 1;
    if (chr == CHR_SOUL && d < 3) d = 3;
    if (chr == CHR_FUNK) d = b.phraseEnd ? 4 : 6;
    b.density = (uint8_t)(d < 1 ? 1 : (d > 6 ? 6 : d));
  }
  // expression depth (SPREAD on models without a layout to choose): 0 = a
  // neutral player, 1 = natural default, 2 = twice the shaping
  const float x = s.expr;
  b.energy = strClamp(1.0f + (e - 1.0f) * x, 0.60f, 1.45f);
  b.accent = strClamp(1.0f + (acc - 1.0f) * x, 0.5f, 2.5f);
  b.attackMul = strClamp(1.0f + (att - 1.0f) * x, 0.6f, 1.6f);
  b.vibIntent = strClamp(1.0f + (vib - 1.0f) * x, 0.15f, 1.6f);
  b.phraseStart = newPhrase;
  // history
  if (ioi < 3.0f) b.ioiAvg += (ioi - b.ioiAvg) * 0.3f;
  b.prevSemis = semis;
  if (b.idx < 255) b.idx++;
  b.onNow = s.now;
}

// v1.36: the velocity part of the interpretation, 6 ms after the gate (the
// velocity CV has settled by then): a note harder than the music around it
// gets more bow and a real accent, a softer one is taken back further
static inline void strBrainVel(StringsEngine &s) {
  StrBrain &b = s.brain;
  const float vel = strClamp(s.velocity, 0.0f, 1.3f);
  const float dv = b.velN ? vel - b.velAvg : 0.0f;
  b.velAvg = b.velN ? b.velAvg + (vel - b.velAvg) * 0.25f : vel;
  if (b.velN < 255) b.velN++;
  const float x = s.expr;
  const float ev = 1.0f + 0.30f * strClamp(dv, -0.5f, 0.5f) * x;
  float acc = dv > 0.12f ? 1.3f + 2.0f * (dv - 0.12f) : (dv < -0.12f ? 0.7f : 1.0f);
  acc = strClamp(1.0f + (acc - 1.0f) * x, 0.5f, 2.5f);
  b.energy = strClamp(b.energy * ev, 0.60f, 1.50f);
  b.accent = strClamp(b.accent * acc, 0.4f, 3.0f);
  // v1.50: a clearly harder note opens the chord one part, a softer one closes it
  if (dv > 0.15f && b.density < 6) b.density++;
  else if (dv < -0.15f && b.density > 1) b.density--;
  for (int i = 0; i < STR_VOICES; i++) {                    // players that already started
    StrVoice &v = s.v[i];
    if (!v.active || !v.gate || v.onset) continue;
    v.peT = b.energy;
    v.accent *= acc;
  }
}

// safety net before the DAC: a look-ahead limiter that only moves the gain
// when a peak would go past the ceiling (normally it does nothing)
template <typename L> static inline float strLimit(L &l, float x) {
  const float a = x < 0 ? -x : x;
  // hold every peak for as long as it is inside the look-ahead, then release
  if (a >= l.pk) { l.pk = a; l.hold = STR_LIM_LOOK; }
  else if (l.hold) l.hold--;
  else l.pk *= 0.99974f;
  const float gt = l.pk > STR_LIM_CEIL ? STR_LIM_CEIL / l.pk : 1.0f;
  l.g += (gt - l.g) * (gt < l.g ? 0.15f : 0.0005f);       // settles fully within the look-ahead
  const float y = l.d[l.w];
  l.d[l.w] = x;
  l.w = (uint8_t)((l.w + 1) % STR_LIM_LOOK);
  return y * l.g;
}

static inline float strAirHp(StrAir &a, int ch, float x) {
  for (int st = 0; st < 2; st++) {
    float *z = a.z[ch][st];
    const float y = a.b0 * x + z[0];
    z[0] = a.b1 * x - a.a1 * y + z[1];
    z[1] = a.b2 * x - a.a2 * y;
    x = y;
  }
  return x;
}

// gate: bow on (arco) / pluck on the rising edge (pizzicato)
static inline float stringsTick(StringsEngine &s, bool gate) {
  // ---- gate edges: every player gets a small onset delay in a section
  const StrModelDef &M = s.model;
  const bool solo = (M.ins == INS_SOLO_VIOLIN || M.ins == INS_SOLO_VIOLA || M.ins == INS_SOLO_CELLO);
  const bool trem = M.trem > 0 ? true : (M.trem == 0 ? false : s.tremolo);
  // ---- tempo: log every gate start (time + velocity); stringsTempo() finds
  //      the pulse, the ostinato pattern and the beat from it
  s.now++;
  if (s.sinceGate < 0xFFFFFFF0u) s.sinceGate++;
  // v1.42: triggers (< 8 ms) are held as notes of ~80 % of the expected length
  {
    const bool raw = gate;
    if (raw && !s.rawPrev) {
      s.rawOn = s.now;
      if (s.trigHold) { s.trigHold = 0; s.trigGap = true; }   // a new strike while holding: retrigger
    }
    if (!raw && s.rawPrev && s.now - s.rawOn < (uint32_t)(0.008f * STR_SR)) {
      const float len = s.brain.nHist ? s.brain.predIoi : (s.brain.ioiAvg > 0.05f ? s.brain.ioiAvg : 0.6f);
      s.trigHold = s.rawOn + (uint32_t)(strClamp(0.8f * len, 0.04f, 2.5f) * STR_SR);
    }
    s.rawPrev = raw;
    if (s.trigHold) { if (s.now < s.trigHold) gate = true; else s.trigHold = 0; }
    if (s.trigGap) { gate = false; s.trigGap = false; }      // one sample off, then the new note
  }
  if (gate && !s.gatePrev && s.sinceGate > (uint32_t)(0.03f * STR_SR)) {   // ignore bounces < 30 ms
    if (s.sinceGate > (uint32_t)(3.0f * STR_SR)) s.onN = 0;               // long pause: new rhythm
    // note length for the bowing: the last interval; free playing = normal bow
    s.noteDur = s.sinceGate < (uint32_t)(3.0f * STR_SR) ? (float)s.sinceGate / STR_SR : 0.6f;
    s.sinceGate = 0;
    s.onT[s.onW] = s.now; s.onV[s.onW] = s.velocity;
    s.onW = (uint8_t)((s.onW + 1) % STR_ONSETS);
    if (s.onN < STR_ONSETS) s.onN++;
    s.onCount++;
    if (s.onN == 1) s.beatAnchor = s.now;                     // the rhythm starts here (bar 1)
    // each new note gives the players a slightly staggered bow-stroke phase
    for (int i = 0; i < STR_VOICES; i++)
      s.v[i].tremPh = 0.25f + 0.01f * (float)i;
    strBrainNote(s);                                         // HAESE: how to play this note
    if (s.brain.downBow && s.trigOut != 2) s.trigOut = 1;     // v1.43: heavy beat -> DIV TRIG
  }
  if (!gate && s.gatePrev) { s.brain.offNow = s.now; s.brain.haveOff = true; if (s.brain.phraseEnd) s.trigOut = 2; }
  if (gate && s.sinceGate == (uint32_t)(0.006f * STR_SR)) strBrainVel(s);   // v1.36
  // the dynamic gate may still be rising at the edge: keep the peak of the first 10 ms
  if (s.sinceGate < (uint32_t)(0.01f * STR_SR) && s.onN) {
    const uint8_t last = (uint8_t)((s.onW + STR_ONSETS - 1) % STR_ONSETS);
    if (s.velocity > s.onV[last]) s.onV[last] = s.velocity;
  }
  if (s.sinceGate > (uint32_t)(4.0f * STR_SR)) { s.clockPeriod = 0; s.pulse = 0; s.patLen = 0; }   // clock stopped

  if (gate != s.gatePrev) {
    // v1.34 ensemble: player 1 (the concertmaster) leads, the others follow
    // a few ms later; at a phrase start they breathe together (much tighter)
    // v1.37: in fast passages a section plays tighter (players lock in)
    const float together = ((gate && s.brain.phraseStart) ? 0.4f : 1.0f) * strClamp(s.noteAhead / 0.4f, 0.3f, 1.0f);
    // v1.38 humanize: a player's own timing tendency plus a different
    // amount every note; the same for letting go (early / late releasers)
    for (int i = 0; i < STR_VOICES; i++) {
      StrVoice &v = s.v[i];
      const float j = 0.5f + 0.5f * strRand(s);
      const float r = gate ? 0.6f * v.hTime + 0.4f * j : 0.6f * v.hRel + 0.4f * j;
      v.onset = (solo || i == 0) ? 0
              : (uint32_t)((gate ? 0.004f + 0.030f * r * together : 0.002f + 0.020f * r) * M.tight * STR_SR);
      if (gate) v.onset += (uint32_t)(s.laid * STR_SR);      // v1.49: laid back (soul) -- the whole section
      if (gate && !solo && i > 0 && v.onset < (uint32_t)(0.003f * STR_SR)) v.onset = (uint32_t)(0.003f * STR_SR);   // v1.50: the new parts are set
      if (gate && !solo) v.hNoteT = 1.0f + 0.118f * M.tight * strRand(s);  // this note: +-1 dB
    }
    if (gate && !solo) strHumanizeMean(s, 1);
    s.gatePrev = gate;
  }

  const StrArticDef &A = STR_ARTIC[s.articEff < ART_COUNT ? s.articEff : (uint8_t)ART_LEGATO];
  const uint32_t strokeMax = (uint32_t)(A.stroke * STR_SR);
  float famBus[STR_FAMILIES]  = { 0, 0, 0, 0 };   // divisi players
  float sideBus[STR_FAMILIES] = { 0, 0, 0, 0 };   // v1.45: their places left / right
  float leadBus = 0.0f;                              // player 1
  uint8_t leadFam = s.v[0].family;

  for (int i = 0; i < STR_VOICES; i++) {
    StrVoice &v = s.v[i];
    if (!v.active) continue;

    // v1.48: in an ensemble every player's string runs at half the sample
    // rate (23.8 kHz, harmonics up to ~12 kHz; the players take turns, so
    // the load is even) and is interpolated back; the bodies, the
    // resonance and the air stay at the full rate. A soloist runs at full rate.
    const int h = solo ? 1 : 2;
    if (h == 2 && ((s.now + (uint32_t)i) & 1u)) {
      const float played = v.outHold;                        // between two steps (see below)
      v.hist[v.hw] = played;
      v.hw = (uint16_t)((v.hw + 1) & (STR_HIST - 1));
      const float heard = v.hist[(v.hw - 1u - v.seatDel) & (STR_HIST - 1)];   // v1.49: from the player's seat
      if (i == 0) leadBus = heard;
      else      { famBus[v.family] += heard; sideBus[v.family] += heard * v.panOff; }
      continue;
    }

    // this player's gate (after the onset delay)
    bool edge = false;                                       // v1.46: refresh the constants after it
    if (v.jumpWin) v.jumpWin = v.jumpWin > h ? (uint16_t)(v.jumpWin - h) : 0;
    if (v.onset) v.onset = v.onset > (uint32_t)h ? v.onset - (uint32_t)h : 0;
    else if (v.gate != gate) {
      v.gate = gate; edge = true;
      if (!gate) {
        v.relN = 0;
        // short notes (fast tempo) and martele: the bow stops on the string,
        // a short bite and the string is damped; long notes: the bow lifts
        // off with a whisper, the string rings on, slower taper for longer notes
        v.relStop = A.mode == MODE_BOW && !s.brain.phraseEnd && (s.noteAhead < 0.35f || s.articEff == ART_MARTELE);
        const float releaseEnergy = 0.75f + 0.25f * strClamp(v.vel, 0.0f, 1.0f);
        // Ease the bow away; the string and body then keep their own decay.
        float tau = v.relStop ? (0.065f + 0.025f * (1.0f - releaseEnergy))
                              : strClamp(0.16f + 0.10f * s.noteAhead, 0.16f, 0.32f);
        if (s.brain.phraseEnd && !v.relStop) tau *= 1.6f;    // v1.37: the end of a phrase rings out
        v.relHum = strRand(s);                               // v1.60: no two releases quite alike
        tau *= 1.0f + 0.12f * v.relHum;
        if (v.family == FAM_CELLO) tau *= 1.18f;
        else if (v.family == FAM_BASS) tau *= 1.25f;
        v.relK = 1.0f / (tau * STR_SR);
        v.relRamp = 0.0f;                                     // the bow slows down gently, no kink
        if (s.fall > 0.0f && s.brain.phraseEnd && A.mode == MODE_BOW && v.env > 0.1f)   // v1.49: the phrase falls off
          v.bendRate = -s.fall * 100.0f / (0.25f * STR_SR) * (0.8f + 0.4f * (0.5f + 0.5f * strRand(s)));
        if (v.env > 0.1f && A.mode == MODE_BOW) {
          const float releaseDyn = 0.45f + 0.30f * strClamp(v.vel, 0.0f, 1.0f);
          // v1.60: softer (it stuck out), and it varies from note to note
          v.tran += (v.relStop ? 0.0015f : 0.0009f) * releaseDyn * (0.70f + 0.30f * (0.5f + 0.5f * strRand(s)));
        }
      }
      if (gate) {
        v.fingerOff = false;
        const bool continuing = (A.legato || s.brain.connected) && v.env > 0.05f;   // same bow
        v.ringLoss = v.ringNext;
        if (continuing && !v.fingerOff) strFingerMove(s, v, v.lenNext, v.openNext);   // slide or cross
        else { v.lenTarget = v.lenNext; v.openLen = v.slideOpen = v.openNext; }
        v.peT = s.brain.energy;                                // phrase shaping, also on tied notes
        if (continuing) { v.vibGrow *= 0.7f; v.vibIntent = 0.5f * (v.vibIntent + s.brain.vibIntent); }
        if (continuing) v.tran += 0.006f * (0.55f + 0.45f * strClamp(v.vel, 0.0f, 1.0f)); // quiet finger / bow change
        if (!continuing) {
          v.strokeN = 0;
          v.vel = strClamp(s.velocity, 0.0f, 1.3f);             // dynamic gate: how hard this note
          // v1.34.1: the gate opens while the CV is still rising (a sequencer
          // step, a slewed or enveloped CV): the velocity is the peak of the
          // first 25 ms, not the level at the threshold
          v.velWin = (uint16_t)(STR_VEL_WIN * STR_SR);
          // Natural default: establish stable stick-slip gradually. Cello and
          // bass respond more slowly; velocity and articulation shape the time.
          const float familyTau = (v.family == FAM_CELLO) ? 0.090f
                                : (v.family == FAM_BASS) ? 0.105f : 0.075f;
          const float articulationTau = strClamp(0.90f - 55.0f * A.attack, 0.48f, 1.0f);
          const float dynamicTau = 1.18f - 0.32f * strClamp(v.vel, 0.0f, 1.0f);
          const float attackTau = strClamp(familyTau * articulationTau * dynamicTau * s.brain.attackMul, 0.025f, 0.16f);
          v.vibIntent = s.brain.vibIntent; v.vibGrow = 0.0f; v.relRamp = 1.0f;
          v.vibGrowK = 1.0f / (strClamp(1.1f * s.noteAhead, 0.3f, 1.4f) * STR_SR);   // v1.37: develops over the note
          v.attackK = 1.0f / (attackTau * STR_SR);
          v.bendRate = 0.0f;                                  // v1.49: scoop into a long note (soul)
          v.bend = (s.scoop > 0.0f && A.mode == MODE_BOW && s.noteAhead > 0.35f) ? -s.scoop * (0.7f + 0.3f * (0.5f + 0.5f * strRand(s))) : 0.0f;
          // bow speed from the note length: short notes (fast tempo) fast bow,
          // long notes slow bow (0.6 s = normal)
          // v1.34: from the look-ahead (this note's expected length), so the
          // player divides the bow: a long note starts slower, a short one faster
          v.bowMul = strClamp(sqrtf(0.6f / strClamp(s.noteAhead, 0.05f, 4.0f)), 0.6f, 1.6f)
                   * (solo ? 1.0f : 1.0f + 0.06f * M.tight * strRand(s));   // v1.38: every player bows a bit differently
          // section players start at different points of their bow, so their
          // bow changes on long notes are spread out (player 1 starts fresh)
          v.bowUsed = (solo || i == 0) ? 0.0f : 0.35f * (0.5f + 0.5f * strRand(s)); v.turn = 0;
          // the string alone gives a slow bow more level than a player would:
          // slow ~-2 dB, fast ~+2 dB against a normal bow (measured)
          v.bowGain = v.bowMul < 1.0f ? 1.0f - 0.96f * (1.0f - v.bowMul) : 1.0f;
          v.slMul = powf(v.bowMul, -0.6f);                     // the same Schelleng scaling per note
          v.slBase = s.slope * v.slMul * v.atSl + v.pressOffs * 4.0f - 0.6f * (v.vel - 1.0f);
          v.accent = A.accent * M.accent * STR_VEL_ACC(v.vel) * s.brain.accent;
          // swell: long notes start soft and grow over ~1/3 of their expected
          // length (at most the model's swell time), short notes do not swell
          v.swell = (M.swell > 0 && s.noteAhead > 0.5f) ? 0.3f : 1.0f;
          v.swK = 1.0f / (strClamp(fminf(M.swell, 0.33f * s.noteAhead), 0.05f, 3.0f) * STR_SR);
          // noise transient: scratch / snap / click, a bit different every time
          const float transientDynamics = (0.28f + 0.42f * strClamp(v.vel, 0.0f, 1.0f))
                                        * (0.78f + 0.22f * s.pressure)
                                        * (0.85f + 0.30f * (0.5f + 0.5f * strRand(s)));
          v.tran = STR_ARTIC_SCRATCH[s.articEff < ART_COUNT ? s.articEff : (uint8_t)ART_LEGATO]
                 * (0.7f + 0.3f * (0.5f + 0.5f * strRand(s))) * transientDynamics;
          // The onset noise now follows note dynamics, with a lower ceiling;
          // bow attacks are especially restrained while pluck character remains.
          if (A.mode == MODE_BOW) v.tran *= 0.025f;
          if ((s.brain.phraseStart || s.brain.downBow) && A.mode == MODE_BOW) v.dir = 1.0f;   // phrase start / heavy beat: down-bow
          else if (A.alternate) v.dir = -v.dir;               // up-bow / down-bow
          // A legato finger change keeps the current string length and slides to the new pitch.
          // Detached/retriggered notes start directly at their target pitch.
          if (!continuing || v.env < 0.05f) { v.len = v.slFrom = v.slTo = v.lenTarget; v.slPos = 1e9f; v.jumpWin = (uint16_t)(0.008f * STR_SR); }
          v.vibAmt = 0;                                       // vibrato starts later:
          // v1.37: the straight tone before the vibrato follows the note length
          v.vibDelay = (uint32_t)(strClamp(0.22f * s.noteAhead, 0.04f, 0.18f) * (1.0f + 0.3f * strRand(s)) * STR_SR);
          v.vibWarm = 0.75f;                                  // then slower and narrower at first
          v.fingerLen = v.lenTarget;
          if (A.mode == MODE_PLUCK) {                         // pizzicato
            v.pluck = true; v.pluckN = 0;
            // harder pluck = shorter, brighter finger contact
            v.pluckLen = (uint32_t)(v.len * 0.25f * (1.35f - 0.55f * strClamp(s.velocity, 0.0f, 1.3f))) + 2;
            v.pluckAmp = 0.5f;
          } else if (A.mode == MODE_STRIKE) {                 // col legno: wood tap
            v.pluck = true; v.pluckN = 0;
            v.pluckLen = 12; v.pluckAmp = 1.2f;
          }
        }
      }
    }
    if (edge) { strVoiceConst(s, v); v.blk = (uint8_t)((i >> 1) % STR_BLK); }   // v1.76: players sharing a tick (half rate: same parity) get different block ticks   // v1.67: players do their block work in different ticks (no CPU spike when all start together)
    if (v.velWin) {                                          // catch the velocity peak
      v.velWin = v.velWin > h ? (uint16_t)(v.velWin - h) : 0;
      const float vn = strClamp(s.velocity, 0.0f, 1.3f);
      if (vn > v.vel) { v.accent *= STR_VEL_ACC(vn) / STR_VEL_ACC(v.vel); v.vel = vn; strVoiceConst(s, v); }
    }

    // ---- v1.47: everything that moves slowly (bow envelope, glide, vibrato,
    //      phrase energy, bow changes, tremolo) is worked out once every 4
    //      samples (84 us); the string length and the bow speed are then
    //      ramped linearly sample by sample, so nothing steps. The string
    //      itself (delay lines, friction, noise) still runs every sample.
    if (v.blk == 0) {
      v.blk = STR_BLK;
      const int nS = STR_BLK * h;                            // samples in this block
      const float n4 = (float)nS;
      #define STR_K4(k) strKn((k), h)
      v.strokeN += nS;
      // finger travel (speed from stringsControl)
      if (v.lenTarget != v.slTo) {
        const float d = v.lenTarget / v.slTo;
        if (d > 0.9774f && d < 1.0231f) {                  // < 0.4 semitone: drift / CV fine moves
          v.slTo = v.lenTarget;                            // (a move in progress lands there)
        } else {                                           // a new move: S-curve from where the finger is
          v.slFrom = v.len; v.slTo = v.lenTarget; v.slPos = 0.0f;
          const float rr = v.slTo / v.slFrom;
          v.slLog = (rr > 1.0231f || rr < 0.9774f) ? 1.0f : 0.0f;   // audible travel (> 0.4 semitone)
        }
      }
      bool travel = false;
      if (v.slPos < v.glideT) {
        v.slPos += n4;
        const float u = v.slPos < v.glideT ? v.slPos / v.glideT : 1.0f;
        v.len = v.slFrom + (v.slTo - v.slFrom) * (u * u * (3.0f - 2.0f * u));   // (in length: within an octave close to the pitch curve)
        travel = v.slLog != 0.0f;
      } else {
        v.len += (v.slTo - v.len) * STR_K4(0.0021f);       // fine moves: follow in ~10 ms
      }
      v.slideAmt += ((travel ? 1.0f : 0.0f) - v.slideAmt) * STR_K4(0.0021f);
      // bow envelope: attack per articulation, release ~60 ms; staccato and
      // spiccato lift the bow after a fixed stroke even if the gate stays high
      bool bowing = v.gate && A.mode == MODE_BOW;
      if (bowing && strokeMax && v.strokeN > strokeMax) bowing = false;
      if (bowing) v.env += (1.0f - v.env) * STR_K4(v.attackK);
      else {
        v.relRamp += (1.0f - v.relRamp) * (0.001f * n4);
        const float strokeRelease = (strokeMax ? 0.0022f : v.relK) * v.relRamp;
        v.env -= v.env * STR_K4(strokeRelease);
      }
      v.bowingB = bowing;
      if (!v.gate) {
        const uint32_t before = v.relN;
        if (v.relN < 0xFFFFFFF0u) v.relN += nS;
        // the finger lifts after ~0.18 s of release: the open string rings on
        const uint32_t at = (uint32_t)((0.18f + 0.045f * v.relHum) * STR_SR);   // v1.60: ~0.14 ... 0.23 s
        if (!v.fingerOff && !v.relStop && A.mode == MODE_BOW && before < at && v.relN >= at
            && v.openLen > v.len * 1.03f) {
          v.fingerOff = true;
          v.len = v.lenTarget = v.fingerLen = v.openLen;
          v.slFrom = v.slTo = v.openLen; v.slPos = 1e9f;
          v.tran += 0.0006f * (0.55f + 0.45f * strClamp(v.vel, 0.0f, 1.0f)) * (0.6f + 0.4f * (0.5f + 0.5f * v.relHum));
        }
      }
      v.restingB = !v.gate && v.relStop && v.relN < (uint32_t)(0.5f * STR_SR);
      { const float d = A.accentDecay, d2 = d * d, d4 = d2 * d2; v.accent *= h == 2 ? d4 * d4 : d4; }
      v.pe += (v.peT - v.pe) * (0.0003f * n4);              // phrase energy glides (~70 ms)
      if (v.gate && v.vibGrow < 1.0f) v.vibGrow += v.vibGrowK * n4;   // vibrato develops over the note
      v.swell += (1.0f - v.swell) * STR_K4(v.swK);
      v.fingerLen = v.len;
      // vibrato: starts after a straight tone, then warms up; every cycle a
      // slightly different rate and width (a human hand)
      if (v.vibDelay) {
        v.vibDelay = v.vibDelay > (uint32_t)nS ? v.vibDelay - nS : 0;
        if (!v.vibDelay) { v.vs = 0.0f; v.vc = -1.0f; }    // v1.61: the vibrato starts with a rise in pitch (Horii)
      }
      else v.vibWarm += (1.0f - v.vibWarm) * (0.00004f * n4);
      if (v.vs >= 0.0f && v.vibPrevS < 0.0f) {
        v.jitRT = 1.0f + 0.04f * strRand(s);
        v.jitDT = 1.0f + 0.15f * strRand(s);
      }
      v.vibPrevS = v.vs;
      v.jitR += (v.jitRT - v.jitR) * (0.0004f * n4);
      v.jitD += (v.jitDT - v.jitD) * (0.0004f * n4);
      const float vk = v.vibK * v.jitR * v.vibWarm * n4;
      v.vs += vk * v.vc;
      v.vc -= vk * v.vs;
      const float vibTarget = (s.vibrato && (v.gate || (v.env > 0.05f && !v.fingerOff)) && A.mode == MODE_BOW && !v.vibDelay)
                            ? v.vibC * v.jitD * (0.4f + 0.6f * v.vibWarm) * (0.5f + 0.5f * v.vibGrow) : 0.0f;
      v.vibAmt += (vibTarget - v.vibAmt) * (0.00007f * n4);
      const float vibShape = v.vs + 0.12f * (2.0f * v.vs * v.vc) + 0.15f;   // v1.61: centre ~2-5 cents flat (as measured), was ~2x that
      const float vibRel = v.vibAmt * 100.0f;
      v.rollB = vibRel * (v.vc < 0 ? -v.vc : v.vc);
      // the string length at the end of this block: ramp towards it
      if (v.bendRate != 0.0f) { v.bend += v.bendRate * n4; if (v.bend < -s.fall * 100.0f) { v.bend = -s.fall * 100.0f; v.bendRate = 0.0f; } }
      else if (v.bend != 0.0f) { v.bend *= 1.0f - n4 * (1.0f / (0.06f * STR_SR)); if (v.bend > -0.5f) v.bend = 0.0f; }   // a scoop settles in ~60 ms
      const float Lend = v.len * (1.0f + v.vibAmt * vibShape * (1.0f - 0.85f * v.slideAmt)) * (1.0f - v.bend * 0.000578f);   // v1.60: vibrato rests while the finger travels
      v.dL = (Lend - v.Lcur) * (1.0f / STR_BLK);           // per step
      v.betaB = s.beta * (0.8f + 0.2f * v.bowMul);
      // bow speed at the end of this block
      float bvEnd = 0.0f;
      if (bowing || v.env > 0.001f || v.restingB) {
        const float bowDirection = (v.dir > 0.0f) ? 1.005f : 0.995f;
        bvEnd = v.bvC * v.env * v.swell * (1.0f + v.accent) * v.dir * bowDirection * v.pe;
        // long notes: when the bow runs out the player changes bow: slows
        // down, turns (scratch) and speeds up again, ~90 ms. Every player has
        // their own bow length, so a section changes bow at different times
        if (bowing && !trem && !strokeMax) {
          v.bowUsed += v.bowMul * (0.4f + 0.6f * s.speed) * v.env * v.bowLenInv * n4;
          if (v.bowUsed >= 1.0f && !v.turn) { v.turn = (uint32_t)(0.09f * STR_SR); v.bowUsed = 0.0f; }
        }
        if (v.turn) {
          const uint32_t T = (uint32_t)(0.09f * STR_SR), half = T / 2;
          const float x = (float)v.turn / (float)T;                     // 1 -> 0
          bvEnd *= 0.3f + 0.7f * fabsf(cosf(3.14159265f * x));          // slow down, turn, speed up
          const uint32_t nt = v.turn > (uint32_t)nS ? v.turn - nS : 0;
          if (v.turn > half && nt <= half) { v.dir = -v.dir; v.tran += 0.012f * (0.45f + 0.55f * strClamp(v.vel, 0.0f, 1.0f)); }
          v.turn = nt;
        }
        // tremolo: the bow alternates quickly, synced to the tempo
        if (trem) {
          v.tremPh += v.tremInc * n4;
          if (v.tremPh >= 1.0f) v.tremPh -= 1.0f;
          float tri = 4.0f * (v.tremPh < 0.5f ? v.tremPh : 1.0f - v.tremPh) - 1.0f;
          tri *= 3.0f;
          tri = strClamp(tri, -1.0f, 1.0f);
          const float sg = tri >= 0 ? 1.0f : -1.0f;
          if (sg != v.tremPrev) { v.tran += 0.025f * (0.5f + 0.5f * strClamp(v.vel, 0.0f, 1.0f)); v.tremPrev = sg; }   // bow change scratch
          bvEnd *= tri;
        }
        bvEnd *= 1.0f + 0.04f * vibRel * v.vc;              // the bow arm moves with the hand
      }
      v.dBv = (bvEnd - v.bvCur) * (1.0f / STR_BLK);       // per step
      // bow force for the friction (the accent bites in with extra pressure)
      const float bowPressure = (v.dir > 0.0f) ? 0.998f : 1.002f;
      v.slB = (v.slBase - 2.5f * v.accent * A.bite) * bowPressure;
      // v1.60: a player lightens the bow as it slows at the release (the
      // same force on a slowing bow crunches: raucous slips = the release
      // click). Force follows the bow speed down, each release a bit its own
      if (!v.gate && A.mode == MODE_BOW)
        v.slB /= strClamp(v.env, (v.relStop ? 0.3f : 0.25f) + 0.05f * v.relHum, 1.0f);
      v.liftB = (!v.gate && !v.relStop && A.mode == MODE_BOW) ? strClamp(v.env * 4.0f, 0.0f, 1.0f) : 1.0f;
      #undef STR_K4
    }
    v.blk--;
    v.Lcur += v.dL;
    v.bvCur += v.dBv;

    float L = h == 2 ? v.Lcur * (0.5f * s.fmInv) + s.halfCorr : v.Lcur * s.fmInv;   // v1.40 pitch FM; v1.48 in steps
    if (L > (float)(STR_NECK_LEN - 8)) L = (float)(STR_NECK_LEN - 8);
    if (L < 8.0f) L = 8.0f;

    // bow position splits the string: bridge side beta, nut side 1 - beta
    float lb = L * v.betaB * s.fmPos;
    if (lb > (float)(STR_BRIDGE_LEN - 4)) lb = (float)(STR_BRIDGE_LEN - 4);
    if (lb < 1.5f) lb = 1.5f;
    const float ln = L - lb;

    const float bridgeOut = strRead(v.bridge, STR_BRIDGE_LEN - 1, v.bw, lb);
    const float neckOut   = strRead(v.neck,   STR_NECK_LEN - 1,   v.nw, ln);

    // bridge reflection with a gentle lowpass (string losses)
    v.lp += (bridgeOut - v.lp) * (h == 2 ? 1.0f - (1.0f - s.bridgeK) * (1.0f - s.bridgeK) : s.bridgeK);
    float loss = (v.env > 0.02f) ? s.loss : v.ringLoss;
    if (!v.gate && v.relStop && v.ringLoss > 0.8f) {        // bow resting on the string
      // v1.60: the damping comes in gradually as the bow settles (it used
      // to switch at once: a step in the string's reflection = a click)
      const float e = v.env > 0.3f ? 1.0f : v.env * (1.0f / 0.3f);
      loss = 0.8f + (s.loss - 0.8f) * e * e;
    }
    const float bridgeRefl = -v.lp * loss;
    const float nutRefl    = -neckOut;
    const float stringVel  = bridgeRefl + nutRefl;

    float newVel = 0.0f;
    if (v.bowingB || v.env > 0.001f || v.restingB) {
      const float bv = v.bvCur * s.fmBow;                    // v1.40: bow FM (audio rate)
      const float nz = strNoise(v.nrng) * (h == 2 ? 0.7071f : 1.0f);   // the same noise density at half rate
      // the noise comes with the slip: when the string slides under the
      // hair (once per period), not as constant hiss
      const float dv = bv - stringVel + nz * s.bowNoise * (0.35f + 1.6f * v.slip) * (1.0f + 2.5f * v.rollB) * (bv < 0 ? -bv : bv);
      float sl = v.slB * s.fmPress;
      if (sl < STR_SL_MIN) sl = STR_SL_MIN;
      float t = dv * sl + 0.001f;
      t = (t < 0 ? -t : t) + 0.75f;
      t = t * t; t = t * t;                                  // ^4
      float f = 1.0f / t;
      if (f > 1.0f) f = 1.0f;
      newVel = dv * f * v.liftB;                             // lifting off
      v.slip += ((1.0f - f) - v.slip) * (h == 2 ? 0.75f : 0.5f);
    }
    if (v.pluck) {                                           // pizzicato / col legno pulse
      if (v.pluckN < v.pluckLen) {
        const float x = (float)v.pluckN / (float)v.pluckLen;
        newVel += v.pluckAmp * (0.3f + 0.7f * v.vel) * (1.0f - x) * (x < 0.15f ? x / 0.15f : 1.0f);
        v.pluckN += (uint32_t)h;
      } else v.pluck = false;
    }

    // noise transient: ~12 ms, part goes into the string, part is heard directly
    float tr = 0.0f;
    if (v.tran > 0.002f) {
      const float nz = strNoise(v.nrng);
      tr = nz * v.tran * s.transient;
      const float td = (A.mode == MODE_STRIKE) ? 0.990f : 0.9982f;   // wood click shorter
      v.tran *= h == 2 ? td * td : td;
      newVel += tr * (h == 2 ? 0.0354f : 0.025f);            // the same energy at half rate
    }
    v.neck[v.nw]   = bridgeRefl + newVel;
    v.bridge[v.bw] = nutRefl + newVel;
    v.nw = (v.nw + 1) & (STR_NECK_LEN - 1);
    v.bw = (v.bw + 1) & (STR_BRIDGE_LEN - 1);

    // radiated transient: highpassed so it is a scratch, not a thump
    // radiated scratch: band-passed (~1.5 ... 6 kHz) like hair on rosin, not hiss
    float trHp = 0.0f;
    if (tr != 0.0f || v.tranHp != 0.0f || v.tBp1 != 0.0f) {          // v1.67: nothing to do between scratches
      v.tranHp += (tr - v.tranHp) * (h == 2 ? 0.7975f : 0.55f);   // lowpass ~6 kHz
      v.tBp1 += (v.tranHp - v.tBp1) * (h == 2 ? 0.3276f : 0.18f); // minus lowpass ~1.5 kHz
      trHp = v.tranHp - v.tBp1;
      if (tr == 0.0f && fabsf(v.tranHp) + fabsf(v.tBp1) < 1e-7f) v.tranHp = v.tBp1 = 0.0f;
    }
    // louder notes sound brighter: tilt the radiated sound with the velocity
    const float tilt = v.tiltC;                             // fast bow a bit brighter
    // v1.65: the bow drags the string sideways at the attack: a one-sided
    // push slower than the note itself. The bridge passes it, a body does not
    // radiate it -- it was the low 'plop' on every gate (cello / bass worst).
    // Taken out per player, 12 dB/oct below a third of its own pitch
    // (the fundamental -0.9 dB)
    const float dk = h == 2 ? 2.0f * v.dcK : v.dcK;
    v.dcLp += (bridgeOut - v.dcLp) * dk;
    const float b1 = bridgeOut - v.dcLp;
    v.dcLp2 += (b1 - v.dcLp2) * dk;
    const float radiated = (b1 - v.dcLp2) + (bridgeOut - v.prevB) * tilt + trHp * 0.018f;
    v.prevB = bridgeOut;
    // dynamics: the string alone follows the bow speed unevenly from note to
    // note; a player also uses force and contact point, so the note level
    // follows the dynamic gate too (1 = no dynamic gate = unchanged)
    const float dyn = v.dynC * (1.0f - v.slDip * v.slideAmt);   // v1.60: the bow lightens a little during an audible shift
    float played = radiated * dyn;
    if (h == 2) {
      // the half-rate string is a little darker and fuller than at full
      // rate (measured against v1.47): a gentle high shelf brings the
      // 1 ... 12 kHz back (+1 dB at 2 kHz, +5 dB at 10 kHz)
      const float eq = (played + 0.55f * (played - v.eqPrev)) * 0.84f;
      v.eqPrev = played; played = eq;
      // 4-point (cubic) midpoint interpolation, 1.5 steps late: flat up to
      // ~10 kHz and far fewer images above than a straight line
      v.o3 = v.o2; v.o2 = v.outPrev; v.outPrev = v.outCur; v.outCur = played;
      played = (9.0f * (v.o2 + v.outPrev) - v.o3 - v.outCur) * (1.0f / 16.0f);   // between o2 and outPrev
      v.outHold = v.outPrev;                                // the next sample: the step value itself
    }
    v.hist[v.hw] = played;                                  // v1.47: for a doubler of this player
    v.hw = (uint16_t)((v.hw + 1) & (STR_HIST - 1));
    // v1.49: each section player is heard from its own seat: 0 ... ~2.5 ms
    // further away (front desk first), so every player has its own phase
    const float heard = solo ? played : v.hist[(v.hw - 1u - v.seatDel) & (STR_HIST - 1)];
    if (i == 0) leadBus = heard;                             // force on the bridge
    else      { famBus[v.family] += heard; sideBus[v.family] += heard * v.panOff; }
  }
  // ---- v1.47 doublers: a delayed copy of a real player (its own timing,
  //      a drifting delay = a few cents of intonation, its own level and
  //      place), through the same family body
  for (int i = 1; i < STR_VOICES; i++) {
    StrVoice &v = s.v[i];
    if (!v.dbl) continue;
    const StrVoice &src = s.v[v.dblSrc];
    const float x = strRead(src.hist, STR_HIST - 1, src.hw, v.dDel) * v.dGG;   // v1.70: delay / level set at control rate
    famBus[v.family] += x; sideBus[v.family] += x * v.panOff;
  }

  // v1.69 desk partners (written before player 1 joins the bus: it has its own desk partner among the players)
  if (s.deskGain > 0.001f) {
    for (int f = 0; f < STR_FAMILIES; f++) {
      const float x = famBus[f] + (f == leadFam && !solo ? leadBus : 0.0f);
      s.fh[f][s.fhw] = x;
      if (!((s.famUsed >> f) & 1)) continue;
      // the second desk of every part: delayed, drifting, on the other side
      const float a = strRead(s.fh[f], STR_HIST - 1, s.fhw, s.deskDel[f][0]) * (s.deskG[f][0] * s.deskGain);
      famBus[f] += 0.8f * a;
      sideBus[f] += (f & 1 ? 0.45f : -0.45f) * a;
    }
    s.fhw = (uint16_t)((s.fhw + 1) & (STR_HIST - 1));
  }

  // v1.47: in an ensemble player 1 sits in its section: it shares the
  // section's body and sympathetic strings (saves a body and a set of
  // resonating strings); only a soloist has a body of its own
  if (!solo) {
    famBus[leadFam] += leadBus; sideBus[leadFam] += leadBus * s.v[0].panOff;
    leadBus = 0.0f;
  }
  // ---- sympathetic resonance: the open strings ring along through the bridge
  {
    if (solo) leadBus += strSymTick(s.sym[0], leadBus);
    float d = 0.0f;
    for (int f = 0; f < STR_FAMILIES; f++) d += famBus[f];
    famBus[s.sym[1].fam] += strSymTick(s.sym[1], d);
  }

  // ---- bodies: player 1 through its own body, the divisi players through
  //      one body per family that is playing. Bodies are linear, so
  //      full mix = lead + divisi.
  float lead = 0.0f;
  if (solo) {
    leadBus = strHp2(s.hpS[STR_FAMILIES], s.hpA[leadFam], leadBus);
    StrMode *m = s.bodyLead[leadFam];
    float y = leadBus * s.bodyDirect[leadFam];
    for (int k = 0; k < STR_BODY_MODES; k++) {
      const float yy = m[k].a1 * m[k].y1 - m[k].a2 * m[k].y2 + m[k].g * leadBus;
      m[k].y2 = m[k].y1;
      m[k].y1 = yy;
      y += yy;
    }
    s.famLpLead[leadFam] += (y - s.famLpLead[leadFam]) * s.famLpK[leadFam];
    lead = s.famLpLead[leadFam];
  }
  // v1.67: the family chain (radiation highpass, presence peak, body,
  // top roll-off, stereo spread) runs at half rate on the average of each
  // sample pair, its output interpolated -- the bodies end at 3.3 kHz, the
  // "air" band above 9.5 kHz is still taken at the full rate. Same sound,
  // about half of this work.
  float divL, divR, airL = 0.0f, airR = 0.0f;
  for (int f = 0; f < STR_FAMILIES; f++) {
    const float p = s.famPan[f], x = famBus[f];
    airL += x * (p > 0.0f ? 1.0f - p : 1.0f);
    airR += x * (p < 0.0f ? 1.0f + p : 1.0f);
  }
  s.fph ^= 1;
  if (s.fph) {
    for (int f = 0; f < STR_FAMILIES; f++) { s.fAcc[f] = famBus[f]; s.sAcc[f] = sideBus[f]; }
    divL = 0.5f * (s.dLp + s.dLc); divR = 0.5f * (s.dRp + s.dRc);
  } else {
    float nL = 0.0f, nR = 0.0f;
    for (int f = 0; f < STR_FAMILIES; f++) {
      StrMode *m = s.body[f];
      float x = 0.5f * (s.fAcc[f] + famBus[f]);
      const float sd = 0.5f * (s.sAcc[f] + sideBus[f]);
      if (x != 0.0f || fabsf(s.hpS[f][3]) > 1e-9f) x = strHp2(s.hpS[f], s.hpAh[f], x);   // v1.59: no plop
      if (!solo && x == 0.0f && !((s.famUsed >> f) & 1)) {
        s.pkX1[f] = s.pkX2[f] = s.pkY1[f] = s.pkY2[f] = 0.0f;
      } else if (!solo) {
        // v1.48: the half-rate strings lose a little presence around 2 kHz:
        // a peak (+4 dB at 2.2 kHz, Q 0.8) per section gives it back
        // (v1.67: the same filter designed for the half rate)
        static const float b0 = 1.12523f, b1 = -1.31432f, b2 = 0.44678f, a1 = -1.31432f, a2 = 0.57201f;
        const float y = b0 * x + b1 * s.pkX1[f] + b2 * s.pkX2[f] - a1 * s.pkY1[f] - a2 * s.pkY2[f];
        s.pkX2[f] = s.pkX1[f]; s.pkX1[f] = x; s.pkY2[f] = s.pkY1[f]; s.pkY1[f] = y;
        x = y;
      }
      // skip bodies nobody plays on, once they have rung out
      if (!((s.famUsed >> f) & 1)) {
        const float e = m[0].y1 * m[0].y1 + m[1].y1 * m[1].y1 + m[2].y1 * m[2].y1;
        if (e < 1e-12f && sd == 0.0f) continue;
      }
      float y = x * s.bodyDirect[f];
      for (int k = 0; k < STR_BODY_MODES; k++) {
        const float yy = m[k].a1 * m[k].y1 - m[k].a2 * m[k].y2 + m[k].g * x;
        m[k].y2 = m[k].y1;
        m[k].y1 = yy;
        y += yy;
      }
      s.famLp[f] += (y - s.famLp[f]) * s.famLpKh[f];            // top end roll-off
      // v1.45 stereo: the family at its place, its players spread around it
      // (balance law: the centre keeps full level in both outputs)
      const float p = s.famPan[f];
      s.sideLp[f] += (sd * s.bodyDirect[f] - s.sideLp[f]) * s.famLpKh[f];
      nL += s.famLp[f] * (p > 0.0f ? 1.0f - p : 1.0f) - s.sideLp[f];
      nR += s.famLp[f] * (p < 0.0f ? 1.0f + p : 1.0f) + s.sideLp[f];
    }
    s.dLp = s.dLc; s.dLc = nL; s.dRp = s.dRc; s.dRc = nR;
    divL = s.dLp; divR = s.dRp;
  }
  const float lp = s.leadPan;
  const float gLl = lp > 0.0f ? 1.0f - lp : 1.0f, gLr = lp < 0.0f ? 1.0f + lp : 1.0f;
  // air: the top octave of the raw strings on top of the bodies
  const float air = s.air * (s.mute ? 0.25f : 1.0f);
  float outL = lead * gLl + divL + strAirHp(s.airF, 0, leadBus * gLl + airL) * air;
  float outR = lead * gLr + divR + strAirHp(s.airF, 1, leadBus * gLr + airR) * air;
  s.xf += (s.xfTarget - s.xf) * (s.xfTarget < s.xf ? 0.0042f : 0.0021f);   // ~5 ms out, ~10 ms in
  outL *= s.level * s.xf;
  outR *= s.level * s.xf;

  // DC blocking per jack (right = DIVISI OUT, left = SAMPLE OUT)
  s.dc2y = outR - s.dc2x + 0.9995f * s.dc2y;
  s.dc2x = outR;
  s.dcy = outL - s.dcx + 0.9995f * s.dcy;
  s.dcx = outL;
  float yL = s.dcy * STR_OUT_GAIN, yR = s.dc2y * STR_OUT_GAIN;

  // v1.77 bus compressor, linked L/R: a slow 2:1 above 2.25 V so loud
  // passages stay inside the outputs and the look-ahead safety net below
  // hardly ever has to act (it pumped 4-7 dB at full velocity before).
  // Peak envelope: ~0.2 ms attack, ~400 ms release (ripple < 2 % at 55 Hz);
  // the gain is worked out every 2nd sample (one division + one sqrt).
  {
    const float aL = yL < 0 ? -yL : yL, aR = yR < 0 ? -yR : yR;
    const float a = aL > aR ? aL : aR;
    s.cEnv += (a - s.cEnv) * (a > s.cEnv ? 0.10f : 0.00005f);
    if ((s.now & 1) == 0) s.cG = s.cEnv > STR_COMP_THR ? sqrtf(STR_COMP_THR / s.cEnv) : 1.0f;
    yL *= s.cG; yR *= s.cG;
  }
  s.outDivisi = strLimit(s.lim[1], yR);
  return strLimit(s.lim[0], yL);
}

// clear all string and body states (instrument change)
static inline void stringsClear(StringsEngine &s) {
  for (int k = 0; k < 2; k++) for (int j = 0; j < STR_SYM_STRINGS; j++) {
    for (int n = 0; n < STR_SYM_LEN; n++) s.sym[k].buf[j][n] = 0.0f;
    s.sym[k].lp[j] = 0.0f;
  }
  for (int k = 0; k < 2; k++) { s.sym[k].acc = s.sym[k].oPrev = s.sym[k].oCur = 0.0f; }
  for (int f = 0; f <= STR_FAMILIES; f++) for (int k = 0; k < 4; k++) s.hpS[f][k] = 0.0f;
  for (int i = 0; i < STR_VOICES; i++) {
    StrVoice &v = s.v[i];
    for (int k = 0; k < STR_NECK_LEN; k++) v.neck[k] = 0;
    for (int k = 0; k < STR_BRIDGE_LEN; k++) v.bridge[k] = 0;
    v.lp = v.env = v.vibAmt = 0; v.gate = false; v.pluck = false;
  }
  for (int f = 0; f < STR_FAMILIES; f++) {
    for (int m = 0; m < STR_BODY_MODES; m++) {
      s.body[f][m].y1 = s.body[f][m].y2 = 0;
      s.bodyLead[f][m].y1 = s.bodyLead[f][m].y2 = 0;
    }
    s.famLp[f] = s.famLpLead[f] = 0; s.sideLp[f] = 0;
  }
  s.dcx = s.dcy = 0; s.dc2x = s.dc2y = 0; s.outDivisi = 0;
  s.gatePrev = false;
}

// generative divisi: the Turing register picks who plays and which chord tone
static inline void stringsDivisi(StringsEngine &s, uint16_t reg) {
  uint8_t mask = 1;                                          // voice 0 always plays
  for (int i = 1; i < STR_VOICES; i++) {
    if ((reg >> (i + 5)) & 1) mask |= (uint8_t)(1 << i);
    s.divisiTone[i] = (int8_t)((reg >> (i * 2)) & 7);
  }
  if (((mask >> 1) & 0x1F) == 0) mask |= 0x04;               // at least two players
  s.divisiMask = mask;
}


