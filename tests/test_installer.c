#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>

#define EXFS_MAGIC 0x45584653U

typedef struct __attribute__((packed)) {
    uint64_t signature;
    uint32_t revision;
    uint32_t header_size;
    uint32_t header_crc32;
    uint32_t reserved;
    uint64_t current_lba;
    uint64_t backup_lba;
    uint64_t first_usable_lba;
    uint64_t last_usable_lba;
    uint8_t  disk_guid[16];
    uint64_t part_entries_lba;
    uint32_t num_part_entries;
    uint32_t part_entry_size;
    uint32_t part_array_crc32;
    uint8_t  pad[420];
} gpt_hdr_test_t;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint64_t total_blocks;
    uint64_t free_blocks;
    uint64_t total_inodes;
    uint64_t free_inodes;
    uint64_t inode_table_block;
    uint64_t block_bitmap_block;
    uint64_t data_start_block;
    uint64_t provenance_block;
    uint64_t provenance_size;
    uint8_t  fs_uuid[16];
    uint64_t journal_block;
    uint64_t journal_size;
    uint64_t bitmap_size;
    uint8_t  reserved[3976];
} exfs_sb_test_t;

static uint32_t crc32_test(const uint8_t *buf, size_t len)
{
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

int main(void)
{
    assert(sizeof(gpt_hdr_test_t) == 512);
    assert(sizeof(exfs_sb_test_t) == 4096);

    gpt_hdr_test_t hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.signature = 0x5452415020494645ULL;
    hdr.revision = 0x00010000U;
    hdr.header_size = 92;
    hdr.header_crc32 = crc32_test((const uint8_t *)&hdr, hdr.header_size);
    assert(hdr.header_crc32 != 0);

    exfs_sb_test_t sb;
    memset(&sb, 0, sizeof(sb));
    sb.magic = EXFS_MAGIC;
    sb.version = 1;
    assert(sb.magic == 0x45584653U);

    printf("PASS: test_installer GPT (512B) + ExFS superblock (4096B) layout\n");
    return 0;
}
