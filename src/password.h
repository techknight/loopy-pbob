//
// Puzzle Bobble for the Casio Loopy
//
// The original's password scheme, ported from sub_0F8F39 (encode) and
// sub_0F9012 (decode) -- see docs/disasm.md "Passwords". Six symbols of
// five bits, the sixth being the XOR key; the payload is a round, a
// continue count and a credit count, with a seven-bit nibble-sum check.
// Hardware-free; the symbol ALPHABET lives in the generated
// src/pb_password.h.
//

#ifndef PB_PASSWORD_H_API
#define PB_PASSWORD_H_API

#include "pb.h"
#include "pb_password.h"

// The payload, as the ROM stores it. `round` is $BC (1..100),
// `continues` is $09F8 (times the player has continued, 1..99 -- a
// password only exists after a continue) and `credits` is $BE's low
// nibble, which is $0B04 exactly as the encoder found it (8F:8F4D).
// The decoder does not load that nibble back verbatim: it sets
// $0B06 = (nibble != 0) and $0B04 = nibble - 1 (8F:90EF..90FA), which
// is what pb_password_credits() returns.
typedef struct {
	uint8_t round;
	uint16_t continues;  // JP takes 1..999 (8F:90CB..90D4), the rest 1..99
	uint8_t credits;
} pb_password_t;

// Credits the game runs with after loading `credits` -- the original's
// $0B04 once decoded. Zero both when the nibble is zero (no credits
// left) and when it is one.
#define pb_password_credits(nibble) ((unsigned) ((nibble) ? (nibble) - 1u : 0u))

// Decode six symbol values (each 0..31). Returns 1 and fills `out` when
// the checksum and both range checks pass, 0 otherwise -- exactly the
// original's accept test at 8F:90C8..90E7.
int pb_password_decode(const uint8_t sym[PB_PW_LEN], pb_password_t *out);

// Encode a payload into six symbol values. `key` is the XOR key, which
// the original takes from the RNG seed ($0334 & 0x1F, 8F:8FFA), so any
// of the 32 keys yields an equally valid password for the same state.
void pb_password_encode(const pb_password_t *in, unsigned key,
                        uint8_t sym[PB_PW_LEN]);

#endif
