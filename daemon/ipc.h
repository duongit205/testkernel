// daemon/ipc.h
#ifndef IPC_H
#define IPC_H

#include "esp_ipc.h"

/* Ưu tiên fd do app truyền (env ESP_SHM_FD / argv[1]); fallback tạo file. */
int           ipc_attach_fd(int fd);
int           ipc_from_env(void);
int           ipc_create(void);
esp_shared_t *ipc_get(void);
void          ipc_destroy(void);

#endif
