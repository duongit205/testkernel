// daemon/mem.h — bộ nhớ tiến trình qua kernel R/W (không inject, không task_for_pid)
#ifndef MEM_H
#define MEM_H

#include <stdint.h>
#include <stddef.h>

int      mem_init(void);                      // nạp offset, tìm allproc/kernproc
uint64_t mem_proc_by_pid(int pid);
uint64_t mem_proc_by_name(const char *name);
int      mem_pid_of(uint64_t proc);
uint64_t mem_task_of(uint64_t proc);
uint64_t mem_pmap_of_task(uint64_t task);

uint64_t mem_va_to_pa(uint64_t pmap, uint64_t va);
int      mem_read(uint64_t pmap, uint64_t va, void *buf, size_t len);
int      mem_write(uint64_t pmap, uint64_t va, const void *buf, size_t len);

// tiện dụng cho 1 pid
int      mem_attach(int pid);                 // lưu pmap của pid
uint64_t mem_base(void);                      // VA của vm_entry đầu tiên (main binary)
int      mem_peek(uint64_t va, void *buf, size_t len);
uint64_t mem_read64(uint64_t va);
uint32_t mem_read32(uint64_t va);
int32_t  mem_read_i32(uint64_t va);
float    mem_read_f32(uint64_t va);
int      mem_read_str(uint64_t va, char *out, size_t outsz);
uint64_t mem_read_ptr(uint64_t va);                           // đọc 1 con trỏ (8 byte)
int      mem_read_cs(uint64_t va, char *out, size_t outsz);   // il2cpp String (utf16)

// pmap của tiến trình đang attach (0 nếu chưa attach)
uint64_t mem_pmap(void);

// tìm module (vd "UnityFramework") trong vm_map của tiến trình đang attach
int      mem_find_module(const char *needle, uint64_t *start, uint64_t *end);

// tự kiểm tra R/W: ghi qua phys vào buffer của chính mình rồi so sánh
int      mem_self_test(char *msg, size_t msgsz);

extern uint64_t g_kernel_base;
extern uint64_t g_allproc;
extern uint64_t g_kernproc;   /* proc pid 0 (kernel_task) — dùng khi không có allproc */

#endif
