#include "../engine/text.h"
#include "button.h"
#include "gradient.h"
#include "icon.h"
#include "standard.h"
#include "ui/text.h"
#include <impossible/win_host.h>

static int ppx(const Calculator *a, int dip) { return (int)((dip * (int64_t)a->dpi + 48) / 96); }
static im_fixed ppx_f(im_fixed dip, int dpi) {
    return (im_fixed)(((int64_t)dip * dpi + 48) / 96);
}
static im_fixed pdip_from_px(int px, int dpi) {
    return (im_fixed)((int64_t)px * 96 * IM_ONE / dpi);
}
static im_rect prect(PadRect b) {
    return (im_rect){b.x * IM_ONE, b.y * IM_ONE, (b.x + b.w) * IM_ONE, (b.y + b.h) * IM_ONE};
}
static im_radii pcorners(int radius) {
    im_fixed v = radius * IM_ONE;
    return (im_radii){v, v, v, v};
}
static uint32_t scale_alpha(uint32_t argb, int num, int den) {
    uint32_t a = ((argb >> 24) * (uint32_t)num + (uint32_t)(den / 2)) / (uint32_t)den;
    if (a > 255u) a = 255u;
    return (a << 24) | (argb & 0x00ffffffu);
}

static int64_t prog_signed_val(int bits, uint64_t v) {
    if (bits < 64 && ((v >> (bits - 1)) & 1u)) v |= ~prog_mask(bits);
    return (int64_t)v;
}

static const char *prog_op_label(ProgOp op) {
    static const char *const labels[] = {
        "", "+", "−", "×", "÷", "mod",
        "AND", "OR", "XOR", "NAND", "NOR",
        "«", "»", "ASR", "ROL", "ROR", "RCL", "RCR"
    };
    return (unsigned)op <= PROG_OP_RCR ? labels[op] : "";
}

static const char *word_name(int bits) {
    return bits == 64 ? "QWORD" : bits == 32 ? "DWORD" : bits == 16 ? "WORD" : "BYTE";
}

static int base_for_control(int control) {
    return control == PROG_BASE_HEX ? 16
         : control == PROG_BASE_DEC ? 10
         : control == PROG_BASE_OCT ? 8
         : control == PROG_BASE_BIN ? 2 : 0;
}

static int control_for_base(int base) {
    return base == 16 ? PROG_BASE_HEX
         : base == 10 ? PROG_BASE_DEC
         : base == 8 ? PROG_BASE_OCT
         : PROG_BASE_BIN;
}

static bool prog_is_word_op(ProgKey k) {
    return k == PROG_KEY_AND || k == PROG_KEY_OR || k == PROG_KEY_XOR || k == PROG_KEY_NOT ||
           k == PROG_KEY_SHL || k == PROG_KEY_SHR_LOGICAL || k == PROG_KEY_SHR_ARITHMETIC ||
           k == PROG_KEY_NAND || k == PROG_KEY_NOR || k == PROG_KEY_ROL || k == PROG_KEY_ROR ||
           k == PROG_KEY_RCL || k == PROG_KEY_RCR || k == PROG_KEY_MOD;
}

static bool prog_is_arith_op(ProgKey k) {
    return k == PROG_KEY_ADD || k == PROG_KEY_SUBTRACT || k == PROG_KEY_MULTIPLY || k == PROG_KEY_DIVIDE;
}

static bool prog_is_digit_or_neg(ProgKey k) {
    return k <= PROG_KEY_F || k == PROG_KEY_NEGATE;
}

static ProgKey prog_effective_key(const Calculator *a, ProgKey k) {
    if (a->prog_ui.shift_arithmetic && k == PROG_KEY_SHR_LOGICAL) return PROG_KEY_SHR_ARITHMETIC;
    if (a->prog_ui.rotate_carry && k == PROG_KEY_ROL) return PROG_KEY_RCL;
    if (a->prog_ui.rotate_carry && k == PROG_KEY_ROR) return PROG_KEY_RCR;
    return k;
}

static bool prog_key_is_pending(const Calculator *a, const Prog *p, ProgKey k) {
    if (!p->after_op || p->pending == PROG_OP_NONE) return false;
    ProgKey eff = prog_effective_key(a, k);
    return eff >= PROG_KEY_ADD && (ProgOp)(eff - PROG_KEY_ADD + PROG_OP_ADD) == p->pending;
}

static const char *prog_key_label(const Calculator *a, const PadKey *k) {
    if (!k) return "";
    if (k->action == PROG_KEY_SHR_LOGICAL && a->prog_ui.shift_arithmetic) return "ASR";
    if (k->action == PROG_KEY_ROL && a->prog_ui.rotate_carry) return "RCL";
    if (k->action == PROG_KEY_ROR && a->prog_ui.rotate_carry) return "RCR";
    return k->label;
}

static const char *prog_key_name(const Calculator *a, int index, const PadKey *k) {
    if (!k) return "";
    if (k->action == PROG_KEY_SHL) return "Shift left";
    if (k->action == PROG_KEY_SHR_LOGICAL) return a->prog_ui.shift_arithmetic ? "Arithmetic shift right" : "Shift right";
    if (k->action == PROG_KEY_ROL) return a->prog_ui.rotate_carry ? "RCL" : "ROL";
    if (k->action == PROG_KEY_ROR) return a->prog_ui.rotate_carry ? "RCR" : "ROR";
    if (k->action == PROG_KEY_CLEAR) return "Clear";
    if (k->action == PROG_KEY_NEGATE) return "Change sign";
    if (k->action == PROG_KEY_BACKSPACE) return "Backspace";
    (void)index;
    return k->label;
}

static size_t format_word_raw(uint64_t val, int base, int bits, bool is_signed, bool pad_bin, char *out, size_t cap) {
    if (!cap) return 0;
    char digits[80];
    size_t n = 0;
    bool neg = false;
    uint64_t v = val & prog_mask(bits);
    if (base == 10 && is_signed) {
        int64_t s = prog_signed_val(bits, v);
        neg = s < 0;
        v = neg ? (0 - (uint64_t)s) : (uint64_t)s;
    }
    do {
        digits[n++] = "0123456789ABCDEF"[v % (uint64_t)base];
        v /= (uint64_t)base;
    } while (v);
    if (base == 2 && pad_bin) {
        while (n % 4) digits[n++] = '0';
    }
    size_t len = 0;
    if (neg && len + 1 < cap) out[len++] = '-';
    while (n && len + 1 < cap) out[len++] = digits[--n];
    out[len] = 0;
    return len;
}

size_t programmer_format_copy(const im_number_format *f, const Prog *p, int base, char *out, size_t cap) {
    if (!cap) return 0;
    out[0] = 0;
    if (!p || (base != 2 && base != 8 && base != 10 && base != 16)) return 0;
    if (base == 10 && f) {
        char raw[80];
        format_word_raw(p->value, 10, p->bits, p->is_signed, false, raw, sizeof raw);
        size_t used = 0;
        for (const char *s = raw; *s; s++) {
            const char *part = (*s == '-' && f->negative_sign[0]) ? f->negative_sign
                             : (*s >= '0' && *s <= '9' && f->digits[*s - '0'][0]) ? f->digits[*s - '0']
                             : NULL;
            if (part) {
                size_t plen = txt_len(part);
                if (used + plen + 1 > cap) break;
                memcpy(out + used, part, plen);
                used += plen;
            } else if (used + 2 <= cap) {
                out[used++] = *s;
            }
        }
        out[used] = 0;
        return used;
    }
    return format_word_raw(p->value, base, p->bits, p->is_signed, base == 2, out, cap);
}

static size_t format_grouped_base(const Calculator *a, uint64_t val, int base, int bits, bool is_signed, bool grouped,
                                  char *out, size_t cap) {
    if (!cap) return 0;
    out[0] = 0;
    if (base == 10) {
        char raw[80];
        format_word_raw(val, 10, bits, is_signed, false, raw, sizeof raw);
        if (!grouped) {
            size_t len = 0;
            for (const char *p = raw; *p; p++) {
                const char *part = NULL;
                char ch[2] = {*p, 0};
                if (*p == '-') part = "−";
                else if (*p >= '0' && *p <= '9') part = a ? a->format.digits[*p - '0'] : ch;
                else part = ch;
                size_t pl = txt_len(part);
                if (len + pl >= cap) break;
                memcpy(out + len, part, pl);
                len += pl;
            }
            out[len] = 0;
            return len;
        }
        im_number_format fmt;
        if (a) fmt = a->format;
        else im_number_format_default(&fmt);
        calculator_format_text(&fmt, raw, out, cap);
        return txt_len(out);
    }
    char raw[80];
    size_t rlen = format_word_raw(val, base, bits, is_signed, base == 2, raw, sizeof raw);
    if (!grouped) {
        size_t n = rlen < cap - 1 ? rlen : cap - 1;
        memcpy(out, raw, n);
        out[n] = 0;
        return n;
    }
    size_t out_len = 0;
    for (size_t i = 0; i < rlen && out_len + 1 < cap; i++) {
        size_t rem = rlen - i;
        if (i > 0 && rem % 4 == 0) {
            if (out_len + 2 >= cap) break;
            out[out_len++] = ' ';
        }
        out[out_len++] = raw[i];
    }
    out[out_len] = 0;
    return out_len;
}

size_t programmer_format_value(const Calculator *a, const Prog *p, int base, bool grouped, char *out, size_t cap) {
    if (!p || (base != 2 && base != 8 && base != 10 && base != 16)) {
        if (cap) out[0] = 0;
        return 0;
    }
    return format_grouped_base(a, p->value, base, p->bits, p->is_signed, grouped, out, cap);
}

static bool parse_raw_unsigned_base(const char *s, size_t len, int base, uint64_t *out) {
    if (!len) return false;
    uint64_t v = 0, max = ~(uint64_t)0;
    for (size_t i = 0; i < len; i++) {
        char c = s[i];
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'A' && c <= 'F') d = 10 + c - 'A';
        else if (c >= 'a' && c <= 'f') d = 10 + c - 'a';
        if (d < 0 || d >= base) return false;
        if (v > (max - (uint64_t)d) / (uint64_t)base) return false;
        v = v * (uint64_t)base + (uint64_t)d;
    }
    *out = v;
    return true;
}

static const char *history_op_to_label(const char *op) {
    if (txt_eq(op, "-")) return "−";
    if (txt_eq(op, "x") || txt_eq(op, "*")) return "×";
    if (txt_eq(op, "/")) return "÷";
    if (txt_eq(op, "Mod")) return "mod";
    if (txt_eq(op, "Lsh")) return "«";
    if (txt_eq(op, "Rsh")) return "»";
    if (txt_eq(op, "Asr")) return "ASR";
    if (txt_eq(op, "Rol")) return "ROL";
    if (txt_eq(op, "Ror")) return "ROR";
    if (txt_eq(op, "Rcl")) return "RCL";
    if (txt_eq(op, "Rcr")) return "RCR";
    return op;
}

void programmer_format_history_expr(const Calculator *a, const HistoryEntry *entry, char *out, size_t cap) {
    if (!cap) return;
    out[0] = 0;
    if (!entry) return;
    int base = entry->word.base;
    int bits = entry->word.bits;
    bool is_signed = entry->word.is_signed;
    bool grouped = a ? a->grouping : true;
    const char *s = entry->expression;
    if (base == 10) {
        /* Format each decimal operand token respecting grouping; translate op names. */
        size_t i = 0;
        bool first = true;
        while (s[i]) {
            while (s[i] == ' ') i++;
            if (!s[i]) break;
            char tok[128];
            size_t t = 0;
            while (s[i] && s[i] != ' ' && t + 1 < sizeof tok) tok[t++] = s[i++];
            tok[t] = 0;
            if (!first) txt_cat(out, cap, " ");
            first = false;
            bool is_num = (tok[0] >= '0' && tok[0] <= '9') || (tok[0] == '-' && tok[1] >= '0' && tok[1] <= '9');
            if (is_num) {
                char num_buf[256];
                if (grouped && a) {
                    calculator_format_text(&a->format, tok, num_buf, sizeof num_buf);
                } else {
                    size_t nl = 0;
                    for (size_t k = 0; k < t && nl + 4 < sizeof num_buf; k++) {
                        if (tok[k] == '-') {
                            memcpy(num_buf + nl, "−", 3);
                            nl += 3;
                        } else if (a && tok[k] >= '0' && tok[k] <= '9') {
                            const char *dg = a->format.digits[tok[k] - '0'];
                            size_t dl = txt_len(dg);
                            if (nl + dl >= sizeof num_buf) break;
                            memcpy(num_buf + nl, dg, dl);
                            nl += dl;
                        } else {
                            num_buf[nl++] = tok[k];
                        }
                    }
                    num_buf[nl] = 0;
                }
                txt_cat(out, cap, num_buf);
            } else {
                txt_cat(out, cap, history_op_to_label(tok));
            }
        }
        txt_cat(out, cap, " =");
        return;
    }
    /* HEX/OCT/BIN: parse "<left> <op> <right>" without ever inserting decimal commas. */
    const char *op_names[] = {"+", "-", "x", "/", "Mod", "AND", "OR", "XOR", "NAND", "NOR",
                              "Lsh", "Rsh", "Asr", "Rol", "Ror", "Rcl", "Rcr"};
    const char *found_op = NULL;
    size_t op_pos = 0, op_len = 0;
    size_t slen = txt_len(s);
    for (size_t i = 0; i + 2 < slen; i++) {
        if (s[i] != ' ') continue;
        for (size_t k = 0; k < sizeof op_names / sizeof *op_names; k++) {
            size_t ol = txt_len(op_names[k]);
            if (i + 1 + ol < slen && s[i + 1 + ol] == ' ' && memcmp(s + i + 1, op_names[k], ol) == 0) {
                found_op = op_names[k];
                op_pos = i;
                op_len = ol;
                break;
            }
        }
        if (found_op) break;
    }
    if (!found_op) {
        txt_set(out, cap, s);
        txt_cat(out, cap, " =");
        return;
    }
    char left_raw[128], right_raw[128], left_fmt[128], right_fmt[128];
    size_t ln = 0, rn = 0;
    for (size_t i = 0; i < op_pos && ln + 1 < sizeof left_raw; i++)
        if (s[i] != ' ') left_raw[ln++] = s[i];
    left_raw[ln] = 0;
    for (size_t i = op_pos + 1 + op_len; i < slen && rn + 1 < sizeof right_raw; i++)
        if (s[i] != ' ') right_raw[rn++] = s[i];
    right_raw[rn] = 0;
    uint64_t lv = 0, rv = 0;
    if (parse_raw_unsigned_base(left_raw, ln, base, &lv))
        format_grouped_base(a, lv, base, bits, is_signed, grouped, left_fmt, sizeof left_fmt);
    else
        txt_set(left_fmt, sizeof left_fmt, left_raw);
    if (parse_raw_unsigned_base(right_raw, rn, base, &rv))
        format_grouped_base(a, rv, base, bits, is_signed, grouped, right_fmt, sizeof right_fmt);
    else
        txt_set(right_fmt, sizeof right_fmt, right_raw);
    txt_set(out, cap, left_fmt);
    txt_cat(out, cap, " ");
    txt_cat(out, cap, history_op_to_label(found_op));
    txt_cat(out, cap, " ");
    txt_cat(out, cap, right_fmt);
    txt_cat(out, cap, " =");
}

static bool take_tok(const char **p, const char *end, const char *tok) {
    size_t len = txt_len(tok);
    if (!len || len > (size_t)(end - *p) || memcmp(*p, tok, len) != 0) return false;
    *p += len;
    return true;
}

static bool is_ascii_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}

static int digit_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
    return -1;
}

int programmer_parse_paste(const im_number_format *f, int base, int bits, bool is_signed, const char *text, size_t len,
                           uint64_t *out) {
    if (!out || !text || !len || (base != 2 && base != 8 && base != 10 && base != 16)) return CALC_SYNTAX;
    if (bits != 8 && bits != 16 && bits != 32 && bits != 64) return CALC_SYNTAX;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c < 32 || c == 127) return CALC_SYNTAX;
    }

    if (base == 10) {
        const char *p = text, *end = text + len;
        bool neg = false;
        if (take_tok(&p, end, "−")) neg = true;
        else if (f && f->negative_sign[0] && take_tok(&p, end, f->negative_sign)) neg = true;
        else if (p < end && *p == '-') { neg = true; p++; }
        else if (p < end && *p == '+') { p++; }

        if (p >= end) return CALC_SYNTAX;
        if (neg && !is_signed) return CALC_OVERFLOW;
        char raw[80];
        size_t used = 0, run = 0;
        bool grouped = false;
        while (p < end) {
            int d = -1;
            if (f) {
                for (int k = 0; k < 10; k++) {
                    if (take_tok(&p, end, f->digits[k])) { d = k; break; }
                }
            }
            if (d < 0 && p < end && *p >= '0' && *p <= '9') {
                d = *p - '0';
                p++;
            }
            if (d >= 0) {
                if (used + 1 >= sizeof raw) return CALC_OVERFLOW;
                raw[used++] = (char)('0' + d);
                run++;
                continue;
            }
            bool matched_grp = false;
            if (f && f->grouping_sep[0] && !txt_eq(f->decimal_sep, f->grouping_sep) && take_tok(&p, end, f->grouping_sep)) {
                matched_grp = true;
            } else if (!f && p < end && *p == ',') {
                matched_grp = true;
                p++;
            }
            if (matched_grp) {
                unsigned pg = f ? f->primary_group : 3;
                unsigned sg = f ? f->secondary_group : 3;
                if (!run || !pg || (grouped ? run != sg : sg && run > sg)) return CALC_SYNTAX;
                run = 0;
                grouped = true;
                continue;
            }
            return CALC_SYNTAX;
        }
        if (!used) return CALC_SYNTAX;
        if (grouped) {
            unsigned pg = f ? f->primary_group : 3;
            if (run != pg) return CALC_SYNTAX;
        }
        uint64_t mag = 0;
        uint64_t limit = is_signed ? (neg ? ((uint64_t)1 << (bits - 1)) : (prog_mask(bits) >> 1)) : prog_mask(bits);
        for (size_t i = 0; i < used; i++) {
            uint64_t dig = (uint64_t)(raw[i] - '0');
            if (mag > (limit - dig) / 10) return CALC_OVERFLOW;
            mag = mag * 10 + dig;
        }
        *out = neg ? ((0 - mag) & prog_mask(bits)) : mag;
        return CALC_OK;
    }

    /* HEX / OCT / BIN: accept base prefix (0x/0o/0b) and valid 4-digit space groups; full width allowed even when signed. */
    const char *p = text, *end = text + len;
    if (end - p >= 2 && p[0] == '0') {
        if ((p[1] == 'x' || p[1] == 'X')) {
            if (base != 16) return CALC_SYNTAX;
            p += 2;
        } else if ((p[1] == 'o' || p[1] == 'O')) {
            if (base != 8) return CALC_SYNTAX;
            p += 2;
        } else if ((p[1] == 'b' || p[1] == 'B')) {
            if (base != 2) return CALC_SYNTAX;
            p += 2;
        }
    }
    if (p >= end) return CALC_SYNTAX;
    /* Reject leading/trailing/consecutive spaces and invalid group widths (must be <=4 first, 4 thereafter). */
    bool has_space = false;
    size_t run = 0;
    uint64_t v = 0, limit = prog_mask(bits);
    size_t digits_seen = 0;
    while (p < end) {
        if (*p == ' ') {
            if (!run || (has_space ? run != 4 : run > 4)) return CALC_SYNTAX;
            has_space = true;
            run = 0;
            p++;
            continue;
        }
        if (!is_ascii_hex(*p)) return CALC_SYNTAX;
        int d = digit_val(*p++);
        if (d < 0 || d >= base) return CALC_SYNTAX;
        if (v > (limit - (uint64_t)d) / (uint64_t)base) return CALC_OVERFLOW;
        v = v * (uint64_t)base + (uint64_t)d;
        run++;
        digits_seen++;
    }
    if (!digits_seen || (has_space && run != 4)) return CALC_SYNTAX;
    *out = v & limit;
    return CALC_OK;
}

int programmer_num_to_word(const Num *v, int bits, bool is_signed, uint64_t *out) {
    if (!v || !out || (bits != 8 && bits != 16 && bits != 32 && bits != 64)) return CALC_INVALID;
    if (num_err(v)) return num_err(v);
    if (!big_is_one(&v->d)) return CALC_INVALID;
    if (v->n.m.n > 2) return CALC_OVERFLOW;
    uint64_t mag = 0;
    if (v->n.m.n >= 1) mag |= (uint64_t)v->n.m.limbs[0];
    if (v->n.m.n == 2) mag |= ((uint64_t)v->n.m.limbs[1] << 32);
    if (v->n.neg && mag != 0) {
        if (!is_signed) return CALC_OVERFLOW;
        uint64_t neg_limit = (uint64_t)1 << (bits - 1);
        if (mag > neg_limit) return CALC_OVERFLOW;
        *out = (0 - mag) & prog_mask(bits);
        return CALC_OK;
    }
    uint64_t pos_limit = is_signed ? (prog_mask(bits) >> 1) : prog_mask(bits);
    if (mag > pos_limit) return CALC_OVERFLOW;
    *out = mag & prog_mask(bits);
    return CALC_OK;
}

void programmer_rebuild_expr(Calculator *a) {
    ProgUi *ui = &a->prog_ui;
    const Prog *p = &a->prog;
    ui->expr[0] = 0;
    if (ui->expr_kind == PROG_EXPR_NONE) return;
    char left[128], right[128];
    format_grouped_base(a, ui->expr_left, p->base, p->bits, p->is_signed, a->grouping, left, sizeof left);
    if (ui->expr_kind == PROG_EXPR_NOT) {
        txt_set(ui->expr, sizeof ui->expr, "NOT(");
        txt_cat(ui->expr, sizeof ui->expr, left);
        txt_cat(ui->expr, sizeof ui->expr, ")");
        return;
    }
    txt_set(ui->expr, sizeof ui->expr, left);
    txt_cat(ui->expr, sizeof ui->expr, " ");
    txt_cat(ui->expr, sizeof ui->expr, prog_op_label(ui->expr_op));
    if (ui->expr_kind == PROG_EXPR_BINARY && ui->expr_has_right) {
        format_grouped_base(a, ui->expr_right, p->base, p->bits, p->is_signed, a->grouping, right, sizeof right);
        txt_cat(ui->expr, sizeof ui->expr, " ");
        txt_cat(ui->expr, sizeof ui->expr, right);
        txt_cat(ui->expr, sizeof ui->expr, " =");
    }
}

void programmer_present(Calculator *a) {
    a->revision++;
    a->unfinished = false;
    a->scroll = a->overflow = a->expression_overflow = 0;
    a->show_leading = !a->prog.entering && !a->prog.error;
    if (a->prog.error) {
        txt_set(a->shown, sizeof a->shown, calc_error_text(a->prog.error));
    } else {
        programmer_format_value(a, &a->prog, a->prog.base, a->grouping, a->shown, sizeof a->shown);
    }
    programmer_rebuild_expr(a);
    txt_set(a->expression, sizeof a->expression, a->prog_ui.expr);
}

void programmer_init(Calculator *a) {
    a->grouping = true;
    a->prog_ui = (ProgUi){.row_h = 26, .strip_h = 32, .bits_top = 308};
    prog_set_bits(&a->prog, 64);
    prog_set_signed(&a->prog, true);
    prog_set_base(&a->prog, 16);
    programmer_present(a);
}

void programmer_free(Calculator *a) {
    if (!a || !a->prog_ui.menu) return;
    im_menu_flyout_close(&a->prog_ui.menu->menu);
    im_popup_manager_destroy(&a->prog_ui.menu->manager);
    calc_free(a->prog_ui.menu);
    a->prog_ui.menu = NULL;
}

void programmer_set_grouping(Calculator *a, bool grouping) {
    if (!a) return;
    im_window tmp = {.user = a};
    calculator_set_grouping(a->window ? a->window : &tmp, grouping);
}

void programmer_on_recall(Calculator *a) {
    if (a->prog.pending == PROG_OP_NONE) {
        a->prog_ui.expr_kind = PROG_EXPR_NONE;
        a->prog_ui.expr_has_right = false;
        a->prog_ui.expr[0] = 0;
    }
    a->notice = NULL;
    programmer_present(a);
}

static void save_narrow_undo(Calculator *a) {
    ProgUi *ui = &a->prog_ui;
    ui->undo = (ProgUndo){
        .valid = true,
        .seq = ++a->undo_seq,
        .prog = a->prog,
        .expr_kind = ui->expr_kind,
        .expr_op = ui->expr_op,
        .expr_left = ui->expr_left,
        .expr_right = ui->expr_right,
        .expr_has_right = ui->expr_has_right
    };
}

bool programmer_undo(im_window *window) {
    Calculator *a = window->user;
    ProgUi *ui = &a->prog_ui;
    if (a->page != PROGRAMMER_PAGE || !ui->undo.valid) return false;
    a->prog = ui->undo.prog;
    a->prog.history = &a->history;
    ui->expr_kind = ui->undo.expr_kind;
    ui->expr_op = ui->undo.expr_op;
    ui->expr_left = ui->undo.expr_left;
    ui->expr_right = ui->undo.expr_right;
    ui->expr_has_right = ui->undo.expr_has_right;
    ui->undo.valid = false;
    a->notice = NULL;
    programmer_present(a);
    return true;
}

static void apply_expr_word_change(Calculator *a, int old_bits) {
    ProgUi *ui = &a->prog_ui;
    int new_bits = a->prog.bits;
    uint64_t *vals[2] = {&ui->expr_left, &ui->expr_right};
    for (int i = 0; i < 2; i++) {
        if (a->prog.is_signed && new_bits > old_bits && ((*vals[i] >> (old_bits - 1)) & 1u)) {
            *vals[i] |= prog_mask(new_bits) & ~prog_mask(old_bits);
        }
        *vals[i] &= prog_mask(new_bits);
    }
}

static void set_base_action(im_window *window, int base) {
    Calculator *a = window->user;
    if (a->prog.base == base) return;
    prog_set_base(&a->prog, base);
    if (a->focus >= 0 && a->focus < 36 && !pad_enabled(&a->prog, a->focus)) {
        a->focus = control_for_base(base);
    }
    a->notice = NULL;
    programmer_present(a);
}

static void set_word_size(im_window *window, int bits) {
    Calculator *a = window->user;
    int old_bits = a->prog.bits;
    if (old_bits == bits) return;
    if (bits < old_bits) save_narrow_undo(a);
    prog_set_bits(&a->prog, bits);
    apply_expr_word_change(a, old_bits);
    if (a->focus >= PROG_BIT_BASE && a->focus < PROG_CONTROL_END && (a->focus - PROG_BIT_BASE) >= bits) {
        a->focus = PROG_BIT_BASE + bits - 1;
    }
    a->notice = NULL;
    programmer_present(a);
}

static void cycle_word_size(im_window *window) {
    Calculator *a = window->user;
    int next = a->prog.bits == 64 ? 32 : a->prog.bits == 32 ? 16 : a->prog.bits == 16 ? 8 : 64;
    set_word_size(window, next);
}

static void toggle_signed(im_window *window) {
    Calculator *a = window->user;
    prog_set_signed(&a->prog, !a->prog.is_signed);
    a->notice = NULL;
    programmer_present(a);
}

static void set_bits_view(im_window *window, bool bits) {
    Calculator *a = window->user;
    if (a->prog_ui.bits_view == bits) return;
    a->prog_ui.bits_view = bits;
    a->hover = NO_CONTROL;
    a->down = NO_CONTROL;
    if (bits) {
        if (a->focus >= 0 && a->focus < 36) a->focus = PROG_VIEW_BITS;
    } else {
        if (a->focus >= PROG_BIT_BASE && a->focus < PROG_CONTROL_END) a->focus = PROG_VIEW_KEYS;
    }
    a->revision++;
    a->notice = NULL;
    programmer_present(a);
}

static void run_prog_key(im_window *window, ProgKey k) {
    Calculator *a = window->user;
    Prog *p = &a->prog;
    ProgUi *ui = &a->prog_ui;
    Prog before = *p;
    int prev_err = p->error;
    bool had_pending = before.pending != PROG_OP_NONE;
    uint64_t prev_acc = before.acc;
    uint64_t prev_val = before.value;
    ProgOp prev_pending = before.pending;
    ProgOp prev_last_op = before.last_op;
    uint64_t prev_last_opnd = before.last_operand;

    int err = prog_key(p, k);
    if (err == CALC_OVERFLOW && k <= PROG_KEY_F) {
        calculator_notify(window, calc_error_text(CALC_OVERFLOW));
        return;
    }
    if (err == CALC_MEMORY) {
        calculator_notify(window, calc_error_text(CALC_MEMORY));
        return;
    }
    if (err == CALC_DIV_ZERO) {
        ui->expr_kind = PROG_EXPR_NONE;
        ui->expr_has_right = false;
        a->notice = NULL;
        programmer_present(a);
        return;
    }
    if (prev_err && (k == PROG_KEY_CLEAR || k == PROG_KEY_CE || k == PROG_KEY_BACKSPACE || k <= PROG_KEY_F)) {
        ui->expr_kind = PROG_EXPR_NONE;
        ui->expr_has_right = false;
        a->notice = NULL;
        programmer_present(a);
        return;
    }
    if (k == PROG_KEY_CLEAR) {
        ui->expr_kind = PROG_EXPR_NONE;
        ui->expr_has_right = false;
    } else if (k == PROG_KEY_NOT) {
        ui->expr_kind = PROG_EXPR_NOT;
        ui->expr_left = prev_val;
        ui->expr_has_right = false;
    } else if (k == PROG_KEY_NEGATE) {
        if (ui->expr_kind == PROG_EXPR_BINARY || ui->expr_kind == PROG_EXPR_NOT) {
            ui->expr_kind = PROG_EXPR_NONE;
            ui->expr_has_right = false;
        }
    } else if (k >= PROG_KEY_ADD) {
        ui->expr_kind = PROG_EXPR_PENDING;
        ui->expr_op = p->pending;
        ui->expr_left = p->acc;
        ui->expr_has_right = false;
    } else if (k == PROG_KEY_EQUALS) {
        if (had_pending) {
            ui->expr_kind = PROG_EXPR_BINARY;
            ui->expr_op = prev_pending;
            ui->expr_left = prev_acc;
            ui->expr_right = prev_val;
            ui->expr_has_right = true;
            calculator_bump_list(a);
            side_pane_on_list_mutation(window);
        } else if (prev_last_op != PROG_OP_NONE) {
            ui->expr_kind = PROG_EXPR_BINARY;
            ui->expr_op = prev_last_op;
            ui->expr_left = prev_val;
            ui->expr_right = prev_last_opnd;
            ui->expr_has_right = true;
            calculator_bump_list(a);
            side_pane_on_list_mutation(window);
        }
    }
    a->notice = NULL;
    programmer_present(a);
}

static bool run_prog_rotate_carry_one(im_window *window, ProgKey rot_key) {
    Calculator *a = window->user;
    if (a->prog.error) return true;
    ProgUi *ui = &a->prog_ui;
    Prog staged = a->prog;
    int err = prog_key(&staged, rot_key);
    if (err != CALC_OK || staged.error != CALC_OK) {
        a->prog = staged;
        ui->expr_kind = PROG_EXPR_NONE;
        ui->expr_has_right = false;
        a->focus = NO_CONTROL;
        a->notice = NULL;
        programmer_present(a);
        return true;
    }
    uint64_t left = staged.acc;
    prog_key(&staged, PROG_KEY_1);
    err = prog_key(&staged, PROG_KEY_EQUALS);
    if (err == CALC_MEMORY) {
        calculator_notify(window, calc_error_text(CALC_MEMORY));
        return true;
    }
    if (err != CALC_OK || staged.error != CALC_OK) {
        a->prog = staged;
        ui->expr_kind = PROG_EXPR_NONE;
        ui->expr_has_right = false;
        a->focus = NO_CONTROL;
        a->notice = NULL;
        programmer_present(a);
        return true;
    }
    a->prog = staged;
    ui->expr_kind = PROG_EXPR_BINARY;
    ui->expr_op = rot_key == PROG_KEY_RCL ? PROG_OP_RCL : PROG_OP_RCR;
    ui->expr_left = left;
    ui->expr_right = 1;
    ui->expr_has_right = true;
    a->focus = NO_CONTROL;
    a->notice = NULL;
    calculator_bump_list(a);
    side_pane_on_list_mutation(window);
    programmer_present(a);
    return true;
}

void programmer_press(im_window *window, int control) {
    Calculator *a = window->user;
    const PadKey *k = pad_key(PAD_PROG, control);
    if (!k) return;
    run_prog_key(window, prog_effective_key(a, (ProgKey)k->action));
}

void programmer_memory_key(im_window *window, MemoryKey key) {
    Calculator *a = window->user;
    if (key == MEM_CLEAR) {
        memory_clear(a->calc.memory);
        calculator_bump_list(a);
        side_pane_on_list_mutation(window);
        return;
    }
    if (key == MEM_RECALL) {
        if (a->prog.error || !a->calc.memory->count) return;
        const Num *top = memory_get(a->calc.memory, 0);
        uint64_t word = 0;
        int err = programmer_num_to_word(top, a->prog.bits, a->prog.is_signed, &word);
        if (err) {
            calculator_notify(window, calc_error_text(err));
            return;
        }
        prog_paste(&a->prog, word);
        if (a->prog_ui.expr_kind == PROG_EXPR_BINARY || a->prog_ui.expr_kind == PROG_EXPR_NOT) {
            a->prog_ui.expr_kind = PROG_EXPR_NONE;
            a->prog_ui.expr_has_right = false;
        }
        a->notice = NULL;
        programmer_present(a);
        return;
    }
    if (a->prog.error) {
        calculator_notify(window, calc_error_text(a->prog.error));
        return;
    }
    Num val = {0};
    HistoryWord w = {a->prog.value, a->prog.base, a->prog.bits, a->prog.is_signed};
    int err = history_word_to_num(w, &val);
    if (!err) err = memory_write(a->calc.memory, key, 0, &val);
    num_free(&val);
    if (err) {
        calculator_notify(window, calc_error_text(err));
        return;
    }
    calculator_bump_list(a);
    side_pane_on_list_mutation(window);
}

bool programmer_copy_base_row(im_window *window, int base) {
    Calculator *a = window->user;
    if (a->prog.error || (base != 2 && base != 8 && base != 10 && base != 16)) return false;
    char buf[512];
    programmer_format_copy(&a->format, &a->prog, base, buf, sizeof buf);
    calculator_copy_text(window, buf);
    return true;
}

void programmer_activate(im_window *window, int control) {
    Calculator *a = window->user;
    if (control >= PROG_BASE_HEX && control <= PROG_BASE_BIN) {
        set_base_action(window, base_for_control(control));
    } else if (control == PROG_VIEW_KEYS) {
        set_bits_view(window, false);
    } else if (control == PROG_VIEW_BITS) {
        set_bits_view(window, true);
    } else if (control == PROG_SIGNED) {
        toggle_signed(window);
    } else if (control == PROG_WORD_SIZE) {
        programmer_menu_open(window, PROG_MENU_WORD, PROG_WORD_SIZE, 0, a->focus == PROG_WORD_SIZE);
    } else if (control >= PROG_BIT_BASE && control < PROG_CONTROL_END) {
        int bit = control - PROG_BIT_BASE;
        if (bit < a->prog.bits) {
            prog_toggle_bit(&a->prog, bit);
            if (a->prog_ui.expr_kind == PROG_EXPR_BINARY || a->prog_ui.expr_kind == PROG_EXPR_NOT) {
                a->prog_ui.expr_kind = PROG_EXPR_NONE;
                a->prog_ui.expr_has_right = false;
            }
            a->notice = NULL;
            programmer_present(a);
        }
    } else if (control >= 0 && control < 36) {
        programmer_press(window, control);
    }
}

typedef struct {
    int row_h;
    int btn_h;
    int carry_h;
    int strip_h;
    int extra_prog;
    int y;
    int font_sz;
    bool wrapped;
    im_rect keys_rect;
    im_rect bits_rect;
    im_rect carry_rect;
    im_rect signed_rect;
    im_rect word_rect;
} ProgStripLayout;

static bool measure_prog_text(const Calculator *a, const char *text, int size, int weight, im_fixed *out) {
    if (!text || !*text) {
        if (out) *out = 0;
        return true;
    }
    im_text_style style = calculator_style(a, weight, false);
    style.font_size = size * IM_ONE;
    im_text_layout layout;
    if (!im_text_layout_build(&layout, im_host_allocator((im_host *)&a->host), text, txt_len(text), &style))
        return false;
    im_fixed unit = IM_ONE / 64;
    if (out) *out = (layout.width + unit - 1) / unit * unit;
    im_text_layout_destroy(&layout);
    return true;
}

static bool measure_prog_text_tabular(const Calculator *a, const char *text, int size, int weight, im_fixed *out) {
    if (!text || !*text) {
        if (out) *out = 0;
        return true;
    }
    static const im_opentype_feature tabular = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    im_text_style style = calculator_style(a, weight, false);
    style.features = &tabular;
    style.feature_count = 1;
    style.font_size = size * IM_ONE;
    im_text_layout layout;
    if (!im_text_layout_build(&layout, im_host_allocator((im_host *)&a->host), text, txt_len(text), &style))
        return false;
    im_fixed unit = IM_ONE / 64;
    if (out) *out = (layout.width + unit - 1) / unit * unit;
    im_text_layout_destroy(&layout);
    return true;
}

static void ensure_strip_widths(const Calculator *a, uint32_t ts, int size, im_fixed *word_w, im_fixed *signed_w,
                                im_fixed *carry_w) {
    ProgUi *ui = &((Calculator *)a)->prog_ui;
    im_fixed min_cw = (im_fixed)(((int64_t)62 * size + 6) / 13) * IM_ONE;
    if (ui->strip_cache_scale == ts && ui->strip_cache_dpi == a->dpi && ui->strip_cache_bits == a->prog.bits &&
        ui->strip_cache_signed == a->prog.is_signed && ui->strip_word_w && ui->strip_signed_w && ui->strip_carry_w) {
        if (word_w) *word_w = ui->strip_word_w;
        if (signed_w) *signed_w = ui->strip_signed_w;
        if (carry_w) *carry_w = ui->strip_carry_w;
        return;
    }
    im_fixed mw = 0, ms = 0, c0 = 0, c1 = 0;
    bool ok_w = measure_prog_text(a, word_name(a->prog.bits), size, 400, &mw);
    bool ok_s = measure_prog_text(a, a->prog.is_signed ? "Signed" : "Unsigned", size, 400, &ms);
    bool ok_c0 = measure_prog_text_tabular(a, "Carry 0", size, 400, &c0);
    bool ok_c1 = measure_prog_text_tabular(a, "Carry 1", size, 600, &c1);
    im_fixed ww = ok_w ? mw + 46 * IM_ONE : (im_fixed)(((int64_t)94 * size + 6) / 13) * IM_ONE;
    im_fixed sw = ok_s ? ms + 20 * IM_ONE : (im_fixed)(((int64_t)75 * size + 6) / 13) * IM_ONE;
    im_fixed cw = min_cw;
    if (ok_c0 && ok_c1) {
        im_fixed meas = (c0 > c1 ? c0 : c1) + 16 * IM_ONE;
        cw = meas > min_cw ? meas : min_cw;
    }
    if (ok_w && ok_s && ok_c0 && ok_c1) {
        ui->strip_word_w = ww;
        ui->strip_signed_w = sw;
        ui->strip_carry_w = cw;
        ui->strip_cache_scale = ts;
        ui->strip_cache_dpi = a->dpi;
        ui->strip_cache_bits = a->prog.bits;
        ui->strip_cache_signed = a->prog.is_signed;
    } else {
        ui->strip_cache_scale = 0;
    }
    if (word_w) *word_w = ww;
    if (signed_w) *signed_w = sw;
    if (carry_w) *carry_w = cw;
}

static void prog_strip_layout_for(const Calculator *a, int main_w, uint32_t ts, ProgStripLayout *out) {
    if (!ts) ts = 100;
    int row_h = ts <= 100 ? 26 : (int)((im_scale_text_size(20 * IM_ONE, ts) + IM_ONE - 1) / IM_ONE) + 6;
    if (ts > 100 && row_h < 32) row_h = 32;
    else if (row_h < 26) row_h = 26;
    int btn_h = ts <= 100 ? 32 : (int)((im_scale_text_size(20 * IM_ONE, ts) + IM_ONE - 1) / IM_ONE) + 12;
    if (btn_h < 32) btn_h = 32;
    int font_sz = (int)((im_scale_text_size(13 * IM_ONE, ts) + IM_ONE / 2) / IM_ONE);
    int carry_h = font_sz + 8;
    if (carry_h < 20) carry_h = 20;

    int y = 156 + a->row.extra + 4 * row_h + 5;
    im_fixed ww = 0, sw = 0, cw = 0;
    ensure_strip_widths(a, ts, font_sz, &ww, &sw, &cw);

    im_fixed w_right = (main_w - 9) * IM_ONE;
    im_fixed w_left = w_right - ww;
    im_fixed s_right = w_left - 2 * IM_ONE;
    im_fixed s_left = s_right - sw;
    im_fixed inline_right = s_left - 2 * IM_ONE;
    im_fixed inline_left = inline_right - cw;
    bool wrapped = inline_left < (91 + 4) * IM_ONE;

    out->row_h = row_h;
    out->btn_h = btn_h;
    out->carry_h = carry_h;
    out->strip_h = wrapped ? btn_h + 2 + carry_h : btn_h;
    out->extra_prog = 4 * (row_h - 26) + (out->strip_h - 32);
    out->y = y;
    out->font_sz = font_sz;
    out->wrapped = wrapped;
    out->keys_rect = (im_rect){9 * IM_ONE, y * IM_ONE, 49 * IM_ONE, (y + btn_h) * IM_ONE};
    out->bits_rect = (im_rect){51 * IM_ONE, y * IM_ONE, 91 * IM_ONE, (y + btn_h) * IM_ONE};
    out->word_rect = (im_rect){w_left, y * IM_ONE, w_right, (y + btn_h) * IM_ONE};
    out->signed_rect = (im_rect){s_left, y * IM_ONE, s_right, (y + btn_h) * IM_ONE};
    if (!wrapped) {
        out->carry_rect = (im_rect){inline_left, y * IM_ONE, inline_right, (y + btn_h) * IM_ONE};
    } else {
        int cy = y + btn_h + 2;
        im_fixed cr_left = w_right - cw;
        if (cr_left < 9 * IM_ONE) cr_left = 9 * IM_ONE;
        out->carry_rect = (im_rect){cr_left, cy * IM_ONE, w_right, (cy + carry_h) * IM_ONE};
    }
}

static void prog_strip_layout(const Calculator *a, ProgStripLayout *out) {
    uint32_t ts = a->row.text_scale ? a->row.text_scale : 100;
    prog_strip_layout_for(a, calculator_main_width_dip(a), ts, out);
}

static void prog_layout_metrics(const Calculator *a, int *row_h_out, int *strip_h_out, int *extra_prog_out) {
    ProgStripLayout sl;
    prog_strip_layout(a, &sl);
    if (row_h_out) *row_h_out = sl.row_h;
    if (strip_h_out) *strip_h_out = sl.strip_h;
    if (extra_prog_out) *extra_prog_out = sl.extra_prog;
}

int programmer_extra_height_for(const Calculator *a, int main_w, uint32_t ts) {
    ProgStripLayout sl;
    prog_strip_layout_for(a, main_w, ts, &sl);
    return sl.extra_prog;
}

int programmer_extra_height(const Calculator *a) {
    int extra = 0;
    prog_layout_metrics(a, NULL, NULL, &extra);
    return extra;
}

static bool strip_rect_dip(const Calculator *a, int control, im_rect *out) {
    ProgStripLayout sl;
    prog_strip_layout(a, &sl);
    if (control == PROG_VIEW_KEYS) { *out = sl.keys_rect; return true; }
    if (control == PROG_VIEW_BITS) { *out = sl.bits_rect; return true; }
    if (control == PROG_WORD_SIZE) { *out = sl.word_rect; return true; }
    if (control == PROG_SIGNED) { *out = sl.signed_rect; return true; }
    return false;
}

static bool bit_rect_dip(const Calculator *a, int bit, im_rect *out) {
    if (bit < 0 || bit >= 64) return false;
    int row_h, strip_h, extra_prog;
    prog_layout_metrics(a, &row_h, &strip_h, &extra_prog);
    int top = 308 + a->row.extra + extra_prog;
    int main_w = calculator_main_width_dip(a);
    im_fixed avail = (main_w - 22) * IM_ONE;
    im_fixed nib_w = (avail - 30 * IM_ONE) / 4;
    im_fixed bit_w = (nib_w - 6 * IM_ONE) / 4;
    int q = 15 - (bit / 4);
    int col = q % 4;
    int row = q / 4;
    int pos = 3 - (bit % 4);
    im_fixed x = 11 * IM_ONE + col * (nib_w + 10 * IM_ONE) + pos * (bit_w + 2 * IM_ONE);
    im_fixed y = (top + row * 62) * IM_ONE;
    *out = (im_rect){x, y, x + bit_w, y + 34 * IM_ONE};
    return true;
}

bool programmer_bounds(const Calculator *a, int control, PadRect *r) {
    if (!a || !r) return false;
    int row_h, strip_h, extra_prog;
    prog_layout_metrics(a, &row_h, &strip_h, &extra_prog);
    int main_w_px = calculator_main_width_px(a);
    int x9 = ppx(a, 9);
    if (control == RESULT) {
        int extra = ppx(a, a->row.extra);
        *r = (PadRect){x9, extra + ppx(a, 96), main_w_px - 2 * x9, ppx(a, 154) - ppx(a, 96)};
        return true;
    }
    if (control >= PROG_BASE_HEX && control <= PROG_BASE_BIN) {
        int idx = control - PROG_BASE_HEX;
        int y = 156 + a->row.extra + idx * row_h;
        *r = (PadRect){x9, ppx(a, y), main_w_px - 2 * x9, ppx(a, y + row_h) - ppx(a, y)};
        return true;
    }
    if (control >= PROG_VIEW_KEYS && control <= PROG_WORD_SIZE) {
        im_rect dip;
        if (!strip_rect_dip(a, control, &dip)) return false;
        int l = ppx_f(dip.left, a->dpi) / IM_ONE;
        int t = ppx_f(dip.top, a->dpi) / IM_ONE;
        int ri = ppx_f(dip.right, a->dpi) / IM_ONE;
        int b = ppx_f(dip.bottom, a->dpi) / IM_ONE;
        *r = (PadRect){l, t, ri - l, b - t};
        return true;
    }
    if (control >= PROG_BIT_BASE && control < PROG_CONTROL_END) {
        if (!a->prog_ui.bits_view) return false;
        im_rect dip;
        if (!bit_rect_dip(a, control - PROG_BIT_BASE, &dip)) return false;
        int l = ppx_f(dip.left, a->dpi) / IM_ONE;
        int t = ppx_f(dip.top, a->dpi) / IM_ONE;
        int ri = ppx_f(dip.right, a->dpi) / IM_ONE;
        int b = ppx_f(dip.bottom, a->dpi) / IM_ONE;
        *r = (PadRect){l, t, ri - l, b - t};
        return true;
    }
    if (control >= 0 && control < 36 && !a->prog_ui.bits_view) {
        int extra_px = (int)(((int64_t)(a->row.extra + extra_prog) * a->dpi) / 96);
        if (!pad_rect(PAD_PROG, control, main_w_px, a->height - extra_px, a->dpi, r)) return false;
        r->y += extra_px;
        return true;
    }
    return false;
}

bool programmer_enabled(const Calculator *a, int control) {
    if (!a) return false;
    if (control == RESULT) return !a->prog.error;
    if (control >= PROG_BASE_HEX && control <= PROG_WORD_SIZE) return true;
    if (control >= PROG_BIT_BASE && control < PROG_CONTROL_END) {
        return a->prog_ui.bits_view && (control - PROG_BIT_BASE) < a->prog.bits;
    }
    if (control >= 0 && control < 36 && !a->prog_ui.bits_view) {
        const PadKey *k = pad_key(PAD_PROG, control);
        if (!k) return false;
        if (a->prog.error) {
            return (k->action <= PROG_KEY_F && k->action < a->prog.base) ||
                   k->action == PROG_KEY_CE || k->action == PROG_KEY_CLEAR || k->action == PROG_KEY_BACKSPACE;
        }
        return pad_enabled(&a->prog, control);
    }
    return false;
}

bool programmer_repeats(const Calculator *a, int control) {
    if (!a || a->page != PROGRAMMER_PAGE || a->prog_ui.bits_view) return false;
    const PadKey *k = pad_key(PAD_PROG, control);
    return k && ((k->action <= PROG_KEY_F && k->action < a->prog.base) || k->action == PROG_KEY_BACKSPACE);
}

int programmer_hit(const Calculator *a, int x, int y) {
    for (int i = MODE; i <= HISTORY; i++) {
        PadRect r;
        if (calculator_bounds(a, i, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    PadRect r;
    if (programmer_bounds(a, RESULT, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return RESULT;
    for (int i = PROG_BASE_HEX; i <= PROG_BASE_BIN; i++) {
        if (programmer_bounds(a, i, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    ProgStripLayout sl;
    prog_strip_layout(a, &sl);
    int strip_y = ppx(a, sl.y);
    int strip_b = ppx(a, sl.y + sl.btn_h);
    if (y >= strip_y && y < strip_b) {
        for (int i = PROG_VIEW_KEYS; i <= PROG_WORD_SIZE; i++) {
            if (programmer_bounds(a, i, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
        }
    }
    if (a->prog_ui.bits_view) {
        for (int i = PROG_BIT_BASE; i < PROG_CONTROL_END; i++) {
            if (programmer_bounds(a, i, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
        }
    } else {
        for (int i = 0; i < 36; i++) {
            if (programmer_bounds(a, i, &r) && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
        }
    }
    return NO_CONTROL;
}

bool programmer_traverse(Calculator *a, bool back) {
    int order[128];
    int count = 0;
    order[count++] = MODE;
    order[count++] = HISTORY;
    order[count++] = RESULT;
    for (int i = PROG_BASE_HEX; i <= PROG_WORD_SIZE; i++) order[count++] = i;
    if (a->prog_ui.bits_view) {
        for (int i = 63; i >= 0; i--) order[count++] = PROG_BIT_BASE + i;
    } else {
        for (int i = 0; i < 36; i++) order[count++] = i;
    }
    int at = back ? 0 : count - 1;
    for (int i = 0; i < count; i++)
        if (order[i] == a->focus) { at = i; break; }
    for (int i = 0; i < count; i++) {
        at = (at + (back ? count - 1 : 1)) % count;
        if (programmer_enabled(a, order[at]) || (order[at] >= MODE && order[at] <= HISTORY)) {
            a->focus = order[at];
            return true;
        }
    }
    return false;
}

bool programmer_move_key(Calculator *a, int arrow) {
    int dx = (arrow == 39) - (arrow == 37);
    int dy = (arrow == 40) - (arrow == 38);
    if (a->focus >= PROG_BASE_HEX && a->focus <= PROG_BASE_BIN && dy) {
        int next = PROG_BASE_HEX + ((a->focus - PROG_BASE_HEX + dy + 4) % 4);
        a->focus = next;
        return true;
    }
    if (a->focus >= PROG_VIEW_KEYS && a->focus <= PROG_WORD_SIZE && dx) {
        int next = PROG_VIEW_KEYS + ((a->focus - PROG_VIEW_KEYS + dx + 4) % 4);
        a->focus = next;
        return true;
    }
    if (a->prog_ui.bits_view && a->focus >= PROG_BIT_BASE && a->focus < PROG_CONTROL_END) {
        int bit = a->focus - PROG_BIT_BASE;
        int row = (63 - bit) / 16;
        int col = (63 - bit) % 16;
        for (int i = 0; i < (dx ? 16 : 4); i++) {
            col = (col + dx + 16) % 16;
            row = (row + dy + 4) % 4;
            int next_bit = 63 - (row * 16 + col);
            if (next_bit >= 0 && next_bit < a->prog.bits) {
                a->focus = PROG_BIT_BASE + next_bit;
                return true;
            }
        }
        return false;
    }
    if (!a->prog_ui.bits_view && a->focus >= 0 && a->focus < 36) {
        int row = a->focus / 6, col = a->focus % 6;
        for (int i = 0; i < 6; i++) {
            col = (col + dx + 6) % 6;
            row = (row + dy + 6) % 6;
            int next = row * 6 + col;
            if (programmer_enabled(a, next)) {
                a->focus = next;
                return true;
            }
        }
    }
    return false;
}

bool programmer_nav_key(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    if (e->key == 113 && !e->mods) { /* F2 cycles word size */
        cycle_word_size(window);
        return true;
    }
    if ((e->key == 114 || e->key == 115) && !e->mods) { /* F3 right-shift mode, F4 rotate mode */
        if (a->prog.error) return true;
        if (a->prog_ui.bits_view) {
            calculator_notify(window, "Switch to Keypad to change shift mode");
            return true;
        }
        if (e->key == 114) a->prog_ui.shift_arithmetic = !a->prog_ui.shift_arithmetic;
        else a->prog_ui.rotate_carry = !a->prog_ui.rotate_carry;
        a->revision++;
        a->notice = NULL;
        return true;
    }
    if (e->mods == (IM_MOD_CTRL | IM_MOD_SHIFT) && (e->key == 'L' || e->key == 'R')) {
        return run_prog_rotate_carry_one(window, e->key == 'L' ? PROG_KEY_RCL : PROG_KEY_RCR);
    }
    if (e->key == 116 && !e->mods) { set_base_action(window, 16); return true; } /* F5 */
    if (e->key == 117 && !e->mods) { set_base_action(window, 10); return true; } /* F6 */
    if (e->key == 118 && !e->mods) { set_base_action(window, 8); return true; }  /* F7 */
    if (e->key == 119 && !e->mods) { set_base_action(window, 2); return true; }  /* F8 */
    if (e->mods == IM_MOD_CTRL) {
        if (e->key == 'M') { programmer_memory_key(window, MEM_STORE); return true; }
        if (e->key == 'P' || e->key == 0x6b || e->key == 0xbb) { programmer_memory_key(window, MEM_ADD); return true; }
        if (e->key == 'Q' || e->key == 0x6d || e->key == 0xbd) { programmer_memory_key(window, MEM_SUBTRACT); return true; }
        if (e->key == 'R') { programmer_memory_key(window, MEM_RECALL); return true; }
        if (e->key == 'L') { programmer_memory_key(window, MEM_CLEAR); return true; }
        if (e->key == 'Z' && a->prog_ui.undo.valid && !a->pane.has_focus) {
            return programmer_undo(window);
        }
    }
    if (!e->mods && a->overflow && (a->focus == NO_CONTROL || a->focus == RESULT)) {
        if (e->key == 37 || e->key == 39) {
            int step = ppx(a, 32) * IM_ONE;
            if (e->key == 37) a->scroll = a->overflow - a->scroll < step ? a->overflow : a->scroll + step;
            else a->scroll = a->scroll < step ? 0 : a->scroll - step;
            return true;
        }
        if (e->key == 36 || e->key == 35) {
            a->scroll = e->key == 36 ? a->overflow : 0;
            return true;
        }
    }
    if (!e->mods && e->key >= 37 && e->key <= 40 && a->focus != NO_CONTROL && a->focus < MODE) {
        return programmer_move_key(a, e->key);
    }
    if (!e->mods && e->key >= 37 && e->key <= 40 && a->focus >= PROG_BASE_HEX && a->focus < PROG_CONTROL_END) {
        return programmer_move_key(a, e->key);
    }
    return false;
}

bool programmer_key(im_window *window, const im_event *e) {
    Calculator *a = window->user;
    if (e->key == 27 && !e->mods) {
        a->focus = NO_CONTROL;
        run_prog_key(window, PROG_KEY_CLEAR);
        return true;
    }
    if (e->key == 8 && !e->mods) {
        a->focus = NO_CONTROL;
        run_prog_key(window, PROG_KEY_BACKSPACE);
        return true;
    }
    if (e->key == 0x2e && !e->mods) {
        a->focus = NO_CONTROL;
        run_prog_key(window, PROG_KEY_CE);
        return true;
    }
    if (e->key == 0x78 && !e->mods) {
        a->focus = NO_CONTROL;
        run_prog_key(window, PROG_KEY_NEGATE);
        return true;
    }
    if (e->key == 13 && !e->mods) {
        a->focus = NO_CONTROL;
        run_prog_key(window, PROG_KEY_EQUALS);
        return true;
    }
    return false;
}

bool programmer_text(im_window *window, uint32_t cp, uint32_t mods) {
    Calculator *a = window->user;
    if (mods & ~(uint32_t)IM_MOD_SHIFT) return false;
    if (cp == 0x2212) cp = '-';
    if (cp >= '0' && cp <= '9') {
        int d = (int)(cp - '0');
        if (d < a->prog.base) {
            a->focus = NO_CONTROL;
            run_prog_key(window, (ProgKey)d);
        }
        return true;
    }
    if ((cp >= 'a' && cp <= 'f') || (cp >= 'A' && cp <= 'F')) {
        int d = 10 + (int)((cp >= 'a' ? cp - 'a' : cp - 'A'));
        if (a->prog.base == 16) {
            a->focus = NO_CONTROL;
            run_prog_key(window, (ProgKey)d);
        }
        return true;
    }
    ProgKey k;
    switch (cp) {
    case '&': k = PROG_KEY_AND; break;
    case '|': k = PROG_KEY_OR; break;
    case '^': k = PROG_KEY_XOR; break;
    case '~': k = PROG_KEY_NOT; break;
    case '<': k = PROG_KEY_SHL; break;
    case '>': k = PROG_KEY_SHR_LOGICAL; break;
    case '%': k = PROG_KEY_MOD; break;
    case 'N': case 'n': k = PROG_KEY_NAND; break;
    case 'O': case 'o': k = PROG_KEY_NOR; break;
    case 'L': case 'l': k = PROG_KEY_ROL; break;
    case 'R': case 'r': k = PROG_KEY_ROR; break;
    case '+': k = PROG_KEY_ADD; break;
    case '-': k = PROG_KEY_SUBTRACT; break;
    case '*': k = PROG_KEY_MULTIPLY; break;
    case '/': k = PROG_KEY_DIVIDE; break;
    case '=': k = PROG_KEY_EQUALS; break;
    default: return false;
    }
    a->focus = NO_CONTROL;
    if (!a->prog.error) run_prog_key(window, prog_effective_key(a, k));
    return true;
}

static bool prog_menu_execute(im_menu *menu, im_menu_action action, size_t index, IM_CONTEXT void *ctx) {
    (void)menu;
    if (action != IM_MENU_EXECUTE) return false;
    im_window *w = ctx;
    Calculator *a = w->user;
    ProgMenu *m = a->prog_ui.menu;
    if (!m || index >= m->item_count) return false;
    ProgMenuKind kind = m->kind;
    int copy_base = m->copy_base;
    int anchor = m->anchor_control;
    im_menu_flyout_close(&m->menu);
    m->kind = PROG_MENU_NONE;
    a->focus = anchor;
    switch (kind) {
    case PROG_MENU_WORD: {
        static const int widths[4] = {64, 32, 16, 8};
        set_word_size(w, widths[index]);
        break;
    }
    case PROG_MENU_SHIFT_RIGHT:
        a->prog_ui.shift_arithmetic = (index == 1);
        a->revision++;
        run_prog_key(w, index == 0 ? PROG_KEY_SHR_LOGICAL : PROG_KEY_SHR_ARITHMETIC);
        break;
    case PROG_MENU_ROL:
        if (index == 3) {
            run_prog_rotate_carry_one(w, PROG_KEY_RCL);
        } else {
            a->prog_ui.rotate_carry = (index == 1);
            a->revision++;
            run_prog_key(w, index == 0 ? PROG_KEY_ROL : PROG_KEY_RCL);
        }
        break;
    case PROG_MENU_ROR:
        if (index == 3) {
            run_prog_rotate_carry_one(w, PROG_KEY_RCR);
        } else {
            a->prog_ui.rotate_carry = (index == 1);
            a->revision++;
            run_prog_key(w, index == 0 ? PROG_KEY_ROR : PROG_KEY_RCR);
        }
        break;
    case PROG_MENU_BASE_COPY:
        programmer_copy_base_row(w, copy_base);
        break;
    default:
        break;
    }
    return true;
}

static ProgMenu *ensure_prog_menu(Calculator *a) {
    if (a->prog_ui.menu) return a->prog_ui.menu;
    ProgMenu *m = calc_alloc(sizeof *m);
    if (!m) return NULL;
    memset(m, 0, sizeof *m);
    im_popup_manager_init(&m->manager, a->key_alloc, 1024 * 1024, NULL, IM_PEER_NONE);
    im_popup_mgr_set_host(&m->manager, &a->host);
    m->menu.manager = &m->manager;
    m->menu.fallback = prog_menu_execute;
    im_menu_context_init(&m->context, &m->menu, (im_rect){0});
    m->ready = true;
    a->prog_ui.menu = m;
    return m;
}

static void populate_prog_menu(Calculator *a, ProgMenu *m, ProgMenuKind kind, int copy_base) {
    m->kind = kind;
    m->copy_base = copy_base;
    if (kind == PROG_MENU_WORD) {
        m->item_count = 4;
        m->items[0] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "QWORD", .hint = "64 bit", .checked = a->prog.bits == 64};
        m->items[1] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "DWORD", .hint = "32 bit", .checked = a->prog.bits == 32};
        m->items[2] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "WORD", .hint = "16 bit", .checked = a->prog.bits == 16};
        m->items[3] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "BYTE", .hint = "8 bit", .checked = a->prog.bits == 8};
    } else if (kind == PROG_MENU_SHIFT_RIGHT) {
        m->item_count = 2;
        m->items[0] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "Logical shift right", .hint = "LSR \xc2\xb7 F3",
                                     .checked = !a->prog_ui.shift_arithmetic, .disabled = a->prog.error != 0};
        m->items[1] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "Arithmetic shift right", .hint = "ASR \xc2\xb7 F3",
                                     .checked = a->prog_ui.shift_arithmetic, .disabled = a->prog.error != 0};
    } else if (kind == PROG_MENU_ROL) {
        m->item_count = 4;
        m->items[0] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "Rotate left", .hint = "ROL \xc2\xb7 F4",
                                     .checked = !a->prog_ui.rotate_carry, .disabled = a->prog.error != 0};
        m->items[1] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "Rotate left through carry", .hint = "RCL \xc2\xb7 F4",
                                     .checked = a->prog_ui.rotate_carry, .disabled = a->prog.error != 0};
        m->items[2] = (im_menu_item){.kind = IM_MENU_SEPARATOR};
        m->items[3] = (im_menu_item){.kind = IM_MENU_COMMAND, .label = "Rotate left 1 bit through carry",
                                     .hint = "Ctrl+Shift+L", .disabled = a->prog.error != 0};
    } else if (kind == PROG_MENU_ROR) {
        m->item_count = 4;
        m->items[0] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "Rotate right", .hint = "ROR \xc2\xb7 F4",
                                     .checked = !a->prog_ui.rotate_carry, .disabled = a->prog.error != 0};
        m->items[1] = (im_menu_item){.kind = IM_MENU_RADIO, .label = "Rotate right through carry", .hint = "RCR \xc2\xb7 F4",
                                     .checked = a->prog_ui.rotate_carry, .disabled = a->prog.error != 0};
        m->items[2] = (im_menu_item){.kind = IM_MENU_SEPARATOR};
        m->items[3] = (im_menu_item){.kind = IM_MENU_COMMAND, .label = "Rotate right 1 bit through carry",
                                     .hint = "Ctrl+Shift+R", .disabled = a->prog.error != 0};
    } else if (kind == PROG_MENU_BASE_COPY) {
        m->item_count = 1;
        m->items[0] = (im_menu_item){.kind = IM_MENU_COMMAND, .label = "Copy", .disabled = a->prog.error != 0};
    }
    m->menu.source = m->items;
    m->menu.count = m->item_count;
}

static bool prepare_prog_menu(im_window *w, ProgMenuKind kind, int anchor_control, int copy_base, im_rect *anchor_out) {
    Calculator *a = w->user;
    PadRect box;
    if (!programmer_bounds(a, anchor_control, &box)) return false;
    ProgMenu *m = ensure_prog_menu(a);
    if (!m) return false;
    populate_prog_menu(a, m, kind, copy_base);
    m->anchor_control = anchor_control;
    im_appearance app;
    if (im_host_appearance(&a->host, &app) != IM_HOST_OK) im_appearance_defaults(&app);
    im_palette lp = app.palette, dp = app.palette;
    uint32_t fb_light = calculator_colours(&lp, FORCE_LIGHT).flyout_opaque;
    uint32_t fb_dark = calculator_colours(&dp, FORCE_DARK).flyout_opaque;
    calculator_colours(&app.palette, a->theme);
    int dpi = a->dpi;
    m->menu.ctx = w;
    im_fixed margin = pdip_from_px(a->width, dpi) > 18 * IM_ONE ? 9 * IM_ONE : 0;
    m->menu.work = (im_rect){margin, 0, pdip_from_px(a->width, dpi) - margin, pdip_from_px(a->height, dpi)};
    m->menu.options = (im_menu_options){
        .font = &a->regular, .alloc = a->key_alloc, .palette = app.palette,
        .max_width = m->menu.work.right - m->menu.work.left, .max_height = m->menu.work.bottom,
        .text_scale = a->row.text_scale, .fallback_light = fb_light, .fallback_dark = fb_dark,
        .reduced_motion = true, .wrap_labels = true
    };
    im_fixed anchor_top = pdip_from_px(box.y, dpi) - 4 * IM_ONE;
    if (anchor_top < 0) anchor_top = 0;
    im_rect anchor = {pdip_from_px(box.x, dpi), anchor_top,
                      pdip_from_px(box.x + box.w, dpi), pdip_from_px(box.y + box.h, dpi) + 4 * IM_ONE};
    if (anchor_out) *anchor_out = anchor;
    m->context.keyboard_anchor = anchor;
    return true;
}

bool programmer_menu_open(im_window *w, ProgMenuKind kind, int anchor_control, int copy_base, bool keyboard) {
    Calculator *a = w->user;
    im_rect anchor;
    if (!prepare_prog_menu(w, kind, anchor_control, copy_base, &anchor)) return false;
    ProgMenu *m = a->prog_ui.menu;
    if (m->menu.depth) im_menu_flyout_close(&m->menu);
    bool ok = im_menu_flyout_open(&m->menu, anchor, im_host_now_ms(&a->host));
    if (ok && keyboard && m->menu.depth) {
        im_menu *pm = &m->menu.levels[0]->menu;
        pm->keyboard = true;
        for (size_t i = 0; i < pm->count; i++) {
            if (pm->items[i].kind == IM_MENU_RADIO && pm->items[i].checked && !pm->items[i].disabled) {
                pm->focus = i;
                break;
            }
        }
    }
    if (ok) {
        a->down = NO_CONTROL;
        a->hover = NO_CONTROL;
        memset(a->held, 0, sizeof a->held);
        a->skip_text = false;
    }
    return ok;
}

void programmer_menu_cancel(Calculator *a) {
    if (!a || !a->prog_ui.menu) return;
    ProgMenu *m = a->prog_ui.menu;
    im_menu_flyout_close(&m->menu);
    m->kind = PROG_MENU_NONE;
    im_menu_context_init(&m->context, &m->menu, (im_rect){0});
}

bool programmer_menu_box(const Calculator *a, im_rect *out) {
    if (!a || !a->prog_ui.menu || !a->prog_ui.menu->menu.depth) return false;
    if (out) *out = a->prog_ui.menu->menu.levels[0]->bounds;
    return true;
}

uint8_t programmer_menu_state(const Calculator *a) {
    if (!a || !a->prog_ui.menu || !a->prog_ui.menu->menu.depth) return 0;
    const im_menu_level *lv = a->prog_ui.menu->menu.levels[0];
    const im_menu *mn = &lv->menu;
    return (uint8_t)((mn->hover & 7) | ((mn->focus & 7) << 3) | (mn->keyboard ? 64 : 0) | ((mn->pressed ? 1 : 0) << 7));
}

bool programmer_menu_next_deadline_ms(const Calculator *a, uint32_t now_ms, uint32_t *out_delay_ms) {
    if (!a || !a->prog_ui.menu) return false;
    return im_gesture_next_deadline_ms(&a->prog_ui.menu->context.gestures, now_ms, out_delay_ms);
}

bool programmer_menu_tick(im_window *w, uint32_t now_ms) {
    Calculator *a = w->user;
    if (!a->prog_ui.menu) return false;
    bool fired = im_menu_context_frame(&a->prog_ui.menu->context, now_ms);
    if (fired && a->prog_ui.menu->menu.depth) {
        a->down = NO_CONTROL;
        a->hover = NO_CONTROL;
        a->pointer = 0;
        a->repeated = false;
        a->repeat_at = 0;
        return true;
    }
    return false;
}

static ProgMenuKind menu_kind_for_control(const Calculator *a, int control, int *copy_base_out) {
    if (copy_base_out) *copy_base_out = 0;
    if (control >= PROG_BASE_HEX && control <= PROG_BASE_BIN) {
        if (copy_base_out) *copy_base_out = base_for_control(control);
        return PROG_MENU_BASE_COPY;
    }
    if (!a->prog_ui.bits_view) {
        if (control == 9) return PROG_MENU_SHIFT_RIGHT; /* » */
        if (control == 30) return PROG_MENU_ROL;        /* ROL */
        if (control == 31) return PROG_MENU_ROR;        /* ROR */
    }
    return PROG_MENU_NONE;
}

bool programmer_menu_input(im_window *w, const im_event *e, int target) {
    Calculator *a = w->user;
    if (a->page != PROGRAMMER_PAGE) return false;
    if (e->kind == IM_WINDOW_FOCUS_LOST || e->kind == IM_DPI_CHANGED || e->kind == IM_THEME_CHANGED ||
        e->kind == IM_NUMBER_FORMAT_CHANGED || (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active)) {
        programmer_menu_cancel(a);
        return false;
    }
    im_input_event input;
    if (!im_win_event_to_menu_input(e, &input)) return false;
    input.timestamp_ms = im_host_now_ms(&a->host);
    im_fixed scale = (im_fixed)((int64_t)a->dpi * IM_ONE / 96);
    ProgMenu *m = a->prog_ui.menu;
    if (m && m->menu.depth) {
        if (e->kind == IM_KEY_DOWN && e->key == 27) {
            int anchor = m->anchor_control;
            im_menu_flyout_close(&m->menu);
            m->kind = PROG_MENU_NONE;
            a->focus = anchor;
            a->held[27] = true;
            a->skip_text = true;
            return true;
        }
        if (input.device != IM_DEVICE_MOUSE && im_gesture_contact_consumed(&m->context.gestures, input.pointer_id))
            im_menu_context_input(&m->context, &input, scale);
        else
            im_menu_flyout_input(&m->menu, &input, scale);
        if (!m->menu.depth) {
            m->kind = PROG_MENU_NONE;
        }
        return true;
    }
    if (m && (e->kind == IM_KEY_DOWN || e->kind == IM_TEXT_INPUT || e->kind == IM_TOUCH_CANCEL ||
              e->kind == IM_POINTER_CANCEL || e->kind == IM_POINTER_LEAVE)) {
        programmer_menu_cancel(a);
    }
    bool key = im_menu_context_key(&input);
    int target_base = 0, focus_base = 0;
    ProgMenuKind target_kind = menu_kind_for_control(a, target, &target_base);
    ProgMenuKind focus_kind = menu_kind_for_control(a, a->focus, &focus_base);
    if (key) {
        if (focus_kind == PROG_MENU_NONE) return false;
        return programmer_menu_open(w, focus_kind, a->focus, focus_base, true);
    }
    if (input.device == IM_DEVICE_PEN) {
        if (e->kind == IM_TOUCH_DOWN && (e->pointer_valid_mask & IM_POINTER_HAS_PEN_FLAGS) &&
            (e->pen_flags & IM_PEN_FLAG_BARREL)) input.kind = IM_INPUT_SECONDARY_DOWN;
        if (e->kind == IM_TOUCH_UP && m && m->context.secondary) input.kind = IM_INPUT_SECONDARY_UP;
    }
    bool secondary = input.kind == IM_INPUT_SECONDARY_DOWN || input.kind == IM_INPUT_SECONDARY_UP;
    if (secondary || (e->kind == IM_TOUCH_DOWN && target_kind != PROG_MENU_NONE)) {
        if (target_kind == PROG_MENU_NONE) {
            if (m) m->context.secondary = false;
            return false;
        }
        if (!prepare_prog_menu(w, target_kind, target, target_base, NULL)) return secondary;
        m = a->prog_ui.menu;
    }
    if (!m) return false;
    if (!secondary && e->kind != IM_TOUCH_DOWN && e->kind != IM_TOUCH_MOVE &&
        e->kind != IM_TOUCH_UP && e->kind != IM_TOUCH_CANCEL) return false;
    im_menu_context_input(&m->context, &input, scale);
    if (m->menu.depth) {
        a->down = NO_CONTROL;
        a->hover = NO_CONTROL;
        memset(a->held, 0, sizeof a->held);
        a->skip_text = false;
    }
    return secondary || m->menu.depth;
}

void programmer_to_store(const Calculator *a, Store *s) {
    if (!a || !s) return;
    s->programmer = a->prog;
    s->programmer.history = &s->history;
    s->bits_view = a->prog_ui.bits_view;
    s->grouping = a->grouping;
    s->prog_shift_arith = a->prog_ui.shift_arithmetic;
    s->prog_rotate_carry = a->prog_ui.rotate_carry;
}

void programmer_from_store(Calculator *a, const Store *s) {
    if (!a || !s) return;
    a->prog = s->programmer;
    a->prog.history = &a->history;
    a->prog_ui.bits_view = s->bits_view;
    a->grouping = s->grouping;
    a->prog_ui.shift_arithmetic = s->prog_shift_arith;
    a->prog_ui.rotate_carry = s->prog_rotate_carry;
    if (a->prog.pending != PROG_OP_NONE) {
        a->prog_ui.expr_kind = PROG_EXPR_PENDING;
        a->prog_ui.expr_op = a->prog.pending;
        a->prog_ui.expr_left = a->prog.acc;
        a->prog_ui.expr_has_right = false;
    } else {
        a->prog_ui.expr_kind = PROG_EXPR_NONE;
        a->prog_ui.expr_has_right = false;
    }
    programmer_present(a);
}

static void record_body(Calculator *a, RowItem item) {
    if (a->body_count < (int)(sizeof a->body / sizeof *a->body))
        a->body[a->body_count++] = item;
}

static void draw_text_line(Calculator *a, im_surface *surface, im_allocator alloc, PadRect box, const char *text,
                           int weight, int size, uint32_t color, bool align_right, bool tnum, bool track,
                           int min_size, bool record, const char *name, int radius, int control, bool clip_h) {
    if (!text || !*text) return;
    im_text_style style = calculator_style(a, weight, align_right);
    style.color = color;
    static const im_opentype_feature tabular = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    if (tnum) {
        style.features = &tabular;
        style.feature_count = 1;
    }
    const char *clip_ind = clipboard_pending_indicator(a);
    bool is_pending = text && text == clip_ind;
    if (track && !a->prog.error) style.letter_spacing = -surface->scale;
    int inset = align_right ? ppx(a, min_size < size && control == RESULT ? 7 : 9) : 0;
    int space = box.w - 2 * inset;
    if (space < 1) space = 1;
    size_t bytes = txt_len(text);
    im_text_layout layout = {0};
    style.font_size = ppx(a, size) * IM_ONE;
    if (!im_text_layout_build(&layout, alloc, text, bytes, &style)) {
        a->failed = true;
        return;
    }
    if ((layout.width > space * IM_ONE || (is_pending && layout.height > box.h * IM_ONE)) && min_size < size) {
        im_text_layout_destroy(&layout);
        im_text_layout best = {0};
        int best_size = min_size;
        int lo = min_size, hi = size - 1;
        while (lo <= hi) {
            int mid = lo + (hi - lo) / 2;
            im_text_layout cand = {0};
            style.font_size = ppx(a, mid) * IM_ONE;
            if (!im_text_layout_build(&cand, alloc, text, bytes, &style)) {
                im_text_layout_destroy(&best);
                a->failed = true;
                return;
            }
            if (cand.width <= space * IM_ONE && (!is_pending || cand.height <= box.h * IM_ONE)) {
                im_text_layout_destroy(&best);
                best = cand;
                best_size = mid;
                lo = mid + 1;
            } else {
                im_text_layout_destroy(&cand);
                hi = mid - 1;
            }
        }
        if (best.line_count || best.glyph_count || best.width) {
            layout = best;
            style.font_size = ppx(a, best_size) * IM_ONE;
        } else {
            style.font_size = ppx(a, min_size) * IM_ONE;
            if (!im_text_layout_build(&layout, alloc, text, bytes, &style)) {
                a->failed = true;
                return;
            }
        }
    }
    im_surface vp = *surface;
    int bx = box.x + inset;
    int left = bx * IM_ONE;
    bool clipped = clip_h && bx >= 0 && bx + space <= vp.width;
    if (clipped && vp.layers) {
        if (!im_layer_push_clip_irect(vp.layers, bx, box.y, bx + space, box.y + box.h)) {
            im_text_layout_destroy(&layout);
            a->failed = true;
            return;
        }
    }
    int spare = space * IM_ONE - layout.width;
    int x = left + (align_right ? spare : 0);
    if (align_right && control == RESULT) {
        im_fixed extent = spare < 0 ? -spare : 0;
        a->overflow = extent > a->expression_overflow ? extent : a->expression_overflow;
        if (a->show_leading || a->scroll > a->overflow) a->scroll = a->overflow;
        a->show_leading = false;
        if (extent) {
            im_fixed off = a->scroll > extent ? extent : a->scroll;
            x += off;
            int track_w = space * IM_ONE;
            int thumb = (int)((int64_t)track_w * track_w / layout.width);
            int start = (int)((int64_t)(extent - off) * (track_w - thumb) / extent);
            int ry = (box.y + box.h) * IM_ONE;
            im_rect rail = {bx * IM_ONE, ry - ppx(a, 2) * IM_ONE, bx * IM_ONE + track_w, ry};
            im_fill_argb(surface, rail, pcorners(0), a->frame_colors.rule);
            rail.left += start;
            rail.right = rail.left + thumb;
            im_fill_argb(surface, rail, pcorners(0), a->frame_colors.accent);
        }
    } else if (align_right && spare < 0 && clip_h && !is_pending) {
        a->expression_overflow = -spare;
        im_fixed off = a->scroll > a->expression_overflow ? a->expression_overflow : a->scroll;
        x += off;
    }
    if (track && spare >= 0) x -= style.letter_spacing;
    int y = box.y * IM_ONE + (box.h * IM_ONE - layout.height) / 2;
    if (layout.line_count) {
        int baseline = layout.lines[0].baseline;
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (layout.height - baseline + IM_ONE / 2) / IM_ONE;
        y = (box.y + (box.h + ascent - descent) / 2) * IM_ONE - baseline;
    }
    if (record) {
        record_body(a, (RowItem){
            .name = name ? name : text, .text = text, .control = control,
            .x = box.x * IM_ONE, .y = box.y * IM_ONE, .width = box.w * IM_ONE, .height = box.h * IM_ONE,
            .size = style.font_size / IM_ONE, .weight = weight, .radius = radius, .ink = color
        });
    }
    if (align_right && text == a->notice && a->notice_kind != INFO) {
        int side = ppx(a, 16);
        PadRect icon = {x / IM_ONE - ppx(a, 5) - side, box.y + (box.h - side) / 2, side, side};
        im_surface pixels = vp;
        pixels.scale = IM_ONE;
        im_icon_id id = a->notice_kind == COPIED ? IM_ICON_CHECKMARK : IM_ICON_WARNING;
        if (icon.x >= bx && !im_icon_draw_grid(&pixels, alloc, id, IM_ICON_REGULAR, IM_ICON_GRID_16,
                                               prect(icon), color, color, false))
            a->failed = true;
    }
    if (!im_text_layout_draw(&vp, alloc, &layout, &style, x, y)) a->failed = true;
    if (clipped && vp.layers) im_layer_pop_clip(vp.layers);
    im_text_layout_destroy(&layout);
}

static void draw_centered_text(Calculator *a, im_surface *surface, im_allocator alloc, im_rect rect_px,
                               const char *text, int weight, int size, uint32_t color, bool word_line) {
    if (!text || !*text) return;
    im_text_style style = calculator_style(a, weight, false);
    style.color = color;
    style.font_size = ppx(a, size) * IM_ONE;
    im_text_layout layout;
    if (!im_text_layout_build(&layout, alloc, text, txt_len(text), &style)) {
        a->failed = true;
        return;
    }
    im_fixed x = rect_px.left + (rect_px.right - rect_px.left - layout.width) / 2;
    im_fixed y = rect_px.top + (rect_px.bottom - rect_px.top - layout.height) / 2;
    if (layout.line_count) {
        int baseline = layout.lines[0].baseline;
        int ascent = (baseline + IM_ONE / 2) / IM_ONE;
        int descent = (layout.height - baseline + IM_ONE / 2) / IM_ONE;
        int tall = word_line ? ppx(a, 20) : ascent + descent;
        int above = tall - ascent - descent;
        above = (above - (above < 0 && above % 2)) / 2;
        im_fixed line = (rect_px.top + (rect_px.bottom - rect_px.top - tall * IM_ONE) / 2 +
                         (above + ascent) * IM_ONE + IM_ONE / 2) / IM_ONE;
        y = line * IM_ONE - baseline;
    }
    if (!im_text_layout_draw(surface, alloc, &layout, &style, x, y)) a->failed = true;
    im_text_layout_destroy(&layout);
}

static void paint_base_rows(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc, int dpi,
                            bool contrast) {
    static const char *const labels[4] = {"HEX", "DEC", "OCT", "BIN"};
    static const int bases[4] = {16, 10, 8, 2};
    static char val_bufs[4][128];
    int row_h, strip_h, extra_prog;
    prog_layout_metrics(a, &row_h, &strip_h, &extra_prog);
    a->prog_ui.row_h = row_h;
    a->prog_ui.strip_h = strip_h;
    a->prog_ui.extra_prog = extra_prog;
    int main_w_px = calculator_main_width_px(a);
    int x9 = ppx(a, 9);
    int w_px = main_w_px - 2 * x9;
    uint32_t ts = a->row.text_scale ? a->row.text_scale : 100;
    int font_sz = (int)((im_scale_text_size(13 * IM_ONE, ts) + IM_ONE / 2) / IM_ONE);

    for (int i = 0; i < 4; i++) {
        int ctl = PROG_BASE_HEX + i;
        bool active = a->prog.base == bases[i];
        int ry = ppx(a, 156 + a->row.extra + i * row_h);
        int rb = ppx(a, 156 + a->row.extra + (i + 1) * row_h);
        PadRect row_r = {x9, ry, w_px, rb - ry};
        im_rect rect = prect(row_r);
        im_radii rad = pcorners(ppx(a, 4));
        if (a->down == ctl) {
            im_fill_argb(surface, rect, rad,
                         contrast ? c->hot : im_brush_over(&surface->palette, IM_BRUSH_SubtleFillColorTertiary, 0, 0, IM_ONE));
        } else if (a->hover == ctl && !contrast) {
            im_fill_argb(surface, rect, rad, im_brush_over(&surface->palette, IM_BRUSH_SubtleFillColorSecondary, 0, 0, IM_ONE));
        }
        if (active) {
            im_fixed bar_w = ppx(a, 3) * IM_ONE;
            im_fixed bar_h = ppx(a, 16) * IM_ONE;
            im_fixed bar_y = rect.top + (rect.bottom - rect.top - bar_h) / 2;
            im_fill_argb(surface, (im_rect){rect.left, bar_y, rect.left + bar_w, bar_y + bar_h},
                         pcorners(ppx(a, 2)), c->accent);
        }
        if (a->focus == ctl && !(a->prog_ui.menu && a->prog_ui.menu->menu.depth)) {
            im_stroke_argb(surface, rect, rad, ppx(a, 2) * IM_ONE, c->focus);
        }
        record_body(a, (RowItem){
            .name = active ? "on" : "button", .control = ctl,
            .x = row_r.x * IM_ONE, .y = row_r.y * IM_ONE, .width = row_r.w * IM_ONE, .height = row_r.h * IM_ONE,
            .radius = 4, .ink = c->ink
        });
        int lbl_x = ppx(a, 21), lbl_w = ppx(a, 44);
        int lbl_h = ppx(a, 20 * (int)ts / 100);
        if (lbl_h < ppx(a, 20)) lbl_h = ppx(a, 20);
        int lbl_y = ry + (row_r.h - lbl_h) / 2;
        draw_text_line(a, surface, alloc, (PadRect){lbl_x, lbl_y, lbl_w, lbl_h}, labels[i], 400, font_sz,
                       contrast ? c->ink : c->dim, false, false, false, font_sz, true, labels[i], 0, NO_CONTROL, false);

        programmer_format_value(a, &a->prog, bases[i], a->grouping, val_bufs[i], sizeof val_bufs[i]);
        int val_x = ppx(a, 65);
        int val_w = main_w_px - ppx(a, 17) - val_x;
        if (val_w < 8) val_w = 8;
        int val_h = ppx(a, 17 * (int)ts / 100);
        if (val_h < ppx(a, 17)) val_h = ppx(a, 17);
        int val_y = ry + (row_r.h - val_h) / 2;
        int val_weight = active ? 600 : 400;

        /* BIN reflow: wrap 64-bit binary across 2 lines at the 32-bit nibble boundary when 1 line exceeds val_w. */
        bool wrapped = false;
        if (bases[i] == 2) {
            im_text_style probe_style = calculator_style(a, val_weight, false);
            static const im_opentype_feature tnum = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
            probe_style.features = &tnum;
            probe_style.feature_count = 1;
            probe_style.font_size = ppx(a, font_sz) * IM_ONE;
            im_text_layout probe;
            if (im_text_layout_build(&probe, alloc, val_bufs[i], txt_len(val_bufs[i]), &probe_style)) {
                bool too_wide = probe.width > val_w * IM_ONE;
                im_text_layout_destroy(&probe);
                const char *full = val_bufs[i];
                size_t flen = txt_len(full);
                char l1[64] = {0}, l2[64] = {0};
                if (too_wide && flen > 39) {
                    size_t split = flen - 39; /* right 32 bits = 8*4 + 7 spaces = 39 chars */
                    while (split > 0 && full[split - 1] != ' ') split--;
                    if (split > 1) {
                        size_t n1 = split - 1;
                        if (n1 >= sizeof l1) n1 = sizeof l1 - 1;
                        memcpy(l1, full, n1);
                        l1[n1] = 0;
                        txt_set(l2, sizeof l2, full + split);
                    }
                }
                if (too_wide && !l1[0] && !a->grouping && flen > 32) {
                    size_t split = flen - 32;
                    if (split >= sizeof l1) split = sizeof l1 - 1;
                    memcpy(l1, full, split);
                    l1[split] = 0;
                    txt_set(l2, sizeof l2, full + split);
                }
                if (l1[0] && l2[0]) {
                    int chosen = font_sz;
                    im_text_layout tl1 = {0}, tl2 = {0};
                    for (int sz = font_sz; sz >= 8; sz--) {
                        probe_style.font_size = ppx(a, sz) * IM_ONE;
                        if (!im_text_layout_build(&tl1, alloc, l1, txt_len(l1), &probe_style)) break;
                        if (!im_text_layout_build(&tl2, alloc, l2, txt_len(l2), &probe_style)) {
                            im_text_layout_destroy(&tl1);
                            break;
                        }
                        bool fits_w = tl1.width <= val_w * IM_ONE && tl2.width <= val_w * IM_ONE;
                        bool fits_h = tl1.height + tl2.height <= row_r.h * IM_ONE;
                        chosen = sz;
                        if ((fits_w && fits_h) || sz == 8) break;
                        im_text_layout_destroy(&tl1);
                        im_text_layout_destroy(&tl2);
                    }
                    if (tl1.line_count && tl2.line_count) {
                        im_fixed total_h = tl1.height + tl2.height;
                        im_fixed top_y = ry * IM_ONE + (row_r.h * IM_ONE - total_h) / 2;
                        probe_style.color = c->ink;
                        probe_style.font_size = ppx(a, chosen) * IM_ONE;
                        if (!im_text_layout_draw(surface, alloc, &tl1, &probe_style, val_x * IM_ONE, top_y))
                            a->failed = true;
                        if (!im_text_layout_draw(surface, alloc, &tl2, &probe_style, val_x * IM_ONE, top_y + tl1.height))
                            a->failed = true;
                        record_body(a, (RowItem){
                            .name = val_bufs[i], .text = val_bufs[i], .control = NO_CONTROL,
                            .x = val_x * IM_ONE, .y = val_y * IM_ONE, .width = val_w * IM_ONE, .height = val_h * IM_ONE,
                            .size = chosen, .weight = val_weight, .ink = c->ink
                        });
                        wrapped = true;
                    }
                    im_text_layout_destroy(&tl1);
                    im_text_layout_destroy(&tl2);
                }
            }
        }
        if (!wrapped) {
            draw_text_line(a, surface, alloc, (PadRect){val_x, val_y, val_w, val_h}, val_bufs[i], val_weight,
                           font_sz, c->ink, false, true, false, 10, true, val_bufs[i], 0, NO_CONTROL, true);
        }
    }
    (void)dpi;
}

static void paint_strip(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc, int dpi,
                        bool contrast) {
    static const im_opentype_feature tabular = {IM_OT_TAG('t', 'n', 'u', 'm'), 1};
    ProgStripLayout sl;
    prog_strip_layout(a, &sl);
    int font_sz = sl.font_sz;
    bool menu_open = a->prog_ui.menu && a->prog_ui.menu->menu.depth;
    int controls[4] = {PROG_VIEW_KEYS, PROG_VIEW_BITS, PROG_SIGNED, PROG_WORD_SIZE};
    const char *names[4] = {"Keypad", "Bits", "Signed or unsigned", "Word size"};
    for (int i = 0; i < 4; i++) {
        if (i == 2) {
            const char *ctext = a->prog.carry ? "Carry 1" : "Carry 0";
            int cweight = a->prog.carry ? 600 : 400;
            uint32_t cink = contrast ? c->ink : (a->prog.carry ? c->accent : c->dim);
            im_rect cdip = sl.carry_rect;
            im_rect crect = {ppx_f(cdip.left, dpi), ppx_f(cdip.top, dpi),
                             ppx_f(cdip.right, dpi), ppx_f(cdip.bottom, dpi)};
            record_body(a, (RowItem){
                .name = ctext, .text = ctext, .control = NO_CONTROL,
                .x = cdip.left, .y = cdip.top, .width = cdip.right - cdip.left, .height = cdip.bottom - cdip.top,
                .size = font_sz, .weight = cweight, .radius = 0, .ink = cink
            });
            im_text_style cstyle = calculator_style(a, cweight, false);
            cstyle.features = &tabular;
            cstyle.feature_count = 1;
            cstyle.color = cink;
            cstyle.font_size = ppx(a, font_sz) * IM_ONE;
            im_text_layout clayout;
            if (im_text_layout_build(&clayout, alloc, ctext, txt_len(ctext), &cstyle)) {
                im_fixed tx = crect.left + (crect.right - crect.left - clayout.width) / 2;
                im_fixed ty = crect.top + (crect.bottom - crect.top - clayout.height) / 2;
                if (!im_text_layout_draw(surface, alloc, &clayout, &cstyle, tx, ty)) a->failed = true;
                im_text_layout_destroy(&clayout);
            }
        }
        int ctl = controls[i];
        im_rect dip = i == 0 ? sl.keys_rect : i == 1 ? sl.bits_rect : i == 2 ? sl.signed_rect : sl.word_rect;
        PadRect r = {ppx_f(dip.left, dpi) / IM_ONE, ppx_f(dip.top, dpi) / IM_ONE,
                     (ppx_f(dip.right, dpi) - ppx_f(dip.left, dpi)) / IM_ONE,
                     (ppx_f(dip.bottom, dpi) - ppx_f(dip.top, dpi)) / IM_ONE};
        im_rect rect = prect(r);
        im_button_state st = a->down == ctl ? IM_PRESSED : a->hover == ctl ? IM_HOVER : IM_REST;
        if (st != IM_REST || contrast) im_draw_button(surface, rect, IM_BUTTON_SUBTLE, st);
        if (a->focus == ctl && !menu_open) {
            int off = ppx(a, 3);
            PadRect rr = {r.x - off, r.y - off, r.w + 2 * off, r.h + 2 * off};
            im_stroke_argb(surface, prect(rr), pcorners(ppx(a, 7)), ppx(a, 2) * IM_ONE, c->focus);
        }
        bool on = (ctl == PROG_VIEW_KEYS && !a->prog_ui.bits_view) || (ctl == PROG_VIEW_BITS && a->prog_ui.bits_view);
        uint32_t ink = on ? c->accent : c->ink;
        const char *txt = ctl == PROG_SIGNED ? (a->prog.is_signed ? "Signed" : "Unsigned")
                        : ctl == PROG_WORD_SIZE ? word_name(a->prog.bits) : NULL;
        record_body(a, (RowItem){
            .name = names[i], .text = txt, .control = ctl,
            .x = dip.left, .y = dip.top, .width = dip.right - dip.left, .height = dip.bottom - dip.top,
            .size = txt ? font_sz : 0, .weight = txt ? 400 : 0, .radius = 4, .ink = ink
        });
        if (ctl == PROG_VIEW_KEYS || ctl == PROG_VIEW_BITS) {
            int side = ppx(a, 18);
            PadRect ir = {r.x + (r.w - side) / 2, r.y + (r.h - side) / 2, side, side};
            im_icon_id icon = ctl == PROG_VIEW_KEYS ? IM_ICON_GRID_VIEW : IM_ICON_VIEW_ALL;
            im_surface pixels = *surface;
            pixels.scale = IM_ONE;
            if (!im_icon_draw_grid(&pixels, alloc, icon, IM_ICON_REGULAR, IM_ICON_GRID_20, prect(ir), ink, c->accent, false))
                a->failed = true;
            record_body(a, (RowItem){
                .name = "symbol", .control = NO_CONTROL, .icon = icon,
                .x = dip.left + (dip.right - dip.left - 18 * IM_ONE) / 2,
                .y = dip.top + (dip.bottom - dip.top - 18 * IM_ONE) / 2,
                .width = 18 * IM_ONE, .height = 18 * IM_ONE, .ink = ink
            });
        } else if (ctl == PROG_SIGNED) {
            im_text_style style = calculator_style(a, 400, false);
            style.color = ink;
            style.font_size = ppx(a, font_sz) * IM_ONE;
            im_text_layout layout;
            if (im_text_layout_build(&layout, alloc, txt, txt_len(txt), &style)) {
                im_fixed tx = rect.left + (rect.right - rect.left - layout.width) / 2;
                im_fixed ty = rect.top + (rect.bottom - rect.top - layout.height) / 2;
                if (!im_text_layout_draw(surface, alloc, &layout, &style, tx, ty)) a->failed = true;
                im_text_layout_destroy(&layout);
            }
        } else {
            int side = ppx(a, 18);
            im_rect tr = {rect.left + ppx(a, 10) * IM_ONE, rect.top,
                          rect.right - ppx(a, 10 + 18 + 8) * IM_ONE, rect.bottom};
            im_text_style style = calculator_style(a, 400, false);
            style.color = ink;
            style.font_size = ppx(a, font_sz) * IM_ONE;
            im_text_layout layout;
            if (im_text_layout_build(&layout, alloc, txt, txt_len(txt), &style)) {
                im_fixed ty = tr.top + (tr.bottom - tr.top - layout.height) / 2;
                if (!im_text_layout_draw(surface, alloc, &layout, &style, tr.left, ty)) a->failed = true;
                im_text_layout_destroy(&layout);
            }
            PadRect ir = {r.x + r.w - ppx(a, 10) - side, r.y + (r.h - side) / 2, side, side};
            im_surface pixels = *surface;
            pixels.scale = IM_ONE;
            if (!im_icon_draw_grid(&pixels, alloc, IM_ICON_CHEVRON_DOWN_SMALL, IM_ICON_REGULAR, IM_ICON_GRID_20,
                                   prect(ir), ink, c->accent, false))
                a->failed = true;
            record_body(a, (RowItem){
                .name = "symbol", .control = NO_CONTROL, .icon = IM_ICON_CHEVRON_DOWN_SMALL,
                .x = dip.right - 28 * IM_ONE,
                .y = dip.top + (dip.bottom - dip.top - 18 * IM_ONE) / 2,
                .width = 18 * IM_ONE, .height = 18 * IM_ONE, .ink = ink
            });
        }
    }
}

static void paint_keypad(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc, int dpi,
                         bool contrast) {
    int row_h, strip_h, extra_prog;
    prog_layout_metrics(a, &row_h, &strip_h, &extra_prog);
    int extra_px = (int)(((int64_t)(a->row.extra + extra_prog) * dpi) / 96);
    int main_w_px = calculator_main_width_px(a);
    bool menu_open = a->prog_ui.menu && a->prog_ui.menu->menu.depth;

    for (int i = 0; i < 36; i++) {
        const PadKey *k = pad_key(PAD_PROG, i);
        PadBox pb;
        PadRect r;
        if (!k || !pad_box(PAD_PROG, i, main_w_px, a->height - extra_px, dpi, &pb) || !programmer_bounds(a, i, &r))
            continue;
        bool enabled = programmer_enabled(a, i);
        bool pressed = enabled && i == a->down;
        bool shrink = pressed && !contrast;
        ProgKey act = (ProgKey)k->action;
        bool is_eq = act == PROG_KEY_EQUALS && enabled;
        bool is_num = prog_is_digit_or_neg(act);
        bool is_arith = prog_is_arith_op(act);
        bool is_word = prog_is_word_op(act);
        bool is_bs = act == PROG_KEY_BACKSPACE;
        int size = is_num ? 21 : is_eq ? 25 : is_arith ? 23 : is_word ? 14 : 16;
        int weight = is_num || is_eq || is_word ? 600 : 400;
        uint32_t fill = a->hover == i && enabled ? c->grid_hot : is_num ? c->num : c->sub;
        bool sel = contrast ? enabled && (a->hover == i || pressed) : is_eq;
        uint32_t ink = !enabled ? c->disabled : sel ? c->action_text : (is_arith || is_word) && !contrast ? c->accent : c->button_text;

        im_fixed bx = (im_fixed)(pb.x * IM_ONE / PAD_UNIT);
        im_fixed by = (im_fixed)(pb.y * IM_ONE / PAD_UNIT) + extra_px * IM_ONE;
        im_fixed bw = (im_fixed)(pb.w * IM_ONE / PAD_UNIT);
        im_fixed bh = (im_fixed)(pb.h * IM_ONE / PAD_UNIT);
        const char *label = prog_key_label(a, k);
        record_body(a, (RowItem){
            .name = prog_key_name(a, i, k), .text = is_bs ? NULL : label,
            .control = i, .radius = 6, .size = size, .weight = weight,
            .x = bx, .y = by, .width = bw, .height = bh, .ink = ink,
            .fill = is_eq ? c->action[0].argb : fill,
            .gradient_end = is_eq ? c->action[1].argb : 0
        });
        im_rect rect = prect(r);
        im_radii rad = pcorners(ppx(a, 6));
        im_transform tr;
        if (shrink) {
            im_fixed f = 97 * IM_ONE / 100;
            tr = im_transform_scale_at(f, f, rect.left + (rect.right - rect.left) / 2,
                                       rect.top + (rect.bottom - rect.top) / 2);
            surface->transform = &tr;
        }
        if (contrast) {
            im_draw_button(surface, rect, IM_BUTTON,
                           !enabled ? IM_DISABLED : pressed ? IM_PRESSED : a->hover == i ? IM_HOVER : IM_REST);
        } else {
            PadRect sh = r;
            sh.y += ppx(a, 1);
            im_stroke_edges_argb(surface, prect(sh), rad, 0, 0, 0, IM_ONE, c->shadow);
            if (is_eq) {
                im_linear_gradient gr = {.end_y = IM_ONE, .stops = c->action, .stop_count = 2};
                im_gradient_fill_rect_linear(surface, rect, rad, &gr);
            } else {
                im_fill_argb(surface, rect, rad, fill);
            }
            if (a->light) {
                im_fixed edge = surface->scale;
                im_rect outer = {rect.left - edge, rect.top - edge, rect.right + edge, rect.bottom + edge};
                im_stroke_argb(surface, outer, pcorners(ppx(a, 7)), edge, c->outline);
            } else {
                im_stroke_edges_argb(surface, rect, rad, 0, IM_ONE, 0, 0, c->rule);
            }
        }
        if (prog_key_is_pending(a, &a->prog, act)) {
            im_stroke_argb(surface, rect, rad, surface->scale * 3 / 2, c->accent);
        }
        if (is_bs) {
            im_fixed side = (im_fixed)((int64_t)20 * IM_ONE * dpi / 96);
            im_fixed gx = bx + (bw - side) / 2, gy = by + (bh - side) / 2;
            record_body(a, (RowItem){
                .name = "symbol", .control = NO_CONTROL, .icon = IM_ICON_CALCULATOR_BACKSPACE,
                .x = gx, .y = gy, .width = side, .height = side, .ink = ink
            });
            im_surface pixels = *surface;
            pixels.scale = IM_ONE;
            im_rect gr = {gx, gy, gx + side, gy + side};
            if (!im_icon_draw_grid(&pixels, alloc, IM_ICON_CALCULATOR_BACKSPACE, IM_ICON_REGULAR, IM_ICON_GRID_20,
                                   gr, ink, c->accent, false))
                a->key_failed = true;
        } else {
            draw_centered_text(a, surface, alloc, (im_rect){bx, by, bx + bw, by + bh},
                               label, weight, size, ink, !is_num && !is_eq && !is_word);
        }
        if (shrink) {
            im_fill_argb(surface, rect, rad, c->pressed);
            surface->transform = NULL;
        }
        if (i == a->focus && !menu_open) {
            im_fixed off = ppx(a, 3) * IM_ONE;
            im_rect fr = {rect.left - off, rect.top - off, rect.right + off, rect.bottom + off};
            im_stroke_argb(surface, fr, pcorners(ppx(a, 9)), ppx(a, 2) * IM_ONE,
                           is_bs && !contrast ? c->ink : c->focus);
        }
    }
}

static void paint_bits(Calculator *a, im_surface *surface, const Colors *c, im_allocator alloc, int dpi,
                       bool contrast) {
    static const char *const bit_names[64] = {
        "Bit 0", "Bit 1", "Bit 2", "Bit 3", "Bit 4", "Bit 5", "Bit 6", "Bit 7",
        "Bit 8", "Bit 9", "Bit 10", "Bit 11", "Bit 12", "Bit 13", "Bit 14", "Bit 15",
        "Bit 16", "Bit 17", "Bit 18", "Bit 19", "Bit 20", "Bit 21", "Bit 22", "Bit 23",
        "Bit 24", "Bit 25", "Bit 26", "Bit 27", "Bit 28", "Bit 29", "Bit 30", "Bit 31",
        "Bit 32", "Bit 33", "Bit 34", "Bit 35", "Bit 36", "Bit 37", "Bit 38", "Bit 39",
        "Bit 40", "Bit 41", "Bit 42", "Bit 43", "Bit 44", "Bit 45", "Bit 46", "Bit 47",
        "Bit 48", "Bit 49", "Bit 50", "Bit 51", "Bit 52", "Bit 53", "Bit 54", "Bit 55",
        "Bit 56", "Bit 57", "Bit 58", "Bit 59", "Bit 60", "Bit 61", "Bit 62", "Bit 63"
    };
    static const char *const idx_labels[16] = {
        "0", "4", "8", "12", "16", "20", "24", "28", "32", "36", "40", "44", "48", "52", "56", "60"
    };
    int row_h, strip_h, extra_prog;
    prog_layout_metrics(a, &row_h, &strip_h, &extra_prog);
    int top = 308 + a->row.extra + extra_prog;
    bool menu_open = a->prog_ui.menu && a->prog_ui.menu->menu.depth;
    im_radii rad = pcorners(ppx(a, 4));

    for (int q = 15; q >= 0; q--) {
        im_rect last_dip = {0};
        for (int b = 3; b >= 0; b--) {
            int bit = q * 4 + b;
            int ctl = PROG_BIT_BASE + bit;
            im_rect dip;
            if (!bit_rect_dip(a, bit, &dip)) continue;
            last_dip = dip;
            bool enabled = bit < a->prog.bits;
            bool one = enabled && (((a->prog.value >> bit) & 1u) != 0);
            uint32_t base_fill = one ? c->num : c->sub;
            uint32_t base_ink = one ? c->accent : c->button_text;
            uint32_t draw_fill = (!enabled && !contrast) ? scale_alpha(base_fill, 3, 10)
                               : (enabled && a->hover == ctl && !contrast) ? c->hot
                               : base_fill;
            uint32_t draw_ink = !enabled ? (contrast ? c->disabled : scale_alpha(base_ink, 3, 10)) : base_ink;
            im_rect px_r = {ppx_f(dip.left, dpi), ppx_f(dip.top, dpi), ppx_f(dip.right, dpi), ppx_f(dip.bottom, dpi)};
            if (contrast) {
                im_draw_button(surface, px_r, IM_BUTTON,
                               !enabled ? IM_DISABLED : a->down == ctl ? IM_PRESSED : a->hover == ctl ? IM_HOVER : IM_REST);
            } else {
                im_fill_argb(surface, px_r, rad, draw_fill);
            }
            if (a->focus == ctl && !menu_open) {
                im_fixed off = ppx(a, 2) * IM_ONE;
                im_rect fr = {px_r.left - off, px_r.top - off, px_r.right + off, px_r.bottom + off};
                im_stroke_argb(surface, fr, pcorners(ppx(a, 6)), ppx(a, 2) * IM_ONE, c->focus);
            }
            const char *txt = one ? "1" : "0";
            record_body(a, (RowItem){
                .name = bit_names[bit], .text = txt, .control = ctl,
                .x = dip.left, .y = dip.top, .width = dip.right - dip.left, .height = dip.bottom - dip.top,
                .size = 16, .weight = 600, .radius = 4, .ink = base_ink, .fill = base_fill
            });
            draw_centered_text(a, surface, alloc, px_r, txt, 600, 16, draw_ink, false);
        }
        int row = (15 - q) / 4;
        int iy = top + row * 62 + 36;
        im_text_style style = calculator_style(a, 400, false);
        style.font_size = ppx(a, 11) * IM_ONE;
        style.color = contrast ? c->ink : c->dim;
        im_text_layout layout;
        const char *lbl = idx_labels[q];
        if (im_text_layout_build(&layout, alloc, lbl, txt_len(lbl), &style)) {
            im_fixed rx = ppx_f(last_dip.right - 2 * IM_ONE, dpi);
            im_fixed lx = rx - layout.width;
            im_fixed ly = ppx(a, iy) * IM_ONE + (ppx(a, 14) * IM_ONE - layout.height) / 2 - ppx(a, 1) * IM_ONE;
            if (!im_text_layout_draw(surface, alloc, &layout, &style, lx, ly)) a->failed = true;
            record_body(a, (RowItem){
                .name = lbl, .text = lbl, .control = NO_CONTROL,
                .x = last_dip.right - 2 * IM_ONE - layout.width * 96 / dpi,
                .y = iy * IM_ONE, .width = layout.width * 96 / dpi, .height = 14 * IM_ONE,
                .size = 11, .weight = 400, .ink = style.color
            });
            im_text_layout_destroy(&layout);
        }
    }
}

void programmer_paint(im_window *window, im_surface *surface, const Colors *c, im_allocator alloc, int dpi) {
    (void)window;
    Calculator *a = window->user;
    bool contrast = surface->palette.theme == IM_CONTRAST;
    int main_w_px = calculator_main_width_px(a);
    int x9 = ppx(a, 9);
    int w_px = main_w_px - 2 * x9;
    int extra = ppx(a, a->row.extra);
    int top = ppx(a, standard_top(a));
    PadRect result = {x9, extra + ppx(a, 96), w_px, ppx(a, 154) - ppx(a, 96)};

    a->body_count = 0;
    const char *clip_ind = clipboard_pending_indicator(a);
    bool is_pending = !a->notice && clip_ind != NULL;
    if (!is_pending) a->expression_overflow = 0;
    if (a->notice && a->notice_kind == COPY_FAILED &&
        txt_eq(a->notice, "Clipboard cleared; copy failed. Try again."))
        a->clip_loss_unpainted = false;
    uint32_t msg_ink = (a->notice && a->notice_kind == COPY_FAILED && !contrast)
                           ? im_brush_over(&surface->palette, IM_BRUSH_SystemFillColorCritical, 0, 0, IM_ONE)
                           : c->dim;
    const char *expr_text = a->notice ? a->notice : is_pending ? clip_ind : a->prog_ui.expr;
    draw_text_line(a, surface, alloc, (PadRect){x9, top, w_px, result.y - top}, expr_text, 400, 15, msg_ink,
                   true, true, false, is_pending ? 11 : 15, true, expr_text, 0, NO_CONTROL, true);

    im_rect rr = prect(result);
    if (!contrast && a->hover == RESULT && !a->prog.error) {
        im_fill_argb(surface, rr, pcorners(ppx(a, 4)),
                     im_brush_over(&surface->palette, IM_BRUSH_SubtleFillColorSecondary, 0, 0, IM_ONE));
    }
    uint32_t res_ink = a->prog.error && !contrast
                           ? im_brush_over(&surface->palette, IM_BRUSH_SystemFillColorCritical, 0, 0, IM_ONE)
                           : c->ink;
    draw_text_line(a, surface, alloc, result, a->shown, 600, a->prog.error ? 26 : 43, res_ink,
                   true, true, true, 15, true, a->shown, 4, RESULT, true);
    if (a->focus == RESULT && !(a->prog_ui.menu && a->prog_ui.menu->menu.depth) &&
        !(a->result_menu && a->result_menu->menu.depth)) {
        im_fixed off = ppx(a, 3) * IM_ONE;
        im_rect fr = {rr.left - off, rr.top - off, rr.right + off, rr.bottom + off};
        im_stroke_argb(surface, fr, pcorners(ppx(a, 7)), ppx(a, 2) * IM_ONE, contrast ? c->focus : c->ink);
    }

    paint_base_rows(a, surface, c, alloc, dpi, contrast);
    paint_strip(a, surface, c, alloc, dpi, contrast);
    if (a->prog_ui.bits_view) paint_bits(a, surface, c, alloc, dpi, contrast);
    else paint_keypad(a, surface, c, alloc, dpi, contrast);
    a->readouts = a->body_count;
}
