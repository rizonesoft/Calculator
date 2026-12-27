#include "../src/store_file.h"
#include "store.h"
#include "text.h"
#include <impossible/base.h>
#include <impossible/file.h>
#include <impossible/text.h>
#include <impossible/thread.h>

#define CHECK(expr)                                                                                          \
    do {                                                                                                     \
        if (!(expr)) {                                                                                       \
            im_print("failed: " #expr "\n");                                                                 \
            return false;                                                                                    \
        }                                                                                                    \
    } while (0)

static bool equal(const Num *a, const Num *b) {
    int order;
    return a && b && !num_cmp(a, b, &order) && !order;
}

static Store *cycle(Store *s) {
    uint8_t *bytes = NULL, *again = NULL;
    size_t n = 0, m = 0;
    Store *next = NULL;
    if (store_encode(s, &bytes, &n) != STORE_OK || store_decode(bytes, n, &next) != STORE_OK ||
        store_encode(next, &again, &m) != STORE_OK || n != m || memcmp(bytes, again, n)) {
        store_free(next);
        next = NULL;
    }
    calc_free(bytes);
    calc_free(again);
    return next;
}

static bool repeated_error(void) {
    Store *s = store_new();
    CHECK(s);
    sci_insert(&s->scientific, "1/(1-ans)");
    CHECK(!sci_equals(&s->scientific) && s->scientific.finished);
    CHECK(sci_equals(&s->scientific) == CALC_DIV_ZERO);
    Store *t = cycle(s);
    CHECK(t && t->scientific.error == CALC_DIV_ZERO && !t->scientific.finished);
    CHECK(equal(&s->scientific.ans, &t->scientific.ans));
    sci_backspace(&t->scientific);
    sci_insert(&t->scientific, "+1)");
    CHECK(!sci_equals(&t->scientific) && txt_eq(t->scientific.display, "1"));
    store_free(t);
    store_free(s);
    return true;
}

static bool resume(void) {
    Store *s = store_new();
    CHECK(s);
    s->theme = 2;
    s->grouping = false;
    s->page = PAGE_DATES;
    s->dates[0] = (CalcDate){2000, 2, 29};
    s->dates[1] = (CalcDate){9999, 12, 31};
    s->shift_date = true;
    s->subtract = true;
    s->years = 999;
    s->months = 57;
    s->days = 5;
    CHECK(!std_key(&s->standard, STD_KEY_2) && !std_key(&s->standard, STD_KEY_ADD) &&
          !std_key(&s->standard, STD_KEY_3) && !std_key(&s->standard, STD_KEY_POINT));
    prog_set_bits(&s->programmer, 16);
    prog_set_signed(&s->programmer, true);
    prog_set_base(&s->programmer, 16);
    s->bits_view = s->programmer.carry = true;
    prog_key(&s->programmer, PROG_KEY_C);
    prog_key(&s->programmer, PROG_KEY_ADD);
    prog_key(&s->programmer, PROG_KEY_3);
    sci_set_angle(&s->scientific, ANGLE_GRAD);
    sci_insert(&s->scientific, "2+");
    sci_set_caret(&s->scientific, 1);
    Store *t = cycle(s);
    CHECK(t && !t->grouping && t->theme == 2 && t->page == PAGE_DATES);
    CHECK(t->dates[0].day == 29 && t->dates[1].year == 9999 && t->dates[1].month == 12 &&
          t->dates[1].day == 31);
    CHECK(t->shift_date && t->subtract && t->years == 999 && t->months == 57 && t->days == 5);
    CHECK(t->bits_view && t->programmer.carry && t->programmer.is_signed && t->programmer.bits == 16 &&
          t->programmer.base == 16);
    CHECK(t->caret == 1 && t->scientific.angle == ANGLE_GRAD);
    CHECK(txt_eq(t->standard.display, "3.") && t->programmer.entering && !t->scientific.finished);
    for (int i = 0; i < 2; i++) {
        Store *u = i ? t : s;
        CHECK(!std_key(&u->standard, STD_KEY_5) && !std_key(&u->standard, STD_KEY_EQUALS));
        CHECK(!prog_key(&u->programmer, PROG_KEY_EQUALS));
        sci_insert(&u->scientific, "3");
        CHECK(!sci_equals(&u->scientific));
    }
    CHECK(txt_eq(t->standard.display, "5.5") && txt_eq(t->standard.display, s->standard.display));
    CHECK(t->programmer.value == 15 && t->programmer.value == s->programmer.value);
    CHECK(txt_eq(t->scientific.display, "5") && equal(&s->scientific.ans, &t->scientific.ans));
    Store *u = cycle(t);
    CHECK(u && u->scientific.finished);
    CHECK(!std_key(&u->standard, STD_KEY_EQUALS) && txt_eq(u->standard.display, "9"));
    CHECK(!prog_key(&u->programmer, PROG_KEY_EQUALS) && u->programmer.value == 18);
    /* Verify entering and after_op round-trip cleanly. */
    {
        Store *ps = store_new();
        CHECK(ps != NULL);
        prog_set_bits(&ps->programmer, 16);
        prog_set_base(&ps->programmer, 10);
        prog_key(&ps->programmer, PROG_KEY_1);
        prog_key(&ps->programmer, PROG_KEY_2);
        CHECK(ps->programmer.entering && !ps->programmer.after_op);
        Store *ps2 = cycle(ps);
        CHECK(ps2 && ps2->programmer.entering && !ps2->programmer.after_op);
        prog_key(&ps2->programmer, PROG_KEY_3);
        CHECK(ps2->programmer.value == 123);
        prog_key(&ps2->programmer, PROG_KEY_ADD);
        CHECK(ps2->programmer.after_op && !ps2->programmer.entering);
        Store *ps3 = cycle(ps2);
        CHECK(ps3 && ps3->programmer.after_op && !ps3->programmer.entering && ps3->programmer.pending == PROG_OP_ADD);
        prog_key(&ps3->programmer, PROG_KEY_MULTIPLY);
        CHECK(ps3->programmer.pending == PROG_OP_MULTIPLY && ps3->programmer.acc == 123);
        prog_key(&ps3->programmer, PROG_KEY_2);
        prog_key(&ps3->programmer, PROG_KEY_EQUALS);
        CHECK(ps3->programmer.value == 246);
        store_free(ps);
        store_free(ps2);
        store_free(ps3);
    }
    sci_insert(&u->scientific, "4");
    CHECK(txt_eq(u->scientific.text, "4"));
    store_free(u);
    u = cycle(t);
    CHECK(u);
    sci_insert(&u->scientific, "+");
    sci_insert(&u->scientific, "7");
    CHECK(!sci_equals(&u->scientific) && txt_eq(u->scientific.display, "12"));
    sci_insert(&u->scientific, "/0");
    CHECK(sci_equals(&u->scientific) == CALC_DIV_ZERO);
    prog_key(&u->programmer, PROG_KEY_DIVIDE);
    prog_key(&u->programmer, PROG_KEY_0);
    prog_key(&u->programmer, PROG_KEY_EQUALS);
    CHECK(!std_key(&u->standard, STD_KEY_C));
    CHECK(!std_key(&u->standard, STD_KEY_DIVIDE));
    CHECK(!std_key(&u->standard, STD_KEY_0));
    CHECK(std_key(&u->standard, STD_KEY_EQUALS) == CALC_UNDEFINED);
    Store *err = cycle(u);
    CHECK(err && err->standard.error == CALC_UNDEFINED && txt_eq(err->standard.display, "Result is undefined"));
    CHECK(!std_key(&err->standard, STD_KEY_4) && txt_eq(err->standard.display, "4"));
    CHECK(err && err->scientific.error == CALC_DIV_ZERO && err->programmer.error == CALC_DIV_ZERO);
    sci_backspace(&err->scientific);
    sci_insert(&err->scientific, "2");
    CHECK(!sci_equals(&err->scientific) && txt_eq(err->scientific.display, "6"));
    prog_key(&err->programmer, PROG_KEY_7);
    CHECK(!err->programmer.error && err->programmer.value == 7);
    sci_clear(&err->scientific);
    err->caret = 0;
    Store *cleared = cycle(err);
    CHECK(cleared && txt_eq(cleared->scientific.display, "0") &&
          equal(&cleared->scientific.ans, &err->scientific.ans));
    for (int i = 0; i < SCI_MAX_EXPRESSION - 2; i++)
        sci_insert(&cleared->scientific, "1");
    sci_insert(&cleared->scientific, "√");
    CHECK(cleared->scientific.length == SCI_MAX_EXPRESSION - 2);
    sci_insert(&cleared->scientific, "×");
    CHECK(cleared->scientific.length == SCI_MAX_EXPRESSION);
    Store *full = cycle(cleared);
    CHECK(full && txt_eq(full->scientific.text, cleared->scientific.text));
    store_free(full);
    store_free(cleared);
    store_free(err);
    store_free(u);
    store_free(t);
    store_free(s);
    return true;
}

static bool lists(void) {
    Store *s = store_new();
    CHECK(s);
    for (int i = 0; i < 100; i++) {
        Num a = num_from_i64(i);
        CHECK(!memory_write(s->standard.memory, MEM_STORE, 0, &a));
        num_free(&a);
    }
    Num third = expr_eval("1/3", 3, ANGLE_DEG, NULL);
    for (int i = 0; i < 1005; i++) {
        HistoryWord w = {(uint64_t)i, 16, 16, true};
        CHECK(!history_add_word(&s->history, "A+1", "B", w));
    }
    CHECK(!history_add(&s->history, HISTORY_STANDARD, "1/3", "0.333", &third));
    CHECK(!history_add_scientific(&s->history, "ans", "0.333", &third, &third, ANGLE_RAD));
    Store *t = cycle(s);
    CHECK(t && t->standard.memory == t->scientific.memory && t->scientific.memory->count == 100);
    CHECK(t->standard.history == &t->history && t->programmer.history == &t->history &&
          t->scientific.history == &t->history);
    CHECK(!std_recall(&t->standard, 0) && txt_eq(t->standard.display, "99"));
    CHECK(!std_recall(&t->standard, 99) && txt_eq(t->standard.display, "0"));
    CHECK(t->history.count == 1000 && history_get(&t->history, 999)->word.value == 7);
    CHECK(equal(&history_get(&t->history, 1)->exact, &third));
    CHECK(txt_eq(history_get(&t->history, 2)->result, "3EC"));
    CHECK(prog_recall(&t->programmer, history_get(&t->history, 2)) && t->programmer.value == 1004);
    CHECK(!sci_recall_expression(&t->scientific, history_get(&t->history, 0)));
    CHECK(t->scientific.angle == ANGLE_RAD && !sci_equals(&t->scientific) &&
          equal(&third, &t->scientific.ans));
    history_set_enabled(&t->history, false);
    Store *u = cycle(t);
    CHECK(u && u->history.disabled && !u->history.count);
    history_set_enabled(&u->history, true);
    CHECK(!u->history.count && !u->history.disabled);
    Store *enabled = cycle(u);
    CHECK(enabled && !enabled->history.disabled && !enabled->history.count);
    store_free(enabled);
    store_free(u);
    store_free(t);
    store_free(s);
    num_free(&third);
    return true;
}

static bool converter(void) {
    Store *s = store_new();
    CHECK(s);
    s->page = PAGE_CONVERTER;
    for (int i = 0; i < 12; i++) {
        CHECK(!converter_category(&s->converter, i));
        CHECK(!converter_select(&s->converter, 0, units_unit_count(i) - 1));
        CHECK(!converter_swap(&s->converter));
    }
    const char *editing[] = {"1.", "-0", "-0.00", "1.250"};
    for (int side = 0; side < 2; side++)
        for (int j = 0; j < 4; j++) {
            txt_set(s->decimal, sizeof s->decimal, editing[j]);
            Num value = num_parse(s->decimal, txt_len(s->decimal));
            CHECK(!converter_edit(&s->converter, side, &value));
            Store *t = cycle(s);
            CHECK(t && t->converter.category == 11 && t->converter.input == side &&
                  equal(&t->converter.value[side], &value));
            CHECK(!memcmp(t->converter.pairs, s->converter.pairs, sizeof s->converter.pairs));
            CHECK(txt_eq(t->decimal, editing[j]));
            txt_cat_char(t->decimal, sizeof t->decimal, '5');
            Num edited = num_parse(t->decimal, txt_len(t->decimal));
            CHECK(!converter_edit(&t->converter, side, &edited));
            if (!j) CHECK(txt_eq(t->converter.text[side], "1.5"));
            t->decimal[txt_len(t->decimal) - 1] = 0;
            Num erased = num_parse(t->decimal, txt_len(t->decimal));
            CHECK(!converter_edit(&t->converter, side, &erased));
            Store *back = cycle(t);
            CHECK(back && txt_eq(back->decimal, s->decimal) && back->converter.input == side &&
                  equal(&back->converter.value[side], &value));
            store_free(back);
            num_free(&erased);
            num_free(&edited);
            num_free(&value);
            store_free(t);
        }
    s->decimal[0] = 0;
    CHECK(!converter_category(&s->converter, 0) && !converter_select(&s->converter, 1, 5));
    Num large = num_parse("1e1233", 6);
    CHECK(converter_edit(&s->converter, 0, &large) == CALC_OVERFLOW);
    Store *t = cycle(s);
    CHECK(t && t->converter.error == CALC_OVERFLOW && equal(&t->converter.value[0], &large));
    CHECK(!converter_value(&t->converter, 1));
    store_free(t);
    store_free(s);
    num_free(&large);
    return true;
}

static void put(uint8_t *buf, uint32_t value) {
    for (int j = 0; j < 4; j++)
        buf[j] = (uint8_t)(value >> (8 * j));
}

static void seal(uint8_t *buf, size_t n) {
    uint32_t crc = UINT32_MAX;
    put(buf + 8, (uint32_t)n);
    for (size_t i = 16; i < n; i++) {
        crc ^= buf[i];
        for (int j = 0; j < 8; j++)
            crc = (crc >> 1) ^ (0xedb88320u * (crc & 1));
    }
    put(buf + 12, ~crc);
}

static bool refusal(void) {
    Store *s = store_new(), *out = s;
    CHECK(s);
    uint8_t *bytes = NULL;
    size_t n = 0;
    CHECK(!store_encode(s, &bytes, &n));
    for (size_t i = 0; i < n; i++)
        CHECK(store_decode(bytes, i, &out) == STORE_DAMAGED && out == s);
    uint32_t seed = 12345;
    uint8_t random[512];
    for (int i = 0; i < 100000; i++) {
        size_t length = (seed % 508) + 4;
        for (size_t j = 0; j < length; j++) {
            seed = seed * 1664525u + 1013904223u;
            random[j] = (uint8_t)(seed >> 24);
        }
        if (i % 2 && length >= 16) {
            memcpy(random, bytes, 8);
            seal(random, length);
        }
        CHECK(store_decode(random, length, &out) == STORE_DAMAGED && out == s);
    }
    /* Every offset is in the default v1 snapshot. Recompute CRC so the field decoder is exercised. */
    const size_t corrupt[] = {16,  20,  24,  40,      44,     48,     56,     64,    68,
                              72,  76,  80,  84,      88,     124,    128,    132,   136,
                              140, 144, 148, n - 140, n - 44, n - 40, n - 12, n - 8, n - 4};
    for (size_t i = 0; i < sizeof corrupt / sizeof *corrupt; i++) {
        size_t offset = corrupt[i];
        uint8_t old = bytes[offset];
        bytes[offset] = 255;
        if (offset == 40) bytes[offset] = 0;
        if (offset == 88) bytes[offset] = 0;
        if (offset >= 64 && offset <= 72) bytes[offset + 1] = 255;
        seal(bytes, n);
        CHECK(store_decode(bytes, n, &out) == STORE_DAMAGED && out == s);
        bytes[offset] = old;
        if (offset >= 64 && offset <= 72) bytes[offset + 1] = 0;
    }
    seal(bytes, n);
    bytes[24] ^= 1;
    CHECK(store_decode(bytes, n, &out) == STORE_DAMAGED && out == s);
    bytes[24] ^= 1;
    bytes[4] = 2;
    CHECK(store_decode(bytes, n, &out) == STORE_NEWER && out == s);
    bytes[4] = 1;
    CHECK(store_decode(bytes, STORE_MAX + 1, &out) == STORE_LIMIT && out == s);
    CHECK(!store_decode(bytes, n, &out) && out != s);
    store_free(out);
    calc_free(bytes);
    static const uint8_t extra[] = {42, 0, 0, 0, 2, 0, 0, 0, 17, 18, 77, 0, 0, 0, 1, 0, 0, 0, 255};
    s->extensions = calc_alloc(sizeof extra);
    CHECK(s->extensions);
    memcpy(s->extensions, extra, sizeof extra);
    s->extension_size = sizeof extra;
    Store *next = cycle(s);
    CHECK(next);
    next->theme = 1;
    Store *changed = cycle(next);
    CHECK(changed && changed->theme == 1 && changed->extension_size == sizeof extra &&
          !memcmp(changed->extensions, extra, sizeof extra));
    store_free(next);
    store_free(changed);
    Num x = expr_eval("-1/3", 4, ANGLE_RAD, NULL);
    CHECK(!memory_write(s->standard.memory, MEM_STORE, 0, &x));
    CHECK(!history_add_scientific(&s->history, "ans", "-0.333", &x, &x, ANGLE_RAD));
    num_free(&x);
    CHECK(!store_encode(s, &bytes, &n));
    bytes[n - 5] = 99;
    seal(bytes, n);
    out = s;
    CHECK(store_decode(bytes, n, &out) == STORE_DAMAGED && out == s);
    bytes[n - 5] = 1;
    seal(bytes, n);
    calc_fail_allocation(0, false);
    CHECK(!store_decode(bytes, n, &out));
    long allocations = calc_allocation_count();
    store_free(out);
    CHECK(allocations > 0);
    out = s;
    for (long i = 1; i <= allocations; i += allocations / 100 + 1) {
        calc_fail_allocation(i, true);
        StoreResult result = store_decode(bytes, n, &out);
        calc_fail_allocation(0, false);
        CHECK(result == STORE_MEMORY && out == s);
    }
    calc_free(bytes);
    store_free(s);
    return true;
}

#ifdef CALCULATOR_FILE_FAULTS
#include <impossible/file_test.h>

static void pause_write(im_file_tx_stage stage, const char *target, const char *part, void *user) {
    if (stage != *(const im_file_tx_stage *)user || !target || !part) return;
    /* The parent terminates this child inside the SDK call while it still owns the lock. */
    im_print("ready\n");
    im_thread_sleep_ms(10000);
}

static bool move_memory(StoreFile *file) {
    /* The parent holds the broken snapshot open without delete sharing for calibration.
     * The last two allocations in a refused move convert its source and destination. */
    Store *out = NULL;
    im_file_test_reset();
    CHECK(store_file_load(file, &out) == FILE_QUARANTINE_FAILED && !out);
    uint64_t calls = im_file_test_get_stats().read_alloc_calls;
    CHECK(calls >= 2 && calls <= UINT32_MAX);
    CHECK(im_print("ready\n"));
    char *data = NULL;
    size_t n = 0;
    CHECK(im_read_input(1, &data, &n) == IM_OK && n == 1);
    im_free(data);
    Store *prior = store_new();
    CHECK(prior);
    for (uint32_t i = 2; i; i--) {
        out = prior;
        im_file_test_reset();
        im_file_test_fail_next(IM_FILE_FAULT_READ_ALLOC, (uint32_t)calls - i);
        CHECK(store_file_load(file, &out) == FILE_NO_MEMORY && out == prior);
        CHECK(im_file_test_get_stats().read_alloc_calls == calls - i + 1);
        CHECK(store_file_save(file, prior) == FILE_RELOAD_REQUIRED);
    }
    store_free(prior);
    return true;
}

static bool inject(StoreFile *file, Store *s, const char *command) {
    static const struct {
        const char *option;
        im_file_tx_stage stage;
    } stops[] = {{"--created", IM_FILE_TX_AFTER_STAGE_CREATE},
                 {"--written", IM_FILE_TX_AFTER_WRITE_BEFORE_FLUSH},
                 {"--flushed", IM_FILE_TX_AFTER_FLUSH_BEFORE_REPLACE},
                 {"--published", IM_FILE_TX_AFTER_PUBLISH_BEFORE_RETURN}};
    for (size_t i = 0; i < sizeof stops / sizeof *stops; i++) {
        if (!im_equal(command, stops[i].option)) continue;
        im_file_tx_stage wanted = stops[i].stage;
        im_file_test_set_observer(pause_write, &wanted);
        store_file_save(file, s);
        im_file_test_reset();
        return false; /* Returning from the transaction means the interruption was missed. */
    }

    static const struct {
        const char *command;
        im_file_fault_kind kind;
    } cases[] = {
        {"--write", IM_FILE_FAULT_WRITE},         {"--zero", IM_FILE_FAULT_WRITE_ZERO},
        {"--disk-full", IM_FILE_FAULT_DISK_FULL}, {"--flush", IM_FILE_FAULT_FLUSH},
        {"--replace", IM_FILE_FAULT_REPLACE},     {"--abandon", IM_FILE_FAULT_ABANDON_BEFORE_REPLACE},
        {"--short", IM_FILE_FAULT_WRITE_SHORT},   {"--collision", IM_FILE_FAULT_STAGE_EXISTS},
        {"--oom", IM_FILE_FAULT_READ_ALLOC}};
    for (size_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        if (!im_equal(command, cases[i].command)) continue;
        im_file_fault_kind kind = cases[i].kind;
        im_file_test_reset();
        if (kind == IM_FILE_FAULT_READ_ALLOC) {
            /* The hook also counts path conversions. Target the final read buffer allocation. */
            Store *loaded = NULL;
            CHECK(store_file_load(file, &loaded) == FILE_LOADED);
            store_free(loaded);
            uint64_t calls = im_file_test_get_stats().read_alloc_calls;
            CHECK(calls && calls <= UINT32_MAX);
            im_file_test_fail_next(kind, (uint32_t)calls - 1);
            Store *prior = s;
            CHECK(store_file_load(file, &prior) == FILE_NO_MEMORY && prior == s);
            CHECK(store_file_save(file, s) == FILE_RELOAD_REQUIRED);
            CHECK(store_file_load(file, &loaded) == FILE_LOADED);
            store_free(loaded);
            im_file_test_fail_next(kind, (uint32_t)calls - 1);
            CHECK(store_file_save(file, s) == FILE_NO_MEMORY);
            CHECK(store_file_save(file, s) == FILE_RELOAD_REQUIRED);
            CHECK(store_file_load(file, &loaded) == FILE_LOADED);
            store_free(loaded);
            return true;
        }
        im_file_test_fail_next(kind, 0);
        FileStatus result = store_file_save(file, s);
        im_file_test_stats stats = im_file_test_get_stats();
        CHECK(stats.write_calls >= 1);
        if (kind == IM_FILE_FAULT_WRITE_SHORT) return result == FILE_SAVED && stats.write_calls >= 2;
        if (kind == IM_FILE_FAULT_STAGE_EXISTS) return result == FILE_SAVED && stats.collision_retries >= 1;
        CHECK(result == FILE_SAVE_FAILED);
        if (kind == IM_FILE_FAULT_DISK_FULL)
            return stats.disk_full_partial_bytes > 0 && !stats.flush_calls && !stats.replace_calls;
        CHECK(stats.flush_calls ==
              (kind == IM_FILE_FAULT_WRITE || kind == IM_FILE_FAULT_WRITE_ZERO ? 0u : 1u));
        return stats.replace_calls == (kind == IM_FILE_FAULT_REPLACE ? 1u : 0u);
    }
    return false;
}
#endif

/* Access is back, but edits, retries and the final save must still respect the failed load. */
static bool retry_read(StoreFile *file, Store *edited) {
    char *original = NULL;
    size_t size = 0;
    CHECK(im_read(file->path, STORE_MAX, &original, &size) == IM_OK);
    for (int i = 0; i < 3; i++) {
        if (i == 1) CHECK(!std_key(&edited->standard, STD_KEY_5));
        CHECK(store_file_save(file, edited) == FILE_RELOAD_REQUIRED);
        char *bytes = NULL;
        size_t length = 0;
        CHECK(im_read(file->path, STORE_MAX, &bytes, &length) == IM_OK);
        CHECK(length == size && !memcmp(bytes, original, size));
        im_free(bytes);
    }
    im_free(original);
    Store *loaded = NULL;
    CHECK(store_file_load(file, &loaded) == FILE_LOADED);
    CHECK(txt_eq(loaded->standard.display, "3"));
    CHECK(!std_key(&loaded->standard, STD_KEY_C) && !std_key(&loaded->standard, STD_KEY_7));
    CHECK(store_file_save(file, loaded) == FILE_SAVED);
    store_free(loaded);
    return true;
}

/* The test runner passes only paths in its fresh private directory. A single-byte
 * pipe barrier lets the parent choose the point at which the save may start. */
static int writer(StoreFile *file, const char *command) {
#ifdef CALCULATOR_FILE_FAULTS
    if (im_equal(command, "--move-memory")) return move_memory(file) ? 0 : 1;
#endif
    if (im_equal(command, "--check-busy")) {
        im_file_lock *lock = NULL;
        im_result result = im_file_lock_acquire(file->path, 0, &lock);
        im_file_lock_release(lock);
        return result == IM_BUSY ? 0 : 1;
    }
    if (im_equal(command, "--hold-lock")) {
        im_file_lock *lock = NULL;
        if (im_file_lock_acquire(file->path, 0, &lock) != IM_OK) return 1;
        im_print("ready\n");
        im_thread_sleep_ms(5000);
        im_file_lock_release(lock);
        return 1;
    }
    Store *s = NULL;
    FileStatus status = store_file_load(file, &s);
    if (im_equal(command, "--read-failure")) {
        if (s || status != FILE_UNREADABLE) return 1;
        s = store_new();
        if (!s) return 1;
    } else if (!s) {
        return (int)status + 10;
    }
    if (im_equal(command, "--load")) {
        im_print(s->standard.display);
        store_free(s);
        return (int)status;
    }
    if (im_equal(command, "--fail-memory")) {
        Store *prior = s;
        calc_fail_allocation(1, true);
        bool rejected = store_file_load(file, &s) == FILE_NO_MEMORY && s == prior;
        calc_fail_allocation(0, false);
        bool blocked = store_file_save(file, s) == FILE_RELOAD_REQUIRED;
        store_free(s);
        return rejected && blocked ? 0 : 1;
    }
    std_key(&s->standard, STD_KEY_C);
    std_key(&s->standard, im_equal(command, "--seven") ? STD_KEY_7 : STD_KEY_3);
#ifdef CALCULATOR_FILE_FAULTS
    if (!inject(file, s, command)) return 1;
#endif
    if (!im_print("ready\n")) return 1;
    char *data = NULL;
    size_t n = 0;
    if (im_read_input(1, &data, &n) != IM_OK || n != 1) return 1;
    bool hold = data[0] == 'k';
    im_free(data);
    if (im_equal(command, "--read-failure")) {
        bool recovered = retry_read(file, s);
        store_free(s);
        return recovered ? 0 : 1;
    }
    FileStatus saved = store_file_save(file, s);
    store_free(s);
#ifdef CALCULATOR_FILE_FAULTS
    if (im_equal(command, "--abandon") && im_file_test_get_stats().abandoned_cleaned != 1) return 1;
#endif
    if (hold && saved == FILE_SAVED) {
        im_print("saved\n");
        im_thread_sleep_ms(2500);
    }
    return saved == FILE_SAVED ? 0 : (int)saved + 10;
}

static bool places_ext(void) {
    Store *s = store_new();
    CHECK(s);
    uint8_t *plain = NULL;
    size_t plain_n = 0;
    CHECK(store_encode(s, &plain, &plain_n) == STORE_OK);
    Num v = num_parse("1435.2", 6);
    CHECK(memory_write_places(s->standard.memory, MEM_STORE, 0, &v, 0) == CALC_OK);
    CHECK(memory_write_places(s->standard.memory, MEM_STORE, 0, &v, 2) == CALC_OK);
    CHECK(history_add(&s->history, HISTORY_STANDARD, "1435.2", "1435.2", &v) == CALC_OK);
    CHECK(history_add(&s->history, HISTORY_STANDARD, "1435.20", "1435.2", &v) == CALC_OK);
    CHECK(history_set_places(&s->history, 0, 2));
    CHECK(memory_places(s->standard.memory, 0) == 2 && memory_places(s->standard.memory, 1) == 0);
    CHECK(history_get(&s->history, 0)->places == 2 && history_get(&s->history, 1)->places == 0);
    static const uint8_t extra[] = {42, 0, 0, 0, 2, 0, 0, 0, 17, 18};
    s->extensions = calc_alloc(sizeof extra);
    CHECK(s->extensions);
    memcpy(s->extensions, extra, sizeof extra);
    s->extension_size = sizeof extra;
    Store *t = cycle(s);
    CHECK(t && t->standard.memory->count == 2 && history_count(&t->history) == 2);
    CHECK(memory_places(t->standard.memory, 0) == 2 && memory_places(t->standard.memory, 1) == 0);
    CHECK(history_get(&t->history, 0)->places == 2 && history_get(&t->history, 1)->places == 0);
    CHECK(t->extension_size == sizeof extra && !memcmp(t->extensions, extra, sizeof extra));
    uint8_t *bytes = NULL;
    size_t n = 0;
    CHECK(store_encode(s, &bytes, &n) == STORE_OK);
    /* Corrupt length of EXT_PLACES (last block: tag(4), len(4), payload(4)). */
    bytes[n - 8] = 3;
    seal(bytes, n);
    Store *out = s;
    CHECK(store_decode(bytes, n, &out) == STORE_DAMAGED && out == s);
    bytes[n - 8] = 4;
    /* Value above NUM_SHOWN_DIGITS must fail. */
    bytes[n - 1] = NUM_SHOWN_DIGITS + 1;
    seal(bytes, n);
    CHECK(store_decode(bytes, n, &out) == STORE_DAMAGED && out == s);
    bytes[n - 1] = 0;
    /* Duplicate EXT_PLACES block must fail. */
    uint8_t *dup = calc_alloc(n + 12);
    CHECK(dup);
    memcpy(dup, bytes, n);
    memcpy(dup + n, bytes + n - 12, 12);
    seal(dup, n + 12);
    CHECK(store_decode(dup, n + 12, &out) == STORE_DAMAGED && out == s);
    calc_free(dup);
    calc_free(bytes);
    calc_free(plain);
    num_free(&v);
    store_free(t);
    store_free(s);
    return true;
}

static bool scientific_unfinished_store(void) {
    Store *s = store_new();
    CHECK(s);
    sci_set_angle(&s->scientific, ANGLE_RAD);
    sci_insert(&s->scientific, "π+sin(30+");
    CHECK(sci_equals(&s->scientific) == CALC_UNFINISHED);
    s->caret = s->scientific.caret;
    Store *t = cycle(s);
    CHECK(t && t->scientific.error == CALC_UNFINISHED && !t->scientific.finished);
    CHECK(t->scientific.angle == ANGLE_RAD && t->scientific.caret == s->scientific.caret &&
          t->caret == s->scientific.caret);
    CHECK(t->scientific.has_error_pos && t->scientific.error_pos == s->scientific.error_pos);
    CHECK(txt_eq(t->scientific.text, "π+sin(30+") &&
          txt_eq(t->scientific.display, calc_error_text(CALC_UNFINISHED)));
    store_free(t);
    /* Distinct mid-expression caret edit after reload (sci_insert_at vs append sci_insert). */
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "2+4");
    sci_set_caret(&s->scientific, 1);
    t = cycle(s);
    CHECK(t && t->scientific.caret == 1 && t->caret == 1);
    sci_insert_at(&t->scientific, "0");
    CHECK(txt_eq(t->scientific.text, "20+4") && sci_equals(&t->scientific) == CALC_OK &&
          txt_eq(t->scientific.display, "24"));
    store_free(t);
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "0/0");
    CHECK(sci_equals(&s->scientific) == CALC_DIV_ZERO);
    sci_set_caret(&s->scientific, 2);
    t = cycle(s);
    CHECK(t && t->scientific.error == CALC_DIV_ZERO && !t->scientific.finished);
    CHECK(t->scientific.has_error_pos && t->scientific.caret == 2 &&
          txt_eq(t->scientific.display, calc_error_text(CALC_DIV_ZERO)));
    store_free(t);
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "sin(30+)");
    CHECK(sci_equals(&s->scientific) == CALC_SYNTAX);
    sci_set_caret(&s->scientific, 2);
    t = cycle(s);
    CHECK(t && t->scientific.error == CALC_SYNTAX && !t->scientific.finished);
    CHECK(t->scientific.has_error_pos && t->scientific.caret == 2 &&
          txt_eq(t->scientific.display, calc_error_text(CALC_SYNTAX)));
    store_free(t);
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "sqrt(-1)");
    CHECK(sci_equals(&s->scientific) == CALC_INVALID);
    sci_set_caret(&s->scientific, 2);
    t = cycle(s);
    CHECK(t && t->scientific.error == CALC_INVALID && !t->scientific.finished);
    CHECK(t->scientific.has_error_pos && t->scientific.caret == 2 &&
          txt_eq(t->scientific.display, calc_error_text(CALC_INVALID)));
    store_free(t);
    /* Round 1 #6: reopened finished expression keeps display consistent with restored ans and round-trips. */
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "5");
    CHECK(sci_equals(&s->scientific) == CALC_OK);
    sci_insert(&s->scientific, "ans+2");
    CHECK(sci_equals(&s->scientific) == CALC_OK && txt_eq(s->scientific.display, "7"));
    sci_reopen(&s->scientific);
    sci_move_caret(&s->scientific, -1);
    t = cycle(s);
    CHECK(t && !t->scientific.finished && txt_eq(t->scientific.text, "ans+2") &&
          txt_eq(t->scientific.display, "5") && t->scientific.caret == 4);
    store_free(t);

    /* Round 1 #7: finished expression preserves prev_ans/prev_angle via EXT_SCI_PREV alongside EXT_PLACES and
     * unknown extensions, and rejects duplicate/trailing/unfinished EXT_SCI_PREV cleanly. */
    sci_clear(&s->scientific);
    sci_set_angle(&s->scientific, ANGLE_RAD);
    sci_insert(&s->scientific, "5");
    CHECK(sci_equals(&s->scientific) == CALC_OK);
    sci_insert(&s->scientific, "ans+2");
    CHECK(sci_equals(&s->scientific) == CALC_OK && txt_eq(s->scientific.display, "7"));
    Num mv = num_from_i64(42);
    CHECK(!memory_write(s->standard.memory, MEM_STORE, 0, &mv));
    num_free(&mv);
    CHECK(memory_set_places(s->standard.memory, 0, 2));
    static const uint8_t unk_ext[] = {99, 0, 0, 0, 2, 0, 0, 0, 0xAB, 0xCD};
    calc_free(s->extensions);
    s->extensions = calc_alloc(sizeof unk_ext);
    CHECK(s->extensions);
    memcpy(s->extensions, unk_ext, sizeof unk_ext);
    s->extension_size = sizeof unk_ext;
    t = cycle(s);
    CHECK(t && t->scientific.finished && t->scientific.has_prev_ans && t->scientific.prev_angle == ANGLE_RAD);
    CHECK(t->extension_size == sizeof unk_ext && !memcmp(t->extensions, unk_ext, sizeof unk_ext));
    CHECK(memory_places(t->standard.memory, 0) == 2);
    sci_reopen(&t->scientific);
    sci_backspace_at(&t->scientific);
    sci_insert_at(&t->scientific, "3");
    CHECK(sci_equals(&t->scientific) == CALC_OK && txt_eq(t->scientific.display, "8"));
    store_free(t);
    /* Corrupt EXT_SCI_PREV cases: trailing byte, duplicate block, and present when !finished. */
    uint8_t *enc = NULL;
    size_t enc_n = 0;
    CHECK(store_encode(s, &enc, &enc_n) == STORE_OK);
    size_t scp_off = 0, scp_len = 0;
    /* EXT_SCI_PREV is appended at the end of the encoded blob. */
    for (size_t i = 16; i + 8 <= enc_n; i++) {
        uint32_t tag = (uint32_t)enc[i] | ((uint32_t)enc[i + 1] << 8) | ((uint32_t)enc[i + 2] << 16) |
                       ((uint32_t)enc[i + 3] << 24);
        uint32_t len = (uint32_t)enc[i + 4] | ((uint32_t)enc[i + 5] << 8) | ((uint32_t)enc[i + 6] << 16) |
                       ((uint32_t)enc[i + 7] << 24);
        if (tag == 0x53435031u && i + 8 + len == enc_n) {
            scp_off = i;
            scp_len = len;
            break;
        }
    }
    CHECK(scp_off > 0 && scp_len > 0);
    Store *bad_out = NULL;
    uint8_t *bad_trail = calc_alloc(enc_n + 1);
    CHECK(bad_trail);
    memcpy(bad_trail, enc, enc_n);
    bad_trail[enc_n] = 0;
    put(bad_trail + scp_off + 4, (uint32_t)(scp_len + 1));
    seal(bad_trail, enc_n + 1);
    CHECK(store_decode(bad_trail, enc_n + 1, &bad_out) == STORE_DAMAGED && !bad_out);
    calc_free(bad_trail);
    uint8_t *bad_dup = calc_alloc(enc_n + 8 + scp_len);
    CHECK(bad_dup);
    memcpy(bad_dup, enc, enc_n);
    memcpy(bad_dup + enc_n, enc + scp_off, 8 + scp_len);
    seal(bad_dup, enc_n + 8 + scp_len);
    CHECK(store_decode(bad_dup, enc_n + 8 + scp_len, &bad_out) == STORE_DAMAGED && !bad_out);
    calc_free(bad_dup);
    calc_free(enc);
    /* Present when !finished must be rejected. */
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "2+3");
    enc = NULL;
    enc_n = 0;
    CHECK(store_encode(s, &enc, &enc_n) == STORE_OK);
    uint8_t *bad_unfin = calc_alloc(enc_n + 12);
    CHECK(bad_unfin);
    memcpy(bad_unfin, enc, enc_n);
    put(bad_unfin + enc_n, 0x53435031u);
    put(bad_unfin + enc_n + 4, 4);
    put(bad_unfin + enc_n + 8, 0);
    seal(bad_unfin, enc_n + 12);
    CHECK(store_decode(bad_unfin, enc_n + 12, &bad_out) == STORE_DAMAGED && !bad_out);
    calc_free(bad_unfin);
    calc_free(enc);
    calc_free(s->extensions);
    s->extensions = NULL;
    s->extension_size = 0;

    /* Round-trip every Scientific diagnostic category with unchanged v1 display ("Syntax error"). */
    static const struct { const char *expr; int err; SciDiagKind kind; const char *msg; } diag_cases[] = {
        {"sin(30+)", CALC_SYNTAX, SCI_DIAG_MISSING_OPERAND, "Enter a number after +"},
        {"sin(30+", CALC_UNFINISHED, SCI_DIAG_MISSING_OPERAND, "Enter a number after +"},
        {"sin(", CALC_SYNTAX, SCI_DIAG_MISSING_OPERAND, "Enter a value for sin()"},
        {"sin()", CALC_SYNTAX, SCI_DIAG_WRONG_ARGC, "sin expects 1 argument"},
        {"foo(1)", CALC_SYNTAX, SCI_DIAG_UNKNOWN_FUNCTION, "Unknown function: foo"},
        {"sin(1,2)", CALC_SYNTAX, SCI_DIAG_WRONG_ARGC, "sin expects 1 argument"},
        {"root(8,3,2)", CALC_SYNTAX, SCI_DIAG_WRONG_ARGC, "root expects 2 arguments"},
        {"sqrt(-1)", CALC_INVALID, SCI_DIAG_INVALID_DOMAIN, "sqrt requires value \xE2\x89\xA5 0"},
        {"ln(0)", CALC_INVALID, SCI_DIAG_INVALID_DOMAIN, "ln requires value > 0"},
        {"asin(2)", CALC_INVALID, SCI_DIAG_INVALID_DOMAIN, "asin requires \xE2\x88\x92""1 to 1"},
        {"(-1)!", CALC_INVALID, SCI_DIAG_INVALID_DOMAIN, "Factorial requires whole number \xE2\x89\xA5 0"},
        {"root(8,0)", CALC_INVALID, SCI_DIAG_INVALID_DOMAIN, "root degree cannot be 0"},
        {"(-2)^0.5", CALC_INVALID, SCI_DIAG_INVALID_DOMAIN, "Negative base needs integer power"},
        {"1/0", CALC_DIV_ZERO, SCI_DIAG_NONE, "Cannot divide by zero"},
    };
    for (size_t i = 0; i < sizeof diag_cases / sizeof diag_cases[0]; i++) {
        sci_clear(&s->scientific);
        sci_insert(&s->scientific, diag_cases[i].expr);
        CHECK(sci_equals(&s->scientific) == diag_cases[i].err);
        s->caret = s->scientific.caret;
        CHECK(txt_eq(s->scientific.display, calc_error_text(diag_cases[i].err)));
        char before_msg[128], after_msg[128];
        sci_diag_format(&s->scientific.error_diag, s->scientific.error, before_msg, sizeof before_msg);
        CHECK(txt_eq(before_msg, diag_cases[i].msg));
        t = cycle(s);
        CHECK(t && t->scientific.error == diag_cases[i].err);
        CHECK(t->scientific.error_diag.kind == diag_cases[i].kind);
        CHECK(t->scientific.error_diag.has_span == s->scientific.error_diag.has_span);
        CHECK(t->scientific.error_diag.span_start == s->scientific.error_diag.span_start &&
              t->scientific.error_diag.span_end == s->scientific.error_diag.span_end);
        CHECK(txt_eq(t->scientific.display, calc_error_text(diag_cases[i].err)));
        sci_diag_format(&t->scientific.error_diag, t->scientific.error, after_msg, sizeof after_msg);
        CHECK(txt_eq(after_msg, diag_cases[i].msg));
        store_free(t);
    }

    /* Non-reproducible diagnostic fallback: forced CALC_MEMORY during load handles OOM cleanly without leaking,
     * and v1 CALC_SYNTAX payload with display "Syntax error" reconstructs SCI_DIAG_MISSING_OPERAND. */
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "sqrt(-1)");
    CHECK(sci_equals(&s->scientific) == CALC_INVALID);
    s->caret = s->scientific.caret;
    uint8_t *diag_enc = NULL;
    size_t diag_n = 0;
    CHECK(store_encode(s, &diag_enc, &diag_n) == STORE_OK);
    Store *reloaded = NULL;
    CHECK(store_decode(diag_enc, diag_n, &reloaded) == STORE_OK && reloaded);
    CHECK(reloaded->scientific.error_diag.kind == SCI_DIAG_INVALID_DOMAIN);
    store_free(reloaded);
    for (int fail = 1; fail <= 6; fail++) {
        Store *oom_t = NULL;
        calc_fail_allocation(fail, true);
        int st = store_decode(diag_enc, diag_n, &oom_t);
        calc_fail_allocation(0, false);
        if (st == STORE_OK) {
            CHECK(oom_t);
            store_free(oom_t);
        } else {
            CHECK(!oom_t);
        }
    }
    calc_free(diag_enc);

    /* Older v1 error mismatch (persisted CALC_DIV_ZERO on sin(1,1/0), which current parser classifies as CALC_SYNTAX):
     * store_decode must succeed, keep persisted error/text/caret/display, and leave error_diag empty. */
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "sin(1,1/0)");
    s->scientific.finished = false;
    s->scientific.error = CALC_DIV_ZERO;
    s->scientific.caret = 7;
    s->scientific.has_error_pos = false;
    memset(&s->scientific.error_diag, 0, sizeof s->scientific.error_diag);
    txt_set(s->scientific.display, sizeof s->scientific.display, calc_error_text(CALC_DIV_ZERO));
    s->caret = 7;
    t = cycle(s);
    CHECK(t && t->scientific.error == CALC_DIV_ZERO && !t->scientific.has_error_pos &&
          t->scientific.error_diag.kind == SCI_DIAG_NONE && txt_eq(t->scientific.text, "sin(1,1/0)") &&
          t->scientific.caret == 7 && txt_eq(t->scientific.display, calc_error_text(CALC_DIV_ZERO)));
    store_free(t);

    /* Deterministic reconstruction OOM fallback: sweep allocation failures during store_decode of a saved
     * CALC_SYNTAX error, proving at least one failure hits STORE_OK with fallback (SCI_DIAG_NONE, !has_error_pos,
     * unchanged text/caret/display "Syntax error"), and clearing OOM retries cleanly. */
    sci_clear(&s->scientific);
    sci_insert(&s->scientific, "sin(30+)+2^3");
    CHECK(sci_equals(&s->scientific) == CALC_SYNTAX && txt_eq(s->scientific.display, "Syntax error"));
    s->caret = s->scientific.caret;
    uint8_t *syn_enc = NULL;
    size_t syn_n = 0;
    CHECK(store_encode(s, &syn_enc, &syn_n) == STORE_OK);
    Store *syn_t = NULL;
    calc_fail_allocation(0, false);
    CHECK(store_decode(syn_enc, syn_n, &syn_t) == STORE_OK && syn_t);
    long total_allocs = calc_allocation_count();
    CHECK(total_allocs > 0);
    CHECK(syn_t->scientific.error == CALC_SYNTAX && txt_eq(syn_t->scientific.display, "Syntax error"));
    CHECK(syn_t->scientific.error_diag.kind == SCI_DIAG_MISSING_OPERAND && syn_t->scientific.has_error_pos);
    store_free(syn_t);
    int hit_fallback = 0;
    for (long fail = 1; fail <= total_allocs; fail++) {
        Store *oom_t = NULL;
        calc_fail_allocation(fail, false);
        int st = store_decode(syn_enc, syn_n, &oom_t);
        calc_fail_allocation(0, false);
        if (st == STORE_OK) {
            CHECK(oom_t && oom_t->scientific.error == CALC_SYNTAX &&
                  txt_eq(oom_t->scientific.text, "sin(30+)+2^3") && oom_t->scientific.caret == 7 &&
                  txt_eq(oom_t->scientific.display, "Syntax error"));
            if (oom_t->scientific.error_diag.kind == SCI_DIAG_NONE && !oom_t->scientific.has_error_pos)
                hit_fallback++;
            store_free(oom_t);
        } else {
            CHECK(!oom_t);
        }
    }
    CHECK(hit_fallback > 0);
    syn_t = NULL;
    CHECK(store_decode(syn_enc, syn_n, &syn_t) == STORE_OK && syn_t);
    CHECK(syn_t->scientific.error == CALC_SYNTAX && txt_eq(syn_t->scientific.display, "Syntax error"));
    CHECK(syn_t->scientific.error_diag.kind == SCI_DIAG_MISSING_OPERAND && syn_t->scientific.has_error_pos);
    store_free(syn_t);
    calc_free(syn_enc);

    store_free(s);
    return true;
}

static uint32_t ps_crc(const uint8_t *p, size_t n) {
    uint32_t crc = UINT32_MAX;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

static void ps_put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void ps_resign(uint8_t *buf, size_t len) {
    ps_put_u32(buf + 8, (uint32_t)len);
    ps_put_u32(buf + 12, ps_crc(buf + 16, len - 16));
}

static bool prog_shift_ext(void) {
    Store *s = store_new();
    CHECK(s && !s->prog_shift_arith && !s->prog_rotate_carry);

    /* Default (false, false) omits EXT_PROG_SHIFT and equals a fresh encode. */
    uint8_t *def = NULL;
    size_t def_n = 0;
    CHECK(store_encode(s, &def, &def_n) == STORE_OK && def && def_n >= 16);
    static const uint8_t psh_tag[4] = {0x31, 0x48, 0x53, 0x50};
    for (size_t i = 16; i + 4 <= def_n; i++) {
        CHECK(memcmp(def + i, psh_tag, 4) != 0);
    }

    /* Absent-tag v1 payload decodes to (false, false). */
    Store *leg = NULL;
    CHECK(store_decode(def, def_n, &leg) == STORE_OK && leg);
    CHECK(!leg->prog_shift_arith && !leg->prog_rotate_carry);
    store_free(leg);

    /* All 4 combinations round-trip, and reverting (true,true)->(false,false) matches def byte-for-byte. */
    for (int mask = 0; mask < 4; mask++) {
        s->prog_shift_arith = (mask & 1) != 0;
        s->prog_rotate_carry = (mask & 2) != 0;
        uint8_t *enc = NULL;
        size_t enc_n = 0;
        CHECK(store_encode(s, &enc, &enc_n) == STORE_OK);
        if (mask == 0) {
            CHECK(enc_n == def_n && memcmp(enc, def, def_n) == 0);
        } else {
            CHECK(enc_n == def_n + 9);
            uint32_t tag = (uint32_t)enc[def_n] | ((uint32_t)enc[def_n + 1] << 8) |
                           ((uint32_t)enc[def_n + 2] << 16) | ((uint32_t)enc[def_n + 3] << 24);
            uint32_t len = (uint32_t)enc[def_n + 4] | ((uint32_t)enc[def_n + 5] << 8) |
                           ((uint32_t)enc[def_n + 6] << 16) | ((uint32_t)enc[def_n + 7] << 24);
            CHECK(tag == 0x50534831u && len == 1 && enc[def_n + 8] == (uint8_t)mask);
        }
        Store *rt = NULL;
        CHECK(store_decode(enc, enc_n, &rt) == STORE_OK && rt);
        CHECK(rt->prog_shift_arith == s->prog_shift_arith && rt->prog_rotate_carry == s->prog_rotate_carry);
        CHECK(rt->extension_size == 0);
        store_free(rt);
        calc_free(enc);
    }
    s->prog_shift_arith = false;
    s->prog_rotate_carry = false;
    uint8_t *rev = NULL;
    size_t rev_n = 0;
    CHECK(store_encode(s, &rev, &rev_n) == STORE_OK && rev_n == def_n && memcmp(rev, def, def_n) == 0);
    calc_free(rev);

    /* Reject invalid values (4, 255), wrong lengths (0, 2), and duplicate EXT_PROG_SHIFT. */
    uint8_t *bad = calc_alloc(def_n + 32);
    CHECK(bad);
    Store *out = NULL;
    uint8_t bad_vals[2] = {4, 255};
    for (int i = 0; i < 2; i++) {
        memcpy(bad, def, def_n);
        ps_put_u32(bad + def_n, 0x50534831u);
        ps_put_u32(bad + def_n + 4, 1);
        bad[def_n + 8] = bad_vals[i];
        ps_resign(bad, def_n + 9);
        out = NULL;
        CHECK(store_decode(bad, def_n + 9, &out) == STORE_DAMAGED && !out);
    }
    /* Wrong length 0 */
    memcpy(bad, def, def_n);
    ps_put_u32(bad + def_n, 0x50534831u);
    ps_put_u32(bad + def_n + 4, 0);
    ps_resign(bad, def_n + 8);
    CHECK(store_decode(bad, def_n + 8, &out) == STORE_DAMAGED && !out);
    /* Wrong length 2 */
    memcpy(bad, def, def_n);
    ps_put_u32(bad + def_n, 0x50534831u);
    ps_put_u32(bad + def_n + 4, 2);
    bad[def_n + 8] = 1;
    bad[def_n + 9] = 0;
    ps_resign(bad, def_n + 10);
    CHECK(store_decode(bad, def_n + 10, &out) == STORE_DAMAGED && !out);
    /* Duplicate tag */
    memcpy(bad, def, def_n);
    ps_put_u32(bad + def_n, 0x50534831u);
    ps_put_u32(bad + def_n + 4, 1);
    bad[def_n + 8] = 1;
    ps_put_u32(bad + def_n + 9, 0x50534831u);
    ps_put_u32(bad + def_n + 13, 1);
    bad[def_n + 17] = 2;
    ps_resign(bad, def_n + 18);
    CHECK(store_decode(bad, def_n + 18, &out) == STORE_DAMAGED && !out);
    calc_free(bad);

    /* Reject EXT_PROG_SHIFT smuggled inside opaque extensions on encode. */
    uint8_t *opaque = calc_alloc(9);
    CHECK(opaque);
    ps_put_u32(opaque, 0x50534831u);
    ps_put_u32(opaque + 4, 1);
    opaque[8] = 1;
    s->extensions = opaque;
    s->extension_size = 9;
    uint8_t *tmp = NULL;
    size_t tmp_n = 0;
    CHECK(store_encode(s, &tmp, &tmp_n) == STORE_DAMAGED && !tmp);
    calc_free(opaque);

    /* Reject STORE_EXTENSIONS budget overflow (STORE_LIMIT). */
    size_t full_n = STORE_EXTENSIONS;
    uint8_t *full = calc_alloc(full_n);
    CHECK(full);
    memset(full, 0, full_n);
    ps_put_u32(full, 0x4F544831u); /* unknown opaque tag */
    ps_put_u32(full + 4, (uint32_t)(full_n - 8));
    s->extensions = full;
    s->extension_size = full_n;
    s->prog_shift_arith = true;
    CHECK(store_encode(s, &tmp, &tmp_n) == STORE_LIMIT && !tmp);
    s->extensions = NULL;
    s->extension_size = 0;
    calc_free(full);

    calc_free(def);
    store_free(s);
    CHECK(calc_live_bytes() == 0);
    return true;
}

int im_main(void) {
    int argc = 0;
    char **args = im_args(&argc);
    if (!args) return 1;
    int result = 1;
    if (argc == 3) {
        StoreFile file = {0};
        if (store_file_open(&file) == FILE_OPENED && im_equal(file.path, args[2]))
            result = writer(&file, args[1]);
        store_file_close(&file);
    } else if (argc == 1) {
        result = repeated_error() && lists() && resume() && converter() && refusal() && places_ext() &&
                         scientific_unfinished_store() && prog_shift_ext()
                     ? 0
                     : 1;
    }
    im_args_free(args);
    return result;
}
