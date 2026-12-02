// daemon/kcalib.c — self-calibration (READ ONLY trên kernel)
#include "kcalib.h"
#include "ffkrw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef __APPLE__
#include <sys/types.h>
#include <sys/sysctl.h>
#endif

#define KBASE_NOMINAL    0xfffffff007004000ULL
#define KBASE_SLIDE_STEP 0x00200000ULL
#define KBASE_SLIDE_MAX  0x30000000ULL   /* 768MB dư sức cho mọi build hiện tại */
#define SCAN_CHUNK       0x00010000ULL
#define SCAN_WINDOW      0x06000000ULL   /* 96MB từ kbase */
#define MAX_PROCS        1024
#define CACHE_PATH       "/var/mobile/Library/FFKernel/calib.cache"
#define PAGE_SHIFT_16K   14

typedef struct { int pid; char comm[24]; } plist_t;

static plist_t g_plist[MAX_PROCS];
static int     g_nplist = 0;
static int     g_anchor;              /* mốc VA của chính daemon để test dịch */

static int is_kptr(uint64_t p) { return p && ((p >> 48) == 0xffff) && ((p & 7) == 0); }

static int printable(const char *s, size_t n)
{
    if (!s[0]) return 0;
    for (size_t i = 0; i < n && s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c > 0x7e) return 0;
    }
    return 1;
}

/* ---------------- 1. kernel base ---------------- */
uint64_t kcalib_kernel_base(void)
{
    for (uint64_t slide = 0; slide <= KBASE_SLIDE_MAX; slide += KBASE_SLIDE_STEP) {
        uint64_t a = KBASE_NOMINAL + slide;
        if (ffkrw_read32(a) != 0xfeedfacfU) continue;          /* MH_MAGIC_64 */
        if (ffkrw_read32(a + 4) != 0x0100000cU) continue;      /* CPU_TYPE_ARM64 (arm64e) */
        uint32_t ncmds = ffkrw_read32(a + 16);
        uint32_t sizeofcmds = ffkrw_read32(a + 20);
        if (ncmds == 0 || ncmds > 128) continue;
        if (sizeofcmds == 0 || sizeofcmds > 0x20000) continue;
        return a;
    }
    return 0;
}

/* ---------------- 2. quét chuỗi "kernel_task" ---------------- */
static uint64_t scan_kernproc_str(uint64_t kbase)
{
    static uint8_t chunk[SCAN_CHUNK];
    static const char needle[] = "kernel_task";
    const size_t nl = sizeof(needle) - 1;

    for (uint64_t off = 0; off + SCAN_CHUNK <= SCAN_WINDOW; off += SCAN_CHUNK) {
        ffkrw_readbuf(kbase + off, chunk, SCAN_CHUNK);
        for (size_t i = 0; i + nl + 1 < SCAN_CHUNK; i++) {
            if (chunk[i] != 'k') continue;
            if (memcmp(chunk + i, needle, nl) != 0) continue;
            if (chunk[i + nl] != 0) continue;
            return kbase + off + i;
        }
    }
    return 0;
}

/* ---------------- 3. danh sách tiến trình thật (để đối chiếu) ---------------- */
static int load_proc_list(void)
{
    g_nplist = 0;
#ifdef __APPLE__
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_ALL, 0 };
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0 || sz == 0) return -1;
    void *buf = malloc(sz + 4096);
    if (!buf) return -1;
    sz += 4096;
    if (sysctl(mib, 4, buf, &sz, NULL, 0) != 0) { free(buf); return -1; }

    size_t entsz = sizeof(struct kinfo_proc);
    if (entsz == 0) { free(buf); return -1; }
    size_t count = sz / entsz;

    uint8_t *p = buf;
    for (size_t i = 0; i < count && g_nplist < MAX_PROCS; i++, p += entsz) {
        struct kinfo_proc *kp = (struct kinfo_proc *)p;
        g_plist[g_nplist].pid = kp->kp_proc.p_pid;
        snprintf(g_plist[g_nplist].comm, sizeof(g_plist[0].comm), "%s", kp->kp_proc.p_comm);
        g_nplist++;
    }
    free(buf);
    return g_nplist > 0 ? 0 : -1;
#else
    return -1;   /* build thử trên Linux: bỏ qua bước đối chiếu */
#endif
}

static const char *plist_comm(int pid)
{
    for (int i = 0; i < g_nplist; i++)
        if (g_plist[i].pid == pid) return g_plist[i].comm;
    return NULL;
}

/* ---------------- 4. dò offset p_list / p_pid / p_comm ---------------- */
static int walk_chain(uint64_t start, uint64_t o_next, uint64_t o_comm,
                      uint64_t *nodes, char comms[][24], int max)
{
    uint64_t node = start;
    int n = 0;
    for (; n < max; n++) {
        char c[24] = {0};
        ffkrw_readbuf(node + o_comm, c, sizeof(c) - 1);
        if (!printable(c, sizeof(c))) break;
        nodes[n] = node;
        memcpy(comms[n], c, sizeof(c));
        uint64_t nxt = ffkrw_read64(node + o_next);
        if (!is_kptr(nxt) || nxt == node) { n++; break; }
        node = nxt;
    }
    return n;
}

static int detect_fields(uint64_t str_addr, kcalib_t *out, char *msg, size_t msgsz)
{
    static const uint64_t next_cands[] = { 0x0, 0x8, 0x10, 0x18 };
    uint64_t nodes[24];
    char comms[24][24];
    int best = -1;

    for (uint64_t comm = 0x100; comm <= 0x400; comm += 4) {
        uint64_t start = str_addr - comm;
        for (int ni = 0; ni < 4; ni++) {
            int n = walk_chain(start, next_cands[ni], comm, nodes, comms, 16);
            if (n < 4) continue;
            if (strcmp(comms[0], "kernel_task") != 0) continue;

            /* pid: giá trị phân biệt, hợp lý, và khớp tên nếu có sysctl */
            for (uint64_t po = 0x40; po <= 0x1c0; po += 4) {
                int score = 0, bad = 0;
                int seen[24];
                for (int i = 0; i < n && !bad; i++) {
                    uint32_t v = ffkrw_read32(nodes[i] + po);
                    if (v > 0x100000) { bad = 1; break; }
                    for (int j = 0; j < i; j++) if (seen[j] == (int)v) { bad = 1; break; }
                    seen[i] = (int)v;
                    if (g_nplist > 0) {
                        const char *cn = plist_comm((int)v);
                        if (cn && strcmp(cn, comms[i]) == 0) score++;
                        else if (!cn) score += 0;
                        else bad = 1;
                    } else {
                        score++;
                    }
                }
                if (bad) continue;
                if (g_nplist > 0 && score < (n / 2 + 1)) continue;

                out->kernproc = start;
                out->o_next   = next_cands[ni];
                out->o_pid    = po;
                out->o_comm   = comm;
                if (score > best) best = score;
                if (msg) snprintf(msg, msgsz, "proc: next=0x%llx pid=0x%llx comm=0x%llx (khop %d/%d)",
                                  (unsigned long long)out->o_next,
                                  (unsigned long long)out->o_pid,
                                  (unsigned long long)out->o_comm, score, n);
                goto done;
            }
        }
    }
done:
    return best >= 0 ? 0 : -1;
}

static uint64_t proc_by_pid_chain(uint64_t start, uint64_t o_next, uint64_t o_pid, int pid)
{
    uint64_t node = start;
    for (int i = 0; node && i < 4096; i++) {
        if (!is_kptr(node)) break;
        if ((int)ffkrw_read32(node + o_pid) == pid) return node;
        node = ffkrw_read64(node + o_next);
    }
    return 0;
}

/* ---------------- 5. dịch VA->PA + kiểm tra ---------------- */
uint64_t kcalib_va_to_pa(uint64_t pmap, uint64_t va, uint64_t o_ttep,
                         int page_shift, int start_level)
{
    if (!pmap) return 0;
    uint64_t table = ffkrw_read64(pmap + o_ttep) & 0x0000FFFFFFFFF000ULL;
    if (!table) return 0;
    const uint64_t pageoff = (1ULL << page_shift) - 1ULL;

    for (int lvl = start_level; lvl <= 3; lvl++) {
        int shift = page_shift + 11 * (3 - lvl);
        uint64_t idx = (va >> shift) & 0x7FF;
        uint64_t ent = ffkrw_read64_pa(table + idx * 8);
        if ((ent & 1) == 0) return 0;                 /* invalid */
        uint64_t pa = ent & 0x0000FFFFFFFFF000ULL;
        if (lvl == 3) return pa + (va & pageoff);     /* page descriptor */
        if ((ent & 3) == 1) {                         /* block descriptor */
            uint64_t bmask = (1ULL << (page_shift + 11 * (4 - lvl))) - 1ULL;
            return pa + (va & bmask);
        }
        table = pa;                                   /* 0b11 = table -> đi tiếp */
    }
    return 0;
}

/* bất biến: page 16KB -> pa & 0x3FFF phải trùng (va & 0x3FFF) */
static int score_pmap(uint64_t pmap, uint64_t o_ttep, int ps, int sl, const uint64_t *vas, int nva)
{
    int ok = 0;
    const uint64_t mask = (1ULL << ps) - 1ULL;
    for (int i = 0; i < nva; i++) {
        uint64_t pa = kcalib_va_to_pa(pmap, vas[i], o_ttep, ps, sl);
        if (pa && ((pa & mask) == (vas[i] & mask))) ok++;
    }
    return ok;
}

int kcalib_validate_pmap(uint64_t pmap, uint64_t o_ttep, int page_shift, int start_level)
{
    void *heap = malloc(0x4000);
    uint64_t vas[5];
    int n = 0;
    vas[n++] = (uint64_t)(uintptr_t)&g_anchor;
    vas[n++] = (uint64_t)(uintptr_t)heap + 0x40;
    vas[n++] = (uint64_t)(uintptr_t)heap + 0x2040;
    vas[n++] = (uint64_t)(uintptr_t)&kcalib_validate_pmap;
    vas[n++] = (uint64_t)(uintptr_t)vas;
    int s = score_pmap(pmap, o_ttep, page_shift, start_level, vas, n);
    free(heap);
    return s >= 2 ? 0 : -1;
}

/* ---------------- 6. dò proc->task -> task->map -> vm_map->pmap ---------------- */
static int calib_mem(uint64_t myproc, kcalib_t *out, char *msg, size_t msgsz)
{
    static const uint64_t tt_cands[] = { 0x0, 0x8, 0x10, 0x18, 0x20 };
    void *heap = malloc(0x4000);
    if (!heap) return -1;

    uint64_t vas[5];
    int nva = 0;
    vas[nva++] = (uint64_t)(uintptr_t)&g_anchor;
    vas[nva++] = (uint64_t)(uintptr_t)heap + 0x40;
    vas[nva++] = (uint64_t)(uintptr_t)heap + 0x2040;
    vas[nva++] = (uint64_t)(uintptr_t)&calib_mem;

    int full = 0, bestScore = 0;
    uint64_t bpt = 0, btm = 0, bvm = 0, btt = 0;
    int bsl = 1;

    for (uint64_t pt = 0x0; pt <= 0x100 && !full; pt += 8) {
        uint64_t T = ffkrw_read64(myproc + pt);
        if (!is_kptr(T)) continue;
        for (uint64_t tm = 0x0; tm <= 0xA0 && !full; tm += 8) {
            uint64_t M = ffkrw_read64(T + tm);
            if (!is_kptr(M)) continue;
            for (uint64_t vm = 0x0; vm <= 0x80 && !full; vm += 8) {
                uint64_t P = ffkrw_read64(M + vm);
                if (!is_kptr(P)) continue;
                for (int ti = 0; ti < 5 && !full; ti++) {
                    uint64_t tt = ffkrw_read64(P + tt_cands[ti]);
                    if (!(tt & 0x0000FFFFFFFFF000ULL)) continue;
                    for (int sl = 0; sl <= 1; sl++) {
                        int s = score_pmap(P, tt_cands[ti], PAGE_SHIFT_16K, sl, vas, nva);
                        if (s > bestScore) {
                            bestScore = s;
                            bpt = pt; btm = tm; bvm = vm;
                            btt = tt_cands[ti]; bsl = sl;
                        }
                        if (s == nva) { full = 1; break; }
                    }
                }
            }
        }
    }

    free(heap);

    if (bestScore < 2) return -1;

    out->o_proc_task = bpt;
    out->o_task_map  = btm;
    out->o_vm_pmap   = bvm;
    out->o_pmap_ttep = btt;
    out->page_shift  = PAGE_SHIFT_16K;
    out->start_level = bsl;
    if (msg) snprintf(msg, msgsz, "mem: proc_task=0x%llx task_map=0x%llx vm_pmap=0x%llx ttep=0x%llx sl=%d score=%d/%d",
                      (unsigned long long)bpt, (unsigned long long)btm, (unsigned long long)bvm,
                      (unsigned long long)btt, bsl, bestScore, nva);
    return full ? 0 : 1;
}

/* ---------------- 7. cache ---------------- */
static void save_cache(const kcalib_t *k)
{
    FILE *f = fopen(CACHE_PATH, "w");
    if (!f) return;
    fprintf(f, "# auto-generated, xoa file nay de do lai\n");
    fprintf(f, "kernproc_off = 0x%llx\n", (unsigned long long)(k->kernproc - k->kbase));
    fprintf(f, "proc_list_next = 0x%llx\n", (unsigned long long)k->o_next);
    fprintf(f, "proc_pid = 0x%llx\n",       (unsigned long long)k->o_pid);
    fprintf(f, "proc_comm = 0x%llx\n",      (unsigned long long)k->o_comm);
    fprintf(f, "proc_task = 0x%llx\n",      (unsigned long long)k->o_proc_task);
    fprintf(f, "task_map = 0x%llx\n",       (unsigned long long)k->o_task_map);
    fprintf(f, "vm_map_pmap = 0x%llx\n",    (unsigned long long)k->o_vm_pmap);
    fprintf(f, "pmap_ttep = 0x%llx\n",      (unsigned long long)k->o_pmap_ttep);
    fprintf(f, "page_shift = %d\n",         k->page_shift);
    fprintf(f, "start_level = %d\n",        k->start_level);
    fclose(f);
}

static int load_cache(kcalib_t *k)
{
    FILE *f = fopen(CACHE_PATH, "r");
    if (!f) return -1;
    char line[128];
    uint64_t kernproc_off = 0;
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = line, *val = eq + 1;
        while (*key == ' ' || *key == '\t') key++;
        while (*val == ' ') val++;
        uint64_t v = strtoull(val, NULL, 0);
        if (!strcmp(key, "kernproc_off")) kernproc_off = v;
        else if (!strcmp(key, "proc_list_next")) k->o_next = v;
        else if (!strcmp(key, "proc_pid")) k->o_pid = v;
        else if (!strcmp(key, "proc_comm")) k->o_comm = v;
        else if (!strcmp(key, "proc_task")) k->o_proc_task = v;
        else if (!strcmp(key, "task_map")) k->o_task_map = v;
        else if (!strcmp(key, "vm_map_pmap")) k->o_vm_pmap = v;
        else if (!strcmp(key, "pmap_ttep")) k->o_pmap_ttep = v;
        else if (!strcmp(key, "page_shift")) k->page_shift = (int)v;
        else if (!strcmp(key, "start_level")) k->start_level = (int)v;
    }
    fclose(f);
    if (!kernproc_off || !k->o_pid || !k->o_comm) return -1;

    k->kernproc = k->kbase + kernproc_off;
    char c[24] = {0};
    ffkrw_readbuf(k->kernproc + k->o_comm, c, sizeof(c) - 1);
    if (!printable(c, sizeof(c))) return -1;
    if (strcmp(c, "kernel_task") != 0) return -1;
    return 0;
}

/* ---------------- 8. entry ---------------- */
int kcalib_run(kcalib_t *out, int use_cache, char *msg, size_t msgsz)
{
    memset(out, 0, sizeof(*out));
    out->page_shift  = PAGE_SHIFT_16K;
    out->start_level = 1;

    load_proc_list();   /* có thể fail -> chỉ giảm độ tin cậy, không chặn */

    out->kbase = kcalib_kernel_base();
    if (!out->kbase) {
        if (msg) snprintf(msg, msgsz, "khong tim thay kernel base (libkrw chua hoat dong?)");
        return -1;
    }

    if (use_cache && load_cache(out) == 0) {
        if (msg) snprintf(msg, msgsz, "calib: cache ok (kbase=0x%llx, kernproc=0x%llx)",
                          (unsigned long long)out->kbase, (unsigned long long)out->kernproc);
        return 0;
    }

    uint64_t straddr = scan_kernproc_str(out->kbase);
    if (!straddr) {
        if (msg) snprintf(msg, msgsz, "khong thay 'kernel_task' trong vung kernel (kbase=0x%llx)",
                          (unsigned long long)out->kbase);
        return -2;
    }

    if (detect_fields(straddr, out, msg, msgsz) != 0) {
        if (msg) snprintf(msg, msgsz, "khong do duoc offset struct proc (str=0x%llx)",
                          (unsigned long long)straddr);
        return -3;
    }

    uint64_t me = proc_by_pid_chain(out->kernproc, out->o_next, out->o_pid, getpid());
    if (!me) {
        if (msg) snprintf(msg, msgsz, "khong tim thay proc cua chinh daemon (pid=%d)", getpid());
        return -4;
    }

    int rc = calib_mem(me, out, msg, msgsz);
    if (rc < 0) return -5;

    save_cache(out);
    return 0;
}
