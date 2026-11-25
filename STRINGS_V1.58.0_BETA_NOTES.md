# Himalia Strings v1.58.0-beta

The CPU load was just too high on the module. Measured per sample on an
emulated Cortex-M4 (instructions; the budget is ~2520 cycles):

| model | v1.57 | v1.58 |
|---|---|---|
| solo violin | 1505 | 1391 |
| violin section (6 real players) | 2368 | 2312 |
| low strings (6 real players) | 2587 | 2550 |

- Sympathetic strings run at half the sample rate (input pairs averaged,
  output interpolated, loop filter and lengths retuned so they ring the same).
- The section presence peak skips families that are not playing.
- CPU guard with more headroom: sustained load above 80 % (was 90 %) or two
  overruns close together cost a player (one busy note-start tick no longer
  does); a player comes back after ~2 s below 60 % (was 70 %).
  Sections therefore usually run with 3-4 real players plus doublers.

Not yet tested on the module.
