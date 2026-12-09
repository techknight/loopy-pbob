//
// Puzzle Bobble for the Casio Loopy
//
// Passwords, ported from the ROM's own pair of routines (docs/disasm.md
// "Passwords"):
//
//   sub_0F9012 (8F:9012..90FF) decodes. It XORs the five data symbols
//   with the sixth (the key), then pulls bit 0 off each in the repeating
//   cycle $B8, $B6, $B4, $B2, $B0 -- 25 pulls, rolling each into an
//   accumulator -- and takes the first 7 bits as the checksum $C4, the
//   next 11 as $BE and the last 7 as $BC.
//
//   sub_0F8F39 (8F:8F39..9011) encodes: it builds the same three fields
//   and rolls them back out through the mirrored cycle before XORing
//   with a key taken from the RNG seed ($0334 & 0x1F).
//
// $BC is the round, rejected outside 1..100. $BE bits 4..10 are the
// continue count $09F8, rejected if zero or 100+. $BE's low nibble is
// the credit counter $0B04: the encoder stores it as it stands
// (8F:8F4D), while the decoder hands back one LESS and sets the "has
// credits" flag $0B06 from whether it was zero at all (8F:90EF..90FA).
// The struct carries the raw nibble, so encode and decode invert each
// other and a password this port prints is the one the original prints;
// pb_password_credits() applies the decoder's step.
//
// The checksum is the sum of five nibbles -- $BE low, middle and high,
// then $BC low and high -- masked to 7 bits (8F:908A..90C1).
//

#include "password.h"
#include "pb_buildcfg.h"

// The 25 pulls, in the decoder's order. Pull p takes bit (p / 5) of the
// variable [$B8, $B6, $B4, $B2, $B0][p % 5] -- symbol indices 4, 3, 2,
// 1, 0 -- and lands in the checksum (bit 6 first), then $BE (bit 10
// first), then $BC (bit 6 first).
#define PW_SYM(p) ((unsigned) (4 - (p) % 5))
#define PW_BIT(p) ((unsigned) ((p) / 5))

static unsigned pw_checksum(unsigned bc, unsigned be)
{
	return ((be & 0xF) + ((be >> 4) & 0xF) + ((be >> 8) & 0xF)
	        + (bc & 0xF) + ((bc >> 4) & 0xF)) & 0x7F;
}

// Where pull p lands: 0 = checksum, 1 = $BE, 2 = $BC, and the bit.
static unsigned pw_field(unsigned p, unsigned *bit)
{
	if (p < 7) {
		*bit = 6 - p;
		return 0;
	}
	if (p < 18) {
		*bit = 17 - p;
		return 1;
	}
	*bit = 24 - p;
	return 2;
}

int pb_password_decode(const uint8_t sym[PB_PW_LEN], pb_password_t *out)
{
	unsigned var[5], field[3] = { 0, 0, 0 };
	unsigned p, i, key, bc, be, continues;

	key = sym[5] & 0x1F;
	for (i = 0; i < 5; ++i)
		var[i] = (unsigned) (sym[i] & 0x1F) ^ key;

	for (p = 0; p < 25; ++p) {
		unsigned bit, f = pw_field(p, &bit);

		field[f] |= ((var[PW_SYM(p)] >> PW_BIT(p)) & 1u) << bit;
	}

	bc = field[2];
	be = field[1];
	if (pw_checksum(bc, be) != field[0])
		return 0;
	if (bc == 0 || bc > 100)                  // 8F:90CE..90D5
		return 0;
#if PB_ROM_JP
	// JP 8F:90CB..90D4: the whole field is $09F8. There is no credit.
	continues = be;
	if (continues == 0 || continues >= 1000)
		return 0;
	out->credits = 0;
#else
	continues = (be >> 4) & 0x7F;             // 8F:90D9..90E7
	if (continues == 0 || continues >= 100)
		return 0;
	out->credits = (uint8_t) (be & 0xF);      // raw $0B04; see the header
#endif
	out->round = (uint8_t) bc;
	out->continues = (uint16_t) continues;
	return 1;
}

void pb_password_encode(const pb_password_t *in, unsigned key,
                        uint8_t sym[PB_PW_LEN])
{
	unsigned var[5] = { 0, 0, 0, 0, 0 };
	unsigned field[3];
	unsigned p, i;

	key &= 0x1F;
	field[2] = in->round & 0x7F;
#if PB_ROM_JP
	field[1] = in->continues & 0x7FFu;        // JP 8F:8F41..8F47
#else
	field[1] = (unsigned) ((in->continues & 0x7F) << 4)
	         | (unsigned) (in->credits & 0xF);
#endif
	field[0] = pw_checksum(field[2], field[1]);

	for (p = 0; p < 25; ++p) {
		unsigned bit, f = pw_field(p, &bit);

		var[PW_SYM(p)] |= ((field[f] >> bit) & 1u) << PW_BIT(p);
	}
	for (i = 0; i < 5; ++i)
		sym[i] = (uint8_t) (var[i] ^ key);
	sym[5] = (uint8_t) key;
}
