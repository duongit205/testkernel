#!/bin/sh
# scripts/selftest-krw.sh — chạy TRÊN MÁY iOS (qua SSH) để xác nhận libkrw sống
# Dùng: ssh root@<ip> 'sh -s' < scripts/selftest-krw.sh
set -e
TMP=/var/jb/tmp
mkdir -p "$TMP"

cat > "$TMP/kt.c" <<'EOF'
#include <stdio.h>
#include <libkrw.h>
int main(void) {
    if (krw_init(NULL) != 0) { puts("KRW_FAIL: krw_init"); return 1; }
    uint64_t a = kallsyms_find("allproc");
    printf("allproc = 0x%llx\n", (unsigned long long)a);
    if (!a) { puts("KRW_FAIL: kallsyms"); return 2; }
    uint64_t v = kread64(a);
    printf("allproc[0] = 0x%llx\n", (unsigned long long)v);
    puts("KRW_OK");
    return 0;
}
EOF

clang -o "$TMP/kt" "$TMP/kt.c" -I/var/jb/usr/include -L/var/jb/usr/lib -lkrw
"$TMP/kt"
