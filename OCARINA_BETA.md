# Himalia Ocarina beta

Branch: `himalia-ocarina-beta` (schoon vanaf `main`). `main` blijft de
resonator-lijn, `himalia-strings-beta` de strijkers.

Firmware: `firmware/Himalia_ocarina_v0.6.0-beta.uf2` (door CI gebouwd, ook bij
de release `ocarina-v0.6.0-beta`). Flashen zoals altijd: dubbel op reset, het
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

## Bediening (v0.5: per paneelsectie, voor mono aansturing)

Gemaakt voor mono: één gate, één pitch-CV, één velocity-CV. Elke sectie van
het paneel heeft één rol.

**SAMPLE-sectie = de speler**

| Himalia | Ocarina |
|---|---|
| SAMPLE TUNE knop + CV | toonhoogte: knop over het bereik van het model (halve tonen), CV 1 V/oct. Melodiemodus: de toonsoort |
| TRIGGER in / knop | gate: blazen zolang hij hoog is; elke nieuwe gate wordt getongd, toonhoogte veranderen onder de gate = legato |
| RATCHET knop | model (7, zie onder) |
| SAMPLE SELECT knop + CV | klank: zoet en zuiver ... luchtig en rieterig (en hoeveel wind je hoort) |
| A/B knop (sample-kant) | console-galm uit / aan (welke galm hangt aan het model) |
| BITRATE knop | melodiemodus: de ocarina speelt eigen deuntjes op je gate als klok |

**NOISE-sectie = de lucht**

| Himalia | Ocarina |
|---|---|
| CLOCK RATE knop | adem / dynamiek: zacht ... luid (midden = zuiver) |
| CV IN RATE jack | adem- / velocity-CV, 0 ... +10 V = zacht ... vol |
| SAMPLE/HOLD CV OUT | **WIND**: vloeiende random modulatie (sample & hold met slew), ±5 V. Bij elke noot een nieuwe windvlaag die in een half tempo (uit je gates) toe-glijdt; speelt er niets, dan langzaam drijvende vlagen. Dezelfde wind waait ook intern: vlagen op de ademruis (meer aan de luchtige kant van SAMPLE SELECT) en een vleugje op de adem (±4 cent). Patch hem naar een filter, VCA of pan en alles ademt mee |
| DIGITAL NOISE TRIGGER IN | **FRASE** (v0.6): hier eindigt de frase (met glinster als hij op de grondtoon thuiskwam), de volgende noot begint een nieuwe (flick, expressie). Melodiemodus: de ocarina haalt adem en het deuntje begint opnieuw bij stap 1, zo loopt het gelijk met de maat of het patroon van je sequencer. Patch bv. een klokdeler (÷8, ÷16) of de reset/EOC van je sequencer |
| DIGITAL NOISE OUT | 5 ms trigger bij elke ocarinanoot (getongd of gebonden), in beide modi |
| LED CLK | aan zolang de ocarina klinkt |

**SQUARES-sectie = de begeleiding, altijd in de toonsoort van de ocarina**

| Himalia | Ocarina |
|---|---|
| SQUARES MAIN TUNE knop | octaaf onder de ocarina: −3, −2, −1, 0 (4 standen) |
| SQUARES MAIN TUNE CV | transponeren, 1 V/oct |
| SPREAD knop + CV | melodie: links vast ... rechts steeds nieuw |
| A/B knop (squares-kant) | toonladder: A = ocarina-5-toons (1 b3 5 6), B = majeur |
| 6 square-uitgangen | zelf spelen: jouw noot, akkoordgrondtoon, terts, kwint, jouw noot +1 oct, bourdon. Het akkoord is het eerste van I, IV, V, vi, ii in de gehoorde toonsoort dat je noot bevat (een noot buiten de toonsoort krijgt een majeurakkoord op zichzelf). Melodiemodus: melodie, akkoord, bourdon |

De melodie-CV-uitgang van v0.1–v0.4 is vervallen: de S&H CV OUT is nu de wind.
ANALOG NOISE OUT, de ruismix-knop, CV IN NOISE FILTER en de comparator zijn
puur analoge hardware en werken zoals altijd (de firmware raakt ze niet).
De fabrieksfirmware las de DIGITAL NOISE TRIGGER IN nooit uit, dus de pin is
niet gedocumenteerd. v0.6 luistert op de twee vrije digitale ingangen naast de
sample-trigger (PB22 en PA27): de ruststand wordt bij opstarten geleerd, een
pin die vanzelf blijft schakelen wordt uitgezet. De seriële monitor (115200
baud) toont `phrase_in PB22` of `PA27` en het aantal triggers zodra hij er
een ziet. Reageert de jack niet, dan zit hij op een andere pin: laat het
weten.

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

## Adaptief spelen (v0.4)

De ocarina leest je gewone gate- en note-stroom (van de jacks of van de eigen
melodiegenerator) zoals een speler in de game met de stick zou spelen. Er is
geen klokingang: tempo en karakter komen uit de gates zelf. Dezelfde frase
klinkt altijd hetzelfde.

- **Tempo en karakter**: het gemiddelde tijdsverschil tussen noten en de
  gate-lengte (legato) geven de expressie E (0 ... 1). Langzaam en gebonden
  spelen geeft veel expressie, snelle staccato-loopjes bijna niets.
- **Inbuigen**: een sprong omhoog van een kwart of meer begint 35 ... 105 cent
  te laag en buigt in 40 ... 130 ms naar de noot. Een gebonden sprong
  (toonhoogte verandert terwijl de gate hoog blijft) glijdt erin.
- **Flick**: elke tweede frase begint, als het expressief is, met een snelle
  hele-toonsvoorslag van boven (30 ... 50 ms).
- **Wiebel-vibrato**: aangehouden noten krijgen na ~0,3 s een toonhoogte-
  vibrato van 12 ... 40 cent bovenop de ademvibrato.
- **Afval**: een lange laatste noot (langer dan het tempo) zakt bij het
  loslaten 40 ... 150 cent weg terwijl de adem uitsterft.
- **Toonsoort**: uit de laatste noten (toonklassen-histogram, Krumhansl-
  Kessler-profiel). Het duet speelt daarmee een diatonische terts eronder.
- **"Geheim"-glinster**: een frase van 8+ noten met een sprong van een kwint
  of meer die op de grondtoon eindigt, krijgt een opgaande gebroken akkoord-
  glinster van belletjes (eigen figuur, geen kopie). Hooguit eens per 20 s.

## Zelda-harmonie in de melodiegenerator (v0.4)

Elk deuntje (32 stappen) krijgt een akkoordschema, één akkoord per 4
stappen, met de wendingen die Zelda-muziek typeren (zonder iets te citeren):

- majeur (A/B squares = B): bVI – bVII – I-slotwending, mineur iv in majeur,
  chromatische mediant I – bIII, de Lydische lift I – II;
- 5-toons (A): i – bVII – bVI – bVII, met soms een majeur slotakkoord.

De melodie volgt het akkoord: in majeur krijgt elk akkoord zijn modus
(Aeolisch bij geleende akkoorden, Lydisch bij II, Mixolydisch bij bVII); op
de sterke stappen schuift een noot die een halve toon naast een akkoordtoon
ligt erop. De squares spelen nu melodie, akkoordgrondtoon, terts, kwint,
melodie-octaaf en een bourdon op de toonsoort. Het duet speelt de akkoordtoon
eronder.

**Toonsoortwissels**: aan het begin van een deuntje kan de toonsoort
verschuiven (kleine terts omhoog, grote terts omlaag, hele toon, naar de
kwart) en na een of twee deuntjes weer thuiskomen. Bij thuiskomen klinkt de
glinster. SPREAD links = vast: één schema, geen wissels (dan elke 8 deuntjes
een glinster).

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
- melodie: vast = exact herhalend per 32 stappen, nooit een herhaalde drie-noten-cel;
- gebaren: inbuigen −100 cent is na 250 ms weer zuiver (+0,8 cent), flick +155 cent,
  wiebel ±42 cent (30 cent + adem), afval −150 cent na 50–90 ms;
- interpretatie: langzaam legato E 0,83 met inbuiging op de sprong; snel staccato
  E 0,00 zonder gebaren; toonsoort C en G majeur goed herkend;
- harmonie: geen halve-toons-botsingen met akkoordtonen op sterke stappen,
  toonsoort hooguit 4 halve tonen weg en komt altijd terug.

## Bekend / nog niet

- Ijking van de CV-ingangen is die van `main` (constanten in de sketch), niet
  de in flash opgeslagen ijking van de strings-firmware.
- Er is geen envelope-uitgang; de LED CLK geeft aan wanneer hij klinkt.
- Nog niet op hardware gehoord: graag horen hoe de ademknop, de chiff en de
  galm uitpakken.
