// daemon/cfg.h — config dạng key=value, đọc từ /var/mobile/Library/FFKernel/offsets.conf
// Lý do dùng key=value: app ghi ra / sửa tay ngay trên máy không cần build lại.
#ifndef CFG_H
#define CFG_H

#include <stdint.h>

#define CFG_PATH "/var/mobile/Library/FFKernel/offsets.conf"

int      cfg_load(const char *path);
uint64_t cfg_u64(const char *key, uint64_t def);
int64_t  cfg_i64(const char *key, int64_t def);
const char *cfg_str(const char *key, const char *def);
int      cfg_has(const char *key);
void     cfg_dump(void);

#endif
