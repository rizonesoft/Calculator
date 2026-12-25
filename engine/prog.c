#include "prog.h"
#include "text.h"
#include <impossible/base.h>

uint64_t prog_mask(int bits) {
    return bits >= 64 ? ~(uint64_t)0 : ((uint64_t)1 << bits) - 1;
}

static bool bit_of(uint64_t v, int index) {
    return (v >> index) & 1;
}

static int64_t sign_extend(int bits, uint64_t v) {
    if (bit_of(v, bits - 1)) v |= ~prog_mask(bits);
    return (int64_t)v;
}

static uint64_t shift_left(int w, uint64_t v, uint64_t n, bool *carry) {
    if (n == 0) return v;
    *carry = n <= (uint64_t)w && bit_of(v, w - (int)n);
    return n >= (uint64_t)w ? 0 : (v << n) & prog_mask(w);
}

static uint64_t shift_right(int w, uint64_t v, uint64_t n, bool arithmetic, bool *carry) {
    if (n == 0) return v;
    bool sign = arithmetic && bit_of(v, w - 1);
    *carry = n <= (uint64_t)w ? bit_of(v, (int)n - 1) : sign;
    if (n >= (uint64_t)w) return sign ? prog_mask(w) : 0;
    uint64_t r = v >> n;
    if (sign) r |= prog_mask(w) & ~(prog_mask(w) >> n);
    return r;
}

static uint64_t rotate(int w, uint64_t v, uint64_t n, bool left, bool *carry) {
    if (n == 0) return v;
    int m = (int)(n % (uint64_t)w);
    uint64_t mask = prog_mask(w);
    if (m) v = left ? ((v << m) | (v >> (w - m))) & mask : ((v >> m) | (v << (w - m))) & mask;
    *carry = left ? bit_of(v, 0) : bit_of(v, w - 1);
    return v;
}

/* Rotates through the carry one bit at a time, so the 65 bit case needs no wide integer. */
static uint64_t rotate_carry(int w, uint64_t v, uint64_t n, bool left, bool *carry) {
    uint64_t steps = n % (uint64_t)(w + 1), mask = prog_mask(w);
    for (uint64_t i = 0; i < steps; i++) {
        bool out;
        if (left) {
            out = bit_of(v, w - 1);
            v = ((v << 1) | (*carry ? 1 : 0)) & mask;
        } else {
            out = bit_of(v, 0);
            v = (v >> 1) | (*carry ? (uint64_t)1 << (w - 1) : 0);
        }
        *carry = out;
    }
    return v;
}

uint64_t prog_calc(int bits, bool is_signed, ProgOp op, uint64_t a, uint64_t b, bool *carry, int *error) {
    uint64_t mask = prog_mask(bits), r = 0;
    a &= mask;
    b &= mask;
    switch (op) {
    case PROG_OP_ADD:
        r = (a + b) & mask;
        *carry = r < a;
        break;
    case PROG_OP_SUBTRACT:
        r = (a - b) & mask;
        *carry = a < b;
        break;
    case PROG_OP_MULTIPLY: r = (a * b) & mask; break;
    case PROG_OP_DIVIDE:
    case PROG_OP_MOD:
        if (b == 0) {
            *error = CALC_DIV_ZERO;
            return 0;
        }
        if (!is_signed) {
            r = op == PROG_OP_DIVIDE ? a / b : a % b;
        } else if (sign_extend(bits, b) == -1) {      /* avoids the one overflowing case, minimum / -1 */
            r = op == PROG_OP_DIVIDE ? (0 - a) & mask : 0;
        } else {
            int64_t x = sign_extend(bits, a), y = sign_extend(bits, b);
            r = (uint64_t)(op == PROG_OP_DIVIDE ? x / y : x % y) & mask;
        }
        break;
    case PROG_OP_AND: r = a & b; break;
    case PROG_OP_OR: r = a | b; break;
    case PROG_OP_XOR: r = a ^ b; break;
    case PROG_OP_NAND: r = ~(a & b) & mask; break;
    case PROG_OP_NOR: r = ~(a | b) & mask; break;
    case PROG_OP_SHL: r = shift_left(bits, a, b, carry); break;
    case PROG_OP_SHR_LOGICAL: r = shift_right(bits, a, b, false, carry); break;
    case PROG_OP_SHR_ARITHMETIC: r = shift_right(bits, a, b, true, carry); break;
    case PROG_OP_ROL: r = rotate(bits, a, b, true, carry); break;
    case PROG_OP_ROR: r = rotate(bits, a, b, false, carry); break;
    case PROG_OP_RCL: r = rotate_carry(bits, a, b, true, carry); break;
    case PROG_OP_RCR: r = rotate_carry(bits, a, b, false, carry); break;
    default: r = b; break;
    }
    return r;
}

size_t prog_format(const Prog *p, int base, char *out, size_t cap) {
    char digits[80];
    size_t n = 0;
    uint64_t v = p->value;
    bool negative = false;
    if (base == 10 && p->is_signed) {
        int64_t s = sign_extend(p->bits, v);
        negative = s < 0;
        v = negative ? 0 - (uint64_t)s : (uint64_t)s;
    }
    do {
        digits[n++] = "0123456789ABCDEF"[v % (uint64_t)base];
        v /= (uint64_t)base;
    } while (v);
    if (base == 2) {
        while (n % 4) digits[n++] = '0';
    }
    if (negative) digits[n++] = '-';
    size_t len = 0;
    while (n && len + 1 < cap) {
        n--;
        out[len++] = digits[n];
        if (base == 2 && n && n % 4 == 0) {
            if (len + 2 >= cap) break;       /* no room for the space and the next digit */
            out[len++] = ' ';
        }
    }
    if (cap) out[len] = 0;
    return len;
}

static void refresh(Prog *p) {
    if (p->error) txt_set(p->display, sizeof p->display, calc_error_text(p->error));
    else prog_format(p, p->base, p->display, sizeof p->display);
}

static void clear_all(Prog *p) {
    p->value = p->acc = p->last_operand = 0;
    p->pending = p->last_op = PROG_OP_NONE;
    p->entering = p->after_op = p->carry = false;
    p->error = CALC_OK;
}

void prog_init(Prog *p, History *history) {
    memset(p, 0, sizeof *p);
    p->bits = 64;
    p->base = 10;
    p->history = history;
    refresh(p);
}

void prog_set_bits(Prog *p, int bits) {
    if (bits != 8 && bits != 16 && bits != 32 && bits != 64) return;
    uint64_t *words[] = {&p->value, &p->acc, &p->last_operand};     /* the pending operands change width too */
    for (int i = 0; i < 3; i++) {
        if (p->is_signed && bits > p->bits && bit_of(*words[i], p->bits - 1)) *words[i] |= prog_mask(bits) & ~prog_mask(p->bits);
        *words[i] &= prog_mask(bits);
    }
    p->bits = bits;
    p->entering = false;
    refresh(p);
}

void prog_set_signed(Prog *p, bool is_signed) {
    p->is_signed = is_signed;
    p->entering = false;
    refresh(p);
}

void prog_set_base(Prog *p, int base) {
    if (base != 2 && base != 8 && base != 10 && base != 16) return;
    p->base = base;
    p->entering = false;
    refresh(p);
}

void prog_toggle_bit(Prog *p, int index) {
    if (index < 0 || index >= p->bits) return;
    p->value ^= (uint64_t)1 << index;
    p->entering = false;
    p->after_op = false;                     /* the edited value is the operand now */
    refresh(p);
}

void prog_paste(Prog *p, uint64_t value) {
    if (!p) return;
    if (p->error) clear_all(p);
    p->value = value & prog_mask(p->bits);
    p->entering = false;
    p->after_op = false;
    refresh(p);
}

static int key_digit(Prog *p, int digit) {
    if (p->is_signed && p->base == 10 && p->entering && sign_extend(p->bits, p->value) < 0) {
        uint64_t mag = (0 - p->value) & prog_mask(p->bits);
        uint64_t neg_limit = (uint64_t)1 << (p->bits - 1);
        if (mag > (neg_limit - (uint64_t)digit) / 10) return CALC_OVERFLOW;
        mag = mag * 10 + (uint64_t)digit;
        p->value = (0 - mag) & prog_mask(p->bits);
        p->entering = true;
        p->after_op = false;
        return CALC_OK;
    }
    uint64_t limit = p->is_signed && p->base == 10 ? prog_mask(p->bits) >> 1 : prog_mask(p->bits);
    uint64_t current = p->entering ? p->value : 0;
    if (current > (limit - (uint64_t)digit) / (uint64_t)p->base) return CALC_OVERFLOW;
    p->value = current * (uint64_t)p->base + (uint64_t)digit;
    p->entering = true;
    p->after_op = false;
    return CALC_OK;
}

static int describe(Prog *p, uint64_t a, uint64_t b, uint64_t result, const char *name) {
    if (!p->history || p->history->disabled) return CALC_OK;
    Prog t = *p;
    char left[80], right[80], out[80], text[HISTORY_EXPR_MAX];
    t.value = a;
    prog_format(&t, p->base, left, sizeof left);
    t.value = b;
    prog_format(&t, p->base, right, sizeof right);
    t.value = result;
    prog_format(&t, p->base, out, sizeof out);
    txt_set(text, sizeof text, left);
    txt_cat(text, sizeof text, " ");
    txt_cat(text, sizeof text, name);
    txt_cat(text, sizeof text, " ");
    txt_cat(text, sizeof text, right);
    return history_add_word(p->history, text, out, (HistoryWord){result, p->base, p->bits, p->is_signed});
}

static const char *op_name(ProgOp op) {
    static const char *const names[] = {"", "+", "-", "x", "/", "Mod", "AND", "OR", "XOR", "NAND", "NOR",
                                        "Lsh", "Rsh", "Asr", "Rol", "Ror", "Rcl", "Rcr"};
    return names[op];
}

static void fail(Prog *p, int err) {
    clear_all(p);
    p->error = err;
}

static void key_operator(Prog *p, ProgOp op) {
    if (p->after_op) {
        p->pending = op;
        return;
    }
    uint64_t x = p->value;
    if (p->pending != PROG_OP_NONE) {
        int err = CALC_OK;
        uint64_t r = prog_calc(p->bits, p->is_signed, p->pending, p->acc, x, &p->carry, &err);
        if (err) {
            fail(p, err);
            return;
        }
        x = r;
    }
    p->acc = p->value = x;
    p->pending = op;
    p->entering = false;
    p->after_op = true;
}

static int key_equals(Prog *p) {
    Prog before = *p;
    int recorded = CALC_OK;
    int err = CALC_OK;
    uint64_t x = p->value, r = x;
    if (p->pending != PROG_OP_NONE) {
        ProgOp op = p->pending;
        r = prog_calc(p->bits, p->is_signed, op, p->acc, x, &p->carry, &err);
        if (!err) {
            recorded = describe(p, p->acc, x, r, op_name(op));
            p->last_op = op;
            p->last_operand = x;
        }
    } else if (p->last_op != PROG_OP_NONE) {
        r = prog_calc(p->bits, p->is_signed, p->last_op, x, p->last_operand, &p->carry, &err);
        if (!err) recorded = describe(p, x, p->last_operand, r, op_name(p->last_op));
    }
    if (err) {
        fail(p, err);
        return err;
    }
    if (recorded) {
        *p = before;
        return recorded;
    }
    p->value = r;
    p->pending = PROG_OP_NONE;
    p->entering = p->after_op = false;
    return CALC_OK;
}

int prog_key(Prog *p, ProgKey key) {
    if ((int)key < PROG_KEY_0 || (int)key > PROG_KEY_RCR) return CALC_OK;      /* not a key */
    if (key <= PROG_KEY_F && (int)key >= p->base) return CALC_OK;
    if (p->error) {
        if (key == PROG_KEY_CE || key == PROG_KEY_CLEAR || key == PROG_KEY_BACKSPACE) clear_all(p);
        else if (key <= PROG_KEY_F) clear_all(p);
        else return CALC_OK;
        if (key > PROG_KEY_F) {
            refresh(p);
            return CALC_OK;
        }
    }
    if (key <= PROG_KEY_F) {
        int d_err = key_digit(p, (int)key);
        refresh(p);
        return d_err;
    } else if (key >= PROG_KEY_ADD) {
        key_operator(p, (ProgOp)(key - PROG_KEY_ADD + PROG_OP_ADD));
    } else {
        switch (key) {
        case PROG_KEY_NOT:
            p->value = ~p->value & prog_mask(p->bits);
            p->entering = p->after_op = false;
            break;
        case PROG_KEY_NEGATE: {
            bool keep_entering = p->is_signed && p->base == 10 && p->entering && p->value != 0;
            p->value = (0 - p->value) & prog_mask(p->bits);
            p->entering = keep_entering;
            p->after_op = false;
            break;
        }
        case PROG_KEY_EQUALS: {
            int err = key_equals(p);
            if (err) {
                refresh(p);
                return err;
            }
            break;
        }
        case PROG_KEY_CE:
            p->value = 0;
            p->entering = false;
            break;
        case PROG_KEY_CLEAR: clear_all(p); break;
        default:    /* backspace drops the last digit of a number being typed */
            if (p->entering) {
                if (p->is_signed && p->base == 10 && sign_extend(p->bits, p->value) < 0) {
                    uint64_t mag = ((0 - p->value) & prog_mask(p->bits)) / 10;
                    p->value = (0 - mag) & prog_mask(p->bits);
                    if (!p->value) p->entering = false;
                } else {
                    p->value /= (uint64_t)p->base;
                }
            }
            break;
        }
    }
    refresh(p);
    return p->error;
}

bool prog_recall(Prog *p, const HistoryEntry *entry) {
    if (!p || !entry || entry->mode != HISTORY_PROGRAMMER || !history_word_valid(entry->word)) return false;
    prog_init(p, p->history);
    p->base = entry->word.base;
    p->bits = entry->word.bits;
    p->is_signed = entry->word.is_signed;
    p->value = entry->word.value;
    refresh(p);
    return true;
}
