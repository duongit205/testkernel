// shared/esp_ipc.h — vùng nhớ chia sẻ giữa daemon (đọc kernel) và overlay (SpringBoard)
// Cả hai map cùng 1 file: /var/mobile/Library/FFKernel/esp.shm
#ifndef ESP_IPC_H
#define ESP_IPC_H

#include <stdint.h>

#define ESP_SHM_PATH   "/var/mobile/Library/FFKernel/esp.shm"
#define ESP_MAGIC      0x5346534Bu   /* "K S F S" little-endian -> dùng để handshake */
#define ESP_VERSION    0x00010000u   /* 1.0.0 */
#define ESP_MAX_ENT    64

/* bitmask tính năng, app bật/tắt qua share->features */
#define F_LINE   (1u << 0)   /* vẽ line từ tâm dưới màn hình tới đầu địch */
#define F_BOX    (1u << 1)   /* vẽ box 2D */
#define F_HP     (1u << 2)   /* thanh máu */
#define F_NAME   (1u << 3)   /* tên */
#define F_DIST   (1u << 4)   /* khoảng cách */

/* trạng thái daemon */
#define ST_IDLE   0
#define ST_RUN    1
#define ST_ERR    2

typedef struct {
    volatile int32_t  visible;
    volatile int32_t  distance;
    volatile int32_t  hp;
    volatile int32_t  pad;
    volatile float    head[2];   /* toạ độ màn hình điểm đầu */
    volatile float    feet[2];   /* toạ độ màn hình điểm chân */
    volatile float    box[4];    /* x0, y0, x1, y1 */
    char              name[24];
} esp_ent_t;

typedef struct {
    volatile uint32_t magic;
    volatile uint32_t version;
    volatile uint32_t seq;        /* daemon tăng mỗi frame -> overlay biết frame mới */
    volatile uint32_t running;    /* 1 = daemon còn sống */
    volatile uint32_t status;     /* ST_* */
    volatile uint32_t env_ok;     /* 1 = qua hết kiểm tra môi trường (app set) */
    volatile uint32_t enabled;    /* HUD master switch (app set) */
    volatile uint32_t features;   /* bitmask F_* (app set) */
    volatile uint32_t count;      /* số entity daemon ghi */
    volatile uint32_t frame_ms;   /* thời gian xử lý 1 frame */
    volatile float    screen_w;
    volatile float    screen_h;
    volatile uint32_t pid;        /* pid game đang bám */
    char     errmsg[160];
    esp_ent_t ent[ESP_MAX_ENT];
} esp_shared_t;

#endif
