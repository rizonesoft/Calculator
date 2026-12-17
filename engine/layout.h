#pragma once
#include "expr.h"
#include "prog.h"
#include "standard.h"

typedef enum { PAD_STD, PAD_SCI, PAD_PROG, PAD_CONVERTER, PAD_SMALL, PAD_MODES } PadMode;
/* The host sends printable ASCII after Shift, or a control/keypad code below.
 * Ctrl chords provide distinct shortcuts for the extra function keys. */
enum {
    KP_0 = 256,
    KP_POINT = KP_0 + 10,
    KP_ADD,
    KP_SUB,
    KP_MUL,
    KP_DIV,
    KP_ENTER,
    PAD_F9,
    PAD_CTRL = 512,
    PAD_ALT = 1024
};
typedef enum { SCI_TEXT, SCI_CLEAR, SCI_ERASE, SCI_EQUAL, SCI_CE, SCI_MEMORY } SciAction;
typedef enum {
    CONV_0,
    CONV_1,
    CONV_2,
    CONV_3,
    CONV_4,
    CONV_5,
    CONV_6,
    CONV_7,
    CONV_8,
    CONV_9,
    CONV_POINT,
    CONV_NEGATE,
    CONV_ERASE,
    CONV_CE,
    CONV_SWAP
} ConverterKey;
typedef struct {
    const char *label;
    int shortcut;
    int action; /* StdKey, SciAction ProgKey or ConverterKey according to the layout */
    const char *token;
} PadKey;
typedef struct {
    int x, y, w, h;
} PadRect;

/* Full client in physical pixels. 420 divides evenly among all grid dimensions.
 * Keep scaled edges exact until pad_rect rounds them for painting and input. */
enum { PAD_UNIT = 96 * 420 };
typedef struct {
    int64_t x, y, w, h;
} PadBox;
bool pad_box(PadMode mode, int index, int width, int height, int dpi, PadBox *out);
int pad_rows(PadMode mode);
int pad_columns(PadMode mode, int row);
int pad_count(PadMode mode);
const PadKey *pad_key(PadMode mode, int index);
/* Feed key-down virtual keys and text scalars separately. Printable keys,
 * including numpad digits/operators, are handled only on text delivery. */
enum { PAD_SHIFT_MOD = 1, PAD_CTRL_MOD = 2, PAD_ALT_MOD = 4 };
int pad_input(PadMode mode, bool text, uint32_t value, uint32_t mods);
int pad_lookup(PadMode mode, int code); /* row-major index, or -1 */
bool pad_rect(PadMode mode, int index, int width, int height, int dpi, PadRect *out);
bool pad_enabled(const Prog *p, int index);
/* False on refusal or allocation failure, with state preserved. Calculation errors remain visible in the
 * mode. */
bool pad_standard(Standard *s, int index);
bool pad_scientific(Scientific *s, int index);
bool pad_programmer(Prog *p, int index);
/* Small-window keyboard input also reaches hidden Standard operations. */
bool pad_small_input(Standard *s, bool text, uint32_t value, uint32_t mods);
/* Route printable Scientific input here to preserve literal names. */
bool pad_scientific_text(Scientific *s, uint32_t value, uint32_t mods);
bool pad_programmer_alternate(Prog *p, int index);
