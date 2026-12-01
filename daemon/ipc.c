// daemon/ipc.c
#include "ipc.h"
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>

static esp_shared_t *s_shm = NULL;
static int           s_fd  = -1;

int ipc_create(void)
{
    mkdir("/var/mobile/Library/FFKernel", 0755);
    s_fd = open(ESP_SHM_PATH, O_RDWR | O_CREAT, 0666);
    if (s_fd < 0) return -1;
    if (ftruncate(s_fd, sizeof(esp_shared_t)) != 0) return -2;

    void *p = mmap(NULL, sizeof(esp_shared_t), PROT_READ | PROT_WRITE, MAP_SHARED, s_fd, 0);
    if (p == MAP_FAILED) return -3;
    s_shm = (esp_shared_t *)p;

    if (s_shm->magic != ESP_MAGIC) {
        memset(s_shm, 0, sizeof(esp_shared_t));
        s_shm->screen_w = 1170.0f;
        s_shm->screen_h = 2532.0f;
    }
    s_shm->magic   = ESP_MAGIC;
    s_shm->version = ESP_VERSION;
    chmod(ESP_SHM_PATH, 0666);
    return 0;
}

esp_shared_t *ipc_get(void) { return s_shm; }

void ipc_destroy(void)
{
    if (s_shm) { s_shm->running = 0; munmap(s_shm, sizeof(esp_shared_t)); s_shm = NULL; }
    if (s_fd >= 0) close(s_fd);
}
