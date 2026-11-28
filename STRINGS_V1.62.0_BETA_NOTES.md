# Himalia Strings v1.62.0-beta

Fixed: sometimes no sound after changing parameters / tempo.

1. **A long note after fast notes stayed silent.** The stroke is chosen from
   the rhythm so far: after fast notes a spiccato, which stops by itself. A
   following long note then sounded for a few ms and was silent for the rest
   (measured: 16 notes of 0.125 s, then a 1 s note: -31 dB, then down to
   -100 dB). Now, when the gate stays high well past the expected length
   (1.6x, at least 0.15 s), the player keeps bowing: the same note now
   reaches full level after ~0.2 s, the next notes are long strokes.
2. **Turning MODEL cut the sound.** The firmware cleared all strings on every
   model step, on top of the engine's own crossfade: a dip of ~7 dB mid-note
   and the next notes ~10 dB too soft at first. Now only the engine's fade
   (~5 ms out, ~10 ms in).

Includes v1.61 (vibrato / tremolo to measurements). Not yet tested on the module.
