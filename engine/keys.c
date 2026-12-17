#include "layout.h"
#include "text.h"

int pad_lookup(PadMode mode, int code) {
    if (code == ',' && mode != PAD_SCI) code = '.';
    if (code >= KP_0 && code <= KP_ENTER)
        code = "0123456789.+-*/="[code - KP_0];
    else if (code == 13)
        code = '=';
    else if (code >= 'a' && code <= 'z')
        code -= 'a' - 'A';
    for (int i = 0; i < pad_count(mode); i++)
        if (pad_key(mode, i)->shortcut == code) return i;
    return -1;
}

int pad_input(PadMode mode, bool text, uint32_t value, uint32_t mods) {
    if (text) {
        if (mods & ~(uint32_t)PAD_SHIFT_MOD || value < 32 || value > 126) return -1;
        return pad_lookup(mode, (int)value);
    }
    if (mods == PAD_CTRL_MOD) {
        if (value >= 'A' && value <= 'Z') return pad_lookup(mode, PAD_CTRL | (int)value);
        if (value == 0x6b || value == 0xbb) return pad_lookup(mode, PAD_CTRL | 'P');
        if (value == 0x6d || value == 0xbd) return pad_lookup(mode, PAD_CTRL | 'Q');
    }
    if (mods) return -1;
    if (value == 0x2e) return pad_lookup(mode, 127);
    if (value == 0x78) return pad_lookup(mode, PAD_F9);
    if (value == 8 || value == 13 || value == 27) return pad_lookup(mode, (int)value);
    return -1;
}

bool pad_standard(Standard *s, int index) {
    const PadKey *k = pad_key(PAD_STD, index);
    if (!s || !k) return false;
    int err = std_key(s, (StdKey)k->action);
    return k->action >= STD_KEY_MC ? err == CALC_OK : err != CALC_MEMORY;
}

bool pad_small_input(Standard *s, bool text, uint32_t value, uint32_t mods) {
    return pad_standard(s, pad_input(PAD_STD, text, value, mods));
}

bool pad_scientific_text(Scientific *s, uint32_t value, uint32_t mods) {
    if (!s || (mods & ~(uint32_t)PAD_SHIFT_MOD)) return false;
    if ((value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') || value == ',' || value == ' ') {
        if (!s->finished && s->length >= SCI_MAX_EXPRESSION) return false;
        sci_insert(s, (char[]){(char)value, 0});
        return true;
    }
    return pad_scientific(s, pad_input(PAD_SCI, true, value, mods));
}

static bool evaluate(Scientific *s) {
    int depth = 0;
    for (size_t i = 0; i < s->length; i++) {
        if (s->text[i] == '(') depth++;
        if (s->text[i] == ')') depth--;
        if (depth < 0) break;
    }
    if (depth <= 0) return sci_equals(s) != CALC_MEMORY;
    if ((size_t)depth > SCI_MAX_EXPRESSION - s->length) return false;
    Scientific copy = *s;
    while (depth--)
        copy.text[copy.length++] = ')';
    copy.text[copy.length] = 0;
    if (sci_equals(&copy) == CALC_MEMORY) return false;
    *s = copy;
    return true;
}

static bool numeric(char c) { return (c >= '0' && c <= '9') || c == '.'; }

bool pad_scientific(Scientific *s, int index) {
    const PadKey *k = pad_key(PAD_SCI, index);
    if (!s || !k) return false;
    switch (k->action) {
    case SCI_CLEAR:
        sci_clear(s);
        break;
    case SCI_MEMORY:
        return sci_memory(s, (MemoryKey)index, 0) == CALC_OK;
    case SCI_CE:
        if (s->length && numeric(s->text[s->length - 1])) {
            do {
                sci_backspace(s);
            } while (s->length && numeric(s->text[s->length - 1]));
        } else
            sci_backspace(s);
        break;
    case SCI_ERASE: {
        bool function = s->length && s->text[s->length - 1] == '(';
        sci_backspace(s);
        while (function && s->length && s->text[s->length - 1] >= 'a' && s->text[s->length - 1] <= 'z')
            sci_backspace(s);
    } break;
    case SCI_EQUAL:
        return evaluate(s);
    default:
        if (!s->finished && txt_len(k->token) > SCI_MAX_EXPRESSION - s->length) return false;
        sci_insert(s, k->token);
    }
    return true;
}

bool pad_enabled(const Prog *p, int index) {
    const PadKey *k = pad_key(PAD_PROG, index);
    return p && k && (k->action > PROG_KEY_F || k->action < p->base);
}

bool pad_programmer(Prog *p, int index) {
    if (!pad_enabled(p, index)) return false;
    return prog_key(p, (ProgKey)pad_key(PAD_PROG, index)->action) != CALC_MEMORY;
}

bool pad_programmer_alternate(Prog *p, int index) {
    const PadKey *key = pad_key(PAD_PROG, index);
    if (!p || !key) return false;
    switch (key->action) {
    case PROG_KEY_SHR_LOGICAL:
        prog_key(p, PROG_KEY_SHR_ARITHMETIC);
        break;
    case PROG_KEY_ROL:
        prog_key(p, PROG_KEY_RCL);
        break;
    case PROG_KEY_ROR:
        prog_key(p, PROG_KEY_RCR);
        break;
    default:
        return false;
    }
    return true;
}
