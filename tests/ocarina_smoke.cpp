// Host test for the Himalia ocarina voice and melody generator.
//   g++ -std=c++11 -O2 -Wall -Wextra -Werror tests/ocarina_smoke.cpp -o ocarina_smoke && ./ocarina_smoke
// Checks: every model speaks, stays finite and bounded, plays in tune at the
// in-tune breath, goes sharp with more breath (like a real ocarina), is nearly
// overtone-free, stops after the gate, and the melody generator repeats when
// locked, never plays the same 3-note cell twice in a row and stays in range.
#include "../IOCore/HimaliaSketch/ocarina.h"
#include "../IOCore/HimaliaSketch/melody.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <cstdio>
#include <vector>

static Ocarina o;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void render(unsigned count, std::vector<float> &out) {
  out.resize(count);
  for (unsigned i = 0; i < count; ++i) {
    if ((i & 127) == 0) ocControl(o);
    out[i] = ocTick(o);
  }
}

static double rms(const std::vector<float> &x, unsigned a, unsigned b) {
  double s = 0; for (unsigned i = a; i < b; ++i) s += (double)x[i] * x[i];
  return std::sqrt(s / (b - a));
}

// frequency by zero crossings with interpolation over a window
static double freqZC(const std::vector<float> &x, unsigned a, unsigned b) {
  double first = -1, last = -1; int n = 0;
  for (unsigned i = a + 1; i < b; ++i) {
    if (x[i - 1] < 0 && x[i] >= 0) {
      const double t = (i - 1) + (-x[i - 1]) / (x[i] - x[i - 1]);
      if (first < 0) first = t; else n++;
      last = t;
    }
  }
  if (n < 2) return 0;
  return OC_SR * n / (last - first);
}

static double goertzel(const std::vector<float> &x, unsigned a, unsigned b, double f) {
  const double w = 2 * M_PI * f / OC_SR, c = 2 * std::cos(w);
  double s1 = 0, s2 = 0;
  for (unsigned i = a; i < b; ++i) {
    const double hann = 0.5 - 0.5 * std::cos(2 * M_PI * (i - a) / (b - a));
    const double s = x[i] * hann + c * s1 - s2; s2 = s1; s1 = s;
  }
  return std::sqrt(s1 * s1 + s2 * s2 - c * s1 * s2);
}

static const char *names[OC_MODELS] = { "soprano", "alto", "bass", "double", "triple", "consort", "duet" };

struct Note { double cents, rms, h2db, h3db, onset_ms, tail; };

static Note play(int model, float midi, float dyn, float timbre) {
  ocInit(o);
  o.model = model; o.midi = midi; o.dyn = dyn; o.timbre = timbre; o.harm = -7;
  ocControl(o);
  o.gate = true; o.tongue++;
  std::vector<float> y;
  render((unsigned)(1.2 * OC_SR), y);
  o.gate = false;
  std::vector<float> t;
  render((unsigned)(0.3 * OC_SR), t);
  Note n{};
  for (float v : y) if (!std::isfinite(v) || std::fabs(v) > 1.01f) { n.rms = -1; return n; }
  const unsigned a = (unsigned)(0.15 * OC_SR), b = (unsigned)(0.30 * OC_SR);  // before the vibrato
  n.rms = rms(y, a, b);
  // expected fundamental of the main voice
  double target = midi;
  if (model == OC_SOPRANO) target = ocFold(midi, OC_R_SOP);
  else if (model == OC_BASS) target = ocFold(midi, OC_R_BASS);
  else if (model == OC_DOUBLE) target = ocFold(midi, OcRange{OC_R_CH1.lo, OC_R_CH2.hi});
  else if (model == OC_TRIPLE) target = ocFold(midi, OcRange{OC_R_CH1.lo, OC_R_CH3.hi});
  else target = ocFold(midi, OC_R_ALTO);
  const double hz = ocHz((float)target);
  if (model <= OC_TRIPLE) {
    const double f = freqZC(y, a, b);
    n.cents = 1200 * std::log2(f / hz);
    const double g1 = goertzel(y, a, b, hz);
    n.h2db = 20 * std::log10(goertzel(y, a, b, 2 * hz) / g1 + 1e-9);
    n.h3db = 20 * std::log10(goertzel(y, a, b, 3 * hz) / g1 + 1e-9);
  }
  const double full = n.rms;
  n.onset_ms = -1;
  for (unsigned i = 0; i + 240 < y.size(); i += 48)
    if (rms(y, i, i + 240) > 0.7 * full) { n.onset_ms = 1000.0 * i / OC_SR; break; }
  n.tail = rms(t, (unsigned)(0.2 * OC_SR), t.size());
  return n;
}

int main() {
  // ---------- every model over its range
  printf("model     note  cents   rms    h2dB   h3dB  onset  tail\n");
  for (int m = 0; m < OC_MODELS; m++) {
    for (float midi = 57; midi <= 117; midi += 4) {
      const Note n = play(m, midi, 0.5f, 0.3f);
      CHECK(n.rms > 0.02, "%s %g silent or out of bounds (rms %g)", names[m], midi, n.rms);
      if (m <= OC_TRIPLE) CHECK(std::fabs(n.cents) < 8, "%s %g out of tune %.1f cents", names[m], midi, n.cents);
      CHECK(n.onset_ms >= 0 && n.onset_ms < 80, "%s %g slow onset %.0f ms", names[m], midi, n.onset_ms);
      CHECK(n.tail < 0.005, "%s %g does not stop (%g)", names[m], midi, n.tail);
      if (((int)midi - 57) % 12 == 0)
        printf("%-8s %5.0f %6.1f %6.3f %6.1f %6.1f %5.0f %6.4f\n", names[m], midi, n.cents, n.rms, n.h2db, n.h3db, n.onset_ms, n.tail);
    }
  }
  // ---------- pure tone at the sweet end
  for (float midi = 81; midi <= 101; midi += 5) {
    const Note n = play(OC_ALTO, midi, 0.5f, 0.0f);
    CHECK(n.h3db < -20 && n.h2db < -20, "alto %g not pure (h2 %.1f h3 %.1f)", midi, n.h2db, n.h3db);
  }
  // ---------- breath -> pitch (real ocarinas: blowing harder raises the pitch)
  printf("\nbreath knob -> pitch (alto, ~70 %% shaded by the player)\n");
  for (float midi = 81; midi <= 101; midi += 10) {
    const Note lo = play(OC_ALTO, midi, 0.0f, 0.3f);
    const Note mid = play(OC_ALTO, midi, 0.5f, 0.3f);
    const Note hi = play(OC_ALTO, midi, 1.0f, 0.3f);
    printf("  note %2.0f: soft %+5.1f  mid %+5.1f  loud %+5.1f cents   level %.2f / %.2f / %.2f\n",
           midi, lo.cents, mid.cents, hi.cents, lo.rms, mid.rms, hi.rms);
    CHECK(lo.cents < mid.cents - 3 && hi.cents > mid.cents + 3, "note %g: no breath-pitch slope", midi);
    CHECK(std::fabs(lo.cents) < 45 && std::fabs(hi.cents) < 45, "note %g: breath pitch too wild", midi);
    CHECK(hi.rms > lo.rms * 1.5, "note %g: no dynamics", midi);
  }
  // ---------- console reverbs: bounded, decaying, every model
  printf("\nconsole reverb per model: peak, wet tail 0.3 s, tail 7.5 s, T60 estimate\n");
  for (int m = 0; m < OC_MODELS; m++) {
    ocInit(o); o.model = m; ocClear(o); o.midi = 88; o.reverb = true;
    std::vector<float> pre; render((unsigned)(0.5 * OC_SR), pre);       // let the wet fade in
    o.gate = true; o.tongue++;
    std::vector<float> y; render((unsigned)(1.0 * OC_SR), y);
    o.gate = false; std::vector<float> t; render((unsigned)(8.0 * OC_SR), t);
    float pk = 0; for (float v : y) pk = std::max(pk, std::fabs(v));
    for (float v : t) pk = std::max(pk, std::fabs(v));
    const double dry = rms(y, (unsigned)(0.5 * OC_SR), y.size());
    const double t1 = rms(t, (unsigned)(0.3 * OC_SR), (unsigned)(0.5 * OC_SR));
    const double t2 = rms(t, (unsigned)(1.3 * OC_SR), (unsigned)(1.5 * OC_SR));
    const double t8 = rms(t, (unsigned)(7.5 * OC_SR), t.size());
    const double t60 = (t2 > 0 && t1 > t2) ? 60.0 / (20 * std::log10(t1 / t2)) : -1;
    printf("  %-8s %-16s peak %.3f  dry %.3f  tail %.4f  late %.6f  T60 ~%.1f s\n",
           names[m], FX_NAMES[OC_FX_OF_MODEL[m]], pk, dry, t1, t8, t60);
    CHECK(pk <= 1.0f, "%s reverb clips", names[m]);
    CHECK(t1 > 0.002 && t1 < dry, "%s reverb level (tail %g, dry %g)", names[m], t1, dry);
    // the SNES echo keeps a tiny integer residue (as the hardware does): < -60 dB
    CHECK(t8 < t1 * 0.01 || t8 < 0.0005, "%s reverb does not die away", names[m]);
  }
  // SNES echo: first repeat exactly EDL x 16 ms after the input (512 samples at 32 kHz)
  {
    static ConsoleFx f; fxInit(f); fxLoad(f, 0);
    int first = -1;
    for (int i = 0; i < 6000; i++) {
      const float y = fxStep(f, i == 0 ? 1.0f : 0.0f);
      if (first < 0 && std::fabs(y) > 1e-4f) first = i;
    }
    printf("  SNES echo: first repeat after %d samples = %.1f ms (EDL %d)\n", first, first / 32.0, FX_PRESETS[0].edl);
    CHECK(first >= (int)FX_PRESETS[0].edl * 512 && first <= (int)FX_PRESETS[0].edl * 512 + 8, "SNES echo delay");
  }
  // ---------- melody generator
  {
    Melody mel; melInit(mel);
    std::vector<int> seq;
    int notes = 0, rests = 0;
    for (int i = 0; i < 256; i++) {
      const MelStep s = melStep(mel, 0.0f, 4);
      seq.push_back(s.type == MEL_NOTE ? s.degree : (s.type == MEL_REST ? 1000 : 2000));
      if (s.type == MEL_NOTE) notes++;
      if (s.type == MEL_REST) rests++;
    }
    bool rep = true;
    for (int i = 64; i < 256; i++) if (seq[i] != seq[i - 32]) rep = false;
    CHECK(rep, "locked melody does not repeat every 32 steps");
    printf("\nmelody locked: %d notes, %d rests in 256 steps; first phrase:", notes, rests);
    for (int i = 0; i < 32; i++) printf(" %s", seq[i] == 1000 ? "." : (seq[i] == 2000 ? "-" : std::to_string(seq[i]).c_str()));
    printf("\n");
    for (int sb = 0; sb < 2; sb++) for (float ch = 0; ch <= 1.0f; ch += 0.25f) {
      melInit(mel);
      std::vector<int> ns;
      for (int i = 0; i < 4000; i++) {
        const MelStep s = melStep(mel, ch, sb ? 7 : 4);
        if (s.type == MEL_NOTE) {
          ns.push_back(s.degree);
          CHECK(s.degree >= MEL_DEG_MIN && s.degree <= MEL_DEG_MAX, "degree %d out of range", s.degree);
        }
      }
      int cellrep = 0;
      for (size_t i = 5; i < ns.size(); i++)
        if (ns[i] == ns[i - 3] && ns[i - 1] == ns[i - 4] && ns[i - 2] == ns[i - 5] &&
            !(ns[i] == ns[i - 1] && ns[i - 1] == ns[i - 2])) cellrep++;
      CHECK(cellrep == 0, "3-note cell repeated %d times (change %.2f)", cellrep, ch);
    }
  }
  printf("\n%s (%d failures)\n", fails ? "FAILED" : "all checks passed", fails);
  return fails ? 1 : 0;
}
