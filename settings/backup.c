#include "fw.h"
#include "../play/gl.h"

/* Stock passes 0x800 bytes to its SAVE reader and writer. The
 * underlying writer rounds that size up to the device write unit. */
enum { SAVE_SECTORS = 4, WRITE_SECTORS = 16, SECTOR_BYTES = 512, BACKUP_MAGIC = 0x3353464e };
static u32 sector[SECTOR_BYTES / sizeof(u32)];

static u32 hash_sector(u32 checksum)
{
    const u8 *bytes = (const u8 *)sector;
    for (u32 i = 0; i < SECTOR_BYTES; ++i)
        checksum = (checksum ^ bytes[i]) * 16777619u;
    return checksum;
}

static int export_backup(void)
{
    if (DMA_BUSY || AUDIO_H || PLAY_STATE == 3)
        return -1;
    if (fw_read(DEV_DB, 0, SECTOR_BYTES, sector) || sector[0] != 0x45564153)
        return -2;

    const char *name = FS_TYPE == 3 ? "NANOSAVE.BIN" : "NANOSAVEBIN";
    int file = fw_file_create("\\", name);
    if (file < 0)
        return -3;

    int result = 0;
    u32 checksum = 2166136261u;
    for (u32 index = 0; index < SAVE_SECTORS; ++index) {
        u32 offset = index * SECTOR_BYTES;
        fw_wdt();
        if (index && fw_read(DEV_DB, offset, SECTOR_BYTES, sector)) {
            result = -4;
            break;
        }
        checksum = hash_sector(checksum);
        if (fw_file_write(sector, offset, SECTOR_BYTES, file) != SECTOR_BYTES) {
            result = -4;
            break;
        }
    }
    if (!result) {
        for (u32 i = 0; i < sizeof sector / sizeof *sector; ++i)
            sector[i] = 0;
        sector[0] = BACKUP_MAGIC;
        sector[1] = checksum;
        if (fw_file_write(sector, SAVE_SECTORS * SECTOR_BYTES, SECTOR_BYTES, file) != SECTOR_BYTES)
            result = -4;
    }

    int closed = fw_file_close(file);
    if (result && !closed)
        fw_file_delete("\\", name);
    return result ? result : closed;
}

#define fw_geometry FW(0x0306c106, int, u32, u16 *)

#define fs_root FW(0x0305bb3c, u32, const char *)
#define fs_entry FW(0x0305b492, int, u8 *, u32, u32)
#define fs_open FW(0x0305beba, int, u8 *, u32, u32, u32, const char *)
#define fs_read FW(FREAD_ADDR, u32, void *, u32, u32)

static int open_backup(void)
{
    /* The stock FAT directory and open ABIs are verified for internal FAT32. */
    if (FS_TYPE != 2)
        return -1;
    u32 root = fs_root("\\");
    if (root >= CLUSTER_BAD)
        return -1;
    u8 entry[32];
    for (u32 index = 0; index < 256; ++index) {
        if (fs_entry(entry, root, index) || !entry[0])
            break;
        if (entry[11] & 0x18)
            continue;
        static const char name[] = "NANOSAVEBIN";
        unsigned length = 0;
        while (length < 11 && entry[length] == (u8)name[length])
            ++length;
        if (length == 11)
            return fs_open(entry, root, index, 3, "R");
    }
    return -1;
}

static int read_backup(u32 *record)
{
    if (DMA_BUSY || AUDIO_H || PLAY_STATE == 3)
        return -1;
    if (fw_read(DEV_DB, 0, SECTOR_BYTES, sector) || sector[0] != 0x45564153)
        return -2;
    u32 version = sector[1];
    int file = open_backup();
    if (file < 0)
        return -3;
    if (file >= NFILES)
        return -3;

    const struct file *info = (const struct file *)(FILES + file * FILE_SIZE);
    int valid = info->size == (SAVE_SECTORS + 1) * SECTOR_BYTES;
    u32 checksum = 2166136261u;
    for (u32 index = 0; valid && index < SAVE_SECTORS; ++index) {
        fw_wdt();
        valid = fs_read(sector, SECTOR_BYTES, file) == SECTOR_BYTES &&
                (index || (sector[0] == 0x45564153 && sector[1] == version));
        if (valid) {
            checksum = hash_sector(checksum);
            if (record)
                for (u32 word = 0; word < sizeof sector / sizeof *sector; ++word)
                    record[index * (SECTOR_BYTES / sizeof(u32)) + word] = sector[word];
        }
    }
    if (valid)
        valid = fs_read(sector, SECTOR_BYTES, file) == SECTOR_BYTES &&
                sector[0] == BACKUP_MAGIC && sector[1] == checksum;
    for (u32 i = 2; valid && i < SECTOR_BYTES / sizeof(u32); ++i)
        valid = !sector[i];
    int closed = fw_file_close(file);
    return !valid ? -4 : closed;
}

int settings_check_backup(void)
{
    return read_backup(0);
}

static int restore_backup(int reboot)
{
    if (TRACK || DMA_BUSY || AUDIO_H || PLAY_STATE == 3)
        return -1;

    u32 record[WRITE_SECTORS * SECTOR_BYTES / sizeof(u32)];
    int result = read_backup(record);
    if (result)
        return result;

    /* Preserve the rest of the measured V3.0.0 virtual write unit. */
    fw_lock();
    u16 geometry[4];
    if (fw_geometry(DEV_DB, geometry) || geometry[3] != WRITE_SECTORS) {
        fw_unlock();
        return -5;
    }
    result = fw_read(DEV_DB, sizeof sector * SAVE_SECTORS,
                     sizeof sector * (WRITE_SECTORS - SAVE_SECTORS),
                     record + SAVE_SECTORS * (SECTOR_BYTES / sizeof(u32)));
    if (!result)
        result = fw_write(DEV_DB, 0, WRITE_SECTORS, record);
    for (u32 index = 0; !result && index < WRITE_SECTORS; ++index) {
        fw_wdt();
        result = fw_read(DEV_DB, index * SECTOR_BYTES, SECTOR_BYTES, sector);
        for (u32 word = 0; !result && word < sizeof sector / sizeof *sector; ++word)
            if (sector[word] != record[index * (SECTOR_BYTES / sizeof(u32)) + word])
                result = -6;
    }
    if (!result && reboot) {
        /* Keep stale live settings from running again after the write. */
        __asm__ volatile("dsb" ::: "memory");
        *(volatile u32 *)0xe000ed0c = 0x05fa0004;
        __asm__ volatile("dsb" ::: "memory");
        for (;;)
            __asm__ volatile("wfi");
    }
    fw_unlock();
    return result;
}

/* These two entries are linked only into the emulator probe overlay. */
int settings_restore_probe(void)
{
    return restore_backup(0);
}

int settings_restore_reboot_probe(void)
{
    return restore_backup(1);
}

__attribute__((section(".text.entry")))
int settings_export(u32 action)
{
    int result = action & 1 ? restore_backup(1) : export_backup();
    if (action & 2) {
        return FW(0x030515e0, int, u32)(result ? 0x73 : 0x71);
    }
    return result;
}
