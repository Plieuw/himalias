# Himalia Ocarina beta

Branch: `himalia-ocarina-beta` (schoon vanaf `main`). `main` blijft de
resonator-lijn, `himalia-strings-beta` de strijkers.

Firmware: `firmware/Himalia_ocarina_v0.3.0-beta.uf2` (door CI gebouwd, ook bij
de release `ocarina-v0.3.0-beta`). Flashen zoals altijd: dubbel op reset, het
.uf2-bestand op de USB-schijf `Himalia` zetten.

## Idee

SAMPLE OUT is een fysiek model van een ocarina, geen sample. Een ocarina is
een Helmholtz-resonator (één resonantie, vrijwel geen boventonen) die door
een luchtstraal (jet) bij het labium wordt aangeblazen. Het model doet precies
dat: de druk in de holte komt met een looptijd terug bij de jet, de jet
verzadigt (tanh) en drijft de resonator. Daardoor gedraagt het zich als een
echte ocarina:

- **harder blazen = iets hoger**; lage noten zijn gevoeliger dan hoge;
- **ademcurve**: zachte lage noten, luide hoge noten (12-gaats);
- vrijwel zuivere toon met ademruis, een korte "chiff" bij elke getongde noot;
- bij een lange noot komt er na ~0,35 s vanzelf een rustige ademvibrato (~5 Hz).

In melodiemodus speelt hij zijn **eigen deuntjes** (zie onder).

## Bediening

| Himalia | Ocarina |
|---|---|
| SAMPLE TUNE knop + CV | toonhoogte: knop over het bereik van het model, in halve tonen; CV 1 V/oct erbovenop. Noten buiten het bereik vouwen per octaaf terug |
| RATCHET knop | model (7, zie onder) |
| SAMPLE SELECT knop + CV | klank: links zoet en zuiver (de "game"-klank) ... rechts luchtig en rieterig (meer ademruis, 2e boventoon, randtoon) |
| CLOCK RATE knop | adem / dynamiek: links zacht, midden = zuiver, rechts luid. Zoals een echte ocarina iets lager bij zacht en iets hoger bij luid; de "speler" corrigeert ~70 % daarvan |
| CV IN RATE jack | adem- / velocity-CV, 0 ... +10 V = zacht ... vol (0 V is zacht, niet stil). Niet ingeplugd = alleen de knop |
| TRIGGER in / knop | gate: blazen zolang hij hoog is, elke nieuwe gate wordt getongd. Toonhoogte veranderen terwijl de gate hoog blijft = legato (gebonden) |
| BIT schakelaar | **melodiemodus**: de ocarina speelt zijn eigen deuntjes op de trigger-klok; SAMPLE TUNE kiest dan de toonsoort (grondtoon) |
| A/B knop (sample-kant) | A = droog, B = console-galm; welke galm hangt aan het model (zie onder) |
| SPREAD knop + CV | melodie: links = vast deuntje (herhaalt elke 32 stappen), rechts = steeds nieuw |
| A/B knop (squares-kant) | toonladder: A = ocarina-5-toons (1 b3 5 6), B = majeur |
| SQUARES MAIN TUNE + CV | grondtoon van de 6 squares / CV-uit (zoals op `main`) |
| ruis-kant DAC uit | melodie-CV, 1 V/oct, 0 ... +5 V |
| PA22 (digitale ruis uit) | 5 ms trigger op elke melodienoot |
| LED CLK | aan zolang de ocarina klinkt |
| 6 square-uitgangen | volgen de melodie (melodie, sub-octaaf, terts/kwart eronder, kwint, octaaf, bourdon) |

## Modellen (RATCHET)

| # | model | bereik | bijzonder |
|---|---|---|---|
| 0 | sopraan C (12-gaats) | A6 ... F8 | helder, hoog |
| 1 | alt C (12-gaats) | A5 ... F7 | de klassieke ocarina zoals in de game, standaard |
| 2 | bas C (12-gaats) | A4 ... F6 | zacht en donker, trager aanspreken |
| 3 | dubbele alt C | A5 ... C8 | 2 kamers (A5–D#7, E7–C8); een kamerwissel wordt opnieuw aangeblazen, de hogere kamer klinkt iets luider en luchtiger |
| 4 | triple alt C | A5 ... G8 | 3 kamers (+ C#8–G8) |
| 5 | consort | | bas + alt + sopraan in octaven, net niet tegelijk, licht ontstemd t.o.v. elkaar |
| 6 | duet | | twee alten + bas. Melodiemodus: tweede stem een diatonische terts eronder; anders een kwint eronder |

**v0.2: alles klinkt een octaaf hoger dan de echte instrumenten** (instelbaar met `OC_SHIFT` in `ocarina.h`, 0 = echte hoogte). De bereiken zijn verder die van de gangbare 12-gaats C-ocarina's (drie halve tonen
subgaten onder de C) en de meerkamer-indeling (Aziatisch systeem).

## Console-galmen (v0.3)

Elk model heeft vast zijn eigen galm; A/B (sample-kant) zet hem aan of uit.
Alle drie draaien op 32 kHz, net als de consoles, dus de galm heeft hun
bandbreedte en een beetje van hun korrel.

| model | galm | sfeer |
|---|---|---|
| sopraan | GameCube, open | luchtig en helder, zeewind ("Wind Waker") |
| alt | SNES-echo, lang (80 ms) | kerker-echo ("A Link to the Past") |
| bas | Wii, donkere hal | groot en donker ("Twilight Princess") |
| dubbel | GameCube, hal | eilandhal, iets langer |
| triple | Wii, hemeltempel | groot en luchtig ("Skyward Sword") |
| consort | SNES-echo, kort (48 ms) | kamer-echo |
| duet | Wii, donker middel | |

- **SNES**: emulatie van de echo-eenheid van de S-DSP zoals gedocumenteerd
  (SNESdev wiki, SnesLab): echobuffer van EDL × 16 ms, 8-taps FIR (FIR0 op het
  oudste sample, 16-bit som, geclipt), terugkoppeling EFB, echovolume EVOL,
  15-bit buffer. De herhalingen worden steeds donkerder door het FIR-laagdoorlaatfilter.
- **GameCube**: galm in de stijl van de GameCube-SDK-galmen: pre-delay, vroege
  reflecties, 4 gedempte kamfilters, 2 allpasses.
- **Wii**: rijkere, licht gemoduleerde galm: diffusie + een 4-lijns feedback
  delay network.

Er zit geen code of data van Nintendo in: de presets (vertraging,
terugkoppeling, FIR, nagalmtijd, demping) zijn eigen waarden, op het gevoel
van die games afgesteld. Gemeten nagalm (host-test): GameCube ~1,5 / 2 s,
Wii ~2,3 ... 3 s, SNES-echo lang ~1,6 s.

## Eigen melodieën (melodiemodus, BIT aan)

Elke trigger is één stap. Een deuntje is vier zinnen van acht stappen in de
klassieke volksliedvorm **A A' B A''**: A, A' met een open einde, B een stap
of twee hoger, A'' eindigt op de grondtoon. Een stap is een noot, een
aanhouding of een rust (ademhalen, de ocarina stopt). Kleine stapjes worden
soms gebonden (legato), de rest wordt getongd.

De twaalf motieven zijn voor deze firmware geschreven; er zitten geen
bestaande (game)melodieën in. Om ook per ongeluk niet in de bekende
"twee keer drie noten"-liedjes te belanden, speelt de generator nooit twee keer
achter elkaar dezelfde drie-noten-cel.

SPREAD werkt als een Turing-machine: links staat het deuntje vast, een beetje
open laat het langzaam veranderen (de wijzigingen blijven bewaard), helemaal
open is het elke keer anders.

Tip: tempo komt van je klok/sequencer. Lange gates (langzame klok) geven
lange, zingende noten met vibrato; snel klokken geeft vlotte getongde loopjes.

## Gemeten (host-test, `tests/ocarina_smoke.cpp`)

- zuiverheid: alle modellen binnen ±1,5 cent op de middenstand van de ademknop;
- adem → toonhoogte (alt, met 70 % correctie): laagste noot −43 / +25 cent,
  midden −29 / +14, hoogste −22 / +10 (zacht / luid). Ongecorrigeerd volgt dit
  de gemeten ademcurves van echte ocarina's (~230 cent per ln(druk) onderin,
  ~80 bovenin, ~2,3× zoveel druk voor de hoogste noot als voor de laagste);
- boventonen bij de zoete klank: 2e ≈ −46 ... −58 dB, 3e ≈ −33 dB;
- aanspreken 30 ... 55 ms (bas laag het traagst), stopt binnen 20 ms na de gate;
- galm blijft begrensd en sterft uit in ~5 s;
- melodie: vast = exact herhalend per 32 stappen, nooit een herhaalde drie-noten-cel.

## Bekend / nog niet

- Ijking van de CV-ingangen is die van `main` (constanten in de sketch), niet
  de in flash opgeslagen ijking van de strings-firmware.
- Er is geen envelope-uitgang; de LED CLK geeft aan wanneer hij klinkt.
- Nog niet op hardware gehoord: graag horen hoe de ademknop, de chiff en de
  galm uitpakken.
