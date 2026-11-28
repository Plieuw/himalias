# Himalia Strings v1.63.0-beta

**Clock input on ARTIC CV.** All jacks are in use, so the ARTIC CV jack
recognises a clock by itself: regular pulses (above 2.5 V, 4 edges within
15 %, 40 ms ... 2 s apart) make it the clock; it then no longer steps the
articulation. No edge for 3 pulses (or 2.5 s): articulation CV again.

- The beat is the power-of-two multiple of the clock nearest 128 BPM, so a
  16th, 8th or quarter clock all give the same beat (checked at 120 and
  140 BPM); 4 beats a bar from the clock edges. BEAT LED and DIV TRIG follow.
- Analog clocks: every edge re-aligns the beat at once; the tempo follows
  each interval half-way, a jump is taken after 2 matching intervals.
  Simulated with +-3 % jitter: drift 120 -> 126 BPM tracked within ~1 %,
  a jump 126 -> 90 BPM caught in 3 pulses.

Includes v1.62. Not yet tested on the module.
