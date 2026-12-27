#include "store.h"
#include "text.h"
#include <impossible/base.h>

/* ICAL, u32 version, u32 total length, u32 CRC-32 over the body, then v1 fields in
 * transfer order. Append-only extensions are (u32 nonzero tag, u32 length, bytes).
 * All integers are little endian. No pointer, padding or host enum representation is stored. */
enum {
    HEADER = 16,
    VERSION = 1,
    EXT_PLACES = 0x504C4331u,
    EXT_SCI_PREV = 0x53435031u,
    EXT_LIVE_PREVIEW = 0x53434C50u,
    EXT_PROG_SHIFT = 0x50534831u
};
typedef struct {
    const uint8_t *input;
    uint8_t *output;
    size_t size, pos;
    StoreResult error;
} Stream;

Store *store_new(void) {
    Store *s = calc_alloc(sizeof *s);
    if (!s) return NULL;
    history_init(&s->history);
    if (!std_init(&s->standard, &s->history) || !sci_init(&s->scientific, &s->history, s->standard.memory) ||
        converter_init(&s->converter)) {
        store_free(s);
        return NULL;
    }
    prog_init(&s->programmer, &s->history);
    s->dates[0] = s->dates[1] = (CalcDate){1601, 1, 1};
    s->grouping = true;
    s->live_preview = true;
    return s;
}

void store_free(Store *s) {
    if (!s) return;
    converter_free(&s->converter);
    sci_free(&s->scientific);
    std_free(&s->standard);
    history_clear(&s->history);
    calc_free(s->extensions);
    calc_free(s);
}

static uint32_t checksum(const uint8_t *p, size_t n) {
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

static void require(Stream *r, bool ok) {
    if (!ok && !r->error) r->error = STORE_DAMAGED;
}

static void calculation(Stream *r, int error) {
    if (error && !r->error) r->error = error == CALC_MEMORY ? STORE_MEMORY : STORE_DAMAGED;
}

static bool room(Stream *r, size_t n) {
    if (!r->error && n > r->size - r->pos) r->error = r->input ? STORE_DAMAGED : STORE_LIMIT;
    return !r->error;
}

static uint32_t u32(Stream *r, uint32_t v) {
    if (!room(r, 4)) return 0;
    if (r->input) v = 0;
    for (unsigned i = 0; i < 4; i++) {
        if (r->input) v |= (uint32_t)r->input[r->pos + i] << (8 * i);
        if (r->output) r->output[r->pos + i] = (uint8_t)(v >> (8 * i));
    }
    r->pos += 4;
    return v;
}

static uint32_t bounded(Stream *r, uint64_t value, uint32_t max) {
    if (!r->input) require(r, value <= max);
    uint32_t v = u32(r, (uint32_t)value);
    require(r, v <= max);
    return r->error ? 0 : v;
}

/* Assign only on input, including when traversing a borrowed collection for output. */
#define FIELD(member, limit)                                                                                 \
    do {                                                                                                     \
        uint32_t field_value = bounded(r, (member), (limit));                                                \
        if (r->input) (member) = field_value;                                                                \
    } while (0)
#define FLAG(member) FIELD(member, 1)

static void word64(Stream *r, uint64_t *v) {
    uint32_t low = u32(r, (uint32_t)*v), high = u32(r, (uint32_t)(*v >> 32));
    if (r->input) *v = low | ((uint64_t)high << 32);
}

static size_t string(Stream *r, char *p, size_t cap) {
    size_t n = 0;
    if (!r->input)
        while (n < cap && p[n])
            n++;
    n = bounded(r, n, (uint32_t)cap - 1);
    if (!room(r, n)) return 0;
    if (r->input) {
        memcpy(p, r->input + r->pos, n);
        p[n] = 0;
    }
    require(r, txt_utf8_prefix(p, n) == n);
    if (r->output) memcpy(r->output + r->pos, p, n);
    r->pos += n;
    return n;
}
#define TEXT(member) string(r, member, sizeof(member))

static void magnitude(Stream *r, Big *m) {
    uint32_t n = bounded(r, m->n, NUM_MAX_BITS / 32);
    if (!room(r, 4 * n)) return;
    if (r->input) {
        big_free(m);
        *m = (Big){0};
        if (n) {
            m->limbs = calc_alloc(n * sizeof *m->limbs);
            if (!m->limbs) {
                r->error = STORE_MEMORY;
                return;
            }
            m->n = m->cap = n;
        }
    }
    require(r, !m->err && (!n || (m->limbs && n <= m->cap)));
    if (r->error) return;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t x = u32(r, m->limbs[i]);
        if (r->input) m->limbs[i] = x;
    }
    require(r, !n || m->limbs[n - 1]);
}

static void number(Stream *r, Num *v) {
    FLAG(v->n.neg);
    magnitude(r, &v->n.m);
    magnitude(r, &v->d);
    if (r->error) return;
    require(r, v->d.n && (v->n.m.n || !v->n.neg));
    if (!r->error && !big_is_one(&v->d)) {
        Big gcd = big_gcd(&v->n.m, &v->d);
        calculation(r, gcd.err);
        require(r, big_is_one(&gcd));
        big_free(&gcd);
    }
}

static bool decimal(const char *text, size_t limit) {
    bool point = false;
    size_t digits = 0;
    if (*text == '-') text++;
    for (; *text; text++) {
        if (*text >= '0' && *text <= '9')
            digits++;
        else if (!point && *text == '.' && digits)
            point = true;
        else
            return false;
    }
    return digits && digits <= limit;
}

static void standard(Stream *r, Standard *s) {
    number(r, &s->acc);
    number(r, &s->cur);
    number(r, &s->last_operand);
    FLAG(s->entering);
    FLAG(s->after_op);
    FIELD(s->pending, STD_OP_DIVIDE);
    FIELD(s->last_op, STD_OP_DIVIDE);
    FIELD(s->error, CALC_UNDEFINED);
    require(r, s->error <= CALC_OVERFLOW || s->error == CALC_UNDEFINED);
    TEXT(s->entry);
    TEXT(s->left_text);
    TEXT(s->operand_text);
    TEXT(s->expression);
    if (r->error) return;
    require(r, !s->entering || decimal(s->entry, STD_ENTRY_DIGITS));
    require(r, !s->after_op || (!s->entering && s->pending != STD_OP_NONE));
    if (r->input) {
        if (s->error)
            txt_set(s->display, sizeof s->display, calc_error_text(s->error));
        else if (s->entering)
            txt_set(s->display, sizeof s->display, s->entry);
        else
            calculation(r, num_to_text(&s->cur, s->display, sizeof s->display));
    }
}

static void scientific(Stream *r, Scientific *s, size_t *caret) {
    number(r, &s->ans);
    FIELD(s->angle, ANGLE_GRAD);
    FLAG(s->finished);
    FIELD(s->error, CALC_UNFINISHED);
    require(r, s->error != CALC_MEMORY);
    size_t length = TEXT(s->text);
    if (r->input) s->length = length;
    require(r, length == s->length && (!s->finished || (!s->error && length)));
    size_t pos = r->input ? 0 : s->caret;
    FIELD(pos, length);
    if (r->error) return;
    require(r, ((unsigned char)s->text[pos] & 192) != 128);
    if (r->input) {
        s->caret = pos;
        *caret = pos;
        memset(&s->error_diag, 0, sizeof s->error_diag);
        if (s->error && !s->finished && length && sci_diagnose_error_detail(s, &s->error_pos, &s->error_diag)) {
            s->has_error_pos = true;
        } else {
            s->error_pos = 0;
            s->has_error_pos = false;
            memset(&s->error_diag, 0, sizeof s->error_diag);
        }
    }
    /* Clear resets the display but retains ans. A partially typed expression may
     * still show the previous result or the previous error until evaluation. */
    TEXT(s->display);
    if (r->error) return;
    char shown[NUM_TEXT_MAX];
    calculation(r, num_to_text(&s->ans, shown, sizeof shown));
    if (r->error) return;
    bool valid = txt_eq(s->display, shown);
    if (s->error)
        valid = txt_eq(s->display, calc_error_text(s->error));
    else if (!s->finished) {
        valid |= txt_eq(s->display, "0");
        for (int e = CALC_DIV_ZERO; e <= CALC_UNFINISHED; e++)
            if (e != CALC_MEMORY) valid |= txt_eq(s->display, calc_error_text(e));
    }
    require(r, valid);
}

static void word(Stream *r, HistoryWord *w) {
    word64(r, &w->value);
    FIELD(w->bits, 64);
    FIELD(w->base, 16);
    FLAG(w->is_signed);
    require(r, history_word_valid(*w));
}

static void programmer(Stream *r, Prog *p) {
    HistoryWord w = {p->value, p->base, p->bits, p->is_signed};
    word(r, &w);
    if (r->error) return;
    if (r->input) {
        p->value = w.value;
        p->bits = w.bits;
        p->base = w.base;
        p->is_signed = w.is_signed;
    }
    word64(r, &p->acc);
    word64(r, &p->last_operand);
    require(r, !((p->acc | p->last_operand) & ~prog_mask(p->bits)));
    FIELD(p->pending, PROG_OP_RCR);
    FIELD(p->last_op, PROG_OP_RCR);
    FLAG(p->entering);
    FLAG(p->after_op);
    FLAG(p->carry);
    FIELD(p->error, CALC_DIV_ZERO);
    require(r, !p->after_op || (!p->entering && p->pending != PROG_OP_NONE));
    if (r->input) {
        if (p->error)
            txt_set(p->display, sizeof p->display, calc_error_text(p->error));
        else
            prog_format(p, p->base, p->display, sizeof p->display);
    }
}

static void conversion(Stream *r, Store *s) {
    Converter *c = &s->converter;
    UnitPair pairs[CONVERT_CATEGORIES];
    memcpy(pairs, c->pairs, sizeof pairs);
    for (int i = 0; i < CONVERT_CATEGORIES; i++)
        for (int j = 0; j < 2; j++)
            FIELD(pairs[i].unit[j], units_unit_count(i) - 1);
    int category = bounded(r, c->category, CONVERT_CATEGORIES - 1);
    int side = bounded(r, c->input, 1);
    TEXT(s->decimal);
    if (r->error) return;
    Num value = {0};
    Num *input = r->input ? &value : &c->value[side];
    number(r, input);
    if (!r->error && *s->decimal) {
        require(r, decimal(s->decimal, STD_ENTRY_DIGITS));
        Num parsed = num_parse(s->decimal, txt_len(s->decimal));
        int order = 0;
        calculation(r, num_cmp(input, &parsed, &order));
        require(r, !order);
        num_free(&parsed);
    }
    if (r->input && !r->error) {
        int err = converter_restore(c, pairs, category, side, input);
        if (err != CALC_OVERFLOW || c->error != CALC_OVERFLOW) calculation(r, err);
    }
    num_free(&value);
}

static void collections(Stream *r, Store *s) {
    Memory *memory = s->standard.memory;
    int count = bounded(r, memory->count, MEMORY_LIMIT);
    for (int i = count - 1; i >= 0 && !r->error; i--) {
        if (!r->input)
            number(r, &memory->values[i]);
        else {
            Num v = {0};
            number(r, &v);
            if (!r->error) calculation(r, memory_write(memory, MEM_STORE, 0, &v));
            num_free(&v);
        }
    }
    History *h = &s->history;
    FLAG(h->disabled);
    count = bounded(r, h->count, h->disabled ? 0 : HISTORY_CAPACITY);
    for (int i = count - 1; i >= 0 && !r->error; i--) {
        HistoryEntry e = {0};
        if (!r->input) {
            const HistoryEntry *item = history_get(h, i);
            require(r, item != NULL);
            if (!item) return;
            e = *item;
        }
        FIELD(e.mode, HISTORY_PROGRAMMER);
        require(r, TEXT(e.expression) > 0);

        if (e.mode == HISTORY_PROGRAMMER)
            word(r, &e.word);
        else
            number(r, &e.exact);
        if (e.mode == HISTORY_SCIENTIFIC) {
            number(r, &e.previous);
            FIELD(e.angle, ANGLE_GRAD);
        }
        if (!r->input) continue;
        /* Never replay a display string that disagrees with the stored number. */
        if (!r->error && e.mode == HISTORY_PROGRAMMER) {
            Prog p = {.value = e.word.value,
                      .base = e.word.base,
                      .bits = e.word.bits,
                      .is_signed = e.word.is_signed};
            prog_format(&p, p.base, e.result, sizeof e.result);
        } else if (!r->error)
            calculation(r, num_to_text(&e.exact, e.result, sizeof e.result));
        if (!r->error) {
            if (e.mode == HISTORY_STANDARD)
                calculation(r, history_add(h, e.mode, e.expression, e.result, &e.exact));
            else if (e.mode == HISTORY_SCIENTIFIC)
                calculation(
                    r, history_add_scientific(h, e.expression, e.result, &e.exact, &e.previous, e.angle));
            else
                calculation(r, history_add_word(h, e.expression, e.result, e.word));
        }
        num_free(&e.exact);
        num_free(&e.previous);
    }
}

static bool has_sci_prev(const Store *s) {
    return s->scientific.finished && s->scientific.has_prev_ans;
}

static void sci_prev(Stream *r, Scientific *s) {
    if (r->input) {
        Num prev = {0};
        Angle pa = ANGLE_DEG;
        number(r, &prev);
        FIELD(pa, ANGLE_GRAD);
        if (r->error) {
            num_free(&prev);
            return;
        }
        num_free(&s->prev_ans);
        s->prev_ans = prev;
        s->has_prev_ans = true;
        s->prev_angle = pa;
    } else {
        number(r, &s->prev_ans);
        FIELD(s->prev_angle, ANGLE_GRAD);
    }
}

static bool has_places(const Store *s) {
    const Memory *m = s->standard.memory;
    for (int i = 0; i < m->count; i++)
        if (m->places[i]) return true;
    uint32_t hc = history_count(&s->history);
    for (uint32_t i = 0; i < hc; i++)
        if (history_get(&s->history, i)->places) return true;
    return false;
}

static void transfer(Stream *r, Store *s) {
    FIELD(s->page, PAGE_CONVERTER);
    FIELD(s->theme, 2);
    FLAG(s->grouping);
    FLAG(s->bits_view);
    FLAG(s->shift_date);
    FLAG(s->subtract);
    for (int i = 0; i < 2; i++) {
        CalcDate *d = &s->dates[i];
        FIELD(d->year, 9999);
        FIELD(d->month, 12);
        FIELD(d->day, 31);
        require(r, date_valid(*d));
    }
    FIELD(s->years, 999);
    FIELD(s->months, 999);
    FIELD(s->days, 999);
    if (r->error) return;
    standard(r, &s->standard);
    scientific(r, &s->scientific, &s->caret);
    programmer(r, &s->programmer);
    conversion(r, s);
    collections(r, s);
    if (r->error) return;
    Memory *memory = s->standard.memory;
    History *h = &s->history;
    if (!r->input) {
        size_t ext_n = s->extension_size;
        if (ext_n > STORE_EXTENSIONS) {
            r->error = STORE_LIMIT;
            return;
        }
        if (ext_n) {
            if (!s->extensions) {
                r->error = STORE_DAMAGED;
                return;
            }
            Stream extra = {.input = s->extensions, .size = ext_n};
            while (extra.pos < ext_n && !extra.error) {
                uint32_t tag = u32(&extra, 0);
                require(&extra, tag != 0 && tag != EXT_PLACES && tag != EXT_SCI_PREV && tag != EXT_LIVE_PREVIEW &&
                                        tag != EXT_PROG_SHIFT);
                uint32_t length = u32(&extra, 0);
                if (room(&extra, length)) extra.pos += length;
            }
            if (extra.error) {
                r->error = extra.error;
                return;
            }
        }
        size_t places_len = 0, places_block = 0;
        if (has_places(s)) {
            uint32_t hc = history_count(h);
            for (int i = 0; i < memory->count; i++)
                require(r, memory->places[i] <= NUM_SHOWN_DIGITS);
            for (uint32_t i = 0; i < hc; i++)
                require(r, history_get(h, i)->places <= NUM_SHOWN_DIGITS);
            if (r->error) return;
            places_len = (size_t)memory->count + hc;
            places_block = 8 + places_len;
            if (places_block > STORE_EXTENSIONS || ext_n > STORE_EXTENSIONS - places_block) {
                r->error = STORE_LIMIT;
                return;
            }
        }
        size_t sci_prev_len = 0, sci_prev_block = 0;
        if (has_sci_prev(s)) {
            Stream m = {.size = STORE_EXTENSIONS};
            sci_prev(&m, &s->scientific);
            if (m.error) {
                r->error = m.error;
                return;
            }
            sci_prev_len = m.pos;
            if (sci_prev_len > STORE_EXTENSIONS - 8) {
                r->error = STORE_LIMIT;
                return;
            }
            sci_prev_block = 8 + sci_prev_len;
            if (ext_n > STORE_EXTENSIONS - sci_prev_block ||
                places_block > STORE_EXTENSIONS - ext_n - sci_prev_block) {
                r->error = STORE_LIMIT;
                return;
            }
        }
        size_t lp_block = s->live_preview ? 0 : 9;
        if (lp_block && (ext_n > STORE_EXTENSIONS - lp_block ||
                         places_block > STORE_EXTENSIONS - ext_n - lp_block ||
                         sci_prev_block > STORE_EXTENSIONS - ext_n - places_block - lp_block)) {
            r->error = STORE_LIMIT;
            return;
        }
        size_t ps_block = (s->prog_shift_arith || s->prog_rotate_carry) ? 9 : 0;
        if (ps_block && (ext_n > STORE_EXTENSIONS - ps_block ||
                         places_block > STORE_EXTENSIONS - ext_n - ps_block ||
                         sci_prev_block > STORE_EXTENSIONS - ext_n - places_block - ps_block ||
                         lp_block > STORE_EXTENSIONS - ext_n - places_block - sci_prev_block - ps_block)) {
            r->error = STORE_LIMIT;
            return;
        }
        if (!room(r, ext_n + places_block + sci_prev_block + lp_block + ps_block)) return;
        if (ext_n) {
            if (r->output) memcpy(r->output + r->pos, s->extensions, ext_n);
            r->pos += ext_n;
        }
        if (places_block) {
            u32(r, EXT_PLACES);
            u32(r, (uint32_t)places_len);
            if (r->output) {
                uint32_t hc = history_count(h);
                for (int i = 0; i < memory->count; i++)
                    r->output[r->pos + (size_t)i] = memory->places[i];
                for (uint32_t i = 0; i < hc; i++)
                    r->output[r->pos + (size_t)memory->count + i] = history_get(h, i)->places;
            }
            r->pos += places_len;
        }
        if (sci_prev_block) {
            u32(r, EXT_SCI_PREV);
            u32(r, (uint32_t)sci_prev_len);
            if (r->output) {
                size_t start_pos = r->pos;
                sci_prev(r, &s->scientific);
                if (!r->error && r->pos - start_pos != sci_prev_len) r->error = STORE_DAMAGED;
            } else {
                r->pos += sci_prev_len;
            }
        }
        if (lp_block) {
            u32(r, EXT_LIVE_PREVIEW);
            u32(r, 1u);
            if (r->output) r->output[r->pos] = 0;
            r->pos += 1;
        }
        if (ps_block) {
            u32(r, EXT_PROG_SHIFT);
            u32(r, 1u);
            if (r->output)
                r->output[r->pos] = (uint8_t)((s->prog_shift_arith ? 1u : 0u) | (s->prog_rotate_carry ? 2u : 0u));
            r->pos += 1;
        }
        return;
    }
    size_t n = r->size - r->pos;
    if (n > STORE_EXTENSIONS) {
        r->error = STORE_LIMIT;
        return;
    }
    if (!n) return;
    const uint8_t *data = r->input + r->pos;
    Stream extra = {.input = data, .size = n};
    bool seen_places = false, seen_sci_prev = false, seen_live_preview = false, live_preview_val = true;
    bool seen_prog_shift = false;
    uint8_t prog_shift_val = 0;
    size_t places_off = 0, places_len = 0, sci_prev_off = 0, sci_prev_len = 0, unknown_bytes = 0;
    size_t expected_places = (size_t)memory->count + history_count(h);
    while (extra.pos < n && !extra.error) {
        uint32_t tag = u32(&extra, 0);
        require(&extra, tag != 0);
        uint32_t length = u32(&extra, 0);
        if (!room(&extra, length)) break;
        if (tag == EXT_PLACES) {
            require(&extra, !seen_places && length == expected_places);
            seen_places = true;
            places_off = extra.pos;
            places_len = length;
            for (size_t i = 0; i < places_len && !extra.error; i++)
                require(&extra, data[places_off + i] <= NUM_SHOWN_DIGITS);
        } else if (tag == EXT_SCI_PREV) {
            require(&extra, !seen_sci_prev && s->scientific.finished && length > 0);
            seen_sci_prev = true;
            sci_prev_off = extra.pos;
            sci_prev_len = length;
        } else if (tag == EXT_LIVE_PREVIEW) {
            require(&extra, !seen_live_preview && length == 1);
            seen_live_preview = true;
            if (!extra.error) {
                require(&extra, data[extra.pos] <= 1);
                if (!extra.error) live_preview_val = data[extra.pos] != 0;
            }
        } else if (tag == EXT_PROG_SHIFT) {
            require(&extra, !seen_prog_shift && length == 1);
            seen_prog_shift = true;
            if (!extra.error) {
                require(&extra, data[extra.pos] <= 3);
                if (!extra.error) prog_shift_val = data[extra.pos];
            }
        } else {
            unknown_bytes += 8 + (size_t)length;
        }
        extra.pos += length;
    }
    if (extra.error) {
        r->error = extra.error;
        return;
    }
    if (unknown_bytes) {
        s->extensions = calc_alloc(unknown_bytes);
        if (!s->extensions) {
            r->error = STORE_MEMORY;
            return;
        }
        Stream copy = {.input = data, .size = n};
        size_t out_pos = 0;
        while (copy.pos < n) {
            size_t block_start = copy.pos;
            uint32_t tag = u32(&copy, 0);
            uint32_t length = u32(&copy, 0);
            copy.pos += length;
            if (tag != EXT_PLACES && tag != EXT_SCI_PREV && tag != EXT_LIVE_PREVIEW && tag != EXT_PROG_SHIFT) {
                size_t block_len = copy.pos - block_start;
                memcpy(s->extensions + out_pos, data + block_start, block_len);
                out_pos += block_len;
            }
        }
        s->extension_size = unknown_bytes;
    }
    if (seen_places) {
        uint32_t hc = history_count(h);
        for (int i = 0; i < memory->count; i++)
            require(r, memory_set_places(memory, i, data[places_off + (size_t)i]));
        for (uint32_t i = 0; i < hc; i++)
            require(r, history_set_places(h, i, data[places_off + (size_t)memory->count + i]));
    }
    if (seen_sci_prev) {
        Stream sp = {.input = data + sci_prev_off, .size = sci_prev_len};
        sci_prev(&sp, &s->scientific);
        require(&sp, sp.pos == sci_prev_len);
        if (sp.error) {
            r->error = sp.error;
            return;
        }
    }
    if (seen_live_preview) s->live_preview = live_preview_val;
    if (seen_prog_shift) {
        s->prog_shift_arith = (prog_shift_val & 1u) != 0;
        s->prog_rotate_carry = (prog_shift_val & 2u) != 0;
    }
    r->pos += n;
}

StoreResult store_encode(const Store *state, uint8_t **bytes, size_t *length) {
    if (!state || !bytes || !length || !state->standard.memory) return STORE_DAMAGED;
    Store view = *state;
    Stream r = {.size = STORE_MAX, .pos = HEADER};
    transfer(&r, &view);
    if (r.error) return r.error;
    size_t n = r.pos;
    uint8_t *data = calc_alloc(n);
    if (!data) return STORE_MEMORY;
    r = (Stream){.output = data, .size = n, .pos = HEADER};
    transfer(&r, &view);
    if (r.error || r.pos != n) {
        calc_free(data);
        return r.error ? r.error : STORE_DAMAGED;
    }
    memcpy(data, "ICAL", 4);
    r.pos = 4;
    u32(&r, VERSION);
    u32(&r, (uint32_t)n);
    u32(&r, checksum(data + HEADER, n - HEADER));
    *bytes = data;
    *length = n;
    return STORE_OK;
}

StoreResult store_decode(const uint8_t *bytes, size_t length, Store **out) {
    if (length > STORE_MAX) return STORE_LIMIT;
    if (!bytes || !out || length < HEADER || memcmp(bytes, "ICAL", 4)) return STORE_DAMAGED;
    Stream r = {.input = bytes, .size = length, .pos = 4};
    uint32_t version = u32(&r, 0);
    if (version > VERSION) return STORE_NEWER;
    if (!version || u32(&r, 0) != length || u32(&r, 0) != checksum(bytes + HEADER, length - HEADER))
        return STORE_DAMAGED;
    Store *state = store_new();
    if (!state) return STORE_MEMORY;
    transfer(&r, state);
    if (r.error) {
        store_free(state);
        return r.error;
    }
    *out = state;
    return STORE_OK;
}
