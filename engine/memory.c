#include "memory.h"
#include <impossible/base.h>

static bool valid(const Memory *m) { return m && (unsigned)m->count <= MEMORY_LIMIT; }

const Num *memory_get(const Memory *m, int index) {
    return valid(m) && index >= 0 && index < m->count ? &m->values[index] : NULL;
}

uint8_t memory_places(const Memory *m, int index) {
    return memory_get(m, index) ? m->places[index] : 0;
}

uint64_t memory_id(const Memory *m, int index) {
    return memory_get(m, index) ? m->ids[index] : 0;
}

uint64_t memory_entry_gen(const Memory *m, int index) {
    return memory_get(m, index) ? m->entry_gen[index] : 0;
}

int memory_find_id(const Memory *m, uint64_t id) {
    if (!valid(m) || !id) return -1;
    for (int i = 0; i < m->count; i++) {
        if (m->ids[i] == id) return i;
    }
    return -1;
}

bool memory_set_places(Memory *m, int index, uint8_t places) {
    if (!memory_get(m, index) || places > NUM_SHOWN_DIGITS) return false;
    m->places[index] = places;
    m->entry_gen[index]++;
    m->gen++;
    return true;
}

bool memory_enabled(const Memory *m, MemoryKey key) {
    return valid(m) && (unsigned)key <= MEM_STORE && (m->count || (key != MEM_CLEAR && key != MEM_RECALL));
}

bool memory_remove(Memory *m, int index) {
    if (!memory_get(m, index)) return false;
    num_free(&m->values[index]);
    m->count--;
    if (index < m->count) {
        memmove(m->values + index, m->values + index + 1, (size_t)(m->count - index) * sizeof(Num));
        memmove(m->places + index, m->places + index + 1, (size_t)(m->count - index) * sizeof(uint8_t));
        memmove(m->ids + index, m->ids + index + 1, (size_t)(m->count - index) * sizeof(uint64_t));
        memmove(m->entry_gen + index, m->entry_gen + index + 1, (size_t)(m->count - index) * sizeof(uint64_t));
    }
    m->values[m->count] = (Num){0};
    m->places[m->count] = 0;
    m->ids[m->count] = 0;
    m->entry_gen[m->count] = 0;
    m->gen++;
    return true;
}

int memory_insert_at(Memory *m, int index, const Num *val, uint8_t places) {
    if (!valid(m) || !val || index < 0 || index > m->count || m->count >= MEMORY_LIMIT ||
        places > NUM_SHOWN_DIGITS)
        return CALC_INVALID;
    Num copy = num_copy(val);
    int err = num_err(&copy);
    if (err) {
        num_free(&copy);
        return err;
    }
    if (index < m->count) {
        memmove(m->values + index + 1, m->values + index, (size_t)(m->count - index) * sizeof(Num));
        memmove(m->places + index + 1, m->places + index, (size_t)(m->count - index) * sizeof(uint8_t));
        memmove(m->ids + index + 1, m->ids + index, (size_t)(m->count - index) * sizeof(uint64_t));
        memmove(m->entry_gen + index + 1, m->entry_gen + index, (size_t)(m->count - index) * sizeof(uint64_t));
    }
    m->values[index] = copy;
    m->places[index] = places;
    m->ids[index] = ++m->next_id;
    m->entry_gen[index] = 1;
    m->count++;
    m->gen++;
    return CALC_OK;
}

void memory_clear(Memory *m) {
    if (!valid(m)) return;
    while (m->count) memory_remove(m, m->count - 1);
}

int memory_write_places(Memory *m, MemoryKey key, int index, const Num *operand, uint8_t places) {
    if (!valid(m) || !operand || places > NUM_SHOWN_DIGITS ||
        (key != MEM_STORE && key != MEM_ADD && key != MEM_SUBTRACT)) return CALC_INVALID;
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
        if (m->count) {
            memmove(m->values + 1, m->values, (size_t)m->count * sizeof(Num));
            memmove(m->places + 1, m->places, (size_t)m->count * sizeof(uint8_t));
            memmove(m->ids + 1, m->ids, (size_t)m->count * sizeof(uint64_t));
            memmove(m->entry_gen + 1, m->entry_gen, (size_t)m->count * sizeof(uint64_t));
        }
        m->count++;
        m->places[0] = places;
        m->ids[0] = ++m->next_id;
        m->entry_gen[0] = 1;
    } else {
        num_free(&m->values[index]);
        if (places > m->places[index]) m->places[index] = places;
        m->entry_gen[index]++;
    }
    m->values[index] = next;
    m->gen++;
    return CALC_OK;
}

int memory_write(Memory *m, MemoryKey key, int index, const Num *operand) {
    return memory_write_places(m, key, index, operand, 0);
}

int memory_update_at(Memory *m, MemoryKey key, int index, const Num *operand, uint8_t places) {
    if (!valid(m) || !operand || places > NUM_SHOWN_DIGITS ||
        (key != MEM_ADD && key != MEM_SUBTRACT) || !m->count || !memory_get(m, index))
        return CALC_INVALID;
    return memory_write_places(m, key, index, operand, places);
}

int memory_replace_at(Memory *m, int index, const Num *val, uint8_t places) {
    if (!valid(m) || !val || places > NUM_SHOWN_DIGITS || !m->count || !memory_get(m, index))
        return CALC_INVALID;
    if (num_err(val)) return num_err(val);
    Num copy = num_copy(val);
    int err = num_err(&copy);
    if (err) {
        num_free(&copy);
        return err;
    }
    num_free(&m->values[index]);
    m->values[index] = copy;
    m->places[index] = places;
    m->entry_gen[index]++;
    m->gen++;
    return CALC_OK;
}
