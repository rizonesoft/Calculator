#pragma once
#include "num.h"

enum { MEMORY_LIMIT = 100 };
typedef enum { MEM_CLEAR, MEM_RECALL, MEM_ADD, MEM_SUBTRACT, MEM_STORE } MemoryKey;

/* Zero-initialize before use. The owner clears the list before releasing it. */
typedef struct {
    Num values[MEMORY_LIMIT];
    uint8_t places[MEMORY_LIMIT];
    uint64_t ids[MEMORY_LIMIT];
    uint64_t entry_gen[MEMORY_LIMIT];
    uint64_t next_id;
    int count;
    uint64_t gen;
} Memory;

/* Borrowed until the next change. Index zero is the newest value. */
const Num *memory_get(const Memory *m, int index);
uint8_t memory_places(const Memory *m, int index);
uint64_t memory_id(const Memory *m, int index);
uint64_t memory_entry_gen(const Memory *m, int index);
int memory_find_id(const Memory *m, uint64_t id);
bool memory_set_places(Memory *m, int index, uint8_t places);
bool memory_enabled(const Memory *m, MemoryKey key);
bool memory_remove(Memory *m, int index);
int memory_insert_at(Memory *m, int index, const Num *val, uint8_t places);
void memory_clear(Memory *m);
/* Store prepends, add and subtract update a selection (zero starts an empty list).
 * All failures leave the entire list intact. */
int memory_write(Memory *m, MemoryKey key, int index, const Num *operand);
int memory_write_places(Memory *m, MemoryKey key, int index, const Num *operand, uint8_t places);
/* Update or replace an existing entry only (refuses empty list and out-of-range index). */
int memory_update_at(Memory *m, MemoryKey key, int index, const Num *operand, uint8_t places);
int memory_replace_at(Memory *m, int index, const Num *val, uint8_t places);
