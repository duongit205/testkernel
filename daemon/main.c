// daemon/main.c — ffkerneld
// Luồng: nạp config -> libkrw -> tiến trình game -> đọc entity -> ghi shm cho overlay vẽ
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <sys/stat.h>

#include "esp_ipc.h"
#include "cfg.h"
#include "ffkrw.h"
#include "mem.h"
#include "esp.h"
#include "ipc.h"

static volatile int g_stop = 0;
static void on_sig(int s) { (void)s; g_stop = 1; }

static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void set_err(esp_shared_t *sh, const char *msg)
{
    snprintf(sh->errmsg, sizeof(sh->errmsg), "%s", msg ? msg : "");
    sh->status = ST_ERR;
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    signal(SIGTERM, on_sig);
    signal(SIGINT,  on_sig);
    signal(SIGPIPE, SIG_IGN);

    mkdir("/var/mobile/Library/FFKernel", 0755);

    if (ipc_create() != 0) return 10;
    esp_shared_t *sh = ipc_get();
    sh->running = 1;
    sh->status  = ST_IDLE;
    printf("[ffkerneld] shm ok\n");

    const char *cfgpath = access(CFG_PATH, R_OK) == 0 ? CFG_PATH : "/var/jb" CFG_PATH;
    if (cfg_load(cfgpath) != 0 && cfg_load(CFG_PATH) != 0)
        printf("[ffkerneld] no config at %s\n", CFG_PATH);
    cfg_dump();

    if (ffkrw_init() != 0) {
        set_err(sh, "Kernel Bridge: khong load duoc libkrw (kiem tra Dopamine krw plugin)");
        sh->running = 0;
        return 11;
    }
    printf("[ffkerneld] krw = %s\n", ffkrw_path());

    int rc = mem_init();
    if (rc != 0) {
        char m[128];
        snprintf(m, sizeof(m), "mem_init loi %d (allproc=0x%llx) — calibrate offsets.conf", rc, (unsigned long long)g_allproc);
        set_err(sh, m);
        sh->running = 0;
        return 12;
    }

    char tmsg[200];
    if (mem_self_test(tmsg, sizeof(tmsg)) != 0) {
        set_err(sh, tmsg);
        printf("[ffkerneld] selftest fail: %s\n", tmsg);
        sh->running = 0;
        return 13;
    }
    printf("[ffkerneld] selftest: %s\n", tmsg);
    sh->status = ST_IDLE;

    int      cur_pid   = 0;
    double   last_resolve = 0;
    const char *gname = cfg_str("game_proc", "FreeFire");
    int      target_pid = (int)cfg_i64("game_pid", 0);

    double frame_start = now_ms();
    int frames = 0, fps = 0;

    while (!g_stop) {
        if (!sh->enabled || !sh->env_ok) {
            sh->count = 0;
            usleep(30 * 1000);
            continue;
        }

        if (!target_pid) {
            uint64_t proc = mem_proc_by_name(gname);
            if (!proc) {
                set_err(sh, "Khong tim thay tien trinh game (game_proc trong offsets.conf)");
                usleep(200 * 1000);
                continue;
            }
            target_pid = mem_pid_of(proc);
        }

        if (target_pid != cur_pid || now_ms() - last_resolve > 5000) {
            if (esp_resolve(target_pid) == 0) {
                cur_pid = target_pid;
                last_resolve = now_ms();
                sh->pid = target_pid;
                sh->status = ST_RUN;
                sh->errmsg[0] = 0;
            } else {
                set_err(sh, "resolve that bai: chua tim thay UnityFramework/matrix/list (kiem tra offset)");
                usleep(500 * 1000);
                continue;
            }
        }

        double t0 = now_ms();
        float sw = sh->screen_w, shh = sh->screen_h;
        int n = esp_update(sh, sw, shh);
        if (n >= 0) {
            sh->count  = (uint32_t)n;
            sh->status = ST_RUN;
        } else {
            char m[96];
            snprintf(m, sizeof(m), "esp_update loi %d", n);
            snprintf(sh->errmsg, sizeof(sh->errmsg), "%s", m);
            /* mất resolve -> ép resolve lại */
            cur_pid = 0;
        }
        sh->frame_ms = (uint32_t)(now_ms() - t0);
        sh->seq++;

        frames++;
        if (now_ms() - frame_start > 1000) { fps = frames; frames = 0; frame_start = now_ms(); (void)fps; }

        usleep(16 * 1000);   /* ~60 Hz */
    }

    sh->count  = 0;
    sh->running = 0;
    ipc_destroy();
    return 0;
}
