// daemon/mem.c
#include "mem.h"
#include "cfg.h"
#include "ffkrw.h"
#include "kcalib.h"
#include "scan.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---- offset lấy từ offsets.conf (calibrate theo build iOS, xem docs/OFFSETS.md) ---- */
static uint64_t O_PROC_NEXT, O_PROC_PID, O_PROC_COMM, O_PROC_TASK;
static uint64_t O_TASK_MAP, O_VM_PMAP, O_PMAP_TTEP;
static uint64_t O_MAP_HDR_LINK = 0x8;
static uint64_t O_VME_NEXT = 0x0, O_VME_START = 0x10;
static int      O_PAGESHIFT = 14;
static int      O_START_LEVEL = 1;

uint64_t g_kernel_base = 0;
uint64_t g_allproc     = 0;
uint64_t g_kernproc    = 0;

static uint64_t g_kpmap = 0;
static uint64_t g_cur_pmap = 0;
static uint64_t g_cur_proc = 0;

int mem_init(void)
{
    O_PROC_NEXT  = cfg_u64("proc_list_next", 0x0);
    O_PROC_PID   = cfg_u64("proc_pid",       0);
    O_PROC_COMM  = cfg_u64("proc_comm",      0);
    O_PROC_TASK  = cfg_u64("proc_task",      0);
    O_TASK_MAP   = cfg_u64("task_map",       0);
    O_VM_PMAP    = cfg_u64("vm_map_pmap",    0);
    O_PMAP_TTEP  = cfg_u64("pmap_ttep",      0);
    O_PAGESHIFT  = (int)cfg_u64("page_shift", 14);
    O_START_LEVEL= (int)cfg_u64("start_level", 1);
    O_VME_NEXT   = cfg_u64("vme_next",   O_VME_NEXT);
    O_VME_START  = cfg_u64("vme_start",  O_VME_START);
    O_MAP_HDR_LINK = cfg_u64("vm_map_links_next", O_MAP_HDR_LINK);

    int auto_calib = (int)cfg_i64("auto_calibrate", 1);

    /* physmap: PA -> VA (lay tu symbol gPhysBase cua dung build, hoac tu do) */
    uint64_t pm = cfg_u64("physmap_base", 0);
    if (!pm) {
        /* libkrw có kallsyms thì lấy thẳng symbol, không cần điền tay */
        uint64_t sym = 0;
        if (ffkrw_kallsyms("gPhysBase", &sym) == 0 && sym)
            pm = ffkrw_read64(sym);
        if (!pm && ffkrw_kallsyms("physmap_base", &sym) == 0 && sym)
            pm = ffkrw_read64(sym);
    }
    ffkrw_set_physmap(pm);
    if (pm) printf("[mem] physmap base = 0x%llx\n", (unsigned long long)pm);
    else    printf("[mem] physmap chua biet -> se doc PTE theo dia chi vat ly truc tiep\n");

    /* 1) kernel base — config, neu khong co thi tu do (quet slide) */
    g_kernel_base = cfg_u64("kernel_base", 0);
    if (!g_kernel_base) {
        g_kernel_base = kcalib_kernel_base();
        if (g_kernel_base)
            printf("[mem] kernel base = 0x%llx\n", (unsigned long long)g_kernel_base);
    }

    /* 2) allproc qua kallsyms neu libkrw cua ban build do co */
    if (ffkrw_kallsyms("allproc", &g_allproc) != 0 || !g_allproc)
        g_allproc = cfg_u64("allproc", 0);

    /* 3) thieu gi tu do cai do (roothide: libkrw khong co kallsyms) */
    if (!g_allproc || !O_PROC_PID || !O_PROC_COMM || !O_PROC_TASK ||
        !O_TASK_MAP || !O_VM_PMAP || !O_PMAP_TTEP) {
        if (!auto_calib) return -1;

        kcalib_t K;
        char m[256] = {0};
        int rc = kcalib_run(&K, 1, m, sizeof(m));
        if (m[0]) printf("[mem] kcalib: %s\n", m);
        if (rc != 0) return -2;

        g_kernproc = K.kernproc;
        if (!g_kernel_base) g_kernel_base = K.kbase;
        if (!O_PROC_NEXT) O_PROC_NEXT = K.o_next;
        if (!O_PROC_PID)  O_PROC_PID  = K.o_pid;
        if (!O_PROC_COMM) O_PROC_COMM = K.o_comm;
        if (!O_PROC_TASK) O_PROC_TASK = K.o_proc_task;
        if (!O_TASK_MAP)  O_TASK_MAP  = K.o_task_map;
        if (!O_VM_PMAP)   O_VM_PMAP   = K.o_vm_pmap;
        if (!O_PMAP_TTEP) O_PMAP_TTEP = K.o_pmap_ttep;
        if (K.page_shift) O_PAGESHIFT = K.page_shift;
        O_START_LEVEL = K.start_level;
    }

    /* 4) kernproc (chi de lay kernel pmap / do tin cay) */
    if (!g_kernproc) {
        uint64_t kp = 0;
        if (ffkrw_kallsyms("kernproc", &kp) == 0 && kp) g_kernproc = kp;
    }
    if (g_kernproc) g_kpmap = mem_pmap_of_task(mem_task_of(g_kernproc));
    if (!g_kpmap) g_kpmap = cfg_u64("kernel_pmap", 0);

    if (!g_allproc && !g_kernproc) return -1;
    if (!O_PROC_PID || !O_PROC_TASK || !O_TASK_MAP || !O_VM_PMAP || !O_PMAP_TTEP) return -2;
    return 0;
}

uint64_t mem_proc_by_pid(int pid)
{
    uint64_t node = g_allproc ? ffkrw_read64(g_allproc) : g_kernproc;
    if (!node) return 0;   /* allproc.lh_first */
    for (int i = 0; node && i < 4096; i++) {
        if ((node >> 48) != 0xffff) break;
        if ((int)ffkrw_read32(node + O_PROC_PID) == pid) return node;
        node = ffkrw_read64(node + O_PROC_NEXT);
    }
    return 0;
}

uint64_t mem_proc_by_name(const char *name)
{
    if (!O_PROC_COMM) return 0;
    uint64_t node = g_allproc ? ffkrw_read64(g_allproc) : g_kernproc;
    if (!node) return 0;
    for (int i = 0; node && i < 4096; i++) {
        if ((node >> 48) != 0xffff) break;
        char comm[32] = {0};
        ffkrw_readbuf(node + O_PROC_COMM, comm, sizeof(comm) - 1);
        if (strncmp(comm, name, strlen(name)) == 0) return node;
        node = ffkrw_read64(node + O_PROC_NEXT);
    }
    return 0;
}

int      mem_pid_of(uint64_t proc)   { return proc ? (int)ffkrw_read32(proc + O_PROC_PID) : -1; }
uint64_t mem_task_of(uint64_t proc)  { return proc ? ffkrw_read64(proc + O_PROC_TASK) : 0; }

uint64_t mem_pmap_of_task(uint64_t task)
{
    if (!task) return 0;
    uint64_t map = ffkrw_read64(task + O_TASK_MAP);
    if (!map) return 0;
    return ffkrw_read64(map + O_VM_PMAP);
}

uint64_t mem_va_to_pa(uint64_t pmap, uint64_t va)
{
    if (!pmap) return 0;
    uint64_t table = ffkrw_read64(pmap + O_PMAP_TTEP) & 0x0000FFFFFFFFF000ULL;
    if (!table) return 0;

    const uint64_t pageoff = (1ULL << O_PAGESHIFT) - 1ULL;
    for (int lvl = O_START_LEVEL; lvl <= 3; lvl++) {
        int shift = O_PAGESHIFT + 11 * (3 - lvl);
        uint64_t idx = (va >> shift) & 0x7FF;
        uint64_t ent = ffkrw_read64_pa(table + idx * 8);
        if ((ent & 1) == 0) return 0;                 /* invalid */
        uint64_t pa = ent & 0x0000FFFFFFFFF000ULL;
        if (lvl == 3) return pa + (va & pageoff);     /* page descriptor */
        if ((ent & 3) == 1) {                         /* block descriptor */
            uint64_t bmask = (1ULL << (O_PAGESHIFT + 11 * (4 - lvl))) - 1ULL;
            return pa + (va & bmask);
        }
        table = pa;                                   /* 0b11 = table -> đi tiếp */
    }
    return 0;
}

int mem_read(uint64_t pmap, uint64_t va, void *buf, size_t len)
{
    uint8_t *out = buf;
    size_t done = 0;
    const size_t pagesz = (size_t)1 << O_PAGESHIFT;
    while (done < len) {
        uint64_t pa = mem_va_to_pa(pmap, va + done);
        if (!pa) {
            memset(out + done, 0, len - done);
            return (int)done;
        }
        size_t chunk = pagesz - (size_t)((va + done) & (pagesz - 1));
        if (chunk > len - done) chunk = len - done;
        ffkrw_read_pa(pa, out + done, chunk);
        done += chunk;
    }
    return (int)done;
}

int mem_write(uint64_t pmap, uint64_t va, const void *buf, size_t len)
{
    const uint8_t *in = buf;
    size_t done = 0;
    const size_t pagesz = (size_t)1 << O_PAGESHIFT;
    while (done < len) {
        uint64_t pa = mem_va_to_pa(pmap, va + done);
        if (!pa) return (int)done;
        size_t chunk = pagesz - (size_t)((va + done) & (pagesz - 1));
        if (chunk > len - done) chunk = len - done;
        ffkrw_write_pa(pa, in + done, chunk);
        done += chunk;
    }
    return (int)done;
}

int mem_attach(int pid)
{
    uint64_t proc = mem_proc_by_pid(pid);
    if (!proc) return -1;
    uint64_t task = mem_task_of(proc);
    if (!task) return -2;
    g_cur_pmap = mem_pmap_of_task(task);
    g_cur_proc = proc;
    return g_cur_pmap ? 0 : -3;
}

uint64_t mem_base(void)
{
    if (!g_cur_pmap) return 0;
    uint64_t map = ffkrw_read64(mem_task_of(g_cur_proc) + O_TASK_MAP);
    uint64_t vme = ffkrw_read64(map + O_MAP_HDR_LINK);
    for (int i = 0; vme && i < 4096; i++) {
        if ((vme >> 48) != 0xffff) break;
        uint64_t start = ffkrw_read64(vme + O_VME_START);
        if (start && start < 0x100000000ULL) return start;
        vme = ffkrw_read64(vme + O_VME_NEXT);
    }
    return 0;
}

uint64_t mem_pmap(void) { return g_cur_pmap; }

int mem_find_module(const char *needle, uint64_t *start, uint64_t *end)
{
    if (!g_cur_pmap || !g_cur_proc || !O_TASK_MAP) return -1;
    uint64_t map = ffkrw_read64(mem_task_of(g_cur_proc) + O_TASK_MAP);
    if (!map) return -2;
    return scan_find_module(g_cur_pmap, map, needle, start, end);
}

int      mem_peek(uint64_t va, void *buf, size_t len)     { return mem_read(g_cur_pmap, va, buf, len); }
uint64_t mem_read64(uint64_t va)   { uint64_t v = 0; mem_peek(va, &v, 8); return v; }
uint32_t mem_read32(uint64_t va)   { uint32_t v = 0; mem_peek(va, &v, 4); return v; }
int32_t  mem_read_i32(uint64_t va) { int32_t  v = 0; mem_peek(va, &v, 4); return v; }
float    mem_read_f32(uint64_t va) { float    v = 0; mem_peek(va, &v, 4); return v; }
uint64_t mem_read_ptr(uint64_t va) { uint64_t v = 0; mem_peek(va, &v, 8); return v; }

int mem_read_str(uint64_t va, char *out, size_t outsz)
{
    if (!va || outsz < 2) return -1;
    if (mem_peek(va, out, outsz - 1) <= 0) return -1;
    out[outsz - 1] = 0;
    return 0;
}

/* il2cpp String: +0x10 length(int32), +0x14 utf16 chars */
int mem_read_cs(uint64_t va, char *out, size_t outsz)
{
    if (!va || outsz < 2) return -1;
    int32_t len = mem_read_i32(va + 0x10);
    if (len > 0 && len < 120) {
        uint16_t buf[128] = {0};
        mem_peek(va + 0x14, buf, (size_t)len * 2);
        size_t n = 0;
        for (int i = 0; i < len && n + 1 < outsz; i++)
            out[n++] = (buf[i] < 0x80) ? (char)buf[i] : '?';
        out[n] = 0;
        return 0;
    }
    return mem_read_str(va, out, outsz);
}

int mem_self_test(char *msg, size_t msgsz)
{
    static char page[4096] __attribute__((aligned(16384)));
    memset(page, 0, sizeof(page));
    snprintf(page, sizeof(page), "FFKERNEL-SELFTEST-%d", getpid());

    uint64_t va = (uint64_t)(uintptr_t)page;
    uint64_t saved_pmap = g_cur_pmap, saved_proc = g_cur_proc;

    int rc = mem_attach(getpid());
    if (rc != 0) {
        snprintf(msg, msgsz, "khong lay duoc pmap cua chinh minh (rc=%d) — kiem tra proc_pid/proc_task/task_map", rc);
        g_cur_pmap = saved_pmap; g_cur_proc = saved_proc;
        return -1;
    }

    uint64_t pa = mem_va_to_pa(g_cur_pmap, va);
    if (!pa) {
        snprintf(msg, msgsz, "dich VA->PA that bai — offset pmap_ttep/start_level chua dung");
        g_cur_pmap = saved_pmap; g_cur_proc = saved_proc;
        return -2;
    }

    const char *probe = "KERNEL-RW-OK";
    ffkrw_write_pa(pa + 64, probe, strlen(probe) + 1);
    if (strcmp(page + 64, probe) != 0) {
        snprintf(msg, msgsz, "ghi qua phys khong phan hoi (ua=0x%llx)", (unsigned long long)pa);
        g_cur_pmap = saved_pmap; g_cur_proc = saved_proc;
        return -3;
    }

    snprintf(msg, msgsz, "kread/kwrite + phys map OK (pa=0x%llx)", (unsigned long long)pa);
    g_cur_pmap = saved_pmap; g_cur_proc = saved_proc;
    return 0;
}
