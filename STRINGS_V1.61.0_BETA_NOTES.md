# Himalia Strings v1.61.0-beta

Vibrato and tremolo, checked against measurements (same way as the glide).

## Vibrato
References: string vibrato 5.5-8 Hz, extent 20-35 cents (Seashore /
Desain-Honing-Timmers); violin soloists mean 6.63 Hz, width 63 cents, wider
in the upper register (Geringer et al.); faster and wider higher on the
string (cello / double-bass studies); ~15 % faster towards the end of a note
(Prame); notes start with a rise in pitch (Horii); centre a few cents flat
(The Strad slow-motion study: 2-5 cents).

Measured in the engine (rate / peak-to-peak), v1.60 -> v1.61:

| model, note | v1.60 | v1.61 |
|---|---|---|
| solo violin A4 | 5.4 Hz / 25 c | 6.6 Hz / 36 c |
| solo violin A5 | 5.4 Hz / 25 c | 6.6 Hz / 40 c |
| solo cello G3 | 4.9 Hz / 30 c | 5.9 Hz / 35 c |
| violin section A4 | 5.4 Hz / 25 c | 6.6 Hz / 37 c |
| romantic violin A4 | 4.9 Hz / 52 c | 6.1 Hz / 71 c |

- Faster (+4 %) and wider (+8 %) per octave above the open string.
- +15 % rate towards the expected end of the note (settles back on a note
  held longer than expected).
- Starts with a rise in pitch; centre ~2-5 cents flat (was ~2x that).

## Tremolo
No published stroke-rate measurements found; the reference is the notation:
an unmeasured tremolo is played as fast as it goes and written as 32nd notes
(8-16 strokes/s at usual tempi). v1.60 fell to 8.5 strokes/s on long notes;
now 11-15.5 strokes/s, bow energy speeds it up, note length only nudges it.

Not yet tested on the module.
