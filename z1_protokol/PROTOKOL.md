# UART protokol R1 → R2

## 1. Format po klasama

| Klasa (ID) | Payload | Okvir na žici | Duljina okvira |
|---|---:|---|---:|
| Telemetrija (0) | 6 B | `00 · COBS(payload · trailer) · 00` | 11 B |
| Konfiguracija (1) | 4–12 B | `00 · COBS(payload · trailer) · 00` | 9–17 B |
| Dijagnostički blok (2) | 0–192 B | `00 · COBS(payload · trailer) · 00` | 5–197 B |

`trailer` = (class << 14) | CRC-14; 2B; big endian

`class` = 2-bitni ID klase

`COBS` = Consistent Overhead Byte Stuffing, ovaj koder mijenja svaki bajt 0x00 u udaljenost do sljedeće nule. Za nizove manje od 254 bajta trošak je konstantan - 1 bajt (dodan na početak, udaljenost do prve nule). Nula se escape-a jer je uzeta kao delimiter.

Duljina payloada se računa implicitno kao duljina izlaza COBS dekodera umanjena za 2, također fiksno.

Žični sloj prihvaća 0–192 B za svaku poznatu klasu (ID < 3), jer
harness traži npr. konfiguracijske okvire od 0 i 192 B. 
Ako želimo odbaciti krive duljine payload-a po klasi (npr Telemetrija od 8B il Konfiguracija od 2B) to je potrebno odraditi u aplikativnom sloju.

## 2. Trošak uokviravanja

Trošak za svaki mogući sadržaj:

 **2 B trailera + 1 B COBS-a + 2 B delimitera = 5 B**. => MAX 197 B poruke

## 3. Provjera i granice zaštite

CRC-14 se računa nad `payload · (class << 6)`, bitovi `[5:0]` zadnjeg (LSB) bajta su nula. 

COBS kodovi i delimiteri ne ulaze u CRC. 

Dva bita klase i 14 bita CRC-a stanu u 2 B; Dulji polinom bi uz slanje tipa klase tražio >5 B na uokviravanje.

Polinom je `g(x) = x^14 + x^10 + x^9 + x^6 + x^2 + 1` (`0x4645`; `0x2322`). 

Izvor : [https://users.ece.cmu.edu/~koopman/crc/index.html](https://users.ece.cmu.edu/~koopman/crc/index.html)
za taj polinom navodi Hammingovu udaljenost
\>= 4 za nizove do 8177 bitova. Ovdje ih je najviše
`(192 + 1) × 8 = 1544`. Teorija informacije kaže da kod sa Hammingovom udaljenosti D može detektirati D-1 - bitne greške.
Također CRC polinom stupnja N detektira sve burst pogreške duljine \<= N bitova.  

## 4. Resinkronizacija i kompromis

Nakon reseta dekoder čeka prvi, početni delimiter `00`. Zatim sprema najviše 195 nenultih
bajtova (`192 + 2 + 1`). Na drugi `00`, provjerava segment i spreman je za primanje novog okvira. 

Ako nakon početnog delimitera stignu 196 uzastopna nenulta bajta, dekoder prelazi u odbacivanje do ponovnog simbola `00`. Tada se prijavi `WIRE_OVERFLOW` i prima novi okvir.
Resinkronizacija traje koliko ima odbačenih bajtova smeća do sljedećeg okvira.

Ako nakon početnog delimitera stigne koruptirani niz (nije prosao crc npr), odluka o odbacivanju paketa je pri zaprimanju završnog delimitera, odn. max 197. bajtu okvira.

Ako je završni delimiter koruptiran, početna `00` idućeg ispravnog okvira vraća dekoder u sinkronizaciju - ispravni okvir se prijavi na završnom delimiteru tog ispravnog okvira. 

Ako je početni delimiter koruptiran, svi podaci se odbacuju, i završni delimiter
tog okvira prebacuje dekoder u stanje primanja. Na dolazak sljedećeg ispravnog okvira sa svojim delimiterom dekoder je sinkroniziran. Ovo proizlazi iz toga da dvije uzastopne nule dekoderu ne znače validan okvir.

Nema konačne granice od početka proizvoljno dugog smeća bez delimitera.

U varijanti samo sa završnim delimiterom ne dekodiraju se valjani paketi ako je ispred njih smeće, što je i pokazao test harness-a u sekciji 6 - prvi okvir svake od pet serija se nije dekodirao: **15/20**. S početnom i završnom nulom rezultat je **20/20**. Cijena je da duljinu saznajemo tek na kraju segmenta, a CRC ne štiti uokviravanje na žici.

## 5. Rezultat mjerenja

Čisti `make && ./harness` na Ubuntu: **`REZULTAT: OK`**, izlazni kod 0.
[ispis harnessa](./HARNESS.txt).