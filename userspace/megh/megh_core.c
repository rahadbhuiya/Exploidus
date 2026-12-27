#include "megh.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 
 * Arena & Scratch Allocators
 */

struct MeghArenaChunk {
    struct MeghArenaChunk *next;
    size_t capacity;
    size_t used;
    _Alignas(16) uint8_t data[];
};

static MeghArenaChunk *megh__chunk_create(size_t capacity) {
    size_t cap = capacity < 4096 ? 4096 : capacity;
    if (cap > SIZE_MAX - sizeof(MeghArenaChunk)) {
        return NULL;
    }
    MeghArenaChunk *chunk = (MeghArenaChunk *)malloc(sizeof(MeghArenaChunk) + cap);
    if (!chunk) {
        return NULL;
    }
    chunk->next = NULL;
    chunk->capacity = cap;
    chunk->used = 0;
    return chunk;
}

MeghArena *megh_arena_create(size_t initial_capacity) {
    size_t cap = initial_capacity ? initial_capacity : (64 * 1024);
    MeghArena *arena = (MeghArena *)calloc(1, sizeof(MeghArena));
    if (!arena) {
        return NULL;
    }
    MeghArenaChunk *first = megh__chunk_create(cap);
    if (!first) {
        free(arena);
        return NULL;
    }
    arena->head = first;
    arena->current = first;
    arena->default_chunk_size = first->capacity;
    arena->total_allocated = first->capacity;
    arena->total_used = 0;
    return arena;
}

void megh_arena_destroy(MeghArena *arena) {
    if (!arena) {
        return;
    }
    MeghArenaChunk *c = arena->head;
    while (c) {
        MeghArenaChunk *next = c->next;
        free(c);
        c = next;
    }
    free(arena);
}

void megh_arena_reset(MeghArena *arena) {
    if (!arena) {
        return;
    }
    for (MeghArenaChunk *c = arena->head; c != NULL; c = c->next) {
        c->used = 0;
    }
    arena->current = arena->head;
    arena->total_used = 0;
}

static bool megh__chunk_fit(MeghArenaChunk *c, size_t size, size_t a,
                            size_t *out_aligned_pos) {
    uintptr_t base = (uintptr_t)c->data;
    if (c->used > c->capacity) {
        return false;
    }
    uintptr_t cur = base + c->used;
    if (cur > UINTPTR_MAX - (a - 1)) {
        return false;
    }
    uintptr_t aligned = MEGH_ALIGN_UP(cur, a);
    size_t aligned_pos = (size_t)(aligned - base);
    if (aligned_pos > c->capacity || size > c->capacity - aligned_pos) {
        return false;
    }
    *out_aligned_pos = aligned_pos;
    return true;
}

void *megh_arena_alloc_aligned(MeghArena *arena, size_t size, size_t align) {
    if (!arena || size == 0) {
        return NULL;
    }
    size_t a = align < sizeof(void *) ? sizeof(void *) : align;
    if ((a & (a - 1)) != 0 || size > SIZE_MAX - a) {
        return NULL;
    }
    MeghArenaChunk *c = arena->current;
    size_t aligned_pos = 0;

    if (!megh__chunk_fit(c, size, a, &aligned_pos)) {
        /* Try walking existing next chunks (e.g., after reset) */
        while (c->next) {
            c = c->next;
            if (megh__chunk_fit(c, size, a, &aligned_pos)) {
                arena->current = c;
                break;
            }
        }
        if (!megh__chunk_fit(c, size, a, &aligned_pos)) {
            size_t needed = size + a;
            size_t next_cap = MEGH_MAX(arena->default_chunk_size, needed);
            MeghArenaChunk *fresh = megh__chunk_create(next_cap);
            if (!fresh) {
                return NULL;
            }
            c->next = fresh;
            c = fresh;
            arena->current = fresh;
            arena->total_allocated += fresh->capacity;
            if (!megh__chunk_fit(c, size, a, &aligned_pos)) {
                return NULL;
            }
        }
    }

    void *ptr = c->data + aligned_pos;
    size_t delta = (aligned_pos + size) - c->used;
    c->used = aligned_pos + size;
    arena->total_used += delta;
    return ptr;
}

void *megh_arena_alloc(MeghArena *arena, size_t size) {
    return megh_arena_alloc_aligned(arena, size, 16);
}

void *megh_arena_alloc_zero(MeghArena *arena, size_t size) {
    void *p = megh_arena_alloc_aligned(arena, size, 16);
    if (p) {
        memset(p, 0, size);
    }
    return p;
}

MeghTemp megh_temp_begin(MeghArena *arena) {
    MeghTemp t = {0};
    if (arena && arena->current) {
        t.arena = arena;
        t.saved_chunk = arena->current;
        t.saved_pos = arena->current->used;
        t.saved_total_used = arena->total_used;
    }
    return t;
}

void megh_temp_end(MeghTemp temp) {
    if (!temp.arena || !temp.saved_chunk) {
        return;
    }
    for (MeghArenaChunk *c = temp.saved_chunk->next; c != NULL; c = c->next) {
        c->used = 0;
    }
    temp.saved_chunk->used = temp.saved_pos;
    temp.arena->current = temp.saved_chunk;
    temp.arena->total_used = temp.saved_total_used;
}

/* 
 * Generation-Indexed Handle Pool (UAF-Safe)
 */

struct MeghPool {
    uint8_t *items;
    uint32_t *generations;
    uint8_t *occupied;
    uint32_t *free_list;
    uint32_t free_top;
    uint32_t capacity;
    uint32_t alive;
    size_t item_size;
};

MeghPool *megh_pool_create(MeghArena *arena, size_t item_size, uint32_t capacity) {
    if (!arena || item_size == 0 || capacity == 0) {
        return NULL;
    }
    MeghPool *pool = megh_push_struct(arena, MeghPool);
    if (!pool) {
        return NULL;
    }
    size_t aligned_item = MEGH_ALIGN_UP(item_size, 16);
    pool->items = (uint8_t *)megh_arena_alloc_zero(arena, aligned_item * capacity);
    pool->generations = megh_push_array(arena, uint32_t, capacity);
    pool->occupied = megh_push_array(arena, uint8_t, capacity);
    pool->free_list = megh_push_array(arena, uint32_t, capacity);
    if (!pool->items || !pool->generations || !pool->occupied || !pool->free_list) {
        return NULL;
    }
    pool->capacity = capacity;
    pool->item_size = aligned_item;
    pool->alive = 0;
    pool->free_top = capacity;
    for (uint32_t i = 0; i < capacity; i++) {
        pool->generations[i] = 1;
        pool->free_list[i] = capacity - 1 - i;
    }
    return pool;
}

MeghHandle megh_pool_alloc(MeghPool *pool, void **out_ptr) {
    if (!pool || pool->free_top == 0) {
        if (out_ptr) {
            *out_ptr = NULL;
        }
        return MEGH_HANDLE_INVALID;
    }
    uint32_t idx = pool->free_list[--pool->free_top];
    pool->occupied[idx] = 1;
    pool->alive++;
    uint8_t *slot = pool->items + ((size_t)idx * pool->item_size);
    memset(slot, 0, pool->item_size);
    if (out_ptr) {
        *out_ptr = slot;
    }
    return (MeghHandle){idx, pool->generations[idx]};
}

void *megh_pool_get(const MeghPool *pool, MeghHandle handle) {
    if (!pool || handle.gen == 0 || handle.index >= pool->capacity) {
        return NULL;
    }
    if (!pool->occupied[handle.index] ||
        pool->generations[handle.index] != handle.gen) {
        return NULL;
    }
    return pool->items + ((size_t)handle.index * pool->item_size);
}

bool megh_pool_free(MeghPool *pool, MeghHandle handle) {
    if (!pool || handle.gen == 0 || handle.index >= pool->capacity) {
        return false;
    }
    if (!pool->occupied[handle.index] ||
        pool->generations[handle.index] != handle.gen) {
        return false;
    }
    pool->occupied[handle.index] = 0;
    pool->generations[handle.index]++;
    if (pool->generations[handle.index] == 0) {
        pool->generations[handle.index] = 1;
    }
    pool->free_list[pool->free_top++] = handle.index;
    pool->alive--;
    return true;
}

uint32_t megh_pool_alive_count(const MeghPool *pool) {
    return pool ? pool->alive : 0;
}

/* 
 *  Fat-Pointer String Slices (MeghStr8)
 */

MeghStr8 megh_str8_from_cstr(const char *cstr) {
    if (!cstr) {
        return (MeghStr8){NULL, 0};
    }
    return (MeghStr8){(const uint8_t *)cstr, strlen(cstr)};
}

const char *megh_str8_to_cstr(MeghArena *arena, MeghStr8 s) {
    char *buf = (char *)megh_arena_alloc(arena, s.len + 1);
    if (!buf) {
        return NULL;
    }
    if (s.len > 0 && s.data) {
        memcpy(buf, s.data, s.len);
    }
    buf[s.len] = '\0';
    return buf;
}

MeghStr8 megh_str8_dup(MeghArena *arena, MeghStr8 s) {
    if (s.len == 0) {
        return (MeghStr8){(const uint8_t *)"", 0};
    }
    uint8_t *buf = (uint8_t *)megh_arena_alloc(arena, s.len + 1);
    if (!buf) {
        return (MeghStr8){NULL, 0};
    }
    memcpy(buf, s.data, s.len);
    buf[s.len] = '\0';
    return (MeghStr8){buf, s.len};
}

MeghStr8 megh_str8_fmt(MeghArena *arena, const char *fmt, ...) {
    va_list args, args_copy;
    va_start(args, fmt);
    va_copy(args_copy, args);
    int needed = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    if (needed < 0) {
        va_end(args_copy);
        return (MeghStr8){NULL, 0};
    }
    size_t len = (size_t)needed;
    char *buf = (char *)megh_arena_alloc(arena, len + 1);
    if (!buf) {
        va_end(args_copy);
        return (MeghStr8){NULL, 0};
    }
    vsnprintf(buf, len + 1, fmt, args_copy);
    va_end(args_copy);
    return (MeghStr8){(const uint8_t *)buf, len};
}

MeghStr8 megh_str8_slice(MeghStr8 s, size_t start, size_t end) {
    size_t clamped_start = MEGH_MIN(start, s.len);
    size_t clamped_end = MEGH_MIN(end, s.len);
    if (clamped_end <= clamped_start) {
        return (MeghStr8){s.data ? s.data + clamped_start : NULL, 0};
    }
    return (MeghStr8){s.data + clamped_start, clamped_end - clamped_start};
}

bool megh_str8_eq(MeghStr8 a, MeghStr8 b) {
    if (a.len != b.len) {
        return false;
    }
    if (a.len == 0) {
        return true;
    }
    return memcmp(a.data, b.data, a.len) == 0;
}

bool megh_str8_starts_with(MeghStr8 s, MeghStr8 prefix) {
    if (prefix.len > s.len) {
        return false;
    }
    if (prefix.len == 0) {
        return true;
    }
    return memcmp(s.data, prefix.data, prefix.len) == 0;
}

bool megh_str8_ends_with(MeghStr8 s, MeghStr8 suffix) {
    if (suffix.len > s.len) {
        return false;
    }
    if (suffix.len == 0) {
        return true;
    }
    return memcmp(s.data + (s.len - suffix.len), suffix.data, suffix.len) == 0;
}

ptrdiff_t megh_str8_find(MeghStr8 haystack, MeghStr8 needle) {
    if (needle.len == 0) {
        return 0;
    }
    if (needle.len > haystack.len) {
        return -1;
    }
    for (size_t i = 0; i <= haystack.len - needle.len; i++) {
        if (memcmp(haystack.data + i, needle.data, needle.len) == 0) {
            return (ptrdiff_t)i;
        }
    }
    return -1;
}

static bool megh__is_space(uint8_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' ||
           c == '\f';
}

MeghStr8 megh_str8_trim(MeghStr8 s) {
    size_t start = 0;
    size_t end = s.len;
    while (start < end && megh__is_space(s.data[start])) {
        start++;
    }
    while (end > start && megh__is_space(s.data[end - 1])) {
        end--;
    }
    return megh_str8_slice(s, start, end);
}

/* 
 *  Type-Safe Dynamic Array Backing
 */

void *megh__vec_grow(void *vec, MeghArena *arena, size_t elem_size,
                    size_t add_count) {
    size_t cur_len = vec ? megh_vec_hdr(vec)->len : 0;
    size_t cur_cap = vec ? megh_vec_hdr(vec)->cap : 0;
    MeghArena *a = vec ? megh_vec_hdr(vec)->arena : arena;
    if (!a || elem_size == 0 || add_count > SIZE_MAX - cur_len) {
        return NULL;
    }
    size_t min_cap = cur_len + add_count;
    size_t new_cap = (cur_cap && cur_cap <= SIZE_MAX / 2) ? cur_cap * 2 : 8;
    if (new_cap < min_cap) {
        new_cap = min_cap;
    }
    if (new_cap > (SIZE_MAX - sizeof(MeghVecHeader)) / elem_size) {
        return NULL;
    }
    MeghVecHeader *hdr = (MeghVecHeader *)megh_arena_alloc_aligned(
        a, sizeof(MeghVecHeader) + new_cap * elem_size, 16);
    if (!hdr) {
        return NULL;
    }
    hdr->arena = a;
    hdr->len = cur_len;
    hdr->cap = new_cap;
    hdr->_pad = 0;
    void *new_data = (void *)(hdr + 1);
    if (vec && cur_len > 0) {
        memcpy(new_data, vec, cur_len * elem_size);
    }
    return new_data;
}

/* 
 *  Open-Addressing Arena HashMap
 */

typedef enum MeghSlotState {
    MEGH_SLOT_EMPTY = 0,
    MEGH_SLOT_FILLED = 1,
    MEGH_SLOT_TOMBSTONE = 2,
} MeghSlotState;

typedef struct MeghMapSlot {
    uint64_t hash;
    MeghStr8 key;
    void *value;
    uint8_t state;
} MeghMapSlot;

struct MeghMap {
    MeghArena *arena;
    MeghMapSlot *slots;
    size_t capacity;
    size_t count;
    size_t tombstones;
    uint64_t seed;
};

static uint64_t megh__fnv1a(uint64_t seed, MeghStr8 key) {
    uint64_t h = 14695981039346656037ULL ^ seed;
    for (size_t i = 0; i < key.len; i++) {
        h ^= (uint64_t)key.data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static size_t megh__next_pow2(size_t n) {
    size_t max_pow2 = (SIZE_MAX >> 1) + 1;
    if (n > max_pow2) {
        return 0;
    }
    size_t p = 16;
    while (p < n) {
        p <<= 1;
    }
    return p;
}

MeghMap *megh_map_create(MeghArena *arena, size_t initial_buckets) {
    if (!arena) {
        return NULL;
    }
    size_t cap = megh__next_pow2(initial_buckets ? initial_buckets : 32);
    if (cap == 0) {
        return NULL;
    }
    MeghMap *map = megh_push_struct(arena, MeghMap);
    if (!map) {
        return NULL;
    }
    map->arena = arena;
    map->capacity = cap;
    map->seed = ((uint64_t)(uintptr_t)map) ^ (((uint64_t)(uintptr_t)arena) << 17);
    map->slots = megh_push_array(arena, MeghMapSlot, cap);
    return map->slots ? map : NULL;
}

static bool megh__map_rehash(MeghMap *map, size_t new_cap) {
    MeghMapSlot *new_slots = megh_push_array(map->arena, MeghMapSlot, new_cap);
    if (!new_slots) {
        return false;
    }
    size_t mask = new_cap - 1;
    for (size_t i = 0; i < map->capacity; i++) {
        MeghMapSlot *old = &map->slots[i];
        if (old->state != MEGH_SLOT_FILLED) {
            continue;
        }
        size_t idx = (size_t)(old->hash & mask);
        while (new_slots[idx].state == MEGH_SLOT_FILLED) {
            idx = (idx + 1) & mask;
        }
        new_slots[idx] = *old;
    }
    map->slots = new_slots;
    map->capacity = new_cap;
    map->tombstones = 0;
    return true;
}

bool megh_map_set(MeghMap *map, MeghStr8 key, void *value) {
    if (!map) {
        return false;
    }
    if ((map->count + map->tombstones + 1) * 10 >= map->capacity * 7) {
        size_t next_cap =
            (map->count * 2 >= map->capacity) ? map->capacity * 2 : map->capacity;
        if (!megh__map_rehash(map, next_cap)) {
            return false;
        }
    }
    uint64_t hash = megh__fnv1a(map->seed, key);
    size_t mask = map->capacity - 1;
    size_t idx = (size_t)(hash & mask);
    size_t first_tomb = (size_t)-1;

    for (;;) {
        MeghMapSlot *slot = &map->slots[idx];
        if (slot->state == MEGH_SLOT_EMPTY) {
            MeghStr8 dup = megh_str8_dup(map->arena, key);
            if (key.len > 0 && !dup.data) {
                return false;
            }
            size_t dst = (first_tomb != (size_t)-1) ? first_tomb : idx;
            if (map->slots[dst].state == MEGH_SLOT_TOMBSTONE) {
                map->tombstones--;
            }
            map->slots[dst].hash = hash;
            map->slots[dst].key = dup;
            map->slots[dst].value = value;
            map->slots[dst].state = MEGH_SLOT_FILLED;
            map->count++;
            return true;
        }
        if (slot->state == MEGH_SLOT_TOMBSTONE && first_tomb == (size_t)-1) {
            first_tomb = idx;
        } else if (slot->state == MEGH_SLOT_FILLED && slot->hash == hash &&
                   megh_str8_eq(slot->key, key)) {
            slot->value = value;
            return true;
        }
        idx = (idx + 1) & mask;
    }
}

void *megh_map_get(const MeghMap *map, MeghStr8 key, bool *out_found) {
    if (out_found) {
        *out_found = false;
    }
    if (!map || map->count == 0) {
        return NULL;
    }
    uint64_t hash = megh__fnv1a(map->seed, key);
    size_t mask = map->capacity - 1;
    size_t idx = (size_t)(hash & mask);

    for (size_t probe = 0; probe < map->capacity; probe++) {
        const MeghMapSlot *slot = &map->slots[idx];
        if (slot->state == MEGH_SLOT_EMPTY) {
            return NULL;
        }
        if (slot->state == MEGH_SLOT_FILLED && slot->hash == hash &&
            megh_str8_eq(slot->key, key)) {
            if (out_found) {
                *out_found = true;
            }
            return slot->value;
        }
        idx = (idx + 1) & mask;
    }
    return NULL;
}

bool megh_map_remove(MeghMap *map, MeghStr8 key) {
    if (!map || map->count == 0) {
        return false;
    }
    uint64_t hash = megh__fnv1a(map->seed, key);
    size_t mask = map->capacity - 1;
    size_t idx = (size_t)(hash & mask);

    for (size_t probe = 0; probe < map->capacity; probe++) {
        MeghMapSlot *slot = &map->slots[idx];
        if (slot->state == MEGH_SLOT_EMPTY) {
            return false;
        }
        if (slot->state == MEGH_SLOT_FILLED && slot->hash == hash &&
            megh_str8_eq(slot->key, key)) {
            slot->state = MEGH_SLOT_TOMBSTONE;
            slot->value = NULL;
            map->count--;
            map->tombstones++;
            return true;
        }
        idx = (idx + 1) & mask;
    }
    return false;
}

size_t megh_map_len(const MeghMap *map) {
    return map ? map->count : 0;
}
