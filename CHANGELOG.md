# Changelog

## Ocarina v0.10.0-beta

- **Spel is nu uit tot je het aanzet:** dubbel tikken op de PHRASE-ingang (twee tikken binnen 0,6 s) zet het spel aan of uit. PA23 brandt zolang het spel aan staat. Met het spel uit speelt de ocarina gewoon, zonder te wachten.
- **Eenvoudiger:** een enkele PHRASE-tik met het spel aan zingt het motief; daarna kopieer je het ritme. Hartjes knipperen alleen in spelmodus.

## Ocarina v0.9.0-beta

- **Echo-uitdaging (zoals Wind's Requiem):** na een PHRASE-trigger zingt de ocarina een motief van drie noten (vaste maat, grondtoon + grote drieklank). Kopieer het ritme met de trigger. Binnen ±140 ms per tik is het een geheim, en dus een hart.

## Ocarina v0.8.0-beta

- **Hartjes:** elke gevonden geheim-sparkle telt mee. Elke 5 geheimen geeft een hart erbij (3 bij start, maximaal 12). Bij een modelwissel knippert PA23 zoveel keer als je hartjes hebt.

## Ocarina v0.7.0-beta

- **Chip:** CMCC-instructiecache aan bij het opstarten; `volatile` weg van de DSP-velden (uitvoer bit-exact gelijk). Optionele hardware-sampleklok via EVSYS (`HIMALIA_DAC_EVENT_CLOCK`, standaard uit, nog niet op het bord getest).
- **Link / Zelda:** een "fairy"-sparkle bij het opstarten, en een eigen "item get"-fanfare bij elk nieuw model (het ratchet-model). Alles is origineel; er zijn geen Nintendo-melodieën of -data gebruikt.

## v1.0.0-beta

**Wavetables vervangen door resonator-modellen** (physical modelling), 5 modellen op de ratchet-knop:
| model | select-knop (klankkleur) |
|---|---|
| snaar | donker nylon … helder staal |
| staaf / marimba | zachte … harde mallet |
| bel / glas | kerkklok … wijnglas / plaat |
| trommel | zachte … harde mallet, toonhoogte zakt na de slag |
| fluit / brass | luchtige fluit … heldere brass (blaast zolang de gate hoog is) |

- **Tune + CV:** toonhoogte (knop 7 octaven vanaf 27,5 Hz, CV 1 V/oct).
- **Trigger:** aanslaan. **A/B-knop:** korte/lange uitsterving. **Bit-schakelaar:** strijken/blazen zolang de gate hoog is.
- **CV in rate:** externe audio stoot de resonator aan (zoals Rings). Rate-ledje brandt als er audio binnenkomt.
- **Clock rate-knop:** wavefolder achter de resonator.
- LPG en wavetables zijn eruit; firmware is nu 32 KB.

## v0.9.1-beta

- **Past weer op het HIMALIA-station:** v0.9.0 was als .uf2 (1,99 MB) groter dan de vrije ruimte op de nepschijf van de bootloader (1,96 MB), dus Windows weigerde te kopiëren. Nu 46 golfvormen per tabel: .uf2 is 1,91 MB.
- De converter waarschuwt voortaan als het te groot wordt.

## v0.9.0-beta

- **10 wavetables** in plaats van 8 (erbij: Harmonic_Morph en de ingebouwde "basic"), elk **48 golfvormen**.
- **Veel minder aliasing:** anti-aliasing per octaaf (7 versies per golfvorm, bovenste boventoon altijd onder 20 kHz), lange tabellen voor de lage versies en kubische interpolatie. Gemeten: het slechtste geval ging van -28 dB naar -42 dB, meestal -50 tot -70 dB.
- De interne flash is nu bijna vol (993 KB van 1008 KB).

## v0.8.0-beta

- **Clock rate-knop = wavefolder, schoon tot 6 folds**, ná de LPG: luider = meer vouwen, dus een pluk begint gevouwen en wordt ronder terwijl hij wegsterft.
- **Sync is altijd hard sync** (soft-stand vervalt), nog steeds via CV in rate.
- A/B-knop (sample-kant) doet alleen nog iets in LPG-modus: korte/lange decay.

## v0.7.1-beta

- **Sequencer-trigger-uitgang** op de oude digital noise out (PA22): korte trigger van 5 ms telkens als de melodie naar een andere noot gaat. Samen met de pitch-CV stuur je zo een externe stem aan.

## v0.7.0-beta

- **Echte oscillator-sync in plaats van de interne sync-verhouding.** Patch de golfvorm van een andere module in **CV in rate**: elke stijgende nuldoorgang herstart de wavetable (exact tussen twee samples geïnterpoleerd).
- **Clock rate-knop: soft ↔ hard.** Rechts = hard sync (elke master-cyclus), naar links = soft sync (alleen herstarten als de golfvorm al bijna rond is, dus "meetrekken").
- Rate-ledje brandt zolang er een sync-signaal binnenkomt. Zonder kabel: geen sync.

## v0.6.2-beta

- **Squares volgen dezelfde schaal als de sequencer-CV:** 0 V = C2 (65 Hz), 1 V/oct. Main tune links: laagste noot C2, rechts: hoogste noot 5 octaven hoger. Een VCO op de CV-uitgang (afgesteld op C2 bij 0 V) speelt dus dezelfde noten als de squares.
- Sample rate in de code gecorrigeerd naar de echte 47.619 Hz (de timer telt 126 stappen, niet 125): toonhoogte van wavetable en squares ~14 cent preciezer.

## v0.6.1-beta

- **Sequencer-CV alleen positief, 0 tot +5 V:** main tune-knop helemaal links = laagste noot op 0 V, helemaal rechts = hoogste noot op +5 V. Niets wordt afgekapt.

## v0.6.0-beta

- **Delay vervangen door hard sync op de wavetable.** Clock rate-knop: sync-verhouding 1× (uit) tot 8×. CV in rate telt erbij op (bipolair, ~0,7 per volt, max 16×). Het rate-ledje brandt als sync actief is. De anti-aliasing houdt rekening met de hogere leessnelheid.
- Sequencer-pitch-CV blijft op de DAC-uitgang van de noise-kant.

## v0.5.1-beta

- **Sequencer-CV volgt de squares main tune-knop:** helemaal links begint de laagste noot op -5 V. Rechtsom schuift de hele melodie omhoog, tot de hoogste noot +5,1 V bereikt (het maximum van de uitgang). Er wordt dus nooit iets afgekapt. Een CV op de main tune-ingang telt mee.

## v0.5.0-beta

- **Sequencer pitch-CV-uitgang** op de DAC-uitgang van de noise-kant: de melodienoot als 1 V/oct, laagste noot = 0 V, alleen positieve spanning (0 tot ~2 V). Patch hem bijvoorbeeld in sample tune CV, dan speelt de wavetable de sequence mee.
- De delay is daardoor mono: beide ping-pong-kanten gaan naar sample out.

## v0.4.1-beta

- **Delay rechts klinkt schoner:** de echo's worden geïnterpoleerd in plaats van getrapt (geen metaalachtige spiegeltonen meer), kleine tempo-schommelingen van de klok (< 2%) veranderen de delaytijd niet meer (geen jankende toonhoogte), en er lekt geen linker echo meer naar rechts.

## v0.4.0-beta

- **Wavetables nagelopen:** (bijna) stille frames worden overgeslagen, plotseling zachte frames worden opgehaald en frames die in fase omgedraaid zijn worden teruggedraaid. Scannen heeft geen plotselinge gaten meer; geleidelijke verlopen blijven.
- **CV in sample tune en sample select zijn bipolair: -10 tot +10 V.** Tune: 1 V/oct bovenop de knop. Select: ±10 V scant de hele tabel. De ijking is berekend uit het schema; met de seriële monitor (115200 baud) zie je de ruwe waarden om bij te stellen.

## v0.3.1-beta

- **CV in rate (noise-kant) is nu de klokingang van de delay.** Gate/trigger, hoog boven ~2V. Niet ingeplugd, of 4 s geen pulsen: de delay volgt de sample-trigger.
- Feedback staat vast op 45%.

## v0.3.0-beta

**Digitale noise → stereo ping-pong delay** op de wavetable/LPG-stem
| control / jack | functie |
|---|---|
| Sample trigger in | klok: delaytijd volgt de tijd tussen triggers |
| Clock rate-knop | deling: 1/8 1/6 1/4 1/3 3/8 1/2 2/3 3/4 1 4/3 3/2 2 |
| CV in rate | feedback (niet ingeplugd: 45%) |
| Sample out | links: droog + echo's |
| DAC-uitgang noise-kant | rechts: echo's (ping-pong) |
| Rate-ledje | knippert op elke echo |

Max 2 s per kant; langere tijden worden gehalveerd. De analoge noise blijft zoals hij was.

## v0.2.0-beta

**Squares: generatieve sequencer** (vervangt de spread-presets)
| control | functie |
|---|---|
| Sample trigger in / knop | klok: elke trigger is één stap (slaat ook de LPG aan) |
| Squares main tune + CV | grondtoon |
| Spread-knop + CV | verandering: links = loop vast, rechts = elke stap nieuw |
| A/B-knop (squares) | toonladder: A = mineur pentatonisch, B = natuurlijk mineur |

6 stemmen: melodie, sub-octaaf, twee harmonieën, octaaf hoger en een drone. Per stap bepaalt het register welke stemmen klinken, hun pulsbreedte en welke filtercondensatoren meedoen.

## v0.1.0-beta

Eerste beta van de wavetable-firmware voor de IO Instruments Himalia.

**Flashen:** zet de module in update-modus (twee keer snel op reset, of de USB-poort openen op 1200 baud) en kopieer `Himalia_v0.1.0-beta.uf2` naar het station HIMALIA. Terug naar fabriek: `Himalia_BODFIX.uf2` uit de repo.

**Sample-kant: wavetable-oscillator**
| control | functie |
|---|---|
| Sample tune + CV | toonhoogte (~16 Hz – 8 kHz, niet geijkt op 1V/oct) |
| Sample select + CV | scannen door 64 golfvormen |
| Ratchet-knop + CV | tabel 1–8 |
| A/B-knop | wavefolder aan/uit · in LPG-modus: korte/lange decay |
| Trigger in / knop | sync · in LPG-modus: opent de low pass gate |
| Bit-schakelaar | LPG-modus (vactrol-stijl), vervangt bytebeat |

Tabellen: 56_BookOfWaves, acid, acidvoicewt, HarmonicSeries, Special_K, Spectral_Sync_01, Unlimited_Power, WALDO1.

**Verder**
- volledige 1 MB flash van de ATSAMD51J20A in gebruik
- squares- en noise-kant ongewijzigd (spread-keuze met hysterese)

**Beta:** gebouwd en gesimuleerd, nog niet uitgebreid op hardware getest. Problemen graag als issue melden.

## ocarina 0.1.0-beta (branch himalia-ocarina-beta)
- SAMPLE OUT: physical-modelling ocarina (Helmholtz vessel + air jet), 7 models:
  soprano / alto / bass C 12-hole, double and triple alto C, consort, duet
- breath knob + breath CV, pitch follows the breath like a real ocarina
- melody mode (BIT): original tunes in A A' B A'' form, SPREAD = change, two scales
- temple reverb (A/B sample side)
- host DSP test tests/ocarina_smoke.cpp, CI build + release

## ocarina 0.2.0-beta
- everything one octave higher (OC_SHIFT = 12 in ocarina.h; 0 = the real instruments' pitch)

## ocarina 0.3.0-beta
- console reverbs, one per model (A/B sample side = on / off), all at 32 kHz:
  SNES S-DSP echo emulation (EDL, EFB, EVOL, 8-tap FIR), GameCube-style and
  Wii-style reverbs, presets tuned towards the Zelda games of each console

## ocarina 0.4.0-beta
- adaptive playing (expr.h) from gate + note only: pace and legato -> expressiveness;
  scoops into upward leaps, slides on slurred leaps, flick grace notes, stick-wobble
  vibrato on held notes, falls on long last notes; key finding for the duet third
- Zelda-style harmony (zharm.h): chord progressions with modal mixture (bVI-bVII-I,
  iv), chromatic mediants, Lydian II; melody follows each chord's mode; key changes
  that come home; squares play the chords
- "secret" sparkle (own rising broken-chord bell figure) when a phrase / key comes home

## ocarina 0.5.0-beta
- panel organised per section for mono control: SAMPLE = the player, NOISE = the air,
  SQUARES = the accompaniment
- analog noise out: WIND, a slewed sample & hold (+-5 V), new gust per note at half the
  played tempo, slow drift when idle; also modulates the breath noise inside
- digital noise out: trigger on every ocarina note, also when you play yourself
- squares always in the ocarina's key: MAIN TUNE knob = octave below (4 detents),
  CV = transpose; when you play yourself they harmonize your notes in the key they hear
- melody pitch CV output removed (the analog out is the wind now)

## ocarina 0.6.0-beta
- DIGITAL NOISE TRIGGER IN = PHRASE: ends the phrase (sparkle if it came home), the next
  note starts a new one; melody mode: breath + tune restarts at step 1 (sync to a pattern)
- the jack's pin is undocumented: PB22 and PA27 are both watched (idle level learned at
  power-up, self-toggling pins switched off); the serial monitor shows which one fired
