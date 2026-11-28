# Himalia Strings v1.66.0-beta

Decay and sustain, checked against research.

## References
- UNSW (Wolfe): pizzicato starts moderately loud and decays fairly quickly;
  nothing adds energy after the pluck.
- A stopped note loses energy into the fingertip; open strings ring on
  much longer. Shorter / thicker sounding lengths decay faster (cellomap).
- Viola study (UIUC): partial decay time ~ inversely proportional to
  frequency (the string model's loop filter already does this).
- Fletcher & Sanders: after the bow leaves, partials die at different
  rates and an after-ring of the other strings remains (the engine has
  sympathetic strings and lets the finger lift, so open strings ring on).
- Bavu / Wolfe: small amounts of period jitter belong to a real bowed
  sound; modest amounts sound unpleasant.

## Measured in the engine (T60)
| | v1.65 | v1.66 |
|---|---|---|
| violin pizz, stopped C5 | 0.78 s | 0.75 s |
| violin pizz, open A4 | 0.96 s | 1.49 s |
| cello pizz, stopped E3 | 1.50 s | 1.43 s |
| cello pizz, open G2 | 2.45 s | 3.88 s |
| violin bowed tail: stopped B4 / open A4 | 0.53 / 1.32 s | unchanged |
| col legno A4, -35 dB after | 90 ms | 250 ms |

- Open strings (within ~10 cents) ring 2.2x longer; a stopped note rings
  shorter the higher up the string (to half at an octave up).
- Col legno: the struck string rings a little (0.12 -> 0.30 s), so the
  strike no longer stands alone.
- Sustain, measured: cycle-to-cycle period jitter 0.03 % (violin, no
  vibrato) - 0.26 % (cello, vibrato); level movement with vibrato 1.3-2.5 dB.
  Small, as the research asks; left unchanged.

Not yet tested on the module.
