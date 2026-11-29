# Himalia Strings v1.74.0-beta

VELOCITY recognises what is patched into it.

The original Himalia (noscene firmware) reads 10 analog channels; all are in
use (VELOCITY = CV IN RATE, 1V/OCT, ZONE, ARTIC, SPREAD + knob, MODEL +
ratchet CV, and the knobs). There is no free jack for a separate expression
CV, so the VELOCITY jack now tells the two kinds of CV apart:

- **A sequencer's velocity** (jumps at the notes, then stands still): the
  strength per note. The bow speed is taken in the note's first 25 ms and
  held for that note, so the next note's step no longer changes the note
  still sounding; no aftertouch from it.
- **An envelope or LFO** (keeps moving): continuous expression. The bow
  follows it during the note (swells) and it works as aftertouch.

Detection: the share of 20 ms windows in which the CV moves, over ~0.3 s; a
jump (> 2 % in 2 ms) is a step, not movement. Simulated: sequencer steps at
250 / 125 / 60 ms -> velocity; an envelope, LFOs of 0.5 and 0.1 Hz ->
expression.

Includes v1.73. Not yet tested on the module.
