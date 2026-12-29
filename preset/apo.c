#include "apo.h"

struct line {
    const char *pos;
    const char *end;
};

static int whitespace(char c)
{
    return c == ' ' || c == '\t';
}

static void skip_space(struct line *line)
{
    while (line->pos != line->end && whitespace(*line->pos))
        ++line->pos;
}

static int take(struct line *line, const char *word)
{
    struct line candidate = *line;
    skip_space(&candidate);
    while (*word) {
        if (candidate.pos == candidate.end)
            return 0;
        char c = *candidate.pos++;
        if (c >= 'a' && c <= 'z')
            c -= 'a' - 'A';
        if (c != *word++)
            return 0;
    }
    *line = candidate;
    return 1;
}

static int separated(const struct line *line)
{
    return line->pos != line->end && whitespace(*line->pos);
}

static int field(struct line *line, const char *word)
{
    return separated(line) && take(line, word);
}

static int digit(char c)
{
    return c >= '0' && c <= '9';
}

static int number(struct line *line, double *result)
{
    if (!separated(line))
        return 0;
    skip_space(line);
    const char *p = line->pos;
    int negative = p != line->end && *p == '-';
    if (p != line->end && (*p == '+' || negative))
        ++p;
    double value = 0;
    unsigned digits = 0;
    while (p != line->end && digit(*p)) {
        if (value > 20000)
            return 0;
        value = value * 10 + (*p++ - '0');
        ++digits;
    }
    if (p != line->end && *p == '.') {
        ++p;
        double fraction = 0;
        double divisor = 1;
        while (p != line->end && digit(*p)) {
            if (divisor >= 1e15)
                return 0;
            fraction = fraction * 10 + (*p++ - '0');
            divisor *= 10;
            ++digits;
        }
        value += fraction / divisor;
    }
    line->pos = p;
    *result = negative ? -value : value;
    return digits != 0;
}

static int parse_band(struct line *line, struct apo_band *band)
{
    static const char *const types[] = {"PK", "LS", "HS", "LP", "HP", "BP", "NO", "AP"};
    unsigned kind;
    for (kind = 0; kind < sizeof types / sizeof *types; ++kind)
        if (field(line, types[kind]))
            break;
    if (kind == sizeof types / sizeof *types)
        return 0;
    int explicit_q = (kind == APO_LP || kind == APO_HP)
        && line->pos != line->end && (*line->pos == 'Q' || *line->pos == 'q');
    int shelf_midpoint = (kind == APO_LS || kind == APO_HS)
        && line->pos != line->end && (*line->pos == 'C' || *line->pos == 'c');
    if (explicit_q || shelf_midpoint)
        ++line->pos;
    if (!field(line, "FC") || !number(line, &band->frequency) || !field(line, "HZ"))
        return 0;
    if (kind <= APO_HS && (!field(line, "GAIN") || !number(line, &band->gain) || !field(line, "DB")))
        return 0;
    band->q = 0.7071067811865475244;
    if (field(line, "Q")) {
        if (!number(line, &band->q))
            return 0;
    } else if (kind == APO_PK || kind == APO_AP || explicit_q) {
        return 0;
    }
    band->kind = kind;
    skip_space(line);
    return line->pos == line->end
        && band->frequency >= 20 && band->frequency <= 20000
        && band->gain >= -12 && band->gain <= 12
        && band->q >= 0.3 && band->q <= APO_MAX_Q;
}

static int parse_line(struct apo_parser *parser, struct line line, unsigned capacity)
{
    skip_space(&line);
    if (line.pos == line.end)
        return 1;
    parser->have_directive = 1;
    if (take(&line, "PREAMP:")) {
        if (parser->have_preamp || !number(&line, &parser->preset.preamp) || !field(&line, "DB")
            || parser->preset.preamp < -24 || parser->preset.preamp > 12)
            return 0;
        skip_space(&line);
        if (line.pos != line.end)
            return 0;
        parser->have_preamp = 1;
        return 1;
    }
    if (!take(&line, "FILTER") || line.pos == line.end
        || (!separated(&line) && *line.pos != ':'))
        return 0;
    skip_space(&line);
    if (line.pos != line.end && digit(*line.pos)) {
        unsigned id = 0;
        do {
            id = id * 10 + (*line.pos++ - '0');
            if (id > 65535)
                return 0;
        } while (line.pos != line.end && digit(*line.pos));
        for (unsigned i = 0; i < parser->id_count; ++i)
            if (parser->ids[i] == id)
                return 0;
        if (parser->id_count == sizeof parser->ids / sizeof *parser->ids)
            return 0;
        parser->ids[parser->id_count++] = (unsigned short)id;
    }
    if (!take(&line, ":"))
        return 0;
    int enabled = field(&line, "ON");
    if (!enabled && !field(&line, "OFF"))
        return 0;
    struct apo_band band = {0};
    if (!parse_band(&line, &band))
        return 0;
    if (enabled && (band.kind > APO_HS || band.gain != 0)) {
        if (parser->preset.count == capacity)
            return 0;
        parser->preset.bands[parser->preset.count++] = band;
    }
    return 1;
}

int apo_feed(struct apo_parser *parser, const char *chunk, size_t length, unsigned capacity)
{
    if (capacity > APO_MAX_BANDS || length > APO_MAX_BYTES - parser->bytes)
        return 0;
    while (length--) {
        unsigned char c = *chunk++;
        unsigned offset = parser->bytes++;
        if (offset < 3) {
            static const unsigned char bom[] = {0xef, 0xbb, 0xbf};
            if (offset == parser->bom && c == bom[offset]) {
                ++parser->bom;
                continue;
            }
            if (parser->bom && parser->bom != 3)
                return 0;
        }
        if (c == '\n' || c == '\r') {
            if (!parse_line(parser, (struct line){parser->line, parser->line + parser->used}, capacity))
                return 0;
            parser->used = 0;
            parser->comment = 0;
        } else {
            if (c < 0x20 && c != '\t')
                return 0;
            if (c == '#')
                parser->comment = 1;
            if (!parser->comment && (parser->used || !whitespace(c))) {
                if (parser->used == sizeof parser->line)
                    return 0;
                parser->line[parser->used++] = c;
            }
        }
    }
    return 1;
}

int apo_finish(struct apo_parser *parser, unsigned capacity)
{
    return capacity <= APO_MAX_BANDS && (!parser->bom || parser->bom == 3)
        && parse_line(parser, (struct line){parser->line, parser->line + parser->used}, capacity)
        && parser->have_directive;
}

int apo_parse(const char *text, size_t length, unsigned capacity, struct apo_preset *out)
{
    if (!text || !out || !length || length > APO_MAX_BYTES || capacity > APO_MAX_BANDS)
        return -1;
    const char *end = text + length;
    if (length >= 3 && (unsigned char)text[0] == 0xef
        && (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
        text += 3;
    struct apo_parser parser = {0};
    int line_no = 0;
    while (text != end) {
        ++line_no;
        const char *start = text;
        const char *comment = NULL;
        while (text != end && *text != '\n' && *text != '\r') {
            if ((unsigned char)*text < 0x20 && *text != '\t')
                return line_no;
            if (*text == '#' && !comment)
                comment = text;
            ++text;
        }
        if (!parse_line(&parser, (struct line){start, comment ? comment : text}, capacity))
            return line_no;
        if (text != end && *text++ == '\r' && text != end && *text == '\n')
            ++text;
    }
    if (!parser.have_directive)
        return -1;
    *out = parser.preset;
    return 0;
}
