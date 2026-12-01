// daemon/ffkrw.h — lớp bọc libkrw (Dopamine cung cấp krw plugin) + fallback tự dò path RootHide
#ifndef FFKRW_H
#define FFKRW_H

#include <stdint.h>
#include <stddef.h>

int      ffkrw_init(void);                 // 0 = ok
int      ffkrw_ready(void);
const char *ffkrw_path(void);              // path đã load được (để log)

uint64_t ffkrw_read64(uint64_t kaddr);
uint32_t ffkrw_read32(uint64_t kaddr);
uint16_t ffkrw_read16(uint64_t kaddr);
uint8_t  ffkrw_read8(uint64_t kaddr);
void     ffkrw_readbuf(uint64_t kaddr, void *buf, size_t len);

void     ffkrw_write64(uint64_t kaddr, uint64_t val);
void     ffkrw_write32(uint64_t kaddr, uint32_t val);
void     ffkrw_writebuf(uint64_t kaddr, const void *buf, size_t len);

// tra symbol trong kernelcache (libkrw của kfund có kallsyms)
int      ffkrw_kallsyms(const char *name, uint64_t *out);

// --- physical memory ---
// Bảng trang (P TE) và dữ liệu sau khi dịch là địa chỉ VẬT LÝ.
// Trên iOS arm64e, RAM được kernel map tại một vùng VA cố định (physmap,
// thường lấy từ symbol gPhysBase / kernel_pmap). base = 0 nghĩa là libkrw
// của bạn chấp nhận đọc thẳng địa chỉ vật lý (hiếm).
void     ffkrw_set_physmap(uint64_t base);
uint64_t ffkrw_physmap(void);
uint64_t ffkrw_read64_pa(uint64_t pa);
void     ffkrw_read_pa(uint64_t pa, void *buf, size_t len);
void     ffkrw_write_pa(uint64_t pa, const void *buf, size_t len);

#endif
