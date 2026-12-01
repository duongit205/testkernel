// daemon/ipc.h
#ifndef IPC_H
#define IPC_H

#include "esp_ipc.h"

int           ipc_create(void);
esp_shared_t *ipc_get(void);
void          ipc_destroy(void);

#endif
