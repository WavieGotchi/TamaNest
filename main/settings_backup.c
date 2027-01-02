/* TamaNest settings backup on the SD card (2027-01-02, promised on Discord: a reinstall with erase, or moving the card
 * to another device, should not lose the settings). Everything TamaNest keeps in its settings memory (NVS) for the player
 * goes to SD:/saves/settings.bak as text lines:
 *     <namespace> TAB <key> TAB <type> TAB <value>
 * (numbers in decimal, strings and blobs in hex). Namespaces: "settings" (all global and per-game settings), "playtime"
 * (MOST PLAYED counts), "dmc" (Digimon Color heart positions), and from "romstore" only the FAST LOAD pins and play counts
 * (the rest describes what is in this device's flash). Left out on purpose: saved Wi-Fi passwords ("wifi": a card is
 * easy to read), the 1.54's last clock time, developer switches. The file is written only when its contents change. */
#include "settings_backup.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "TamaNest";
static const char *const NS[] = { "settings", "playtime", "dmc", "romstore" };
static bool key_wanted(const char *ns, const char *key)
{
    if (!strcmp(ns, "romstore")) return !strcmp(key, "pins") || !strcmp(key, "plays");
    return true;
}
static const char *type_name(nvs_type_t t)
{
    switch (t) {
    case NVS_TYPE_U8: return "U8";   case NVS_TYPE_I8: return "I8";   case NVS_TYPE_U16: return "U16"; case NVS_TYPE_I16: return "I16";
    case NVS_TYPE_U32: return "U32"; case NVS_TYPE_I32: return "I32"; case NVS_TYPE_U64: return "U64"; case NVS_TYPE_I64: return "I64";
    case NVS_TYPE_STR: return "STR"; case NVS_TYPE_BLOB: return "BLOB"; default: return NULL;
    }
}
typedef struct { char *p; size_t n, cap; } Buf;
static bool put(Buf *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 16384;
        while (nc < b->n + n + 1) nc *= 2;
        char *q = heap_caps_realloc(b->p, nc, MALLOC_CAP_SPIRAM);
        if (!q) return false;
        b->p = q; b->cap = nc;
    }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
    return true;
}
static bool puts_(Buf *b, const char *s) { return put(b, s, strlen(s)); }
static bool put_hex(Buf *b, const uint8_t *d, size_t n)
{
    static const char H[] = "0123456789abcdef";
    char t[64];
    for (size_t i = 0; i < n; ) {
        size_t k = 0;
        for (; i < n && k + 2 <= sizeof t; i++) { t[k++] = H[d[i] >> 4]; t[k++] = H[d[i] & 15]; }
        if (!put(b, t, k)) return false;
    }
    return true;
}
/* The whole backup text in PSRAM (caller frees), NULL if nothing could be read. */
static char *build(size_t *len)
{
    Buf b = { 0 };
    if (!puts_(&b, "TNSET1\n")) return NULL;
    int keys = 0;
    for (size_t k = 0; k < sizeof NS / sizeof NS[0]; k++) {
        nvs_handle_t h;
        if (nvs_open(NS[k], NVS_READONLY, &h) != ESP_OK) continue;
        nvs_iterator_t it = NULL;
        esp_err_t e = nvs_entry_find(NVS_DEFAULT_PART_NAME, NS[k], NVS_TYPE_ANY, &it);
        while (e == ESP_OK && it) {
            nvs_entry_info_t info;
            nvs_entry_info(it, &info);
            const char *tn = type_name(info.type);
            if (tn && key_wanted(NS[k], info.key)) {
                char line[96]; bool ok = true;
                snprintf(line, sizeof line, "%s\t%s\t%s\t", NS[k], info.key, tn);
                ok = puts_(&b, line);
                char v[32] = "";
                switch (info.type) {
                case NVS_TYPE_U8:  { uint8_t x;  ok = ok && nvs_get_u8(h, info.key, &x) == ESP_OK;  snprintf(v, sizeof v, "%u", x); break; }
                case NVS_TYPE_I8:  { int8_t x;   ok = ok && nvs_get_i8(h, info.key, &x) == ESP_OK;  snprintf(v, sizeof v, "%d", x); break; }
                case NVS_TYPE_U16: { uint16_t x; ok = ok && nvs_get_u16(h, info.key, &x) == ESP_OK; snprintf(v, sizeof v, "%u", x); break; }
                case NVS_TYPE_I16: { int16_t x;  ok = ok && nvs_get_i16(h, info.key, &x) == ESP_OK; snprintf(v, sizeof v, "%d", x); break; }
                case NVS_TYPE_U32: { uint32_t x; ok = ok && nvs_get_u32(h, info.key, &x) == ESP_OK; snprintf(v, sizeof v, "%lu", (unsigned long)x); break; }
                case NVS_TYPE_I32: { int32_t x;  ok = ok && nvs_get_i32(h, info.key, &x) == ESP_OK; snprintf(v, sizeof v, "%ld", (long)x); break; }
                case NVS_TYPE_U64: { uint64_t x; ok = ok && nvs_get_u64(h, info.key, &x) == ESP_OK; snprintf(v, sizeof v, "%llu", (unsigned long long)x); break; }
                case NVS_TYPE_I64: { int64_t x;  ok = ok && nvs_get_i64(h, info.key, &x) == ESP_OK; snprintf(v, sizeof v, "%lld", (long long)x); break; }
                case NVS_TYPE_STR: case NVS_TYPE_BLOB: {
                    size_t n = 0;
                    esp_err_t r = info.type == NVS_TYPE_STR ? nvs_get_str(h, info.key, NULL, &n) : nvs_get_blob(h, info.key, NULL, &n);
                    uint8_t *d = (r == ESP_OK && n) ? heap_caps_malloc(n, MALLOC_CAP_SPIRAM) : NULL;
                    if (d) {
                        r = info.type == NVS_TYPE_STR ? nvs_get_str(h, info.key, (char *)d, &n) : nvs_get_blob(h, info.key, d, &n);
                        if (r == ESP_OK) ok = ok && put_hex(&b, d, info.type == NVS_TYPE_STR && n ? n - 1 : n);
                        heap_caps_free(d);
                    }
                    break;
                }
                default: break;
                }
                ok = ok && puts_(&b, v) && puts_(&b, "\n");
                if (!ok) { nvs_release_iterator(it); nvs_close(h); heap_caps_free(b.p); return NULL; }
                keys++;
            }
            e = nvs_entry_next(&it);
        }
        nvs_release_iterator(it);
        nvs_close(h);
    }
    *len = b.n;
    return b.p;
}
static uint32_t fnv(const char *p, size_t n) { uint32_t h = 2166136261u; while (n--) { h ^= (uint8_t)*p++; h *= 16777619u; } return h; }
static uint32_t s_last;                              /* what the file holds now (0 = not known yet) */

bool settings_backup_write(const char *path)
{
    size_t n = 0;
    char *t = build(&n);
    if (!t) return false;
    const uint32_t h = fnv(t, n);
    if (h == s_last) { heap_caps_free(t); return true; }
    if (!s_last) {                                    /* first look since start-up: maybe the file is already this */
        FILE *f = fopen(path, "rb");
        if (f) {
            char *o = heap_caps_malloc(n + 1, MALLOC_CAP_SPIRAM);
            size_t r = o ? fread(o, 1, n + 1, f) : 0;
            fclose(f);
            bool same = o && r == n && !memcmp(o, t, n);
            heap_caps_free(o);
            if (same) { s_last = h; heap_caps_free(t); return true; }
            /* a file from before this start that differs (another device, or settings not restored): kept once as .prev */
            char prev[160]; snprintf(prev, sizeof prev, "%s.prev", path);
            remove(prev); rename(path, prev);
        }
    }
    char tmp[160]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    bool ok = f && fwrite(t, 1, n, f) == n;
    if (f) ok = (fclose(f) == 0) && ok;
    if (ok) { remove(path); ok = rename(tmp, path) == 0; }
    else remove(tmp);
    heap_caps_free(t);
    if (ok) { s_last = h; ESP_LOGI(TAG, "Settings backup written to the SD card (%u bytes)", (unsigned)n); }
    else ESP_LOGW(TAG, "Settings backup: could not write %s", path);
    return ok;
}
bool settings_backup_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    char m[8] = ""; bool ok = fread(m, 1, 7, f) == 7 && !memcmp(m, "TNSET1\n", 7);
    fclose(f);
    return ok;
}
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
int settings_backup_restore(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    if (sz < 7 || sz > 2 * 1024 * 1024) { fclose(f); return -1; }
    char *t = heap_caps_malloc((size_t)sz + 1, MALLOC_CAP_SPIRAM);
    size_t r = t ? fread(t, 1, (size_t)sz, f) : 0;
    fclose(f);
    if (!t || r != (size_t)sz || memcmp(t, "TNSET1\n", 7)) { heap_caps_free(t); return -1; }
    t[sz] = 0;
    int n = 0;
    nvs_handle_t h = 0; char cur[16] = "";
    for (char *line = t + 7, *next; line && *line; line = next) {
        next = strchr(line, '\n'); if (next) *next++ = 0;
        char *f1 = strchr(line, '\t'); if (!f1) continue; *f1++ = 0;
        char *f2 = strchr(f1, '\t'); if (!f2) continue; *f2++ = 0;
        char *f3 = strchr(f2, '\t'); if (!f3) continue; *f3++ = 0;
        const char *ns = line, *key = f1, *ty = f2; char *val = f3;
        bool known = false;
        for (size_t k = 0; k < sizeof NS / sizeof NS[0]; k++) if (!strcmp(ns, NS[k])) known = true;
        if (!known || !key_wanted(ns, key) || strlen(key) > 15) continue;
        if (strcmp(cur, ns)) {
            if (h) { nvs_commit(h); nvs_close(h); h = 0; }
            if (nvs_open(ns, NVS_READWRITE, &h) != ESP_OK) { h = 0; cur[0] = 0; continue; }
            snprintf(cur, sizeof cur, "%s", ns);
        }
        esp_err_t e = ESP_FAIL;
        if (!strcmp(ty, "U8")) e = nvs_set_u8(h, key, (uint8_t)strtoul(val, NULL, 10));
        else if (!strcmp(ty, "I8")) e = nvs_set_i8(h, key, (int8_t)strtol(val, NULL, 10));
        else if (!strcmp(ty, "U16")) e = nvs_set_u16(h, key, (uint16_t)strtoul(val, NULL, 10));
        else if (!strcmp(ty, "I16")) e = nvs_set_i16(h, key, (int16_t)strtol(val, NULL, 10));
        else if (!strcmp(ty, "U32")) e = nvs_set_u32(h, key, (uint32_t)strtoul(val, NULL, 10));
        else if (!strcmp(ty, "I32")) e = nvs_set_i32(h, key, (int32_t)strtol(val, NULL, 10));
        else if (!strcmp(ty, "U64")) e = nvs_set_u64(h, key, strtoull(val, NULL, 10));
        else if (!strcmp(ty, "I64")) e = nvs_set_i64(h, key, strtoll(val, NULL, 10));
        else if (!strcmp(ty, "STR") || !strcmp(ty, "BLOB")) {
            size_t hl = strlen(val) / 2;
            uint8_t *d = heap_caps_malloc(hl + 1, MALLOC_CAP_SPIRAM);
            if (!d) continue;
            bool okh = true;
            for (size_t i = 0; i < hl; i++) { int a = hexv(val[2 * i]), b = hexv(val[2 * i + 1]); if (a < 0 || b < 0) okh = false; d[i] = (uint8_t)(a << 4 | b); }
            if (okh) { if (ty[0] == 'S') { d[hl] = 0; e = nvs_set_str(h, key, (const char *)d); } else e = nvs_set_blob(h, key, d, hl); }
            heap_caps_free(d);
        }
        if (e == ESP_OK) n++;
    }
    if (h) { nvs_commit(h); nvs_close(h); }
    heap_caps_free(t);
    s_last = 0;
    ESP_LOGI(TAG, "Settings restored from the SD card: %d entries", n);
    return n;
}
