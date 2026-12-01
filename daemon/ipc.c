// daemon/ipc.c
// v3: daemon KHÔNG tạo file nữa — nó nhận fd shm đã mở sẵn từ app.
//     (giữ nhánh fallback tạo file để test bằng terminal)
#include "ipc.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static esp_shared_t *s_shm = NULL;
static int           s_fd  = -1;
static int           s_owned = 0;

static int map_fd(int fd, int owned)
{
    if (fd < 0) return -1;
    void *p = mmap(NULL, sizeof(esp_shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (p == MAP_FAILED) return -3;

    esp_shared_t *sh = (esp_shared_t *)p;
    if (sh->magic != ESP_MAGIC) {
        /* app chưa kịp init -> mình init (app sẽ thấy magic sau khi mmap) */
        memset(sh, 0, sizeof(esp_shared_t));
        sh->screen_w = 1170.0f;
        sh->screen_h = 2532.0f;
        sh->magic    = ESP_MAGIC;
        sh->version  = ESP_VERSION;
    }
    s_shm   = sh;
    s_fd    = fd;
    s_owned = owned;
    s_shm->running = 1;
    s_shm->status  = ST_IDLE;
    return 0;
}

int ipc_attach_fd(int fd)
{
    return map_fd(fd, 0);
}

int ipc_from_env(void)
{
    const char *e = getenv(ESP_ENV_FD);
    if (!e || !*e) return -1;
    int fd = atoi(e);
    if (fd < 0) return -1;
    return map_fd(fd, 0);
}

int ipc_create(void)
{
    mkdir("/var/mobile/Library/FFKernel", 0755);
    s_fd = open(ESP_SHM_PATH, O_RDWR | O_CREAT, 0666);
    if (s_fd < 0) return -1;
    if (ftruncate(s_fd, sizeof(esp_shared_t)) != 0) return -2;
    int rc = map_fd(s_fd, 1);
    if (rc == 0) chmod(ESP_SHM_PATH, 0666);
    return rc;
}

esp_shared_t *ipc_get(void) { return s_shm; }

void ipc_destroy(void)
{
    if (s_shm) {
        s_shm->running = 0;
        s_shm->count   = 0;
        munmap(s_shm, sizeof(esp_shared_t));
        s_shm = NULL;
    }
    if (s_fd >= 0 && s_owned) close(s_fd);
    s_fd = -1;
}
