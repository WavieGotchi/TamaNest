/* TamaNest skins: PNG / BMP loader (see skin_img.h). PNG data is inflated by the decompressor in the ESP32-S3's
 * ROM (miniz tinfl), so this costs almost no app space. On the Mac (IMG_HOST) zlib does that part for tests. */
#include "skin_img.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef IMG_HOST
#include <zlib.h>
#define IMG_ALLOC(n) malloc(n)
#define IMG_FREE(p)  free(p)
#else
#include "esp_heap_caps.h"
#include "miniz.h"
#define IMG_ALLOC(n) heap_caps_malloc(n, MALLOC_CAP_SPIRAM)
#define IMG_FREE(p)  heap_caps_free(p)
#endif

#define IMG_MAX_FILE (4u << 20)       /* a bigger picture file is refused */
#define IMG_MAX_RAW  (3u << 20)       /* and so is one that unpacks to more than this */
#define IMG_MAX_SIDE 2048

#define FAIL(...) do { if (err) snprintf(err, errn, __VA_ARGS__); goto out; } while (0)

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[1] << 8 | p[0]); }

static uint8_t *read_file(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *b = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long sz = ftell(f);
        if (sz > 0 && (unsigned long)sz <= IMG_MAX_FILE && fseek(f, 0, SEEK_SET) == 0 && (b = IMG_ALLOC((size_t)sz))) {
            if (fread(b, 1, (size_t)sz, f) == (size_t)sz) *n = (size_t)sz;
            else { IMG_FREE(b); b = NULL; }
        } else if (sz > 0 && (unsigned long)sz > IMG_MAX_FILE) *n = (size_t)-1;   /* too big */
    }
    fclose(f);
    return b;
}

/* A decoded picture, read pixel by pixel while scaling: PNG rows after unfiltering, or the BMP's own rows. */
typedef struct {
    int w, h;
    int kind;                         /* 0 PNG, 1 BMP */
    /* PNG */
    const uint8_t *raw; size_t stride; int ctype, depth;
    uint8_t pal[256][4]; int npal;
    int trns_grey; int trns_r, trns_g, trns_b;   /* -1: none */
    /* BMP */
    const uint8_t *bpx; int bstride, bbpp; bool topdown;
    int rs, gs, bs, as; uint32_t rm, gm, bm, am;   /* 32-bit channel masks */
} Pic;

static inline int sample16(const uint8_t *row, int i, int depth)   /* sample i of a row (8 or 16 bits: high byte) */
{
    return depth == 16 ? row[i * 2] : row[i];
}
static void pic_px(const Pic *p, int x, int y, int *r, int *g, int *b, int *a)
{
    if (p->kind == 1) {
        int yy = p->topdown ? y : p->h - 1 - y;
        const uint8_t *q = p->bpx + (size_t)yy * (size_t)p->bstride + (size_t)x * (size_t)(p->bbpp / 8);
        if (p->bbpp == 24) { *b = q[0]; *g = q[1]; *r = q[2]; *a = 255; return; }
        uint32_t v = le32(q);
        *r = p->rm ? (int)(((v & p->rm) >> p->rs) * 255 / (p->rm >> p->rs)) : 0;
        *g = p->gm ? (int)(((v & p->gm) >> p->gs) * 255 / (p->gm >> p->gs)) : 0;
        *b = p->bm ? (int)(((v & p->bm) >> p->bs) * 255 / (p->bm >> p->bs)) : 0;
        *a = p->am ? (int)(((v & p->am) >> p->as) * 255 / (p->am >> p->as)) : 255;
        return;
    }
    const uint8_t *row = p->raw + (size_t)y * p->stride + 1;
    switch (p->ctype) {
    case 0: case 3: {                 /* grey / palette: 1, 2, 4, 8 (grey also 16) bits */
        int v;
        if (p->depth >= 8) v = sample16(row, x, p->depth);
        else {
            int per = 8 / p->depth, sh = (per - 1 - x % per) * p->depth;
            v = (row[x / per] >> sh) & ((1 << p->depth) - 1);
        }
        if (p->ctype == 3) {
            if (v < p->npal) { *r = p->pal[v][0]; *g = p->pal[v][1]; *b = p->pal[v][2]; *a = p->pal[v][3]; }
            else { *r = *g = *b = 0; *a = 255; }
            return;
        }
        int raw = v;
        if (p->depth < 8) v = v * 255 / ((1 << p->depth) - 1);
        *r = *g = *b = v;
        *a = (p->trns_grey >= 0 && raw == (p->depth == 16 ? p->trns_grey >> 8 : p->trns_grey)) ? 0 : 255;
        return;
    }
    case 2:
        *r = sample16(row, x * 3, p->depth); *g = sample16(row, x * 3 + 1, p->depth); *b = sample16(row, x * 3 + 2, p->depth);
        *a = (p->trns_r >= 0 && *r == (p->depth == 16 ? p->trns_r >> 8 : p->trns_r) && *g == (p->depth == 16 ? p->trns_g >> 8 : p->trns_g)
              && *b == (p->depth == 16 ? p->trns_b >> 8 : p->trns_b)) ? 0 : 255;
        return;
    case 4: *r = *g = *b = sample16(row, x * 2, p->depth); *a = sample16(row, x * 2 + 1, p->depth); return;
    default: *r = sample16(row, x * 4, p->depth); *g = sample16(row, x * 4 + 1, p->depth); *b = sample16(row, x * 4 + 2, p->depth);
             *a = sample16(row, x * 4 + 3, p->depth); return;
    }
}

static int paeth(int a, int b, int c)
{
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

/* (2026-12-15) unpack the IDAT chunks straight from the file: no copy of all the packed data first (that copy
 * cost about the file's size in PSRAM, and a game running from memory, e.g. a P's, can be short of it) */
typedef struct { const uint8_t *f; size_t n; } Chunks;
static const uint8_t *next_idat(const Chunks *c, size_t *pos, uint32_t *len)
{
    while (*pos + 12 <= c->n) {
        const uint32_t l = be32(c->f + *pos);
        const uint8_t *t = c->f + *pos + 4;
        if (l > c->n - *pos - 12) return NULL;
        const size_t at = *pos + 8;
        *pos += 12 + l;
        if (!memcmp(t, "IDAT", 4)) { *len = l; return c->f + at; }
        if (!memcmp(t, "IEND", 4)) return NULL;
    }
    return NULL;
}
static bool inflate_chunks(const Chunks *c, uint8_t *out, size_t out_n)
{
    size_t pos = 8; uint32_t len = 0;
    const uint8_t *in = next_idat(c, &pos, &len);
    if (!in) return false;
#ifdef IMG_HOST
    z_stream z; memset(&z, 0, sizeof z);
    if (inflateInit(&z) != Z_OK) return false;
    z.next_out = out; z.avail_out = (uInt)out_n;
    int r = Z_OK;
    while (in) {
        z.next_in = (Bytef *)in; z.avail_in = len;
        r = inflate(&z, Z_NO_FLUSH);
        if (r == Z_STREAM_END || (r != Z_OK && r != Z_BUF_ERROR)) break;
        in = next_idat(c, &pos, &len);
    }
    const bool ok = r == Z_STREAM_END && z.total_out == out_n;
    inflateEnd(&z);
    return ok;
#else
    tinfl_decompressor *d = IMG_ALLOC(sizeof *d);   /* ~11 KB: not on a task stack */
    if (!d) return false;
    tinfl_init(d);
    size_t done = 0;
    tinfl_status st = TINFL_STATUS_FAILED;
    while (in) {
        size_t p2 = pos; uint32_t l2 = 0;
        const bool more = next_idat(c, &p2, &l2) != NULL;
        size_t ni = len, no = out_n - done;
        st = tinfl_decompress(d, in, &ni, out, out + done, &no,
                              TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF | (more ? TINFL_FLAG_HAS_MORE_INPUT : 0));
        done += no; in += ni; len -= (uint32_t)ni;
        if (st == TINFL_STATUS_DONE || st < 0) break;
        if (st == TINFL_STATUS_NEEDS_MORE_INPUT) { if (len) continue; in = next_idat(c, &pos, &len); continue; }
        if (st == TINFL_STATUS_HAS_MORE_OUTPUT) break;  /* (more data than the picture needs) */
    }
    IMG_FREE(d);
    return st == TINFL_STATUS_DONE && done == out_n;
#endif
}

static void scale_out(const Pic *p, int w, int h, uint16_t *rgb, uint8_t *alpha)
{
    if (p->w == w && p->h == h) {             /* already the right size: one pixel each */
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int r, g, b, a;
                pic_px(p, x, y, &r, &g, &b, &a);
                if (!a) r = g = b = 0;
                rgb[y * w + x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
                if (alpha) alpha[y * w + x] = (uint8_t)a;
            }
        return;
    }
    for (int ty = 0; ty < h; ty++) {
        int y0 = (int)((int64_t)ty * p->h / h), y1 = (int)((int64_t)(ty + 1) * p->h / h);
        if (y1 <= y0) y1 = y0 + 1;
        for (int tx = 0; tx < w; tx++) {
            int x0 = (int)((int64_t)tx * p->w / w), x1 = (int)((int64_t)(tx + 1) * p->w / w);
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t sr = 0, sg = 0, sb = 0, sa = 0, n = 0;
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++) {
                    int r, g, b, a;
                    pic_px(p, x, y, &r, &g, &b, &a);
                    sr += (uint32_t)(r * a); sg += (uint32_t)(g * a); sb += (uint32_t)(b * a); sa += (uint32_t)a; n++;
                }
            int r = sa ? (int)(sr / sa) : 0, g = sa ? (int)(sg / sa) : 0, b = sa ? (int)(sb / sa) : 0;   /* colours weighted by alpha */
            rgb[ty * w + tx] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            if (alpha) alpha[ty * w + tx] = (uint8_t)(sa / n);
        }
    }
}

/* (2026-12-22, owner: custom shells said NOT ENOUGH MEMORY in Digimon Color) a PNG is unpacked ROW BY ROW and scaled
 * as the rows arrive: a 32 KB window and two rows instead of the whole unpacked picture (0.9 MB for a 480x480 PNG
 * with transparency). The result is the same as scale_out's, pixel for pixel (checked on the Mac). */
typedef struct {
    Pic *p; int w, h; uint16_t *rgb; uint8_t *alpha;
    uint32_t *acc;                    /* per output column: r, g, b, a sums and the count (box average) */
    int ty, y;                        /* the next output row; the source row being added */
    uint8_t *cur, *prev; size_t k; int bpp;
    bool bad;
} Rows;
static void rows_add(Rows *R)         /* source row R->y (unfiltered, in R->cur) into the output */
{
    Pic *p = R->p; const int w = R->w, h = R->h;
    p->raw = R->cur;                  /* (pic_px reads row 0) */
    if (p->w == w && p->h == h) {
        for (int x = 0; x < w; x++) {
            int r, g, b, a;
            pic_px(p, x, 0, &r, &g, &b, &a);
            if (!a) r = g = b = 0;
            R->rgb[R->y * w + x] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            if (R->alpha) R->alpha[R->y * w + x] = (uint8_t)a;
        }
        return;
    }
    while (R->ty < h) {
        int y0 = (int)((int64_t)R->ty * p->h / h), y1 = (int)((int64_t)(R->ty + 1) * p->h / h);
        if (y1 <= y0) y1 = y0 + 1;
        if (R->y < y0) return;
        for (int tx = 0; tx < w; tx++) {
            int x0 = (int)((int64_t)tx * p->w / w), x1 = (int)((int64_t)(tx + 1) * p->w / w);
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t *q = R->acc + tx * 5;
            for (int x = x0; x < x1; x++) {
                int r, g, b, a;
                pic_px(p, x, 0, &r, &g, &b, &a);
                q[0] += (uint32_t)(r * a); q[1] += (uint32_t)(g * a); q[2] += (uint32_t)(b * a); q[3] += (uint32_t)a; q[4]++;
            }
        }
        if (R->y != y1 - 1) return;   /* more source rows for this output row */
        for (int tx = 0; tx < w; tx++) {
            uint32_t *q = R->acc + tx * 5;
            int r = q[3] ? (int)(q[0] / q[3]) : 0, g = q[3] ? (int)(q[1] / q[3]) : 0, b = q[3] ? (int)(q[2] / q[3]) : 0;
            R->rgb[R->ty * w + tx] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            if (R->alpha) R->alpha[R->ty * w + tx] = (uint8_t)(q[3] / q[4]);
            q[0] = q[1] = q[2] = q[3] = q[4] = 0;
        }
        R->ty++;                      /* (an upscaled row may feed the next output row too) */
    }
}
static void rows_feed(Rows *R, const uint8_t *b, size_t n)   /* unpacked bytes, in order */
{
    const size_t stride = R->p->stride, rb = stride - 1;
    while (n && !R->bad && R->y < R->p->h) {
        size_t t = stride - R->k; if (t > n) t = n;
        memcpy(R->cur + R->k, b, t); R->k += t; b += t; n -= t;
        if (R->k < stride) return;
        uint8_t *c = R->cur + 1; const uint8_t *u = R->y ? R->prev + 1 : NULL; const size_t bp = (size_t)R->bpp;
        switch (R->cur[0]) {          /* undo the row filter */
        case 0: break;
        case 1: for (size_t i = bp; i < rb; i++) c[i] = (uint8_t)(c[i] + c[i - bp]); break;
        case 2: if (u) for (size_t i = 0; i < rb; i++) c[i] = (uint8_t)(c[i] + u[i]); break;
        case 3: for (size_t i = 0; i < rb; i++) c[i] = (uint8_t)(c[i] + (((i >= bp ? c[i - bp] : 0) + (u ? u[i] : 0)) >> 1)); break;
        case 4: for (size_t i = 0; i < rb; i++) c[i] = (uint8_t)(c[i] + paeth(i >= bp ? c[i - bp] : 0, u ? u[i] : 0, (u && i >= bp) ? u[i - bp] : 0)); break;
        default: R->bad = true; return;
        }
        rows_add(R);
        uint8_t *t2 = R->prev; R->prev = R->cur; R->cur = t2; R->k = 0; R->y++;
    }
}
static bool png_rows(const Chunks *c, Rows *R)
{
    size_t pos = 8; uint32_t len = 0;
    const uint8_t *in = next_idat(c, &pos, &len);
    if (!in) return false;
#ifdef IMG_HOST
    z_stream z; memset(&z, 0, sizeof z);
    if (inflateInit(&z) != Z_OK) return false;
    static uint8_t buf[4096];
    int r = Z_OK;
    while (in && r == Z_OK && !R->bad) {
        z.next_in = (Bytef *)in; z.avail_in = len;
        do {
            z.next_out = buf; z.avail_out = sizeof buf;
            r = inflate(&z, Z_NO_FLUSH);
            rows_feed(R, buf, sizeof buf - z.avail_out);
        } while (r == Z_OK && z.avail_out == 0 && !R->bad);
        if (r == Z_BUF_ERROR) r = Z_OK;
        if (r == Z_OK && !z.avail_in) in = next_idat(c, &pos, &len);
    }
    inflateEnd(&z);
    return !R->bad && R->y == R->p->h;
#else
    tinfl_decompressor *d = IMG_ALLOC(sizeof *d);   /* ~11 KB: not on a task stack */
    uint8_t *dict = IMG_ALLOC(TINFL_LZ_DICT_SIZE);  /* the 32 KB window the unpacking wraps round */
    bool ok = false;
    if (d && dict) {
        tinfl_init(d);
        size_t ofs = 0;
        for (;;) {
            size_t p2 = pos; uint32_t l2 = 0;
            const bool more = next_idat(c, &p2, &l2) != NULL;
            size_t ni = len, no = TINFL_LZ_DICT_SIZE - ofs;
            const tinfl_status st = tinfl_decompress(d, in, &ni, dict, dict + ofs, &no,
                                    TINFL_FLAG_PARSE_ZLIB_HEADER | (more ? TINFL_FLAG_HAS_MORE_INPUT : 0));
            rows_feed(R, dict + ofs, no);
            ofs = (ofs + no) & (TINFL_LZ_DICT_SIZE - 1);
            in += ni; len -= (uint32_t)ni;
            if (R->bad || st < 0) break;
            if (st == TINFL_STATUS_DONE) { ok = true; break; }
            if (st == TINFL_STATUS_NEEDS_MORE_INPUT) {
                if (len) continue;
                if (!(in = next_idat(c, &pos, &len))) break;
                continue;
            }
            if (R->y >= R->p->h) { ok = true; break; }   /* (HAS_MORE_OUTPUT past the picture: not needed) */
        }
    }
    IMG_FREE(d); IMG_FREE(dict);
    return ok && !R->bad && R->y == R->p->h;
#endif
}

static bool png_head(const uint8_t *f, size_t n, int *w, int *h)
{
    static const uint8_t SIG[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
    if (n < 33 || memcmp(f, SIG, 8) || memcmp(f + 12, "IHDR", 4)) return false;
    *w = (int)be32(f + 16); *h = (int)be32(f + 20);
    return true;
}
static bool bmp_head(const uint8_t *f, size_t n, int *w, int *h)
{
    if (n < 54 || f[0] != 'B' || f[1] != 'M') return false;
    int32_t hh = (int32_t)le32(f + 22);
    *w = (int)(int32_t)le32(f + 18); *h = hh < 0 ? -hh : hh;
    return true;
}

static bool webp_head(const uint8_t *f, size_t n) { return n >= 12 && !memcmp(f, "RIFF", 4) && !memcmp(f + 8, "WEBP", 4); }
bool img_is_webp(const char *path)
{
    uint8_t h[12]; FILE *f = fopen(path, "rb");
    if (!f) return false;
    const bool ok = fread(h, 1, sizeof h, f) == sizeof h && webp_head(h, sizeof h);
    fclose(f);
    return ok;
}
bool img_size(const char *path, int *w, int *h)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t b[64]; size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    return png_head(b, n, w, h) || bmp_head(b, n, w, h);
}

static int mask_shift(uint32_t m) { int s = 0; if (!m) return 0; while (!(m & 1)) { m >>= 1; s++; } return s; }

bool img_load(const char *path, int w, int h, uint16_t *rgb, uint8_t *alpha, int *src_w, int *src_h, char *err, size_t errn)
{
    bool ok = false;
    size_t n = 0;
    uint8_t *f = read_file(path, &n), *idat = NULL, *raw = NULL;
    Pic p; memset(&p, 0, sizeof p);
    p.trns_grey = p.trns_r = -1;
    if (!f) { if (n == (size_t)-1) FAIL("file over %u MB", IMG_MAX_FILE >> 20); FAIL("not found / not readable"); }
    if (webp_head(f, n)) FAIL("a WebP picture, not PNG (save it again as PNG)");
    if (png_head(f, n, &p.w, &p.h)) {
        p.depth = f[24]; p.ctype = f[25];
        if (f[26] || f[27]) FAIL("unknown PNG compression");
        if (f[28]) FAIL("interlaced PNG (save it without interlacing)");
        int ch = p.ctype == 0 ? 1 : p.ctype == 2 ? 3 : p.ctype == 3 ? 1 : p.ctype == 4 ? 2 : p.ctype == 6 ? 4 : 0;
        bool dok = p.ctype == 3 ? (p.depth == 1 || p.depth == 2 || p.depth == 4 || p.depth == 8)
                 : p.ctype == 0 ? (p.depth == 1 || p.depth == 2 || p.depth == 4 || p.depth == 8 || p.depth == 16)
                 : (p.depth == 8 || p.depth == 16);
        if (!ch || !dok) FAIL("unsupported PNG type %d/%d", p.ctype, p.depth);
        if (p.w <= 0 || p.h <= 0 || p.w > IMG_MAX_SIDE || p.h > IMG_MAX_SIDE) FAIL("picture %dx%d too big", p.w, p.h);
        p.stride = 1 + ((size_t)p.w * (size_t)ch * (size_t)p.depth + 7) / 8;
        size_t raw_n = p.stride * (size_t)p.h;     /* (2027-01-02: the row-by-row reader below needs no room for it) */
        /* chunks: palette and transparency; the IDAT data is unpacked where it is (inflate_chunks) */
        size_t idat_n = 0, pos = 8;
        while (pos + 12 <= n) {
            uint32_t len = be32(f + pos);
            const uint8_t *type = f + pos + 4, *d = f + pos + 8;
            if (len > n - pos - 12) FAIL("PNG file cut short");
            if (!memcmp(type, "IDAT", 4)) idat_n += len;
            else if (!memcmp(type, "PLTE", 4)) {
                p.npal = (int)(len / 3 > 256 ? 256 : len / 3);
                for (int i = 0; i < p.npal; i++) { p.pal[i][0] = d[i * 3]; p.pal[i][1] = d[i * 3 + 1]; p.pal[i][2] = d[i * 3 + 2]; p.pal[i][3] = 255; }
            } else if (!memcmp(type, "tRNS", 4)) {
                if (p.ctype == 3) for (uint32_t i = 0; i < len && i < 256; i++) p.pal[i][3] = d[i];
                else if (p.ctype == 0 && len >= 2) p.trns_grey = d[0] << 8 | d[1];
                else if (p.ctype == 2 && len >= 6) { p.trns_r = d[0] << 8 | d[1]; p.trns_g = d[2] << 8 | d[3]; p.trns_b = d[4] << 8 | d[5]; }
                if (p.depth < 16 && p.ctype == 0) p.trns_grey &= 0xff;
                if (p.depth < 16 && p.ctype == 2) { p.trns_r &= 0xff; p.trns_g &= 0xff; p.trns_b &= 0xff; }
            } else if (!memcmp(type, "IEND", 4)) break;
            pos += 12 + len;
        }
        if (!idat_n) FAIL("PNG without picture data");
        if (p.ctype == 3 && !p.npal) FAIL("PNG palette missing");
        {   /* (2026-12-22) row by row: two rows, a 32 KB window and one row of sums instead of the whole picture */
            Rows R; memset(&R, 0, sizeof R);
            R.p = &p; R.w = w; R.h = h; R.rgb = rgb; R.alpha = alpha; R.bpp = (ch * p.depth + 7) / 8;
            R.cur = IMG_ALLOC(p.stride); R.prev = IMG_ALLOC(p.stride);
            R.acc = (p.w == w && p.h == h) ? NULL : IMG_ALLOC((size_t)w * 5 * sizeof(uint32_t));
            if (R.acc) memset(R.acc, 0, (size_t)w * 5 * sizeof(uint32_t));
            bool fine = R.cur && R.prev && (R.acc || (p.w == w && p.h == h));
            const Chunks ck = { f, n };
            const bool done = fine && png_rows(&ck, &R);
            IMG_FREE(R.cur); IMG_FREE(R.prev); IMG_FREE(R.acc);
            if (!fine) FAIL("not enough memory");
            if (!done) FAIL(R.bad ? "PNG data damaged (row filter)" : "PNG data damaged");
            if (src_w) *src_w = p.w;
            if (src_h) *src_h = p.h;
            ok = true;
            goto out;
        }
        /* (the whole-picture way, kept for reference: no longer used) */
        if (raw_n > IMG_MAX_RAW) FAIL("picture %dx%d too big", p.w, p.h);
        if (!(raw = IMG_ALLOC(raw_n))) FAIL("not enough memory");
        { const Chunks ck = { f, n }; if (!inflate_chunks(&ck, raw, raw_n)) FAIL("PNG data damaged"); }
        IMG_FREE(idat); idat = NULL;
        IMG_FREE(f); f = NULL;                    /* (only the unpacked rows are needed now) */
        /* undo the row filters */
        const int bpp = (ch * p.depth + 7) / 8;
        const size_t rb = p.stride - 1;
        for (int y = 0; y < p.h; y++) {
            uint8_t *r = raw + (size_t)y * p.stride, *c = r + 1;
            const uint8_t *u = y ? r - p.stride + 1 : NULL;
            switch (r[0]) {
            case 0: break;
            case 1: for (size_t i = (size_t)bpp; i < rb; i++) c[i] = (uint8_t)(c[i] + c[i - bpp]); break;
            case 2: if (u) for (size_t i = 0; i < rb; i++) c[i] = (uint8_t)(c[i] + u[i]); break;
            case 3: for (size_t i = 0; i < rb; i++) c[i] = (uint8_t)(c[i] + (((i >= (size_t)bpp ? c[i - bpp] : 0) + (u ? u[i] : 0)) >> 1)); break;
            case 4: for (size_t i = 0; i < rb; i++) c[i] = (uint8_t)(c[i] + paeth(i >= (size_t)bpp ? c[i - bpp] : 0, u ? u[i] : 0, (u && i >= (size_t)bpp) ? u[i - bpp] : 0)); break;
            default: FAIL("PNG data damaged (filter %d)", r[0]);
            }
        }
        p.kind = 0; p.raw = raw;
    } else if (bmp_head(f, n, &p.w, &p.h)) {
        uint32_t off = le32(f + 10), hs = le32(f + 14), comp = le32(f + 30);
        p.bbpp = le16(f + 28);
        p.topdown = (int32_t)le32(f + 22) < 0;
        if (p.w <= 0 || p.h <= 0 || p.w > IMG_MAX_SIDE || p.h > IMG_MAX_SIDE) FAIL("picture %dx%d too big", p.w, p.h);
        if (p.bbpp != 24 && p.bbpp != 32) FAIL("BMP with %d bits per pixel (use 24 or 32)", p.bbpp);
        if (!(comp == 0 || (comp == 3 && p.bbpp == 32))) FAIL("compressed BMP");
        if (p.bbpp == 32) {
            p.rm = 0x00FF0000u; p.gm = 0x0000FF00u; p.bm = 0x000000FFu; p.am = 0;
            if (comp == 3 && 14 + hs >= 54 && n >= 66) {   /* masks after the 40-byte header (or inside a V4/V5 header) */
                p.rm = le32(f + 54); p.gm = le32(f + 58); p.bm = le32(f + 62);
                p.am = (hs >= 56 && n >= 70) ? le32(f + 66) : 0;
            } else if (comp == 0 && hs >= 108) p.am = 0xFF000000u;   /* V4/V5 without masks: BGRA */
            p.rs = mask_shift(p.rm); p.gs = mask_shift(p.gm); p.bs = mask_shift(p.bm); p.as = mask_shift(p.am);
        }
        p.bstride = (p.w * (p.bbpp / 8) + 3) & ~3;
        if (off > n || (size_t)p.bstride * (size_t)p.h > n - off) FAIL("BMP file cut short");
        p.kind = 1; p.bpx = f + off;
    } else FAIL("not a PNG or BMP");
    if (src_w) *src_w = p.w;
    if (src_h) *src_h = p.h;
    scale_out(&p, w, h, rgb, alpha);
    ok = true;
out:
    IMG_FREE(f); IMG_FREE(idat); IMG_FREE(raw);
    return ok;
}
