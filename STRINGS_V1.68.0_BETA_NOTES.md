# Himalia Strings v1.68.0-beta

Controls and glide per section.

## SPREAD per section
The knob now offers only the layouts that fit the section, spread over its
whole travel (bigger, easier steps):
- violins: unison, octaves, major, minor, divisi major, divisi minor
- violas, celli: unison, octaves, fifths, divisi major, divisi minor
- low strings: unison, octaves, fifths, major, minor
- full strings: unison, octaves, major, minor, divisi major, divisi minor, cluster
Soloists: SPREAD stays the expression depth.

## Glide per section
- Shift / portamento time follows how far the hand travels: violin 1,
  viola 1.08, cello 1.2, bass 1.35.
- A section hides its shifts more than a soloist (x0.75, bow dips less) and
  every player shifts at their own speed (+-15 %), so a section slide is not
  mechanical. Measured (violin section, portamento line): sliding time 32.7
  -> 25.5 player-seconds.
- A change of divisi part (the generative divisi step, the phrase opening or
  closing the chord) is a finger change, not a slide.

Includes v1.67 (CPU optimisation). Not yet tested on the module.
