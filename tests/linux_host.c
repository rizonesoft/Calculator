/* What the engine and its tests take from the SDK, from Linux: only tools/sanitize.sh links this. */
#include <impossible/base.h>
#include <impossible/thread.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>

struct im_thread {
    pthread_t id;
    void (*run)(void *);
    void *context;
};

void *im_alloc(size_t bytes) { return calloc(1, bytes); }
void im_free(void *memory) { free(memory); }
bool im_print(const char *text) { return fputs(text, stdout) >= 0; }
void im_thread_yield(void) { sched_yield(); }

static void *begin(void *thread) {
    im_thread *t = thread;
    t->run(t->context);
    return NULL;
}

im_status im_thread_start(im_thread **thread, void (*routine)(void *context), void *context) {
    im_thread *t = malloc(sizeof *t);
    if (!t) return IM_ERR_NO_MEMORY;
    *t = (im_thread){.run = routine, .context = context};
    if (pthread_create(&t->id, NULL, begin, t)) {
        free(t);
        return IM_ERR_NO_MEMORY;
    }
    *thread = t;
    return IM_STATUS_OK;
}

im_status im_thread_join(im_thread **thread) {
    if (!*thread || pthread_join((*thread)->id, NULL)) return IM_ERR_INVALID;
    free(*thread);
    *thread = NULL;
    return IM_STATUS_OK;
}

int main(void) { return im_main(); }
