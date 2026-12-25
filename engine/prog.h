/* Programmer mode: one integer value in an 8, 16, 32 or 64 bit word, signed or unsigned,
 * shown in hex, decimal, octal and binary. Same immediate-execution model as Standard.
 *
 * Shifts and rotates take their count from the second operand, read as an unsigned number,
 * and are defined for every count:
 *   SHL / SHR_LOGICAL   a count of the word width or more gives 0
 *   SHR_ARITHMETIC      copies the top bit; a count of the width or more gives all zeros or all ones
 *   ROL / ROR           rotate by count modulo the width
 *   RCL / RCR           rotate through the carry flag by count modulo (width + 1)
 * The carry flag holds the last bit shifted out (after rotates the bit that wrapped round, after
 * add and subtract the carry or borrow out). A count of 0 changes nothing. */
#pragma once
#include "history.h"
#include "num.h"

typedef enum {
    PROG_OP_NONE,
    PROG_OP_ADD, PROG_OP_SUBTRACT, PROG_OP_MULTIPLY, PROG_OP_DIVIDE, PROG_OP_MOD,
    PROG_OP_AND, PROG_OP_OR, PROG_OP_XOR, PROG_OP_NAND, PROG_OP_NOR,
    PROG_OP_SHL, PROG_OP_SHR_LOGICAL, PROG_OP_SHR_ARITHMETIC,
    PROG_OP_ROL, PROG_OP_ROR, PROG_OP_RCL, PROG_OP_RCR
} ProgOp;

typedef enum {
    PROG_KEY_0, PROG_KEY_1, PROG_KEY_2, PROG_KEY_3, PROG_KEY_4, PROG_KEY_5, PROG_KEY_6, PROG_KEY_7,
    PROG_KEY_8, PROG_KEY_9, PROG_KEY_A, PROG_KEY_B, PROG_KEY_C, PROG_KEY_D, PROG_KEY_E, PROG_KEY_F,
    PROG_KEY_NOT, PROG_KEY_NEGATE, PROG_KEY_EQUALS, PROG_KEY_CE, PROG_KEY_CLEAR, PROG_KEY_BACKSPACE,
    /* operator keys, in the order of ProgOp after PROG_OP_NONE */
    PROG_KEY_ADD, PROG_KEY_SUBTRACT, PROG_KEY_MULTIPLY, PROG_KEY_DIVIDE, PROG_KEY_MOD,
    PROG_KEY_AND, PROG_KEY_OR, PROG_KEY_XOR, PROG_KEY_NAND, PROG_KEY_NOR,
    PROG_KEY_SHL, PROG_KEY_SHR_LOGICAL, PROG_KEY_SHR_ARITHMETIC,
    PROG_KEY_ROL, PROG_KEY_ROR, PROG_KEY_RCL, PROG_KEY_RCR
} ProgKey;

typedef struct {
    int bits;               /* 8, 16, 32 or 64 */
    bool is_signed;
    int base;               /* input base: 2, 8, 10 or 16 */
    uint64_t value;         /* the shown value, always within the word */
    uint64_t acc, last_operand;
    ProgOp pending, last_op;
    bool entering, after_op, carry;
    int error;
    char display[96];       /* value in the input base, or the error */
    History *history;       /* may be NULL */
} Prog;

uint64_t prog_mask(int bits);
/* One operation on words of this width; values are masked first. Division and remainder
 * by zero set *error to CALC_DIV_ZERO and return 0. carry is read and written for shifts and rotates. */
uint64_t prog_calc(int bits, bool is_signed, ProgOp op, uint64_t a, uint64_t b, bool *carry, int *error);

void prog_init(Prog *p, History *history);
/* A failed history allocation leaves the calculation available for retry. */
int prog_key(Prog *p, ProgKey key);
bool prog_recall(Prog *p, const HistoryEntry *entry);
void prog_set_bits(Prog *p, int bits);      /* other sizes are ignored; narrowing truncates, widening a negative signed value extends its sign */
void prog_set_signed(Prog *p, bool is_signed);
void prog_set_base(Prog *p, int base);
void prog_toggle_bit(Prog *p, int index);   /* index 0 is the lowest bit */
void prog_paste(Prog *p, uint64_t value);   /* clears error, masks to word width, keeps pending op */
/* Writes the value in a base (2, 8, 10, 16): hex in capitals, binary in groups of four. Returns the length. */
size_t prog_format(const Prog *p, int base, char *out, size_t cap);
