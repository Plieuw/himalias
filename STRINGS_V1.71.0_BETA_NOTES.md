# Himalia Strings v1.71.0-beta

DSP checked for double work.

- Doublers and desk partners now work the same way: their slow delay drift
  and fade-in are set once per control tick (the doublers did it every
  sample). Same speeds, same sound (level per model unchanged), a little
  less CPU.
- A leftover field of an undone experiment (v1.65) removed.
- Checked and kept on purpose: the low-frequency cleaning in two stages
  (per player below a third of its pitch, per family below half its lowest
  string). They look like doubles, but measured: without the family stage
  the attack plop comes back 2.5-3x louder; both are needed.
- Also checked: the per-player high shelf and the per-family presence peak
  (both repair the half-rate strings, different bands), the two DC
  blockers / limiters (one per output jack): no double work.

Includes v1.70 (ARTIC long to short). Not yet tested on the module.
