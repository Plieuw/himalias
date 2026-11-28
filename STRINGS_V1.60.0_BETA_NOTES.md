# Himalia Strings v1.60.0-beta

## Glide, checked against references
Literature on measured portamenti (Yang & Chew, QMUL: logistic modelling of
note transitions, erhu / violin; Leech-Wilkinson; Sole 2026) shows an
S-shaped pitch curve (slow start, fastest in the middle, clean landing),
durations of tens to a few hundred ms, steeper slides at faster tempi, a
slightly lighter bow during a shift, and vibrato resting while the finger
travels. The old glide was an exponential: fastest at the start, then a long
sour tail (9-semitone portamento still 1.4 semitones flat after 350 ms,
landed only after ~0.7 s).

Measured on the solo violin (10-90 % time / landed within 1 %):

| move | v1.59 | v1.60 |
|---|---|---|
| portamento 2 st | 218 / 433 ms | 108 / 167 ms |
| portamento 9 st | 389 / 708 ms | 153 / 240 ms |
| legato shift 9 st | 121 / 242 ms | 65 / 102 ms |
| finger drop 2 st | 22 / 43 ms | 12 / 20 ms |

- S-curve (smoothstep) finger travel; small CV moves (< 0.4 semitone) are
  followed directly in ~10 ms.
- Never longer than ~a third of the expected note (fast tempo = steeper).
- Vibrato rests during an audible shift, the bow lightens ~1 dB.
- Still one string only, max an octave (v1.35).

## Release
- Release scratch ~40 % softer, finger-lift "pling" ~40 % softer.
- The bow lightens as it slows (no crunch from full force on a slow bow).
- Bow resting on the string: its damping comes in gradually (was a step).
- Humanize: every release its own length (+-12 %), finger-lift moment
  (0.14 ... 0.23 s) and scratch amount.

Not yet tested on the module.
