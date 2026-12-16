#include "layout.h"
#include "text.h"

int pad_lookup(PadMode mode, int code) {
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
        if (value == 0x6b || value == 0xbb) return pad_lookup(mode, PAD_CTRL | '+');
        if (value == 0x6d || value == 0xbd) return pad_lookup(mode, PAD_CTRL | '-');
    }
    if (mods) return -1;
    if (value == 0x2e) return pad_lookup(mode, mode == PAD_SCI ? 27 : 127);
    if (value == 8 || value == 13 || value == 27) return pad_lookup(mode, (int)value);
    return -1;
}

bool pad_standard(Standard *s, int index) {
    const PadKey *k = pad_key(PAD_STD, index);
    if (!s || !k) return false;
    return std_key(s, (StdKey)k->action) != CALC_MEMORY;
}

bool pad_scientific(Scientific *s, int index) {
    const PadKey *k = pad_key(PAD_SCI, index);
    if (!s || !k) return false;
    switch (k->action) {
    case SCI_CLEAR:
        sci_clear(s);
        break;
    case SCI_ERASE:
        sci_backspace(s);
        break;
    case SCI_EQUAL:
        return sci_equals(s) != CALC_MEMORY;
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
    prog_key(p, (ProgKey)pad_key(PAD_PROG, index)->action);
    return true;
}
