# Himalia Strings v1.64.0-beta

- **Clock input removed again** (v1.63): ARTIC CV is articulation CV only;
  the tempo comes from the gates, as before.
- **Adaptive playing follows tempo changes in patterns.** Measured with 6
  rhythms (8ths, quarters, 16ths, 3+3+2, long-short-short, dotted), tempo
  changes x0.75 and x1.33, 0 and 4 % timing jitter, 5 runs each:
  - v1.62: slowing a 3+3+2 or dotted rhythm by 3/4 with exact timing was
    never picked up (some new intervals still fit the old grid, the old
    tempo stuck).
  - v1.64: every case re-locks, on average after 4.1 notes. Each new
    interval is now also compared with the one at the same place one
    pattern earlier (the last pattern is remembered while it is lost).
  - With 6 % jitter the 3+3+2 ostinato locks after 7.8 notes (was 12.6)
    with no false tempo jumps (was 4).
- Includes v1.62 (a long note after fast notes keeps bowing; no hard clear
  on MODEL changes) and v1.61 (vibrato / tremolo to measurements).

Not yet tested on the module.
