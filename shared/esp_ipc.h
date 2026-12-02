// shared/esp_ipc.h — vùng nhớ chia sẻ giữa 3 thành phần (v3)
//
//   app (TrollStore, unsandboxed)  ── tạo + mmap file shm, giữ fd
//        │
//        ├── posix_spawn ffkerneld  (truyền fd shm)      -> đọc kernel, ghi entity
//        └── posix_spawn game       (truyền fd shm)      -> libesp.dylib đọc để vẽ
//
// Vì cả 2 tiến trình con đều NHẬN fd đã mở sẵn từ app, game nằm trong sandbox
// riêng vẫn mmap được (không cần quyền mở đường dẫn).
#ifndef ESP_IPC_H
#define ESP_IPC_H

#include <stdint.h>

#define ESP_SHM_PATH   "/var/mobile/Library/FFKernel/esp.shm"
#define ESP_MAGIC      0x5346534Bu   /* "K S F S" little-endian */
#define ESP_VERSION    0x00020000u   /* 2.0.0 — kiến trúc 1 .tipa */
#define ESP_MAX_ENT    64

/* fd cố định truyền cho tiến trình con (dup2 về đúng số này) */
#define ESP_FD_NUM      3
#define ESP_ENV_FD      "ESP_SHM_FD"
#define ESP_ENV_GAME_PID   "ESP_GAME_PID"
#define ESP_ENV_GAME_NAME  "ESP_GAME_NAME"
#define ESP_ENV_DYLIB      "ESP_DYLIB"
#define ESP_ENV_LOG        "ESP_LOG"

/* bitmask tính năng, app hoặc menu trong game bật/tắt */
#define F_LINE   (1u << 0)   /* line từ tâm dưới màn hình tới địch */
#define F_BOX    (1u << 1)   /* box 2D */
#define F_HP     (1u << 2)   /* thanh máu */
#define F_NAME   (1u << 3)   /* tên */
#define F_DIST   (1u << 4)   /* khoảng cách */

/* trạng thái */
#define ST_IDLE   0
#define ST_RUN    1
#define ST_ERR    2

typedef struct {
    volatile int32_t  visible;
    volatile int32_t  distance;
    volatile int32_t  hp;
    volatile int32_t  pad;
    volatile float    head[2];
    volatile float    feet[2];
    volatile float    box[4];
    char              name[24];
    volatile int32_t  team;   /* TeamModeID của Player (0 = chưa rõ) */
    volatile int32_t  self;   /* 1 = chính mình */
    volatile int32_t  dead;   /* 1 = đã chết (daemon thường bỏ qua) */
    volatile int32_t  pad2;
} esp_ent_t;

typedef struct {
    volatile uint32_t magic;
    volatile uint32_t version;
    volatile uint32_t seq;        /* daemon tăng mỗi frame */
    volatile uint32_t running;    /* 1 = daemon còn sống */
    volatile uint32_t status;     /* ST_* */
    volatile uint32_t env_ok;     /* 1 = app đã kiểm tra môi trường xong */
    volatile uint32_t enabled;    /* công tắc HUD chính */
    volatile uint32_t features;   /* bitmask F_* */
    volatile uint32_t count;      /* số entity daemon ghi */
    volatile uint32_t frame_ms;
    volatile uint32_t pid;        /* pid game daemon đang bám */
    volatile uint32_t game_pid;   /* pid game app đã spawn */
    volatile uint32_t inject_ok;  /* 1 = dylib đã báo có mặt trong game */
    volatile uint32_t tick;       /* dylib tăng mỗi frame -> daemon biết overlay sống */
    volatile float    screen_w;
    volatile float    screen_h;
    char     errmsg[160];
    esp_ent_t ent[ESP_MAX_ENT];
} esp_shared_t;

#endif
