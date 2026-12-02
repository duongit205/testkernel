// daemon/esp.h — tính toán ESP từ dữ liệu đọc qua kernel R/W
#ifndef ESP_H
#define ESP_H

#include <stdint.h>
#include "esp_ipc.h"

int  esp_resolve(int pid);
void esp_reset(void);
int  esp_update(esp_shared_t *sh, float screen_w, float screen_h);
int  esp_w2s(const float *vp, float x, float y, float z,
             float sw, float sh, float *ox, float *oy);

#endif
