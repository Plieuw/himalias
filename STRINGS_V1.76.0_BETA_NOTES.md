# Himalia Strings v1.76.0-beta

Plops "after a while": the CPU guard learns.

The guard brought a real player back after ~2 s of quiet sustain. The next
note start -- the busiest tick -- then ran over (a plop) and the player was
dropped again: a plop every few seconds once the module had been playing a
while.

- A player now only comes back after ~2 s below 60 % load that included
  note starts (so the busy ticks were measured with that many players).
- An overload within 5 s of bringing a player back sets a ceiling: no more
  players than that for the next ~60 s, then it may try again.
- Players that share a tick (half rate, same parity) do their block work in
  different ticks (section spikes: violin section 3920 -> 3600, low strings
  4240 -> 3880 instructions, emulated Cortex-M4).
- The diagnose load meter no longer divides every tick.

Also tried: moving the phrase analysis (~900 instructions at each note
start) out of the busiest tick. It helped the soloists (max 3160 -> 2560)
but not the sections and changed the note timing the tests rely on: not
included.

Includes v1.75. Not yet tested on the module.
