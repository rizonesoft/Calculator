#include "standard.h"
#include "../engine/text.h"
#include <impossible/clipboard.h>
#include <impossible/win_host.h>

enum { RAW_CAP = DISPLAY_DIGITS * 2 + 33, TEXT_CAP = RAW_CAP * 22 };

static bool take(const char **p, const char *end, const char *token) {
    size_t len = txt_len(token);
    if (!len || len > (size_t)(end - *p) || memcmp(*p, token, len)) return false;
    *p += len;
    return true;
}

/* Pick a ratio delimiter distinct from the user's decimal and grouping marks. */
static const char *ratio_mark(const im_number_format *f) {
    const char *marks[] = {"/", "⁄", "∕"};
    for (size_t i = 0; i < 2; i++)
        if (!txt_eq(f->decimal_sep, marks[i]) && !txt_eq(f->grouping_sep, marks[i])) return marks[i];
    return marks[2];
}

/* Validate grouping from the left, then require the last group to have the primary width. */
static int regional(const im_number_format *f, const char *p, size_t len, Num *out) {
    char raw[RAW_CAP];
    const char *end = p + len;
    size_t used = 0, run = 0;
    bool grouped = false, whole = true;
    while (p < end) {
        if (used == sizeof raw) return CALC_OVERFLOW;
        int d = 0;
        while (d < 10 && !take(&p, end, f->digits[d])) d++;
        if (d < 10 || (*p >= '0' && *p <= '9')) {
            raw[used++] = d < 10 ? (char)('0' + d) : *p++;
            run++;
            continue;
        }
        if ((!used || raw[used-1] == 'e' || raw[used-1] == 'E') &&
            (take(&p, end, f->negative_sign) || take(&p, end, "−"))) {
            raw[used++] = '-';
            continue;
        }
        if (whole && !txt_eq(f->decimal_sep, f->grouping_sep) && take(&p, end, f->grouping_sep)) {
            if (!run || !f->primary_group || (grouped ? run != f->secondary_group :
                f->secondary_group && run > f->secondary_group)) return CALC_SYNTAX;
            run = 0;
            grouped = true;
            continue;
        }
        if (whole && grouped && run != f->primary_group) return CALC_SYNTAX;
        if (take(&p, end, f->decimal_sep)) raw[used++] = '.';
        else if (take(&p, end, ratio_mark(f))) raw[used++] = '/';
        else if (*p == '+' || *p == '-') {
            raw[used++] = *p++;
            continue;
        } else if (*p == 'e' || *p == 'E' || *p == '/') raw[used++] = *p++;
        else return CALC_SYNTAX;
        whole = false;
    }
    if (whole && grouped && run != f->primary_group) return CALC_SYNTAX;
    return display_read_exchange(raw, used, out);
}

static int format_raw_regional(const im_number_format *f, const char *raw, char **text) {
    size_t cap = txt_len(raw) * sizeof f->decimal_sep + 1;
    *text = calc_alloc(cap);
    if (!*text) return CALC_MEMORY;
    size_t used = 0;
    for (const char *p = raw; *p; p++) {
        const char *part = *p == '-' ? f->negative_sign : *p == '.' ? f->decimal_sep :
                           *p == '/' ? ratio_mark(f) : f->digits[*p - '0'];
        size_t len = txt_len(part);
        memcpy(*text + used, part, len);
        used += len;
    }
    (*text)[used] = 0;
    return CALC_OK;
}

static int copy_text(Calculator *a, char **text) {
    char raw[RAW_CAP];
    if (a->page == PROGRAMMER_PAGE) {
        if (a->prog.error) return a->prog.error;
        *text = calc_alloc(512);
        if (!*text) return CALC_MEMORY;
        programmer_format_copy(&a->format, &a->prog, a->prog.base, *text, 512);
        return CALC_OK;
    }
    if (a->page == SCIENTIFIC_PAGE) {
        if (!a->sci.finished) {
            size_t cap = a->sci.length * 22 + 1;
            *text = calc_alloc(cap);
            if (!*text) return CALC_MEMORY;
            scientific_format_expr(&a->format, a->sci.text, a->sci.length, *text, cap, NULL);
            return CALC_OK;
        }
        int err = display_exchange(&a->sci.ans, raw, sizeof raw);
        if (err) return err;
        return format_raw_regional(&a->format, raw, text);
    }
    Standard *s = &a->calc;
    if (s->entering) txt_set(raw, sizeof raw, s->entry);
    else {
        int err = display_exchange(&s->cur, raw, sizeof raw);
        if (err) return err;
    }
    return format_raw_regional(&a->format, raw, text);
}

static bool has_control(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c == 127) return true;
    }
    return false;
}

static volatile int32_t g_clip_workers_live = 0;

int calculator_clip_workers_live(void) {
    return (int)__atomic_load_n(&g_clip_workers_live, __ATOMIC_ACQUIRE);
}

struct ClipJob {
    volatile int32_t refs;
    volatile int32_t cancel; /* monotonic 0 -> 1 */
    struct ClipJob *next_cancelled;
    bool paste;
    uint32_t expected_seq;
    char *copy_text;
    size_t copy_len;
    char *paste_text;
    bool (*try_set)(im_window *, const char *, size_t, uint32_t, const volatile int32_t *, bool *);
    bool (*try_get)(im_window *, uint32_t, size_t, char *, size_t, size_t *, const volatile int32_t *);
    im_clipboard_error (*last_err)(void);
    bool done, ok, committed;
    bool feedback_on_cancel;
    im_clipboard_error err;
    size_t out_len;
};

struct ClipWorker {
    volatile int32_t refs; /* starts at 2: UI + worker */
    im_mutex lock;
    im_cond work_cv;
    im_cond done_cv;
    im_thread *thread;
    bool stop;
    bool busy;
    ClipJob *queued;
    char *paste_buf;
    im_status (*cond_wait_ms)(im_cond *, im_mutex *, uint32_t);
    im_status (*detach_thread)(im_thread **);
};

static void clip_job_release(ClipJob *j) {
    if (j && __atomic_sub_fetch(&j->refs, 1, __ATOMIC_ACQ_REL) == 0) {
        calc_free(j->copy_text);
        calc_free(j->paste_text);
        calc_free(j);
    }
}

static void clip_worker_release(ClipWorker *w) {
    if (w && __atomic_sub_fetch(&w->refs, 1, __ATOMIC_ACQ_REL) == 0) {
        if (w->thread && w->detach_thread) (void)w->detach_thread(&w->thread);
        calc_free(w->paste_buf);
        im_cond_destroy(&w->done_cv);
        im_cond_destroy(&w->work_cv);
        im_mutex_destroy(&w->lock);
        calc_free(w);
    }
}

static void clip_worker_main(IM_CONTEXT void *ctx) {
    ClipWorker *w = ctx;
    for (;;) {
        im_mutex_lock(&w->lock);
        while (!w->stop && !w->queued) im_cond_wait(&w->work_cv, &w->lock);
        if (w->stop && !w->queued) {
            im_mutex_unlock(&w->lock);
            break;
        }
        ClipJob *job = w->queued;
        w->queued = NULL;
        w->busy = true;
        im_mutex_unlock(&w->lock);

        bool ok = false;
        bool committed = false;
        size_t out_len = 0;
        im_clipboard_error err = IM_CLIPBOARD_OK;
        if (job->paste) {
            if (!w->paste_buf) w->paste_buf = calc_alloc(TEXT_CAP);
            if (!w->paste_buf) {
                err = IM_CLIPBOARD_ERR_OUT_OF_MEMORY;
            } else {
                ok = job->try_get(NULL, job->expected_seq, TEXT_CAP - 1, w->paste_buf, TEXT_CAP, &out_len, &job->cancel);
                err = job->last_err();
                if (ok) {
                    char *copy = calc_alloc(out_len + 1);
                    if (!copy) {
                        ok = false;
                        err = IM_CLIPBOARD_ERR_OUT_OF_MEMORY;
                    } else {
                        if (out_len) memcpy(copy, w->paste_buf, out_len);
                        copy[out_len] = 0;
                        job->paste_text = copy;
                    }
                }
            }
        } else {
            ok = job->try_set(NULL, job->copy_text, job->copy_len, job->expected_seq, &job->cancel, &committed);
            err = job->last_err();
        }

        im_mutex_lock(&w->lock);
        job->ok = ok;
        job->committed = committed;
        job->out_len = out_len;
        job->err = err;
        job->done = true;
        w->busy = false;
        im_cond_signal(&w->done_cv);
        im_mutex_unlock(&w->lock);
        clip_job_release(job);
    }
    __atomic_sub_fetch(&g_clip_workers_live, 1, __ATOMIC_ACQ_REL);
    clip_worker_release(w);
}

static ClipWorker *ensure_clip_worker(Calculator *a, im_clipboard_error *out_err) {
    if (a->clip_worker) return a->clip_worker;
    ClipWorker *w = calc_alloc(sizeof *w);
    if (!w) {
        if (out_err) *out_err = IM_CLIPBOARD_ERR_OUT_OF_MEMORY;
        return NULL;
    }
    *w = (ClipWorker){.refs = 2, .lock = IM_MUTEX_INIT, .work_cv = IM_COND_INIT, .done_cv = IM_COND_INIT,
                      .cond_wait_ms = a->clip_cond_wait_ms ? a->clip_cond_wait_ms : im_cond_wait_ms,
                      .detach_thread = a->clip_detach_thread ? a->clip_detach_thread : im_thread_detach};
    __atomic_add_fetch(&g_clip_workers_live, 1, __ATOMIC_ACQ_REL);
    im_status st = a->clip_start_thread(&w->thread, clip_worker_main, w);
    if (st != IM_STATUS_OK) {
        __atomic_sub_fetch(&g_clip_workers_live, 1, __ATOMIC_ACQ_REL);
        im_cond_destroy(&w->done_cv);
        im_cond_destroy(&w->work_cv);
        im_mutex_destroy(&w->lock);
        calc_free(w);
        if (out_err) *out_err = IM_CLIPBOARD_ERR_SYSTEM;
        return NULL;
    }
    a->clip_worker = w;
    return w;
}

static const char *copy_error_message(im_clipboard_error err) {
    return err == IM_CLIPBOARD_ERR_LOST ? "Clipboard cleared; copy failed. Try again."
                                        : "Copy failed. Try again.";
}

static bool use_native_worker(const Calculator *a) {
    bool custom_try = (a->clip_try_set && a->clip_try_set != im_clipboard_try_set_text_if_seq) ||
                      (a->clip_try_get && a->clip_try_get != im_clipboard_try_get_text_bounded);
    if (custom_try) return true;
    return a->default_clip_set && a->default_clip_get &&
           a->host.clipboard_set_utf8 == a->default_clip_set &&
           a->host.clipboard_get_utf8 == a->default_clip_get &&
           a->clipboard_error == im_clipboard_last_error;
}

static ClipPasteSnap capture_paste_snap(const Calculator *a) {
    return (ClipPasteSnap){
        .page = a->page,
        .revision = a->revision,
        .sci_caret = a->sci.caret,
        .sci_length = a->sci.length,
        .sci_angle = a->sci.angle,
        .sci_finished = a->sci.finished,
        .prog_base = a->prog.base,
        .prog_bits = a->prog.bits,
        .prog_signed = a->prog.is_signed,
        .prog_bits_view = a->prog_ui.bits_view,
        .prog_value = a->prog.value,
        .list_gen = a->list_gen,
    };
}

static bool paste_snap_matches(const Calculator *a, const ClipPasteSnap *s) {
    if (a->page != s->page || a->revision != s->revision || a->list_gen != s->list_gen) return false;
    if (a->page == SCIENTIFIC_PAGE) {
        return a->sci.caret == s->sci_caret && a->sci.length == s->sci_length &&
               a->sci.angle == s->sci_angle && a->sci.finished == s->sci_finished;
    }
    if (a->page == PROGRAMMER_PAGE) {
        return a->prog.base == s->prog_base && a->prog.bits == s->prog_bits &&
               a->prog.is_signed == s->prog_signed && a->prog_ui.bits_view == s->prog_bits_view &&
               a->prog.value == s->prog_value;
    }
    return true;
}

static void track_cancelled_copy(Calculator *a, ClipJob *job) {
    if (!job || job->paste) {
        clip_job_release(job);
        return;
    }
    job->next_cancelled = a->cancelled_copy;
    a->cancelled_copy = job;
}

static void clear_clip_retry(Calculator *a, bool keep_cancelled_copy) {
    ClipJob *old_job = a->clip.job;
    char *old_text = a->clip.copy_text;
    uint32_t next_gen = a->clip.gen + 1u;
    a->clip = (ClipRetry){.gen = next_gen};
    calc_free(old_text);
    if (old_job) {
        __atomic_store_n(&old_job->cancel, 1, __ATOMIC_RELEASE);
        if (keep_cancelled_copy && !old_job->paste) track_cancelled_copy(a, old_job);
        else clip_job_release(old_job);
    }
}

static const char *pending_label(bool paste) {
    return paste ? "Pasting\xe2\x80\xa6 Press Esc to cancel" : "Copying\xe2\x80\xa6 Press Esc to cancel";
}

bool clipboard_pending(const Calculator *a) {
    return a && a->clip.active;
}

const char *clipboard_pending_indicator(const Calculator *a) {
    return (a && a->clip.active && a->clip.indicator_shown) ? pending_label(a->clip.paste) : NULL;
}

bool clipboard_next_deadline_ms(const Calculator *a, uint32_t now_ms, uint32_t *out_delay_ms) {
    if (!a || (!a->clip.active && !a->cancelled_copy)) return false;
    uint32_t target = a->clip.active ? a->clip.next_try_ms : now_ms + CLIP_RETRY_INTERVAL_MS;
    if (a->clip.active && !a->clip.indicator_shown) {
        uint32_t ind_at = a->clip.start_ms + CLIP_PENDING_DELAY_MS;
        if ((int32_t)(ind_at - target) < 0) target = ind_at;
    }
    if (a->clip.active && (int32_t)(a->clip.deadline_ms - target) < 0) target = a->clip.deadline_ms;
    int32_t rem = (int32_t)(target - now_ms);
    if (out_delay_ms) *out_delay_ms = rem > 0 ? (uint32_t)rem : 1u;
    return true;
}

static bool check_cancelled_copy(im_window *window);

void clipboard_cancel(Calculator *a) {
    if (!a || !a->clip.active) return;
    clear_clip_retry(a, true);
}

void clipboard_cancel_with_feedback(im_window *window) {
    if (!window || !window->user) return;
    Calculator *a = window->user;
    if (!a->clip.active) return;
    bool was_announced = a->clip.indicator_announced;
    bool was_paste = a->clip.paste;
    ClipJob *in_flight_copy = (!was_paste && a->clip.use_worker) ? a->clip.job : NULL;
    if (in_flight_copy) {
        if (a->clip_worker) {
            im_mutex_lock(&a->clip_worker->lock);
            in_flight_copy->feedback_on_cancel = was_announced;
            im_mutex_unlock(&a->clip_worker->lock);
        } else {
            in_flight_copy->feedback_on_cancel = was_announced;
        }
        clear_clip_retry(a, true);
        (void)check_cancelled_copy(window);
        return;
    }
    clear_clip_retry(a, true);
    if (check_cancelled_copy(window)) return;
    if (was_announced) calculator_message(window, INFO, was_paste ? "Paste cancelled" : "Copy cancelled");
}

void clipboard_cancel_paste(Calculator *a) {
    if (!a || !a->clip.active || !a->clip.paste) return;
    clear_clip_retry(a, false);
}

void clipboard_check_paste_context(Calculator *a) {
    if (!a || !a->clip.active || !a->clip.paste) return;
    if (!paste_snap_matches(a, &a->clip.paste_snap)) clipboard_cancel_paste(a);
}

void clipboard_on_schedule_failed(im_window *window) {
    if (!window || !window->user) return;
    Calculator *a = window->user;
    if (!a->clip.active) return;
    bool was_paste = a->clip.paste;
    clear_clip_retry(a, true);
    if (was_paste) calculator_notify(window, "Paste unavailable");
    else calculator_message(window, COPY_FAILED, "Copy failed. Try again.");
    a->clip_notice_keep = a->notice;
}

void clipboard_free(Calculator *a) {
    if (!a) return;
    clear_clip_retry(a, false);
    ClipJob *cc = a->cancelled_copy;
    a->cancelled_copy = NULL;
    while (cc) {
        ClipJob *next = cc->next_cancelled;
        cc->next_cancelled = NULL;
        __atomic_store_n(&cc->cancel, 1, __ATOMIC_RELEASE);
        clip_job_release(cc);
        cc = next;
    }
    ClipWorker *w = a->clip_worker;
    a->clip_worker = NULL;
    if (!w) return;
    im_mutex_lock(&w->lock);
    w->stop = true;
    if (w->queued) {
        ClipJob *q = w->queued;
        w->queued = NULL;
        __atomic_store_n(&q->cancel, 1, __ATOMIC_RELEASE);
        q->done = true;
        q->ok = false;
        q->committed = false;
        q->err = IM_CLIPBOARD_ERR_CANCELLED;
        clip_job_release(q);
    }
    im_cond_broadcast(&w->work_cv);
    uint32_t start = im_host_now_ms(&a->host);
    while (w->busy) {
        uint32_t elapsed = im_host_now_ms(&a->host) - start;
        if (elapsed >= 300u) break;
        uint32_t rem = 300u - elapsed;
        im_status wst = w->cond_wait_ms(&w->done_cv, &w->lock, rem);
        if (wst != IM_STATUS_OK) break;
    }
    bool still_busy = w->busy;
    im_mutex_unlock(&w->lock);
    if (w->thread) {
        if (!still_busy) (void)im_thread_join(&w->thread);
        if (w->thread) (void)w->detach_thread(&w->thread);
    }
    clip_worker_release(w);
}

static bool check_cancelled_copy(im_window *window) {
    Calculator *a = window->user;
    if (!a->cancelled_copy) return false;
    ClipWorker *w = a->clip_worker;
    bool lost = false, published = false, clean_cancel = false;
    ClipJob **pp = &a->cancelled_copy;
    while (*pp) {
        ClipJob *j = *pp;
        bool done = false, ok = false, committed = false, fb = false;
        im_clipboard_error err = IM_CLIPBOARD_OK;
        if (w) {
            im_mutex_lock(&w->lock);
            done = j->done;
            ok = j->ok;
            committed = j->committed;
            err = j->err;
            fb = j->feedback_on_cancel;
            im_mutex_unlock(&w->lock);
        } else {
            done = true;
            fb = j->feedback_on_cancel;
        }
        if (!done) {
            pp = &j->next_cancelled;
            continue;
        }
        *pp = j->next_cancelled;
        j->next_cancelled = NULL;
        clip_job_release(j);
        if (committed && !ok && err == IM_CLIPBOARD_ERR_LOST) lost = true;
        else if (committed && ok) published = true;
        else if (fb) clean_cancel = true;
    }
    if (lost) {
        calculator_message(window, COPY_LOST, copy_error_message(IM_CLIPBOARD_ERR_LOST));
        return true;
    }
    if (published) {
        calculator_message(window, COPIED, "Copied");
        return true;
    }
    if (clean_cancel && !a->clip.active) {
        calculator_message(window, INFO, "Copy cancelled");
        return true;
    }
    return false;
}

static bool update_pending_indicator(im_window *window, uint32_t now) {
    Calculator *a = window->user;
    if (!a->clip.active) return false;
    bool changed = false;
    if (!a->clip.indicator_shown && (int32_t)(now - a->clip.start_ms) >= CLIP_PENDING_DELAY_MS) {
        a->clip.indicator_shown = true;
        if (a->hint_dragging && a->down == RESULT) a->down = NO_CONTROL;
        if (a->preview_dragging && a->down == EXPR_ROW) a->down = NO_CONTROL;
        a->preview_dragging = false;
        a->hint_dragging = false;
        if (a->down == EXPR_ROW) a->down = NO_CONTROL;
        if (a->hover == EXPR_ROW) a->hover = NO_CONTROL;
        changed = true;
    }
    if (a->clip.indicator_shown && !a->clip.indicator_announced && !a->notice) {
        a->clip.indicator_announced = true;
        im_host_announce(&a->host, pending_label(a->clip.paste));
    }
    return changed;
}

static int normalize_sci_expr(const im_number_format *f, const char *src, size_t len, char *out, size_t cap,
                              size_t *out_len) {
    const char *p = src, *end = src + len;
    bool comma_dec = f && txt_eq(f->decimal_sep, ",");
    size_t used = 0;
    while (p < end) {
        if (used + 4 >= cap) return CALC_OVERFLOW;
        int d = 0;
        while (f && d < 10 && !take(&p, end, f->digits[d])) d++;
        if (f && d < 10) {
            out[used++] = (char)('0' + d);
            continue;
        }
        if (comma_dec) {
            if (*p == ',') {
                out[used++] = '.';
                p++;
                continue;
            }
            if (*p == ';') {
                out[used++] = ',';
                p++;
                continue;
            }
        } else if (f && f->decimal_sep[0] && !txt_eq(f->decimal_sep, ".") && take(&p, end, f->decimal_sep)) {
            out[used++] = '.';
            continue;
        }
        out[used++] = *p++;
    }
    out[used] = 0;
    *out_len = used;
    return CALC_OK;
}

static bool apply_pasted_text(im_window *window, const char *text, size_t len) {
    Calculator *a = window->user;
    bool sci = a->page == SCIENTIFIC_PAGE;
    bool prog = a->page == PROGRAMMER_PAGE;
    int err = CALC_OK;
    if (prog) {
        uint64_t word = 0;
        if (len >= TEXT_CAP) err = CALC_OVERFLOW;
        else err = programmer_parse_paste(&a->format, a->prog.base, a->prog.bits, a->prog.is_signed, text, len, &word);
        if (err) {
            calculator_notify(window, calc_error_text(err));
            return true;
        }
        prog_paste(&a->prog, word);
        if (a->prog_ui.expr_kind == PROG_EXPR_BINARY || a->prog_ui.expr_kind == PROG_EXPR_NOT) {
            a->prog_ui.expr_kind = PROG_EXPR_NONE;
            a->prog_ui.expr_has_right = false;
        }
        calculator_clear_notice(a);
        programmer_present(a);
        im_host_announce(&a->host, "Pasted");
        return true;
    }
    Num value = {0};
    bool sci_ctrl = sci && (!len || has_control(text, len));
    if (len >= TEXT_CAP) err = CALC_OVERFLOW;
    else if (sci_ctrl) err = CALC_SYNTAX;
    else {
        err = regional(&a->format, text, len, &value);
        if (err == CALC_SYNTAX) err = display_read_exchange(text, len, &value);
    }
    if (sci) {
        SciUndo snap = {0};
        if (!scientific_capture_undo(a, &snap, "paste")) {
            num_free(&value);
            calculator_notify(window, calc_error_text(CALC_MEMORY));
            return true;
        }
        SciDiagDetail diag = {0};
        if (!err) err = sci_recall_at(&a->sci, &value);
        else if (!sci_ctrl && (err == CALC_SYNTAX || err == CALC_DIV_ZERO)) {
            char norm[SCI_MAX_EXPRESSION + 16];
            size_t norm_len = 0;
            err = normalize_sci_expr(&a->format, text, len, norm, sizeof norm, &norm_len);
            if (!err) err = sci_paste_expression_diag(&a->sci, norm, norm_len, &diag);
        }
        num_free(&value);
        if (err) {
            scientific_free_snapshot(a, &snap);
            sci_diag_format(&diag, err, a->notice_buf, sizeof a->notice_buf);
            calculator_notify(window, a->notice_buf);
            return true;
        }
        scientific_commit_if_changed(a, &snap);
        calculator_clear_notice(a);
        scientific_present(a);
        calculator_reconcile_sci_focus(a);
        result_menu_refresh(window);
        scientific_tooltip_refresh(a);
        im_host_announce(&a->host, "Pasted");
        return true;
    }
    if (!err) err = std_paste(&a->calc, &value);
    num_free(&value);
    if (err) {
        calculator_notify(window, calc_error_text(err));
        return true;
    }
    a->places = 0;
    calculator_clear_notice(a);
    calculator_present_value(a);
    im_host_announce(&a->host, "Pasted");
    return true;
}

static ClipJob *submit_worker_job(Calculator *a, bool paste, uint32_t expected_seq,
                                  const char *copy_text, size_t copy_len,
                                  bool *out_done, bool *out_ok, bool *out_committed,
                                  im_clipboard_error *out_err) {
    *out_done = false;
    *out_ok = false;
    *out_committed = false;
    *out_err = IM_CLIPBOARD_ERR_SYSTEM;
    ClipWorker *w = ensure_clip_worker(a, out_err);
    if (!w) {
        return NULL;
    }
    ClipJob *job = calc_alloc(sizeof *job);
    if (!job) {
        *out_err = IM_CLIPBOARD_ERR_OUT_OF_MEMORY;
        return NULL;
    }
    job->refs = 2; /* UI + worker */
    job->cancel = 0;
    job->next_cancelled = NULL;
    job->paste = paste;
    job->expected_seq = expected_seq;
    job->copy_len = copy_len;
    job->done = false;
    job->ok = false;
    job->committed = false;
    job->feedback_on_cancel = false;
    job->err = IM_CLIPBOARD_OK;
    job->out_len = 0;
    job->paste_text = NULL;
    job->try_set = a->clip_try_set ? a->clip_try_set : im_clipboard_try_set_text_if_seq;
    job->try_get = a->clip_try_get ? a->clip_try_get : im_clipboard_try_get_text_bounded;
    job->last_err = a->clipboard_error ? a->clipboard_error : im_clipboard_last_error;
    if (!paste) {
        job->copy_text = calc_alloc(copy_len + 1);
        if (!job->copy_text) {
            calc_free(job);
            *out_err = IM_CLIPBOARD_ERR_OUT_OF_MEMORY;
            return NULL;
        }
        if (copy_len) memcpy(job->copy_text, copy_text, copy_len);
        job->copy_text[copy_len] = 0;
    }

    im_mutex_lock(&w->lock);
    if (w->queued) {
        ClipJob *prev = w->queued;
        __atomic_store_n(&prev->cancel, 1, __ATOMIC_RELEASE);
        prev->done = true;
        prev->ok = false;
        prev->committed = false;
        prev->err = IM_CLIPBOARD_ERR_CANCELLED;
        clip_job_release(prev);
    }
    w->queued = job;
    im_cond_signal(&w->work_cv);
    uint32_t start = im_host_now_ms(&a->host);
    while (!job->done) {
        uint32_t elapsed = im_host_now_ms(&a->host) - start;
        if (elapsed >= 5u) break;
        im_status wst = w->cond_wait_ms(&w->done_cv, &w->lock, 5u - elapsed);
        if (wst != IM_STATUS_OK) break;
    }
    *out_done = job->done;
    *out_ok = job->ok;
    *out_committed = job->committed;
    *out_err = job->err;
    im_mutex_unlock(&w->lock);
    return job;
}

static void finish_copy(im_window *window, bool ok, bool committed, im_clipboard_error err) {
    if (ok) calculator_message(window, COPIED, "Copied");
    else if (committed && err == IM_CLIPBOARD_ERR_LOST)
        calculator_message(window, COPY_LOST, copy_error_message(IM_CLIPBOARD_ERR_LOST));
    else calculator_message(window, COPY_FAILED, copy_error_message(err));
}

static bool run_attempt(im_window *window, uint32_t now) {
    Calculator *a = window->user;
    if (a->clip.use_worker) {
        bool done = false, ok = false, committed = false;
        im_clipboard_error err = IM_CLIPBOARD_ERR_SYSTEM;
        ClipJob *job = submit_worker_job(a, a->clip.paste, a->clip.start_seq,
                                         a->clip.copy_text, a->clip.copy_len,
                                         &done, &ok, &committed, &err);
        if (!job) {
            bool paste = a->clip.paste;
            clear_clip_retry(a, false);
            if (paste) calculator_notify(window, err == IM_CLIPBOARD_ERR_OUT_OF_MEMORY ? "Out of memory" : "Paste unavailable");
            else calculator_message(window, COPY_FAILED, err == IM_CLIPBOARD_ERR_OUT_OF_MEMORY ? "Out of memory" : "Copy failed. Try again.");
            return true;
        }
        uint32_t finish_now = im_host_now_ms(&a->host);
        bool past_deadline = (int32_t)(finish_now - a->clip.deadline_ms) > 0;
        if (!done) {
            a->clip.job = job;
            if (past_deadline) {
                bool paste = a->clip.paste;
                clear_clip_retry(a, true);
                if (paste) calculator_notify(window, "Paste unavailable");
                else calculator_message(window, COPY_FAILED, "Copy failed. Try again.");
                return true;
            }
            a->clip.next_try_ms = finish_now + CLIP_RETRY_INTERVAL_MS;
            return false;
        }
        if (past_deadline) {
            bool paste = a->clip.paste;
            clip_job_release(job);
            clear_clip_retry(a, false);
            if (paste) calculator_notify(window, "Paste unavailable");
            else if (committed && !ok && err == IM_CLIPBOARD_ERR_LOST) finish_copy(window, false, true, err);
            else if (ok) finish_copy(window, true, true, IM_CLIPBOARD_OK);
            else calculator_message(window, COPY_FAILED, "Copy failed. Try again.");
            return true;
        }
        if (ok && a->clip.paste) {
            char *buf = job->paste_text;
            job->paste_text = NULL;
            size_t len = job->out_len;
            clip_job_release(job);
            clear_clip_retry(a, false);
            apply_pasted_text(window, buf ? buf : "", len);
            calc_free(buf);
            return true;
        }
        if (!ok && err == IM_CLIPBOARD_ERR_BUSY &&
            (int32_t)(finish_now + CLIP_RETRY_INTERVAL_MS - a->clip.deadline_ms) <= 0) {
            clip_job_release(job);
            a->clip.next_try_ms = finish_now + CLIP_RETRY_INTERVAL_MS;
            return false;
        }
        bool paste = a->clip.paste;
        clip_job_release(job);
        clear_clip_retry(a, false);
        if (paste) calculator_notify(window, err == IM_CLIPBOARD_ERR_OUT_OF_MEMORY ? calc_error_text(CALC_MEMORY) : "Paste unavailable");
        else finish_copy(window, ok, committed, err);
        return true;
    }

    /* Single-threaded injected test-double path. */
    if (!a->clip.paste) {
        uint32_t cur_seq = a->clipboard_sequence ? a->clipboard_sequence() : 0u;
        if (cur_seq == 0u || cur_seq != a->clip.start_seq) {
            clear_clip_retry(a, false);
            calculator_message(window, COPY_FAILED, "Copy failed. Try again.");
            return true;
        }
        im_host_result r = im_host_clipboard_set_utf8(&a->host, a->clip.copy_text, a->clip.copy_len);
        im_clipboard_error err = a->clipboard_error();
        if (r == IM_HOST_OK) {
            clear_clip_retry(a, false);
            calculator_message(window, COPIED, "Copied");
            return true;
        }
        if (r == IM_HOST_FAILED && err == IM_CLIPBOARD_ERR_BUSY &&
            (int32_t)(now + CLIP_RETRY_INTERVAL_MS - a->clip.deadline_ms) <= 0) {
            a->clip.next_try_ms = now + CLIP_RETRY_INTERVAL_MS;
            return false;
        }
        clear_clip_retry(a, false);
        finish_copy(window, false, err == IM_CLIPBOARD_ERR_LOST, err);
        return true;
    }

    if (a->clip.start_seq != 0u && a->clipboard_sequence && a->clipboard_sequence() != a->clip.start_seq) {
        clear_clip_retry(a, false);
        calculator_notify(window, "Paste unavailable");
        return true;
    }
    char *text = calc_alloc(TEXT_CAP);
    if (!text) {
        clear_clip_retry(a, false);
        calculator_notify(window, calc_error_text(CALC_MEMORY));
        return true;
    }
    size_t len = 0;
    im_host_result r = im_host_clipboard_get_utf8(&a->host, text, TEXT_CAP, &len);
    im_clipboard_error err = a->clipboard_error();
    if (r == IM_HOST_OK) {
        clear_clip_retry(a, false);
        apply_pasted_text(window, text, len);
        calc_free(text);
        return true;
    }
    calc_free(text);
    if (r == IM_HOST_FAILED && err == IM_CLIPBOARD_ERR_BUSY &&
        (int32_t)(now + CLIP_RETRY_INTERVAL_MS - a->clip.deadline_ms) <= 0) {
        a->clip.next_try_ms = now + CLIP_RETRY_INTERVAL_MS;
        return false;
    }
    clear_clip_retry(a, false);
    calculator_notify(window, "Paste unavailable");
    return true;
}

bool clipboard_tick(im_window *window, uint32_t now) {
    if (!window || !window->user) return false;
    Calculator *a = window->user;
    bool changed = check_cancelled_copy(window);
    if (!a->clip.active) return changed;

    if (a->clip.paste && !paste_snap_matches(a, &a->clip.paste_snap)) {
        clear_clip_retry(a, false);
        return changed;
    }

    bool past_deadline = (int32_t)(now - a->clip.deadline_ms) > 0;
    if (a->clip.use_worker && a->clip.job) {
        ClipWorker *w = a->clip_worker;
        ClipJob *job = a->clip.job;
        bool done = false, ok = false, committed = false;
        im_clipboard_error err = IM_CLIPBOARD_OK;
        if (w) {
            im_mutex_lock(&w->lock);
            done = job->done;
            ok = job->ok;
            committed = job->committed;
            err = job->err;
            im_mutex_unlock(&w->lock);
        } else {
            done = true;
            err = IM_CLIPBOARD_ERR_SYSTEM;
        }
        if (done) {
            if (!past_deadline && ok && a->clip.paste) {
                char *buf = job->paste_text;
                job->paste_text = NULL;
                size_t len = job->out_len;
                clear_clip_retry(a, false);
                apply_pasted_text(window, buf ? buf : "", len);
                calc_free(buf);
                return true;
            }
            if (!past_deadline && !ok && err == IM_CLIPBOARD_ERR_BUSY &&
                (int32_t)(now + CLIP_RETRY_INTERVAL_MS - a->clip.deadline_ms) <= 0) {
                a->clip.job = NULL;
                clip_job_release(job);
                a->clip.next_try_ms = now + CLIP_RETRY_INTERVAL_MS;
                return update_pending_indicator(window, now) || changed;
            }
            bool paste = a->clip.paste;
            clear_clip_retry(a, false);
            if (paste) calculator_notify(window, err == IM_CLIPBOARD_ERR_OUT_OF_MEMORY ? calc_error_text(CALC_MEMORY) : "Paste unavailable");
            else if (past_deadline && !(committed && (ok || err == IM_CLIPBOARD_ERR_LOST)))
                calculator_message(window, COPY_FAILED, "Copy failed. Try again.");
            else finish_copy(window, ok, committed, err);
            return true;
        }
        if (past_deadline || (int32_t)(now - a->clip.deadline_ms) >= 0) {
            bool paste = a->clip.paste;
            clear_clip_retry(a, true);
            if (paste) calculator_notify(window, "Paste unavailable");
            else calculator_message(window, COPY_FAILED, "Copy failed. Try again.");
            return true;
        }
        a->clip.next_try_ms = now + CLIP_RETRY_INTERVAL_MS;
        return update_pending_indicator(window, now) || changed;
    }

    if (past_deadline) {
        bool paste = a->clip.paste;
        clear_clip_retry(a, true);
        if (paste) calculator_notify(window, "Paste unavailable");
        else calculator_message(window, COPY_FAILED, "Copy failed. Try again.");
        return true;
    }
    if ((int32_t)(now - a->clip.next_try_ms) < 0) return update_pending_indicator(window, now) || changed;
    bool res = run_attempt(window, now);
    if (a->clip.active) res = update_pending_indicator(window, now) || res;
    return res || changed;
}

static void start_clipboard_op(im_window *window, bool paste, char *owned_copy_text, size_t copy_len) {
    Calculator *a = window->user;
    clear_clip_retry(a, true);
    calculator_clear_notice(a);
    a->clip_notice_keep = a->notice;
    uint32_t seq = a->clipboard_sequence ? a->clipboard_sequence() : 0u;
    if (!paste && seq == 0u) {
        calc_free(owned_copy_text);
        calculator_message(window, COPY_FAILED, "Copy failed. Try again.");
        calculator_schedule_next(window);
        return;
    }
    uint32_t now = im_host_now_ms(&a->host);
    a->clip.active = true;
    a->clip.paste = paste;
    a->clip.use_worker = use_native_worker(a);
    a->clip.start_seq = seq;
    a->clip.start_ms = now;
    a->clip.indicator_shown = false;
    a->clip.indicator_announced = false;
    a->clip.next_try_ms = now;
    a->clip.deadline_ms = now + CLIP_RETRY_BUDGET_MS;
    a->clip.copy_text = paste ? NULL : owned_copy_text;
    a->clip.copy_len = paste ? 0 : copy_len;
    a->clip.paste_snap = capture_paste_snap(a);
    run_attempt(window, now);
    calculator_schedule_next(window);
}

void calculator_copy_text(im_window *window, const char *text) {
    if (!window || !window->user || !text) return;
    Calculator *a = window->user;
    clear_clip_retry(a, true);
    size_t len = txt_len(text);
    char *copy = calc_alloc(len + 1);
    if (!copy) {
        calculator_notify(window, calc_error_text(CALC_MEMORY));
        calculator_schedule_next(window);
        return;
    }
    if (len) memcpy(copy, text, len);
    copy[len] = 0;
    start_clipboard_op(window, false, copy, len);
}

void calculator_copy_value(im_window *window, const Num *value) {
    if (!window || !window->user || !value) return;
    Calculator *a = window->user;
    clear_clip_retry(a, true);
    char raw[RAW_CAP];
    char *text = NULL;
    int err = display_exchange(value, raw, sizeof raw);
    if (!err) err = format_raw_regional(&a->format, raw, &text);
    if (err) {
        calc_free(text);
        calculator_notify(window, calc_error_text(err));
        calculator_schedule_next(window);
        return;
    }
    start_clipboard_op(window, false, text, txt_len(text));
}

void calculator_clipboard(im_window *window, bool paste) {
    Calculator *a = window->user;
    bool sci = a->page == SCIENTIFIC_PAGE;
    bool prog = a->page == PROGRAMMER_PAGE;
    bool can_copy = sci ? (a->sci.finished ? !a->sci.error : a->sci.length > 0)
                  : prog ? !a->prog.error
                  : calculator_enabled(a, RESULT);
    if ((!expr_page(a) && !prog) || (!paste && !can_copy)) return;
    if (paste) {
        start_clipboard_op(window, true, NULL, 0);
        return;
    }
    clear_clip_retry(a, true);
    char *text = NULL;
    int err = copy_text(a, &text);
    if (err) {
        calc_free(text);
        calculator_notify(window, calc_error_text(err));
        calculator_schedule_next(window);
        return;
    }
    start_clipboard_op(window, false, text, txt_len(text));
}

static void populate_result_menu(Calculator *a, ResultMenu *m) {
    bool copy_disabled = a->page == SCIENTIFIC_PAGE
                             ? (a->sci.finished ? a->sci.error != CALC_OK : !a->sci.length)
                             : a->page == PROGRAMMER_PAGE ? a->prog.error != CALC_OK
                             : !calculator_enabled(a, RESULT);
    m->items[0] = (im_menu_item){.kind = IM_MENU_COMMAND, .label = "Copy", .hint = "Ctrl+C",
                                 .icon = a->page == SCIENTIFIC_PAGE ? IM_ICON_COPY : IM_ICON_NONE,
                                 .disabled = copy_disabled};
    txt_set(m->help[0], sizeof m->help[0], copy_disabled ? "Copy unavailable" : "Copy (Ctrl+C)");
    if (a->page == SCIENTIFIC_PAGE) {
        scientific_command_menu_label(a, false, m->undo_label, sizeof m->undo_label);
        scientific_command_menu_label(a, true, m->redo_label, sizeof m->redo_label);
        scientific_command_tooltip(a, false, m->help[2], sizeof m->help[2]);
        scientific_command_tooltip(a, true, m->help[3], sizeof m->help[3]);
        m->help[1][0] = 0;
        m->items[1] = (im_menu_item){.kind = IM_MENU_SEPARATOR};
        m->items[2] = (im_menu_item){.kind = IM_MENU_COMMAND, .label = m->undo_label, .hint = "Ctrl+Z",
                                     .icon = IM_ICON_UNDO, .disabled = !scientific_undo_enabled(a)};
        m->items[3] = (im_menu_item){.kind = IM_MENU_COMMAND, .label = m->redo_label, .hint = "Ctrl+Y",
                                     .icon = IM_ICON_REDO, .disabled = !scientific_redo_enabled(a)};
        m->item_count = 4;
    } else {
        m->item_count = 1;
        m->help[1][0] = m->help[2][0] = m->help[3][0] = 0;
    }
    m->menu.source = m->items;
    m->menu.count = m->item_count;
}

static void restore_result_menu_focus(Calculator *a, ResultMenu *m) {
    a->focus = m->restore_focus;
    calculator_reconcile_sci_focus(a);
}

static bool execute(im_menu *menu, im_menu_action action, size_t index, IM_CONTEXT void *ctx) {
    (void)menu;
    if (action != IM_MENU_EXECUTE) return false;
    im_window *w = ctx;
    Calculator *a = w->user;
    ResultMenu *m = a->result_menu;
    if (!m || index >= m->item_count || m->items[index].kind != IM_MENU_COMMAND || m->items[index].disabled)
        return false;
    int rf = m->restore_focus;
    im_menu_flyout_close(&m->menu);
    if (index == 0) calculator_clipboard(w, false);
    else if (index == 2 && a->page == SCIENTIFIC_PAGE) (void)scientific_restore_undo(w);
    else if (index == 3 && a->page == SCIENTIFIC_PAGE) (void)scientific_restore_redo(w);
    else return false;
    a->focus = rf;
    calculator_reconcile_sci_focus(a);
    return true;
}

void result_menu_cancel(Calculator *a) {
    ResultMenu *m = a->result_menu;
    if (!m) return;
    im_menu_flyout_close(&m->menu);
    im_menu_context_init(&m->context, &m->menu, (im_rect){0});
}

static im_fixed logical(int px, int dpi) {
    int64_t v = (int64_t)px * 96 * IM_ONE / dpi;
    return v > INT32_MAX ? INT32_MAX : (im_fixed)v;
}

void result_menu_sync_peers(ResultMenu *m) {
    if (!m || !m->peer_tree_ready || !m->menu.depth || !m->menu.levels[0]) return;
    im_menu_level *lvl = m->menu.levels[0];
    for (size_t i = 0; i < m->item_count && i < lvl->menu.count; i++) {
        if (m->items[i].kind == IM_MENU_SEPARATOR) continue;
        im_peer_id pid = lvl->rows[i].peer;
        if (pid != IM_PEER_NONE)
            (void)im_peer_set_help_text(&m->peer_tree, pid, m->help[i], txt_len(m->help[i]));
    }
}

static bool prepare(im_window *w, bool by_keyboard) {
    Calculator *a = w->user;
    PadRect box;
    if (!calculator_bounds(a, RESULT, &box)) return false;
    if (!a->result_menu) {
        ResultMenu *m = calc_alloc(sizeof *m);
        if (!m) return false;
        memset(m, 0, sizeof *m);
        a->result_menu = m;
        if (im_peer_tree_init(&m->peer_tree, a->key_alloc) == IM_PEER_OK) {
            if (im_peer_create(&m->peer_tree, IM_PEER_NONE,
                               &(im_peer_desc){.role = IM_ROLE_WINDOW, .explicit_name = "Calculator",
                                               .state_flags = IM_PEER_STATE_ENABLED},
                               &m->peer_root) == IM_PEER_OK)
                m->peer_tree_ready = true;
            else
                im_peer_tree_destroy(&m->peer_tree);
        }
        im_popup_manager_init(&m->manager, a->key_alloc, 1024 * 1024,
                              m->peer_tree_ready ? &m->peer_tree : NULL,
                              m->peer_tree_ready ? m->peer_root : IM_PEER_NONE);
        im_popup_mgr_set_host(&m->manager, &a->host);
        m->menu.manager = &m->manager;
        m->menu.fallback = execute;
        im_menu_context_init(&m->context, &m->menu, (im_rect){0});
    }
    ResultMenu *m = a->result_menu;
    m->restore_focus = by_keyboard ? RESULT : a->focus;
    scientific_tooltip_dismiss(a);
    populate_result_menu(a, m);
    im_appearance appearance;
    if (im_host_appearance(&a->host, &appearance) != IM_HOST_OK) im_appearance_defaults(&appearance);
    im_palette light_p = appearance.palette, dark_p = appearance.palette;
    uint32_t fallback_light = calculator_colours(&light_p, FORCE_LIGHT).flyout_opaque;
    uint32_t fallback_dark = calculator_colours(&dark_p, FORCE_DARK).flyout_opaque;
    calculator_colours(&appearance.palette, a->theme);
    int dpi = a->dpi;
    m->menu.ctx = w;
    m->menu.work = (im_rect){0, 0, logical(a->width, dpi), logical(a->height, dpi)};
    m->menu.options = (im_menu_options){.font=&a->regular, .alloc=a->key_alloc, .palette=appearance.palette,
        .max_width=m->menu.work.right, .max_height=m->menu.work.bottom, .text_scale=a->row.text_scale,
        .fallback_light=fallback_light, .fallback_dark=fallback_dark, .reduced_motion=true,
        .wrap_labels=(a->page == SCIENTIFIC_PAGE)};
    im_fixed left = logical(box.x, dpi), right = logical(box.x + box.w, dpi);
    im_menu_layout layout;
    im_menu_row rows[4];
    if (im_menu_measure(&m->menu.options, m->items, m->item_count, &layout, rows) && right - layout.width > left)
        left = right - layout.width;
    m->context.keyboard_anchor = (im_rect){left, logical(box.y, dpi),
        right, logical(box.y + box.h, dpi) + 4 * IM_ONE};
    return true;
}

void result_menu_refresh(im_window *w) {
    Calculator *a = w->user;
    ResultMenu *m = a->result_menu;
    if (!m || !m->menu.depth) return;
    const im_menu_level *lvl = m->menu.levels[0];
    bool kb = lvl && lvl->menu.keyboard;
    int saved_rf = m->restore_focus;
    im_menu_flyout_close(&m->menu);
    if (prepare(w, kb)) {
        m->restore_focus = saved_rf;
        m->menu.options.keyboard_open = kb;
        if (im_menu_flyout_open(&m->menu, m->context.keyboard_anchor, im_host_now_ms(&a->host)) &&
            m->menu.depth) {
            if (kb) m->menu.levels[0]->menu.keyboard = true;
            result_menu_sync_peers(m);
        }
    }
}

bool result_menu_input(im_window *w, const im_event *e, bool over_result) {
    Calculator *a = w->user;
    if (!expr_page(a) && a->page != PROGRAMMER_PAGE) return false;
    if (e->kind == IM_WINDOW_FOCUS_LOST || e->kind == IM_DPI_CHANGED || e->kind == IM_THEME_CHANGED ||
        e->kind == IM_NUMBER_FORMAT_CHANGED || (e->kind == IM_WINDOW_ACTIVE_CHANGED && !e->active)) {
        result_menu_cancel(a);
        return false;
    }
    im_input_event input;
    if (!im_win_event_to_menu_input(e, &input)) return false;
    input.timestamp_ms = im_host_now_ms(&a->host);
    ResultMenu *m = a->result_menu;
    im_fixed scale = (im_fixed)((int64_t)a->dpi * IM_ONE / 96);
    if (m && m->menu.depth) {
        bool is_sci_undo = a->page == SCIENTIFIC_PAGE && e->kind == IM_KEY_DOWN &&
                           e->mods == IM_MOD_CTRL && e->key == 'Z';
        bool is_sci_redo = a->page == SCIENTIFIC_PAGE && e->kind == IM_KEY_DOWN &&
                           ((e->mods == IM_MOD_CTRL && e->key == 'Y') ||
                            (e->mods == (IM_MOD_CTRL | IM_MOD_SHIFT) && e->key == 'Z'));
        if (e->kind == IM_KEY_DOWN && e->key == 'C' && e->mods == IM_MOD_CTRL && !e->key_repeat) {
            im_menu_flyout_close(&m->menu);
            calculator_clipboard(w, false);
            restore_result_menu_focus(a, m);
        } else if (is_sci_undo || is_sci_redo) {
            if (e->key_repeat || a->held[e->key]) {
                a->skip_text = true;
                return true;
            }
            a->held[e->key] = true;
            a->skip_text = true;
            im_menu_flyout_close(&m->menu);
            if (is_sci_undo && scientific_undo_enabled(a)) (void)scientific_restore_undo(w);
            else if (is_sci_redo && scientific_redo_enabled(a)) (void)scientific_restore_redo(w);
            restore_result_menu_focus(a, m);
        } else if (input.device != IM_DEVICE_MOUSE &&
            im_gesture_contact_consumed(&m->context.gestures, input.pointer_id)) {
            im_menu_context_input(&m->context, &input, scale);
        } else {
            im_menu_flyout_input(&m->menu, &input, scale);
            if (!m->menu.depth) restore_result_menu_focus(a, m);
        }
        return true;
    }
    if (m && (e->kind == IM_KEY_DOWN || e->kind == IM_TEXT_INPUT || e->kind == IM_TOUCH_CANCEL ||
              e->kind == IM_POINTER_CANCEL || e->kind == IM_POINTER_LEAVE)) {
        result_menu_cancel(a);
        if (a->down == RESULT && !(e->kind == IM_KEY_DOWN && e->key == 27)) a->down = NO_CONTROL;
    }
    bool key = im_menu_context_key(&input);
    if (key && a->focus != RESULT) return false;
    if (input.device == IM_DEVICE_PEN) {
        if (e->kind == IM_TOUCH_DOWN && (e->pointer_valid_mask & IM_POINTER_HAS_PEN_FLAGS) &&
            (e->pen_flags & IM_PEN_FLAG_BARREL)) input.kind = IM_INPUT_SECONDARY_DOWN;
        if (e->kind == IM_TOUCH_UP && m && m->context.secondary) input.kind = IM_INPUT_SECONDARY_UP;
    }
    bool secondary = input.kind == IM_INPUT_SECONDARY_DOWN || input.kind == IM_INPUT_SECONDARY_UP;
    if (key || (over_result && (secondary || e->kind == IM_TOUCH_DOWN))) {
        if (!prepare(w, key)) return key || secondary;
        m = a->result_menu;
    }
    if (!m) return false;
    if (secondary && !over_result) {
        m->context.secondary = false;
        return false;
    }
    if (!key && !secondary && !(e->kind == IM_TOUCH_DOWN && over_result) &&
        e->kind != IM_TOUCH_MOVE && e->kind != IM_TOUCH_UP && e->kind != IM_TOUCH_CANCEL) return false;
    im_menu_context_input(&m->context, &input, scale);
    if (m->menu.depth) {
        if (key) m->menu.levels[0]->menu.keyboard = true;
        result_menu_sync_peers(m);
        a->down = NO_CONTROL;
        a->hover = NO_CONTROL;
        memset(a->held, 0, sizeof a->held);
        a->skip_text = false;
    }
    return key || secondary || m->menu.depth;
}
