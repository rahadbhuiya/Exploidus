#pragma once
#include <stdint.h>
#include <stdbool.h>

#define PAGE_SIZE  4096UL
#define PAGE_SHIFT 12

typedef enum {
    ZONE_GREEN  = 0,
    ZONE_YELLOW = 1,
    ZONE_RED    = 2,
    ZONE_COUNT  = 3
} mem_zone_t;

#define PF_FREE   (1 << 0)
#define PF_LOCKED (1 << 1)
#define PF_AUDIT  (1 << 2)

typedef struct {
    uint32_t   ref_count;
    mem_zone_t zone;
    uint8_t    flags;
    uint8_t    _pad[3];
} page_frame_t;

void       pmm_init(uint64_t mem_base, uint64_t mem_size);
uint64_t   pmm_alloc(mem_zone_t zone);
void       pmm_free(uint64_t phys);
mem_zone_t pmm_zone_of(uint64_t phys);
uint64_t   pmm_free_pages(mem_zone_t zone);

uint64_t   pmm_total_pages(void);
void       pmm_ref(uint64_t phys);

typedef struct {
    uint64_t total_kb;     /* total physical memory PMM manages */
    uint64_t free_kb;
    uint64_t used_kb;      /* total_kb - free_kb */
} meminfo_t;