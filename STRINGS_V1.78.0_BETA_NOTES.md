# Himalia Strings v1.78.0-beta

## Glijden weer per snaar, geen onmogelijke glijders

- **Bereik per snaar.** Een legato-lijn klom eindeloos over één snaar
  (G3 → D4 → A4 → E5 allemaal glijdend over de G-snaar, tot 28 halve tonen
  boven de losse snaar). Nu blijft de vinger alleen op de snaar zolang de
  noot binnen bereik is (een kwint boven de losse snaar); daarboven wisselt
  de speler van snaar, zonder glijder. Alleen de hoogste snaar klimt verder.
- **Eerste positie = vingerval.** Liggen beide noten binnen de eerste
  positie, dan valt er alleen een vinger (~12 ms), geen hoorbare
  positiewissel. Reikwijdte: viool/altviool een kwint, cello een grote
  terts, bas een hele toon.
- **Juiste glijtijd vanaf de eerste sample.** De glijtijd werd berekend met
  het interval van de vorige noot (één control-tick lang). Nu meteen met het
  nieuwe interval; een glijder wordt halverwege niet meer herberekend.
- **Geen aanglijden bij losse noten.** Komt de pitch-CV net na de gate, dan
  gleed een détaché/staccato-noot ~25 ms vanaf de vorige toon. Nu springt de
  noot in de eerste 8 ms direct naar zijn toon.

Tests toegevoegd (falen op v1.77, slagen nu). CPU gelijk aan v1.77.
