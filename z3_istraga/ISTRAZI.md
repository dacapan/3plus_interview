# Zadatak 3

## Tri pitanja kupcu prije zahvata

1. **Možete li poslati PC skriptu, sirovi izvadak loga oko nekoliko rupa i podatak ide li veza preko USB-UART adaptera?** Iz koda i sirovih bajtova odmah doznajem tko stavlja vremensku oznaku, koristi li se kontrola toka ili mrežni disk te može li uzrok biti skripta ili adapter bez izlaska u pogon.
2. **Jesu li PC, kabel, skripta i odredište datoteke isti kao u hali bez motora?** Samo ako jesu, vjerojatno je da su smetnje motora uzrokovale grešku na komunikaciji.
3. **Postoji li dnevnik uključivanja motora ili smjena s vremenima?** Ako se rupe ne poklapaju s pokretanjem motora, vjerojatnije je da je greška na PC strani ili na firmware-u uređaja nego na kanalu.

## Hipoteze po rastućem trošku provjere u logu

Iz loga utvrdim gdje nastaje oznaka. Ako na uređaju onda timestamp raste točno po 10 ms i nakon gubitka napajanja kreće iz nule. Oznaka PC-a ima jitter od nekoliko ms i grupe redaka s istim vremenom.

1. **[Potrošač] Skripta na PC-u ima zastoj upisa** Prekid upisa skripte dok čeka na disk/mrežu. U logu tražim rupu od 200ms. Ako 20-ak validnih uzoraka nakon rupe ima isti timestamp sa PC-a znači da je skripta odjednom ispraznila sve što je imala u ulaznom spremniku. Ako u zbroju uzoraka nije ~100 linija/s odn. ako nedostaje 20-ak linija odbacjuem hipotezu.

2. **[Prijenos] EMI smetnja motora oštećuje bajtove na UART liniji** U logu prije rupa tražim ne-ASCII znakove i npr spojene linije jer je `\r\n` oštećen. Nakon rupa od 200ms uredni zapisi bez kopija.

3. **[Potrošač/Prijenos] Skripta ponovno otvara COM port zbog smetnje motora.** USB-UART adapter može bit osjetljiv na EMI smetnje, moguće da se nakratko odspoji i spoji natrag. Možda skripta zapiše što ima u ulaznom spremniku na close COM porta, bez da obriše vlastiti lokalni. I onda ponovo ti isti uzorci ostaju kad se ponovno otvori port. Usporedim linije prije i poslije rupa. Ako je duljina ponovljenog bloka u bajtima kroz sve incidente na nekom okruglom broju (veličina buffera npr. 512/4096 B) pa nakon toga rupa i onda identični uzorci to može biti potvrda.

4. **[Proizvođač] Firmware blokira i ponovno šalje iz DMA / fifo TX spremnika.** Petlja zablokira, propušta ~20 uzoraka, neosvježeni DMA spremnik pošalje zadnji blok gotovih linija još jednom. U logu provjerim koliki je skok ADC signala i MCU vremena preko rupe i jesu li kopije uvijek isti broj uzoraka. Npr. cijele linije L98, L99, L100, bez UART smeća ponovljene iste cijele linije L98, L99, L100, nagli skok ADC vrijednosti (i MCU oznake za ~200 ms), uredan nastavak L121, L122.

## Eksperiment za dvije vodeće hipoteze H3 i H4

Bez izmjene skripte i firmware-a do iduće pojave spojim se na TX uređaja odn. RX PC-a i RTS/CTS linije. Snimam sirovi promet s timestampovima.

- **Ishod za H3 (PC / adapter / skripta):** Na TX-u uređaja ide neprekinut niz urednih linija svakih 10 ms bez rupe i duplikata (ili pauzu zatraži PC preko RTS/CTS), dok rupa i kopije postoje samo u na PC logu.

- **Ishod za H4 (proizvođač / MCU):** Bez deaktivacije RTS/CTS PC-a, na TX izlazu uređaja postoji stanka od ~200 ms i iste ponovljene cijele linije kao na PC logu.

- **Promjena mišljenja za vodeću hipotezu H3**
- Pasivni snimač na TX pinu uređaja zabilježi istu rupu ili kopije bez zahtjeva za pauzu s PC-a.
- Skripta čita i piše nebufferirano liniju po liniju bez ponovnog otvaranja porta, a OS dnevnik PC-a nema nijedan zapis odspajanja adaptera u vrijeme incidenata.

## Promjene u firmwareu

- Pri dovršetku pretvorbe uz svaki uzorak bilježim redni broj (sample_seq_num) i vrijeme s neovisnog hardverskog brojača (tick_ms).
- Prijenosima na žici isto dodati redni broj (frame_sequence_num). Isti uzorak s novim brojem slanja znači ponovno slanje iz uređaja.
- Dodajem CRC po liniji kako bih otkrio i zamjenu jedne znamenke drugom.