#include "../libc/syscall.h"

#define GPT_SECTOR_SIZE  512
#define EXFS_MAGIC       0x45584653U
#define EXFS_VERSION     1U
#define EXFS_BLOCK_SIZE  4096U

typedef struct __attribute__((packed)) {
    uint8_t  boot_indicator;
    uint8_t  start_chs[3];
    uint8_t  os_type;
    uint8_t  end_chs[3];
    uint32_t starting_lba;
    uint32_t size_lba;
} mbr_part_t;

typedef struct __attribute__((packed)) {
    uint8_t    boot_code[446];
    mbr_part_t parts[4];
    uint16_t   signature;
} protective_mbr_t;

typedef struct __attribute__((packed)) {
    uint64_t signature;          /* "EFI PART" */
    uint32_t revision;           /* 0x00010000 */
    uint32_t header_size;        /* 92 */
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
} gpt_header_t;

typedef struct __attribute__((packed)) {
    uint8_t  type_guid[16];
    uint8_t  unique_guid[16];
    uint64_t first_lba;
    uint64_t last_lba;
    uint64_t attrs;
    uint16_t name[36];
} gpt_entry_t;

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
} exfs_sb_disk_t;

static void println(const char *s) { puts(s); putc('\n'); }

static uint32_t crc32_calc(const uint8_t *buf, uint64_t len)
{
    uint32_t crc = 0xFFFFFFFFU;
    for (uint64_t i = 0; i < len; i++) {
        crc ^= buf[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1U);
            crc = (crc >> 1) ^ (0xEDB88320U & mask);
        }
    }
    return ~crc;
}

static void set_utf16_name(gpt_entry_t *e, const char *src)
{
    for (int i = 0; i < 36; i++) e->name[i] = 0;
    for (int i = 0; i < 35 && src[i]; i++) e->name[i] = (uint16_t)(uint8_t)src[i];
}

static int install_gpt_and_exfs(const char *target_dev, uint64_t total_sectors)
{
    if (total_sectors < 16384) return -1;

    int fd = open(target_dev, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0) return -1;

    /* LBA 0: Protective MBR */
    protective_mbr_t mbr;
    memset_u(&mbr, 0, sizeof(mbr));
    mbr.parts[0].os_type = 0xEE;
    mbr.parts[0].starting_lba = 1;
    mbr.parts[0].size_lba = (total_sectors > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : (uint32_t)(total_sectors - 1);
    mbr.signature = 0xAA55;
    if (write(fd, &mbr, sizeof(mbr)) != (int64_t)sizeof(mbr)) { close(fd); return -1; }

    /* LBA 2..33: Partition entries (2 partitions: ESP + Exploidus ExFS) */
    static gpt_entry_t entries[128];
    memset_u(entries, 0, sizeof(entries));

    /* Partition 0: EFI System Partition (LBA 2048 .. 6143, 2 MiB) */
    entries[0].type_guid[0] = 0x28; entries[0].type_guid[1] = 0x73;
    entries[0].type_guid[2] = 0x2A; entries[0].type_guid[3] = 0xC1;
    entries[0].unique_guid[0] = 0xE1;
    entries[0].first_lba = 2048;
    entries[0].last_lba  = 6143;
    set_utf16_name(&entries[0], "EFI System");

    /* Partition 1: Exploidus ExFS Root (LBA 6144 .. total_sectors - 34) */
    uint64_t root_first = 6144;
    uint64_t root_last  = total_sectors - 34;
    entries[1].type_guid[0] = 0x45; entries[1].type_guid[1] = 0x58;
    entries[1].type_guid[2] = 0x46; entries[1].type_guid[3] = 0x53;
    entries[1].unique_guid[0] = 0xE2;
    entries[1].first_lba = root_first;
    entries[1].last_lba  = root_last;
    set_utf16_name(&entries[1], "Exploidus Root");

    /* LBA 1: Primary GPT header */
    gpt_header_t hdr;
    memset_u(&hdr, 0, sizeof(hdr));
    hdr.signature        = 0x5452415020494645ULL; /* "EFI PART" */
    hdr.revision         = 0x00010000U;
    hdr.header_size      = 92;
    hdr.current_lba      = 1;
    hdr.backup_lba       = total_sectors - 1;
    hdr.first_usable_lba = 34;
    hdr.last_usable_lba  = total_sectors - 34;
    hdr.disk_guid[0]     = 0x45;
    hdr.disk_guid[1]     = 0x58;
    hdr.part_entries_lba = 2;
    hdr.num_part_entries = 128;
    hdr.part_entry_size  = sizeof(gpt_entry_t);
    hdr.part_array_crc32 = crc32_calc((const uint8_t *)entries, sizeof(entries));
    hdr.header_crc32     = crc32_calc((const uint8_t *)&hdr, hdr.header_size);

    if (write(fd, &hdr, sizeof(hdr)) != (int64_t)sizeof(hdr)) { close(fd); return -1; }
    if (write(fd, entries, sizeof(entries)) != (int64_t)sizeof(entries)) { close(fd); return -1; }

    /* Pad up to ExFS root partition start (LBA 6144) */
    uint8_t zero_sec[GPT_SECTOR_SIZE];
    memset_u(zero_sec, 0, sizeof(zero_sec));
    uint64_t cur_lba = 34;
    while (cur_lba < root_first) {
        if (write(fd, zero_sec, GPT_SECTOR_SIZE) != GPT_SECTOR_SIZE) { close(fd); return -1; }
        cur_lba++;
    }

    /* Write ExFS superblock at root_first */
    uint64_t exfs_blocks = (root_last - root_first + 1) / (EXFS_BLOCK_SIZE / GPT_SECTOR_SIZE);
    exfs_sb_disk_t sb;
    memset_u(&sb, 0, sizeof(sb));
    sb.magic              = EXFS_MAGIC;
    sb.version            = EXFS_VERSION;
    sb.total_blocks       = exfs_blocks;
    sb.free_blocks        = (exfs_blocks > 64) ? (exfs_blocks - 64) : 0;
    sb.total_inodes       = 4096;
    sb.free_inodes        = 4095;
    sb.block_bitmap_block = 1;
    sb.bitmap_size        = 1;
    sb.inode_table_block  = 2;
    sb.journal_block      = 34;
    sb.journal_size       = 16;
    sb.provenance_block   = 50;
    sb.provenance_size    = 14;
    sb.data_start_block   = 64;
    if (write(fd, &sb, sizeof(sb)) != (int64_t)sizeof(sb)) { close(fd); return -1; }

    close(fd);
    return 0;
}

int main(int argc, char **argv)
{
    const char *target = "/dev/sda";
    if (argc >= 2 && argv && argv[1] && argv[1][0]) {
        target = argv[1];
    }

    println("=== Exploidus Drive Installer (ex-installer) ===");
    puts("Target disk: "); println(target);
    println("[1/3] Writing Protective MBR + GPT partition table (ESP + ExFS)...");
    if (install_gpt_and_exfs(target, 131072ULL) != 0) {
        println("[FAIL] Could not partition/format target disk.");
        syscall1(SYS_EXIT, 1);
        return 1;
    }
    println("[2/3] Formatted Exploidus Root with ExFS v1 superblock (4 KiB blocks).");
    println("[3/3] GPT + ExFS deployment complete. Ready for GRUB stage.");

    syscall1(SYS_EXIT, 0);
    return 0;
}
