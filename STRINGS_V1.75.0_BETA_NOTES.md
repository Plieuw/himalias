# Himalia Strings v1.75.0-beta

Glide time follows the interval (close notes = short glide).

## References
- Cello portamenti measured at ~600-4500 Hz/s; sung glides 500-8000 Hz/s,
  the rate rising with the interval size (spectrographic gradient study,
  2026).
- Pitch transitions in singing get longer with larger steps, but much less
  than the step itself (ICPhS 1995: transition time vs interval).
- Slower performances: steeper, longer slides (same gradient study); the
  engine already caps a glide at ~1/3 of the expected note.

## Change
Glide time ~ interval^0.6 (rate grows with the interval):

| portamento, solo violin (10-90 %) | v1.74 | v1.75 |
|---|---|---|
| 1 semitone | ~100 ms | 38 ms |
| 2 semitones | 108 ms | 58 ms |
| 5 semitones | 128 ms | 102 ms |
| octave | 216 ms | ~215 ms |

2 semitones at A4 = ~900 Hz/s, an octave from A3 ~1000 Hz/s: inside the
measured range. Legato shifts above a third follow the same law (5 st 45 ms);
finger drops up to a major third stay ~12 ms. Section and family factors
(v1.68) unchanged.

Not yet tested on the module.
