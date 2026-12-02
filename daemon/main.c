// daemon/main.c — ffkerneld (v3)
//
// Luồng: nhận fd shm từ app -> nạp config -> libkrw -> tự dò offset ->
//        bám pid game (app truyền vào) -> đọc entity -> ghi shm
// libesp.dylib (nằm trong process game) chỉ đọc shm để vẽ -> không cần .deb.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
#include <sys/stat.h>
#include <errno.h>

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

static int env_int(const char *name, int def)
{
    const char *v = getenv(name);
    if (!v || !*v) return def;
    return atoi(v);
}

int main(int argc, char **argv)
{
    signal(SIGTERM, on_sig);
    signal(SIGINT,  on_sig);
    signal(SIGPIPE, SIG_IGN);

    mkdir("/var/mobile/Library/FFKernel", 0755);

    /* ---- 1. shm: ưu tiên fd app truyền, rồi argv, rồi tự tạo ---- */
    int rc = -1;
    if (getenv(ESP_ENV_FD))            rc = ipc_from_env();
    else if (argc > 1 && atoi(argv[1]) >= 0) rc = ipc_attach_fd(atoi(argv[1]));
    if (rc != 0)                       rc = ipc_create();
    if (rc != 0) { fprintf(stderr, "[ffkerneld] shm loi %d\n", rc); return 10; }

    esp_shared_t *sh = ipc_get();
    sh->running = 1;
    sh->status  = ST_IDLE;

    /* ---- 2. config ---- */
    const char *cfgpath = access(CFG_PATH, R_OK) == 0 ? CFG_PATH : "/var/jb" CFG_PATH;
    if (cfg_load(cfgpath) != 0 && cfg_load(CFG_PATH) != 0)
        printf("[ffkerneld] no config at %s\n", CFG_PATH);
    cfg_dump();

    /* ---- 3. kernel R/W ---- */
    if (ffkrw_init() != 0) {
        set_err(sh, "Kernel Bridge: khong load duoc libkrw (bat KRW trong Dopamine)");
        sh->running = 0;
        return 11;
    }
    printf("[ffkerneld] krw = %s\n", ffkrw_path());

    rc = mem_init();
    if (rc != 0) {
        char m[128];
        snprintf(m, sizeof(m), "mem_init loi %d — calibrate offsets.conf", rc);
        set_err(sh, m);
        sh->running = 0;
        return 12;
    }

    char tmsg[200];
    if (mem_self_test(tmsg, sizeof(tmsg)) != 0) {
        set_err(sh, tmsg);
        sh->running = 0;
        return 13;
    }
    printf("[ffkerneld] selftest: %s\n", tmsg);

    /* ---- 4. vòng lặp ---- */
    const char *gname = getenv(ESP_ENV_GAME_NAME);
    if (!gname || !*gname) gname = cfg_str("game_proc", "FreeFire");

    int forced_pid   = env_int(ESP_ENV_GAME_PID, (int)cfg_i64("game_pid", 0));
    int target_pid   = forced_pid > 0 ? forced_pid : 0;
    int cur_pid      = 0;
    double last_resolve = 0;
    double frame_start  = now_ms();
    int frames = 0;

    printf("[ffkerneld] game '%s' pid=%d\n", gname, target_pid);

    while (!g_stop) {
        /* game bị kill -> pid chết -> quay về dò theo tên */
        if (target_pid > 0 && kill(target_pid, 0) != 0 && errno == ESRCH) {
            target_pid = 0;
            cur_pid    = 0;
            sh->count  = 0;
        }

        if (!sh->enabled || !sh->env_ok) {
            sh->count = 0;
            usleep(30 * 1000);
            continue;
        }

        if (!target_pid) {
            if (!cfg_i64("game_pid", 0)) {
                uint64_t proc = mem_proc_by_name(gname);
                if (!proc) {
                    set_err(sh, "Khong tim thay tien trinh game — mo game bang nut LAUNCH");
                    usleep(200 * 1000);
                    continue;
                }
                target_pid = mem_pid_of(proc);
            } else {
                target_pid = (int)cfg_i64("game_pid", 0);
            }
            if (!target_pid) { usleep(200 * 1000); continue; }
        }

        if (target_pid != cur_pid || now_ms() - last_resolve > 5000) {
            if (esp_resolve(target_pid) == 0) {
                cur_pid      = target_pid;
                last_resolve = now_ms();
                sh->pid      = (uint32_t)target_pid;
                sh->status   = ST_RUN;
                sh->errmsg[0] = 0;
            } else {
                set_err(sh, "resolve that bai — xem log: GameFacade/chua vao tran, hoac matrix chua tim thay");
                usleep(500 * 1000);
                continue;
            }
        }

        double t0 = now_ms();
        int n = esp_update(sh, sh->screen_w, sh->screen_h);
        if (n >= 0) {
            sh->count  = (uint32_t)n;
            sh->status = ST_RUN;
        } else {
            snprintf(sh->errmsg, sizeof(sh->errmsg), "esp_update loi %d", n);
            cur_pid = 0;   /* bắt buộc resolve lại */
        }
        sh->frame_ms = (uint32_t)(now_ms() - t0);
        sh->seq++;

        frames++;
        if (now_ms() - frame_start > 1000) {
            frames = 0;
            frame_start = now_ms();
        }

        usleep(16 * 1000);   /* ~60 Hz */
    }

    sh->count   = 0;
    sh->running = 0;
    ipc_destroy();
    return 0;
}
