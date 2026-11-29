# Himalia Strings v1.72.0-beta

Controls without overlap: every control one job.

- **ARTIC**: sul tasto and sul ponticello are gone from the knob -- ZONE
  (SAMPLE SELECT) is the contact point (left = tasto, right = ponticello).
  Order: AUTO, legato, portamento, flageolet, detache, martele, staccato,
  spiccato, col legno, pizzicato. Only AUTO follows the gate length; a
  chosen stroke (knob or CV) stays exactly that stroke.
- **CLOCK RATE (bow speed)** is no longer a volume knob: the string's level,
  which grew 14 dB from left to right, is evened out (measured: solo violin
  and cello within +-1 dB, sections within ~3 dB). It sets how often the bow
  changes on long notes and the tremolo speed; dynamics are VELOCITY's job.
  Vibrato depth no longer follows the bow speed.
- **Vibrato**: A/B is on / off; velocity, aftertouch and the phrase only set
  how deep, and only while it is on (checked: already gated in the engine).

Includes v1.71. Not yet tested on the module.
