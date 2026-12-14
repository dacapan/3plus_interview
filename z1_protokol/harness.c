/* -----------------------------------------------------------------------------
 * harness.c — mjerenje koje pokrece evaluator. NE MIJENJATI.
 *
 * Harness ne cita nikakvu datoteku i ne treba podatke od vas: sve payloade
 * generira sam, deterministicki, pa je svaki ispis ponovljiv. On poziva VASE
 * funkcije i broji sto se dogodi.
 *
 *   make && ./harness
 * -------------------------------------------------------------------------- */
#include "protocol.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define MAXPL    256
#define MAXWIRE  1024
#define BUDGET   5      /* najveci dopusteni trosak uokviravanja, u bajtovima */

static uint8_t       rx_buf[MAXPL + 8];
static size_t        rx_len;
static int           rx_count;
static int           rx_bad;
static wire_status_t rx_st;
static int           rx_ok_cls[4];

static void on_frame(wire_status_t st, uint8_t cls, const uint8_t *p,
                     size_t n, void *u)
{
    (void)u;
    rx_st = st; rx_len = n; rx_count++;
    if (st == WIRE_OK) {
        rx_ok_cls[cls & 3u]++;
        if (n <= MAXPL) memcpy(rx_buf, p, n);
    } else {
        rx_bad++;
    }
}

/* cetiri karakteristicna sadrzaja: generiran uzorak, same nule, sami 0xFF
 * i najcesci "specijalni" bajtovi (0x00, 0x55, 0xAA, 0x7D) */
static void payload_fill(uint8_t *p, size_t n, int mode)
{
    static const uint8_t spec[4] = { 0x00u, 0x55u, 0xAAu, 0x7Du };
    for (size_t i = 0; i < n; i++) {
        switch (mode) {
        case 0: p[i] = (uint8_t)(i * 37u + 11u); break;
        case 1: p[i] = 0x00u; break;
        case 2: p[i] = 0xFFu; break;
        default: p[i] = spec[i & 3u]; break;
        }
    }
}

static void decode(const uint8_t *wire, size_t n)
{
    wire_decoder_reset(on_frame, NULL);
    for (size_t i = 0; i < n; i++) wire_decoder_feed(wire[i]);
}

/* 1 ako je tocno jedan okvir primljen, OK, iste duljine i sadrzaja */
static int roundtrip(uint8_t cls, size_t plen, int mode, size_t *on_wire)
{
    uint8_t wire[MAXWIRE], pl[MAXPL];

    payload_fill(pl, plen, mode);
    *on_wire = wire_encode(cls, pl, plen, wire, sizeof wire);
    if (*on_wire == 0) return 0;

    rx_count = 0; rx_bad = 0; rx_st = (wire_status_t)-1; rx_len = 0;
    decode(wire, *on_wire);

    return (rx_count == 1 && rx_st == WIRE_OK && rx_len == plen &&
            memcmp(rx_buf, pl, plen) == 0);
}

int main(void)
{
    int fails = 0;

    printf("== 1. Trosak uokviravanja po okviru (budzet: <= %d B) ==\n", BUDGET);
    printf("   sve sto nije payload: zaglavlje, oznaka klase, provjera, escape,\n");
    printf("   delimiter... Mjeri se za cetiri sadrzaja, jer escape sheme ovise\n");
    printf("   o podacima. Brojevi su bajtovi uokviravanja.\n\n");
    printf("   %-9s %-9s %-9s %-9s %-9s %s\n",
           "payload", "uzorak", "0x00", "0xFF", "spec", "sud");
    {
        size_t sizes[] = { 6, 12, 36, 192 };
        for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
            size_t f[4]; size_t worst = 0; int ok_all = 1;
            for (int m = 0; m < 4; m++) {
                size_t w = 0;
                int ok = roundtrip(WIRE_CLS_TELEMETRY, sizes[i], m, &w);
                f[m] = w - sizes[i];
                if (f[m] > worst) worst = f[m];
                if (!ok) ok_all = 0;
            }
            if (worst > BUDGET) fails++;
            printf("   %3zu B     %2zu B      %2zu B      %2zu B      %2zu B      %s\n",
                   sizes[i], f[0], f[1], f[2], f[3],
                   ok_all ? (worst <= BUDGET ? "OK" : "PREKO BUDZETA") : "FAIL");
        }
        printf("\n   Budzet je %d B po okviru, neovisno o sadrzaju. Ako tvoj format\n", BUDGET);
        printf("   negdje potrosi 6 B, ne prolazi — ma koliko to bilo rijetko.\n");
    }

    printf("\n== 2. Ostale klase (round-trip mora proci, budzet isto) ==\n");
    {
        size_t other[] = { 0, 4, 8, 12, 192 };
        for (unsigned i = 0; i < sizeof other / sizeof other[0]; i++) {
            for (unsigned c = 1; c <= 2; c++) {
                size_t w = 0;
                int ok = roundtrip((uint8_t)c, other[i], 0, &w);
                size_t fr = w ? w - other[i] : 0;
                if (!ok || fr > BUDGET) fails++;
                printf("   klasa %u, %3zu B : %s, uokviravanje %zu B\n",
                       c, other[i], ok ? "OK" : "FAIL", fr);
            }
        }
    }

    printf("\n== 3. Kapacitet veze na 115200 8E1 (informatvno) ==\n");
    {
        const double bytes_s = 115200.0 / 11.0;
        size_t w = 0;
        roundtrip(WIRE_CLS_TELEMETRY, 6, 0, &w);
        printf("   11 bita po bajtu -> %.1f B/s sirovog UART-a\n", bytes_s);
        printf("   jedan uzorak: 6 B payloada + %zu B uokviravanja = %zu B\n",
               w - 6, w);
        printf("   50 Hz -> %.0f B/s = %.2f %% kanala; ostatak je rezerva\n",
               50.0 * (double)w, 100.0 * 50.0 * (double)w / bytes_s);
        printf("   (kanala ima 20-ak puta vise nego sto treba — budzet iz\n");
        printf("   zahtjeva 2 nije o kapacitetu, nego o tome koliko je okvir dugacak.)\n");
    }

    printf("\n== 4. Neotkrivene jednobitne greske (okvir 36 B payloada) ==\n");
    {
        uint8_t wire[MAXWIRE], bad[MAXWIRE], pl[MAXPL];
        size_t w;
        unsigned undet = 0;
        payload_fill(pl, 36, 0);
        w = wire_encode(WIRE_CLS_TELEMETRY, pl, 36, wire, sizeof wire);
        for (size_t bit = 0; bit < w * 8u; bit++) {
            memcpy(bad, wire, w);
            bad[bit / 8u] ^= (uint8_t)(1u << (bit % 8u));
            rx_count = 0; rx_st = (wire_status_t)-1;
            decode(bad, w);
            if (rx_count > 0 && rx_st == WIRE_OK) undet++;
        }
        printf("   okvir %zu B = %zu bitova; neotkrivenih: %u\n", w, w * 8u, undet);
        if (undet) fails++;
    }

    printf("\n== 5. Neotkrivene dvobitne greske (20000 parova, seed 1) ==\n");
    {
        uint8_t wire[MAXWIRE], bad[MAXWIRE], pl[MAXPL];
        size_t w;
        unsigned undet = 0;
        payload_fill(pl, 36, 0);
        w = wire_encode(WIRE_CLS_TELEMETRY, pl, 36, wire, sizeof wire);
        srand(1);
        for (unsigned t = 0; t < 20000u; t++) {
            size_t a = (size_t)(rand() % (int)(w * 8u));
            size_t b = (size_t)(rand() % (int)(w * 8u));
            if (a == b) continue;
            memcpy(bad, wire, w);
            bad[a / 8u] ^= (uint8_t)(1u << (a % 8u));
            bad[b / 8u] ^= (uint8_t)(1u << (b % 8u));
            rx_count = 0; rx_st = (wire_status_t)-1;
            decode(bad, w);
            if (rx_count > 0 && rx_st == WIRE_OK) undet++;
        }
        printf("   neotkrivenih: %u / 20000\n", undet);
        if (undet) fails++;
    }

    printf("\n== 6. Resync: smece izmedju okvira ==\n");
    {
        uint8_t wire[MAXWIRE];
        size_t  w;
        size_t  glen[] = { 1, 3, 7, 17, 40 };
        unsigned tot_ok = 0;
        payload_fill((uint8_t *)0, 0, 0);
        {
            uint8_t pl[MAXPL];
            payload_fill(pl, 36, 0);
            w = wire_encode(WIRE_CLS_TELEMETRY, pl, 36, wire, sizeof wire);
        }
        for (unsigned g = 0; g < sizeof glen / sizeof glen[0]; g++) {
            uint8_t stream[4096];
            size_t  n = 0;
            for (size_t k = 0; k < glen[g]; k++)
                stream[n++] = (uint8_t)(0xA5u * (k + 1u) + 0x0Fu);
            for (int f = 0; f < 4; f++) { memcpy(stream + n, wire, w); n += w; }
            rx_count = 0; rx_bad = 0; rx_ok_cls[0] = 0;
            decode(stream, n);
            printf("   smece %2zu B + 4 okvira -> dekodirano %d/4, odbaceno %d\n",
                   glen[g], rx_ok_cls[0], rx_bad);
            tot_ok += (unsigned)rx_ok_cls[0];
        }
        printf("   ukupno nakon smeca: %u/20 okvira\n", tot_ok);
        if (tot_ok < 16u) fails++;
    }

    printf("\n== 7. Fuzz: 100000 slucajnih bajtova, pa tri okvira ==\n");
    {
        uint8_t wire[MAXWIRE], pl[MAXPL];
        size_t  w;
        payload_fill(pl, 36, 0);
        w = wire_encode(WIRE_CLS_TELEMETRY, pl, 36, wire, sizeof wire);
        wire_decoder_reset(on_frame, NULL);
        srand(7);
        for (int i = 0; i < 100000; i++) wire_decoder_feed((uint8_t)(rand() & 0xFF));
        rx_count = 0; rx_bad = 0; rx_ok_cls[0] = 0;
        for (int f = 0; f < 3; f++)
            for (size_t i = 0; i < w; i++) wire_decoder_feed(wire[i]);
        printf("   petlja se vratila; nakon 100k smeca dekodirano %d/3 okvira\n",
               rx_ok_cls[0]);
        if (rx_ok_cls[0] < 2) fails++;
    }

    printf("\n== 8. Encode u premali buffer mora vratiti 0 ==\n");
    {
        uint8_t pl[16], out[4];
        size_t r;
        payload_fill(pl, sizeof pl, 0);
        r = wire_encode(WIRE_CLS_CONFIG, pl, 12, out, sizeof out);
        printf("   wire_encode(12 B u 4 B buffera) = %zu %s\n", r,
               r == 0 ? "(0, OK)" : "(ocekivano 0, FAIL)");
        if (r != 0) fails++;
    }

    printf("\n== REZULTAT: %s ==\n", fails ? "FAIL" : "OK");
    return fails ? 1 : 0;
}
