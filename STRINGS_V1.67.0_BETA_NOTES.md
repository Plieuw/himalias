# Himalia Strings v1.67.0-beta

CPU optimisation (some models crackled again).

- Section bodies, presence peak, radiation highpass, top roll-off and
  stereo spread run at half rate on the average of each sample pair (the
  bodies end at 3.3 kHz); the air band above 9.5 kHz stays at full rate.
  Level per model within +-0.5 dB of v1.66.
- Players no longer do their block work in the same tick after a gate
  (spikes: violin section max 3880 -> 3440 instructions).
- Pitch FM: one division per sample instead of one per player (a division
  costs ~14 cycles on the M4; not visible in the instruction count).
- The bow-scratch band-pass is skipped between scratches.

Instructions per sample (emulated Cortex-M4), v1.66 -> v1.67:
solo violin 1451 -> 1496, violin section 2398 -> 2359,
low strings 2653 -> 2480, film tutti 2780 -> 2541.

Not yet tested on the module.
