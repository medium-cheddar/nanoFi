#include "fat32.h"

static int next_cluster(struct eq_volume *v, uint32_t *cluster)
{
    if (v->read(v->context, v->fat + *cluster / 128, v->sector))
        return 0;
    const uint8_t *p = v->sector + (*cluster % 128) * 4;
    *cluster = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16
        | (uint32_t)(v->exfat ? p[3] : p[3] & 15) << 24;
    return 1;
}

enum eq_status eq_parse_text(struct eq_volume *v, const struct eq_file *file,
                             unsigned capacity)
{
    if (!file->size || file->size > APO_MAX_BYTES)
        return EQ_INVALID;
    struct apo_parser *parser = &v->scratch.parser;
    *parser = (struct apo_parser){0};
    uint32_t cluster = file->cluster, remaining = file->size;
    uint32_t visited[APO_MAX_BYTES / EQ_SECTOR_BYTES];
    unsigned count = 0;
    for (;;) {
        /* Each cluster holds at least one sector, so count stays in range. */
        if (cluster < 2 || cluster - 2 >= v->cluster_count)
            return EQ_INVALID;
        for (unsigned i = 0; i < count; ++i)
            if (visited[i] == cluster)
                return EQ_INVALID;
        visited[count++] = cluster;
        uint32_t first = v->data + (cluster - 2) * v->cluster_sectors;
        for (unsigned i = 0; i < v->cluster_sectors; ++i) {
            if (v->read(v->context, first + i, v->sector))
                return EQ_IO;
            unsigned length = remaining < EQ_SECTOR_BYTES ? remaining : EQ_SECTOR_BYTES;
            if (!apo_feed(parser, (const char *)v->sector, length, capacity))
                return EQ_INVALID;
            remaining -= length;
            if (!remaining)
                return apo_finish(parser, capacity) ? EQ_OK : EQ_INVALID;
        }
        if (file->contiguous)
            ++cluster;
        else if (!next_cluster(v, &cluster))
            return EQ_IO;
    }
}
