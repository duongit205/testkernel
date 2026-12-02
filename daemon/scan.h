// daemon/scan.h — AOB / pattern scanner trên bộ nhớ game (qua kernel R/W)
#ifndef SCAN_H
#define SCAN_H

#include <stdint.h>
#include <stddef.h>

/* quét trong [start, start+size), sig dạng "48 8B ?? 05 ?? ?? ?? ??" (?? = wildcard) */
int scan_aob(uint64_t pmap, uint64_t start, uint64_t size,
             const char *sig, uint64_t *out, int max_out);

/* tìm module theo chuỗi nhận dạng (vd "UnityFramework") trong các vm_entry */
int scan_find_module(uint64_t pmap, uint64_t task_map_addr, const char *needle,
                     uint64_t *start, uint64_t *end);

#endif
