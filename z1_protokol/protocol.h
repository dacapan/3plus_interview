/* -----------------------------------------------------------------------------
 * protocol.h — javni API za Zadatak 1
 *
 * Ovaj header NE mijenjati. Harness ga includa i poziva funkcije iz
 * protocol.c. Format okvira na zici je vasa odluka; API ostaje isti.
 * -------------------------------------------------------------------------- */
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

/* Klase prometa. Vrijednosti su fiksne — harness ih koristi. */
#define WIRE_CLS_TELEMETRY 0u   /* 6 B po uzorku, 50 Hz, stalno */
#define WIRE_CLS_CONFIG    1u   /* 4-12 B, rijetko */
#define WIRE_CLS_BLOCK     2u   /* 0-192 B, jednom u minuti */

typedef enum {
    WIRE_OK = 0,        /* okvir primljen i provjera ispravna */
    WIRE_BAD_CHECK,       /* okvir kompletiran, provjera ne prolazi */
    WIRE_BAD_LEN,       /* duljina izvan dopustenih granica za klasu */
    WIRE_TRUNCATED,     /* okvir prekinut prije kraja */
    WIRE_OVERFLOW       /* okvir veci od internog buffera */
} wire_status_t;

/* Callback: poziva se za SVAKI kompletiran okvir, valjan ili odbacen.
 *   payload je dekodirani sadrzaj; NULL ako status != WIRE_OK.
 *   len je broj bajtova payloada.
 */
typedef void (*wire_cb_t)(wire_status_t status, uint8_t cls,
                          const uint8_t *payload, size_t len, void *user);

/* Kodira jedan okvir u out. Vraca broj bajtova na zici, ili 0 ako ne stane. */
size_t wire_encode(uint8_t cls, const uint8_t *payload, size_t len,
                   uint8_t *out, size_t out_cap);

/* Reset dekodera prije prvog bajta. */
void wire_decoder_reset(wire_cb_t cb, void *user);

/* Jedan bajt sa zice. */
void wire_decoder_feed(uint8_t b);

#endif /* PROTOCOL_H */
