#include "memory.h"
#include <impossible/base.h>

static bool valid(const Memory *m) { return m && (unsigned)m->count <= MEMORY_LIMIT; }

const Num *memory_get(const Memory *m, int index) {
    return valid(m) && index >= 0 && index < m->count ? &m->values[index] : NULL;
}

bool memory_enabled(const Memory *m, MemoryKey key) {
    return valid(m) && (unsigned)key <= MEM_STORE && (m->count || (key != MEM_CLEAR && key != MEM_RECALL));
}

bool memory_remove(Memory *m, int index) {
    if (!memory_get(m, index)) return false;
    num_free(&m->values[index]);
    m->count--;
    if (index < m->count)
        memmove(m->values + index, m->values + index + 1, (size_t)(m->count - index) * sizeof(Num));
    m->values[m->count] = (Num){0};
    return true;
}

void memory_clear(Memory *m) {
    if (!valid(m)) return;
    while (m->count) memory_remove(m, m->count - 1);
}

int memory_write(Memory *m, MemoryKey key, int index, const Num *operand) {
    if (!valid(m) || !operand || (key != MEM_STORE && key != MEM_ADD && key != MEM_SUBTRACT)) return CALC_INVALID;
    if (num_err(operand)) return num_err(operand);
    bool prepend = key == MEM_STORE || !m->count;
    if (prepend ? index != 0 : !memory_get(m, index)) return CALC_INVALID;

    Num next = prepend ? (key == MEM_SUBTRACT ? num_neg(operand) : num_copy(operand))
                       : num_sum_exact(&m->values[index], operand, key == MEM_SUBTRACT);
    int err = num_err(&next);
    if (err) {
        num_free(&next);
        return err;
    }
    if (prepend) {
        if (m->count == MEMORY_LIMIT) memory_remove(m, MEMORY_LIMIT - 1);
        if (m->count) memmove(m->values + 1, m->values, (size_t)m->count * sizeof(Num));
        m->count++;
    } else {
        num_free(&m->values[index]);
    }
    m->values[index] = next;
    return CALC_OK;
}
