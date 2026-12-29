#include "shared.h"
#include "binary.h"
#include "exfat.h"
#include "../play/gl.h"

#define SD_DEVICE 0x40000u
#define INTERNAL_DEVICE 0x30002u    /* user partition disk on internal storage */
#define fw_card_ready FW(0x0306c154, int, uint32_t device)
#define fw_card_present FW(0x0306c176, int, uint32_t device)
#define fw_card_open FW(0x0306c198, int, uint32_t device)
#define eq_text_swap FW(0x03051550, unsigned, const struct eq_file *file)
/* Stock 0x03058fc4(5): read the channel-enable register, no writes.
 * AudioStart uses this same channel before beginning the next transfer. */
#define PCM_DMA_RUNNING ((*(volatile uint32_t *)0x600003a0) & (1u << 5))

static uint32_t staged_size;
struct preset_coefficients eq_overlay_bank;

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8
        | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static enum eq_status mount(uint32_t device)
{
    volume.read = read_device;
    volume.context = (void *)device;
    /* As the stock mount at 0x0305adf0. After a normal restart nothing has
     * initialised the card yet, and every raw read of it fails. */
    if (!fw_card_ready(device) && fw_card_present(device))
        fw_card_open(device);
    if (read_device(volume.context, 0, volume.sector))
        return EQ_IO;
    const uint8_t *boot = volume.sector;
    if (boot[510] != 0x55 || boot[511] != 0xaa)
        return EQ_INVALID;
    /* Same rules as the stock mount at 0x0305abfc: the volume may start at
     * sector 0 without a partition table, and the partition type is ignored.
     * Bytes 3..6 are "EXFA", bytes 82..85 are "FAT3". */
    uint32_t start = 0, sectors = UINT32_MAX;
    if (le32(boot + 3) != 0x41465845 && le32(boot + 82) != 0x33544146) {
        start = le32(boot + 446 + 8);
        sectors = le32(boot + 446 + 12);
        if (!start || !sectors || start > UINT32_MAX - sectors)
            return EQ_INVALID;
        if (read_device(volume.context, start, volume.sector))
            return EQ_IO;
    }
    if (le32(boot + 3) == 0x41465845)
        return eq_mount_exfat(&volume, start, sectors);
    return eq_mount(&volume, start, sectors);
}

static enum eq_status discover(uint32_t device, eq_visit visitor, void *context)
{
    enum eq_status result = mount(device);
    if (result != EQ_OK)
        return result;
    return (volume.exfat ? eq_discover_exfat_kinds : eq_discover_kinds)(
        &volume, EQ_KIND_EQB | EQ_KIND_TXT, visitor, context);
}

typedef int (*configure_bank)(const struct peq_band *, u32, int, u32);

enum { CATALOG_ROWS = 8, CATALOG_LABEL_UNITS = 36 };

/* Module 65 clears these on a full load. The two TXT workers cannot write
 * here, so an in-progress track keeps the same menu catalog. */
uint32_t eq_cache_tag __attribute__((section(".catalog.tag")));
static uint64_t catalog_identities[CATALOG_ROWS] __attribute__((section(".catalog.ids")));
static uint16_t catalog_labels[CATALOG_ROWS][CATALOG_LABEL_UNITS]
    __attribute__((section(".catalog.labels")));

static unsigned name_unit(const char *alias, const uint16_t *label, unsigned i)
{
    return label ? label[i] : (unsigned char)alias[i];
}

static unsigned name_length(const char *alias, const uint16_t *label)
{
    unsigned length = 0;
    while (name_unit(alias, label, length))
        ++length;
    return length;
}

/* Copy length units, or as many as fit, without splitting a surrogate pair. */
static void copy_label(uint16_t *out, unsigned capacity, const char *alias,
                       const uint16_t *label, unsigned length)
{
    unsigned n = 0;
    if (length >= capacity)
        length = capacity - 1;
    for (; n < length; ++n)
        out[n] = name_unit(alias, label, n);
    if (n && (out[n - 1] & 0xfc00) == 0xd800)
        --n;
    out[n] = 0;
}

/* FNV-1a over UTF-16LE, including short aliases widened to UTF-16. The shared
 * identity spells the extension "eqb" for both formats, so a TXT and its
 * converted EQB match, as do selections saved by EQB-only firmware. */
static uint64_t name_identity(const char *alias, const uint16_t *label, int shared)
{
    uint64_t key = UINT64_C(14695981039346656037);
    unsigned length = name_length(alias, label);
    for (unsigned i = 0; i < length; ++i) {
        unsigned ch = shared && i + 3 >= length ? (unsigned char)"eqb"[i + 3 - length]
                                                : name_unit(alias, label, i);
        key = (key ^ (ch & 255)) * UINT64_C(1099511628211);
        key = (key ^ (ch >> 8)) * UINT64_C(1099511628211);
    }
    return key;
}

static int collect_label(void *context, const char *alias, const uint16_t *label,
                         const struct eq_file *file)
{
    (void)file;
    /* macOS leaves a 4 KiB "._name.txt" beside each file copied to a card. */
    if (name_unit(alias, label, 0) == '.')
        return 1;
    unsigned *count = context;
    uint64_t key = name_identity(alias, label, 1);
    for (unsigned i = 0; i < *count; ++i)
        if (catalog_identities[i] == key)
            return 1;
    catalog_identities[*count] = key;
    copy_label(catalog_labels[*count], CATALOG_LABEL_UNITS, alias, label,
               name_length(alias, label) - 4);
    return ++*count < CATALOG_ROWS;
}

/* The PCM interrupt can set DMA_BUSY again after the stock stop routine clears
 * it at 0x03082d9a. Nothing clears it once the idle vector is back, so the flag
 * only counts while playback owns the vector. */
static int playback_owns_dma(void)
{
    return DMA_BUSY && *(volatile uint32_t *)0x03004038 != 0x0306ab13;
}

static int catalog_idle(void)
{
    uint32_t handle = AUDIO_H;
    return *(volatile uint32_t *)0x03004038 == 0x0306ab13
        && (handle == 0 || handle == UINT32_MAX)
        && PLAY_STATE != 3;
}

/* SD rows come first. A card that fails part way contributes no rows. */
static void build_catalog(int scan)
{
    eq_cache_tag = 0;
    unsigned count = 0;
    if (scan) {
        if (discover(SD_DEVICE, collect_label, &count) != EQ_OK)
            count = 0;
        unsigned kept = count;
        if (count < CATALOG_ROWS && discover(INTERNAL_DEVICE, collect_label, &count) != EQ_OK)
            count = kept;
    }
    for (; count < CATALOG_ROWS; ++count)
        catalog_labels[count][0] = 0;
    eq_cache_tag = UINT32_C(0x4e464551);
}

void eq_overlay_cache_labels(void)
{
    build_catalog(catalog_idle());
}

void eq_overlay_render_label(unsigned resource, uint16_t *destination, unsigned capacity)
{
    unsigned row = resource >= 0x81 && resource <= 0x84 ? resource - 0x80 :
                   resource >= 0x87 && resource <= 0x8a ? resource - 0x82 : 0;
    if (row && catalog_labels[row - 1][0] && capacity >= 2)
        copy_label(destination, capacity / 2, 0, catalog_labels[row - 1], CATALOG_LABEL_UNITS);
    else if (row >= 6 && capacity >= 2) {
        char fallback[] = "SD Preset 6";
        fallback[10] += row - 6;
        copy_label(destination, capacity / 2, fallback, 0, sizeof fallback - 1);
    } else
        FW(0x030690f0, void, unsigned, uint16_t *, unsigned)(resource, destination, capacity);
}

struct identity_match {
    uint64_t key;
    struct eq_file text, binary;
};

static int match_identity(void *context, const char *alias, const uint16_t *label,
                          const struct eq_file *file)
{
    struct identity_match *match = context;
    int text = file->kind == EQ_KIND_TXT;
    if (name_identity(alias, label, 1) == match->key)
        *(text ? &match->text : &match->binary) = *file;
    /* Earlier firmware saved the extension's own case. */
    else if (!text && name_identity(alias, label, 0) == match->key)
        match->binary = *file;
    return 1;
}

/* Leave a decodable EQB1 record in volume.sector and return its size. A valid
 * TXT wins over its EQB, and SD wins over internal storage. The workers
 * share the sector buffer and leave the catalog intact. */
static uint32_t stage_identity(uint64_t key)
{
    for (unsigned i = 0; i < 2; ++i) {
        struct identity_match match = {.key = key};
        if (discover(i ? INTERNAL_DEVICE : SD_DEVICE, match_identity, &match) != EQ_OK)
            continue;
        if (match.text.size) {
            uint32_t size = eq_text_swap(&match.text);
            if (size)
                return size;
        }
        uint32_t size = match.binary.size;
        if (size && !read_device(volume.context, match.binary.first_sector, volume.sector) &&
            eqb_decode(volume.sector, size, 44100, &eq_overlay_bank))
            return size;
    }
    return 0;
}

/* Validate the preset and check that the row still matches the current media
 * before saving the selection. */
unsigned eq_overlay_confirm(unsigned row)
{
    if (row > CATALOG_ROWS)
        return 0;
    uint64_t identity = 0;
    if (row) {
        if (!catalog_labels[row - 1][0])
            return 0;
        identity = catalog_identities[row - 1];
        /* While playback or pause owns the filesystem nothing may be read
         * here. Save the cached identity instead of refusing: the menu marks
         * the row either way, and eq_overlay_stage() reads and validates the
         * file at the next track start, where a failure leaves PEQ off. */
        if (catalog_idle()) {
            int usable = stage_identity(identity) != 0;
            eq_overlay_cache_labels();
            if (!usable || !catalog_labels[row - 1][0] || catalog_identities[row - 1] != identity)
                return 0;
        }
    }
    volatile uint32_t *saved = (volatile uint32_t *)(SETTINGS + 0x270);
    saved[0] = identity;
    saved[1] = identity >> 32;
    STOCK_EQ_MODE = 0;
    GL_SWITCH = row;
    return FW(0x0307d090, unsigned, unsigned, unsigned)(0, row);
}

/* Read before codec open so the stock SD driver cannot interfere with an
 * open audio stream. The sector buffer retains both sample-rate banks. */
__attribute__((section(".text.entry")))
void eq_overlay_stage(unsigned slot)
{
    staged_size = 0;
    if (playback_owns_dma())
        return;
    /* The PEQ menu cannot read the card once playback is open. Bit 8 asks for
     * its names here, at the one point where a track start may read. */
    if (slot & 0x100)
        build_catalog(1);
    slot &= 0xff;
    if (!slot || slot > 8 || STOCK_EQ_MODE)
        return;
    const volatile uint32_t *identity = (const volatile uint32_t *)(SETTINGS + 0x270);
    uint64_t key = (uint64_t)identity[1] << 32 | identity[0];
    if (key && key != UINT64_MAX)
        staged_size = stage_identity(key);
    else
        GL_SWITCH = 0;
}

/* AudioStart calls this after format detection and before its first PCM fetch.
 * No filesystem calls are made here. Mask IRQs only for bank publication. */
int eq_overlay_apply(unsigned allow_flac, configure_bank configure)
{
    unsigned rate = CINFO[4];
    unsigned codec = CODEC_TYPE;
    unsigned bits = CINFO[3];
    uint32_t size = staged_size;
    staged_size = 0;
    /* DMA_BUSY can be left set by the previous track (see playback_owns_dma)
     * and AudioStart only clears it at 0x030821b4, after this call. Ask the
     * controller whether PCM is really being transferred. */
    if (!size)
        return -1;
    if (PCM_DMA_RUNNING)
        return -2;
    if (STOCK_EQ_MODE || CINFO[5] != 2
        || (bits != 16 && bits != 24)
        || (codec != 3 && (codec != 6 || !allow_flac)) ||
        !eqb_decode(volume.sector, size, rate, &eq_overlay_bank))
        return -3;
    u32 mask;
    __asm volatile("mrs %0, primask\n cpsid i" : "=r"(mask) : : "memory");
    int applied = PCM_DMA_RUNNING ? -2 :
        (!STOCK_EQ_MODE && configure(eq_overlay_bank.bands, eq_overlay_bank.count, eq_overlay_bank.preamp, rate) ? 1 : -3);
    __asm volatile("msr primask, %0" : : "r"(mask) : "memory");
    return applied;
}
