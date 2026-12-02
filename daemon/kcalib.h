// daemon/kcalib.h — tự dò kernel base + struct offset (chỉ ĐỌC, không ghi kernel)
//
// Mục đích: trên Dopamine roothide, libkrw KHÔNG có kallsyms -> không có "allproc".
// Thay vì bắt người dùng đi tìm symbol offset cho từng build iOS, daemon tự dò:
//   1. kernel base  (quét slide, tìm mach_header_64 của kernel)
//   2. kernproc     (quét __DATA tìm chuỗi "kernel_task")
//   3. offset p_list.lh_first / p_pid / p_comm  (đối chiếu list tiến trình thật từ sysctl)
//   4. proc->task / task->map / map->pmap / pmap->ttep / page_shift / start_level
//      (kiểm bằng bất biến: pa & 0x3FFF == va & 0x3FFF với page 16KB)
//
// Toàn bộ chỉ dùng kread -> sai offset thì chỉ ra kết quả rỗng, KHÔNG panic.
#ifndef KCALIB_H
#define KCALIB_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    uint64_t kbase;
    uint64_t kernproc;      // VA của proc pid 0 (kernel_task)
    uint64_t o_next;        // LIST_ENTRY(proc).le_next
    uint64_t o_pid;         // proc->p_pid
    uint64_t o_comm;        // proc->p_comm
    uint64_t o_proc_task;   // proc->task
    uint64_t o_task_map;    // task->map
    uint64_t o_vm_pmap;     // vm_map->pmap
    uint64_t o_pmap_ttep;   // pmap->ttep (arm64e, 16KB granule)
    int      page_shift;    // 14 = 16KB
    int      start_level;   // 1 = đi từ L1
} kcalib_t;

// Trả 0 = ok. use_cache: dùng lại calib.cache nếu còn đúng build.
int      kcalib_run(kcalib_t *out, int use_cache, char *msg, size_t msgsz);

// Chỉ dò kernel base (nhanh, gọi được riêng).
uint64_t kcalib_kernel_base(void);

// Dịch VA->PA theo pmap đã cho (dùng chung cho mem.c).
uint64_t kcalib_va_to_pa(uint64_t pmap, uint64_t va,
                         uint64_t o_ttep, int page_shift, int start_level);

// Kiểm tra pmap có dịch đúng không (0 = ok, âm = nghi ngờ).
int      kcalib_validate_pmap(uint64_t pmap, uint64_t o_ttep,
                              int page_shift, int start_level);

#endif
