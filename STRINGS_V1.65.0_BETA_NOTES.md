# Himalia Strings v1.65.0-beta

Attack transients, checked against research (as for glide / vibrato).

## References
- Guettler & Askenfelt (JASA): listeners and players accept a noisy,
  aperiodic attack (pre-Helmholtz transient) of at most ~50 ms (~10 periods,
  open G) with prolonged periods, ~90 ms (~18 periods) with multiple
  flyback; professional players stay within these limits.
- Lampis / Mayer / Chatziioannou (Acta Acustica 2024): 50-90 ms is
  generally perceived as musically acceptable.
- A body does not radiate the slow sideways push of the bow.

## Measured in the engine (open G / cello G2, solo)
- Aperiodic attack: detache 40 ms, martele 60 ms (violin), detache 63 ms,
  martele 58 ms (cello, ~6 periods): inside the accepted limits; the
  levels show no overshoot (+0.2 ... +2.3 dB over the held note).
- What stood out was the low-frequency push at each gate (the "plop"):
  below 30 Hz at the onset, 4-12x the held note's own low end.

## Change
- Every player's string now loses its slow sideways push below a third of
  its own pitch (12 dB/oct; the fundamental -0.9 dB). Onset bump below
  30 Hz, average over articulations: solo violin -5.6 dB, violin section
  -7.5 dB, cello section -6.8 dB, full strings -8.6 dB.
- Overall level -0.7 dB. CPU +~10 instructions per sample.

Not yet tested on the module.
