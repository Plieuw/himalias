# Himalia Strings v1.59.0-beta

Fixed: attacks that "plop" in some models.

Measured per model (notes of 300 ms, 6 pitches, render on the host): at the
attack the output carried a one-sided low bump of ~20 ms -- the bow's push on
the string went straight through the body's direct path. Worst case (funk
violin section) the 5 ms average reached 3.4x the note's sustain RMS; now
every model stays within +-0.3x (no bump left).

- Radiation highpass per family, 12 dB/oct at half the family's lowest open
  string (violin 98 Hz, viola 65, cello 33, bass 21 Hz); that lowest note
  loses 1.9 dB. A body does not radiate below its lowest notes either.
- Includes v1.58 (lower CPU load). CPU cost of this fix: ~+40 instructions
  per sample (solo 1437, sections 2339-2718, emulated Cortex-M4).

Not yet tested on the module.
