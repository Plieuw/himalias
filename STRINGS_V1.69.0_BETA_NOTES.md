# Himalia Strings v1.69.0-beta

Bigger sections: desk partners.

- In every ensemble each family gets a second desk: a copy of the whole
  family with its own seat delay (5-7 ms), its own slow intonation drift,
  its own level, on the other side of the section. 6 players sound like a
  section about twice as big, and every divisi part is played by more
  players.
- Per family, not per player (CPU): one history write and one read per
  family in use. Extra cost (emulated Cortex-M4, instructions per sample):
  violin section 2359 -> 2472, film tutti 2541 -> 2747, soloists unchanged.
- The number of *different* divisi notes is still set by the real players
  the CPU allows (up to 6); the desks double those parts.
- Overall level per model kept within about +-1 dB of v1.68; with fewer
  real players (CPU guard) the desks fill in a little more.
- RAM: +16 KB (about 43 KB left for the stack).

Not yet tested on the module.
