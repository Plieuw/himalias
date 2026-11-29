# Himalia Strings v1.77.0-beta

## Uitgangsniveau: geen dichtgedrukte master meer

Bij volle velocity kwam het signaal vóór het vangnet tot ~8 V (overstuurd tot ~11 V).
Het look-ahead vangnet drukte dat 4-7 dB weg, tot 24 % van de tijd: hoorbaar als
een dichtgeknepen, clippende master.

- Uitgangsversterking 0,62 → 0,50.
- Nieuwe bus-compressor (L/R gekoppeld): 2:1 boven 2,25 V, ~0,2 ms attack,
  ~400 ms release. Geen clipper; zachte notes blijven onaangetast.
- Vangnet-plafond 4,98 V → 4,7 V (marge voor tolerantie in de uitgangstrap).

Gemeten (alle 24 modellen, sequence over 4 octaven):

| velocity | piek voorheen | piek nu | vangnet actief |
|---|---|---|---|
| normaal (0,6) | 3,6 V | 2,9 V | 0 % |
| vol (1,0) | 4,98 V (8 V ingedrukt) | ≤ 4,4 V | 0 % |
| overstuurd (1,25) | 4,98 V (11,8 V ingedrukt) | 4,7 V | ≤ 1,3 % |

CPU: +~35 instructies per sample (~1,4 % van het budget).
