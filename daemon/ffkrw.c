// daemon/ffkrw.c — nạp libkrw (Dopamine / roothide) + fallback tự dò đường dẫn
//
// Vì sao phải dò: roothide random hoá bootstrap root mỗi lần boot
// (dạng /var/containers/Bundle/Application/.jbroot-XXXXXXXXXXXX), nên path cứng
// "/usr/lib/libkrw.dylib" hay "/var/jb/usr/lib/libkrw.dylib" chỉ đúng ở rootless thuần.
#include "ffkrw.h"
#include <dlfcn.h>
#include <glob.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <limits.h>

typedef struct {
    void     *h;
    char      path[512];
    int     (*init)(const char *socket_path);
    uint64_t (*r64)(uint64_t);
    uint32_t (*r32)(uint64_t);
    uint16_t (*r16)(uint64_t);
    uint8_t  (*r8)(uint64_t);
    void     (*rbuf)(uint64_t, void *, size_t);
    void     (*w64)(uint64_t, uint64_t);
    void     (*w32)(uint64_t, uint32_t);
    void     (*wbuf)(uint64_t, const void *, size_t);
    int      (*ksym)(const char *, uint64_t *);
} krw_t;

static krw_t K = {0};

static const char *candidates[] = {
    "/var/jb/usr/lib/libkrw.dylib",
    "/var/jb/usr/lib/libkrw/libkrw.dylib",
    "/usr/lib/libkrw.dylib",
    "/usr/lib/libkrw/libkrw.dylib",
    NULL
};

/* roothide: jbroot nằm trong .jbroot-* -> phải glob */
static const char *globs[] = {
    "/var/containers/Bundle/Application/.jbroot-*/usr/lib/libkrw*.dylib",
    "/private/var/containers/Bundle/Application/.jbroot-*/usr/lib/libkrw*.dylib",
    "/var/mobile/Containers/Data/Application/*/.jbroot-*/usr/lib/libkrw*.dylib",
    "/private/preboot/.jbroot-*/usr/lib/libkrw*.dylib",
    "/private/preboot/*/.jbroot-*/usr/lib/libkrw*.dylib",
    "/private/preboot/*/procursus/usr/lib/libkrw*.dylib",
    "/var/jb/usr/lib/libkrw*.dylib",
    "/private/preboot/*/procursus/**/libkrw*.dylib",
    NULL
};

static int bind_syms(void *h)
{
    K.h    = h;
    K.init = dlsym(h, "krw_init");
    K.r64  = dlsym(h, "kread64");
    K.r32  = dlsym(h, "kread32");
    K.r16  = dlsym(h, "kread16");
    K.r8   = dlsym(h, "kread8");
    K.rbuf = dlsym(h, "kreadbuf");
    K.w64  = dlsym(h, "kwrite64");
    K.w32  = dlsym(h, "kwrite32");
    K.wbuf = dlsym(h, "kwritebuf");
    K.ksym = dlsym(h, "kallsyms_find");
    if (!K.ksym) K.ksym = dlsym(h, "kallsyms_lookup");
    return (K.init && K.r64 && K.r32) ? 0 : -1;
}

static int try_load(const char *path)
{
    void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!h) return -1;
    if (bind_syms(h) != 0) { dlclose(h); memset(&K, 0, sizeof(K)); return -1; }

    /* Dopamine: krw_init(NULL) = dùng socket mặc định. Retry vì plugin có thể chưa lên. */
    int rc = -1;
    for (int i = 0; i < 4; i++) {
        rc = K.init(NULL);
        if (rc == 0) break;
        usleep(150 * 1000);
    }
    if (rc != 0) { dlclose(h); memset(&K, 0, sizeof(K)); return -1; }

    snprintf(K.path, sizeof(K.path), "%s", path);
    return 0;
}

/* /var/jb có thể là symlink -> thử cả đường dẫn thật */
static int try_varjb_link(char *out, size_t outsz)
{
    char buf[PATH_MAX] = {0};
    ssize_t n = readlink("/var/jb", buf, sizeof(buf) - 1);
    if (n <= 0) return -1;
    buf[n] = 0;
    if (buf[0] != '/') return -1;
    snprintf(out, outsz, "%s/usr/lib/libkrw.dylib", buf);
    return 0;
}

int ffkrw_init(void)
{
    if (K.h) return 0;
    char buf[600];

    /* 1) bootstrap export JBROOT (rootless/roothide khi chạy trong context jb) */
    const char *jb = getenv("JBROOT");
    if (jb && *jb) {
        snprintf(buf, sizeof(buf), "%s/usr/lib/libkrw.dylib", jb);
        if (try_load(buf) == 0) return 0;
        snprintf(buf, sizeof(buf), "%s/usr/lib/libkrw/libkrw.dylib", jb);
        if (try_load(buf) == 0) return 0;
    }

    /* 2) /var/jb (symlink hoặc thật) */
    if (try_varjb_link(buf, sizeof(buf)) == 0 && try_load(buf) == 0) return 0;
    for (int i = 0; candidates[i]; i++)
        if (try_load(candidates[i]) == 0) return 0;

    /* 3) glob các layout đã biết (roothide random root) */
    for (int i = 0; globs[i]; i++) {
        glob_t g = {0};
        if (glob(globs[i], GLOB_NOSORT, NULL, &g) == 0) {
            for (size_t k = 0; k < g.gl_pathc; k++)
                if (try_load(g.gl_pathv[k]) == 0) { globfree(&g); return 0; }
            globfree(&g);
        }
    }
    return -1;
}

int ffkrw_ready(void)  { return K.h != NULL; }
const char *ffkrw_path(void) { return K.path; }

uint64_t ffkrw_read64(uint64_t a) { return K.r64 ? K.r64(a) : 0; }
uint32_t ffkrw_read32(uint64_t a) { return K.r32 ? K.r32(a) : 0; }
uint16_t ffkrw_read16(uint64_t a) { return K.r16 ? K.r16(a) : 0; }
uint8_t  ffkrw_read8 (uint64_t a) { return K.r8  ? K.r8(a)  : 0; }

void ffkrw_readbuf(uint64_t a, void *buf, size_t len)
{
    if (K.rbuf) { K.rbuf(a, buf, len); return; }
    uint8_t *o = buf;
    size_t i = 0;
    for (; i + 8 <= len; i += 8) { uint64_t v = K.r64(a + i); memcpy(o + i, &v, 8); }
    for (; i < len; i++) o[i] = K.r8(a + i);
}

void ffkrw_write64(uint64_t a, uint64_t v) { if (K.w64) K.w64(a, v); }
void ffkrw_write32(uint64_t a, uint32_t v) { if (K.w32) K.w32(a, v); }

void ffkrw_writebuf(uint64_t a, const void *buf, size_t len)
{
    if (K.wbuf) { K.wbuf(a, buf, len); return; }
    const uint8_t *o = buf;
    for (size_t i = 0; i + 8 <= len; i += 8) {
        uint64_t v; memcpy(&v, o + i, 8); K.w64(a + i, v);
    }
}

/* ---- physical access ---- */
static uint64_t g_physmap = 0;

void     ffkrw_set_physmap(uint64_t base) { g_physmap = base; }
uint64_t ffkrw_physmap(void) { return g_physmap; }

uint64_t ffkrw_read64_pa(uint64_t pa)
{
    uint64_t v = 0;
    ffkrw_read_pa(pa, &v, 8);
    return v;
}

void ffkrw_read_pa(uint64_t pa, void *buf, size_t len)
{
    if (g_physmap) ffkrw_readbuf(g_physmap + pa, buf, len);
    else           ffkrw_readbuf(pa, buf, len);
}

void ffkrw_write_pa(uint64_t pa, const void *buf, size_t len)
{
    if (g_physmap) ffkrw_writebuf(g_physmap + pa, buf, len);
    else           ffkrw_writebuf(pa, buf, len);
}

int ffkrw_kallsyms(const char *name, uint64_t *out)
{
    if (!K.ksym) return -1;
    return K.ksym(name, out);
}
