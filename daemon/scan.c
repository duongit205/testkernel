// daemon/scan.c
#include "scan.h"
#include "mem.h"
#include "ffkrw.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int parse_sig(const char *sig, uint8_t *bytes, uint8_t *mask, int maxlen)
{
    int n = 0;
    const char *p = sig;
    while (*p && n < maxlen) {
        while (*p == ' ') p++;
        if (!*p) break;
        if (p[0] == '?' && p[1] == '?') { bytes[n] = 0; mask[n] = 0; p += 2; }
        else {
            char hex[3] = { p[0], p[1], 0 };
            bytes[n] = (uint8_t)strtoul(hex, NULL, 16);
            mask[n]  = 0xFF;
            p += 2;
        }
        n++;
    }
    return n;
}

int scan_aob(uint64_t pmap, uint64_t start, uint64_t size,
             const char *sig, uint64_t *out, int max_out)
{
    uint8_t pat[128], msk[128];
    int plen = parse_sig(sig, pat, msk, 128);
    if (plen <= 0 || !size) return 0;

    const size_t chunk = 1 << 20;
    const size_t overlap = (size_t)plen;
    uint8_t *buf = malloc(chunk + overlap);
    if (!buf) return 0;

    int found = 0;
    uint64_t va = start;
    size_t carry = 0;
    uint64_t end = start + size;

    while (va < end && found < max_out) {
        size_t want = chunk;
        if (va + want > end) want = (size_t)(end - va);
        if (mem_read(pmap, va, buf + carry, want) <= 0) { va += want; carry = 0; continue; }
        size_t total = carry + want;

        for (size_t i = 0; i + (size_t)plen <= total && found < max_out; i++) {
            int ok = 1;
            for (int j = 0; j < plen; j++)
                if (msk[j] && buf[i + j] != pat[j]) { ok = 0; break; }
            if (ok) out[found++] = va - carry + i;
        }
        if (total >= overlap) { memmove(buf, buf + total - overlap, overlap); carry = overlap; }
        else carry = total;
        va += want;
    }
    free(buf);
    return found;
}

int scan_find_module(uint64_t pmap, uint64_t task_map_addr, const char *needle,
                     uint64_t *start, uint64_t *end)
{
    uint64_t vme = ffkrw_read64(task_map_addr + 0x8);
    for (int i = 0; vme && i < 8192; i++) {
        if ((vme >> 48) != 0xffff) break;
        uint64_t s = ffkrw_read64(vme + 0x10);
        uint64_t e = ffkrw_read64(vme + 0x18);
        if (s && e > s && (e - s) < (1ULL << 32)) {
            uint32_t magic = 0;
            mem_read(pmap, s, &magic, 4);
            if (magic == 0xfeedfacf || magic == 0xcffaedfe) {
                static uint8_t hdr[0x4000];
                if (mem_read(pmap, s, hdr, sizeof(hdr)) > 0) {
                    size_t nl = strlen(needle);
                    for (size_t off = 0; off + nl < sizeof(hdr); off++) {
                        if (memcmp(hdr + off, needle, nl) == 0) {
                            *start = s; *end = e; return 0;
                        }
                    }
                }
            }
        }
        vme = ffkrw_read64(vme + 0x0);
    }
    return -1;
}
