# KIẾN TRÚC v3 — một .tipa, không .deb

Tài liệu này giải thích **cơ chế** để bạn tự sửa khi cần. Đọc `README.md` trước.

---

## 1. Vì sao bỏ được .deb

Bản v1/v2 dùng 2 mảnh: app `.tipa` + tweak SpringBoard trong `.deb`.

Lý do hồi đó: app thường bị đẩy ra sau khi mở game, nên phải vẽ từ SpringBoard
(thằng composite toàn bộ màn hình).

Bản v3 đi đường khác — **đưa code vẽ vào bên trong process game**:

```
app  --posix_spawn(binary game, DYLD_INSERT_LIBRARIES=libesp.dylib)-->  FreeFire
                                                                        └─ libesp.dylib
                                                                           tạo UIWindow riêng
```

Cửa sổ đó là **của chính game** → không bị đẩy ra sau, nằm trên màn hình game thật.
Vì vậy chỉ cần 1 file `.tipa`.

Điều kiện để chạy được:

| Điều kiện | Vì sao có |
|---|---|
| App cài bằng **TrollStore** | cần `platform-application` + `no-sandbox` để posix_spawn app khác và đọc path JB |
| Máy đã **jailbreak** (Dopamine) | AMFI patch cho phép load dylib ad-hoc, không cần chữ ký của Garena |
| Game mở **từ nút LAUNCH** | chỉ lúc spawn mình mới đặt được `DYLD_INSERT_LIBRARIES` |

---

## 2. Truyền dữ liệu giữa 3 process

Không dùng socket path, không dùng mach service — cả hai đều dễ bị sandbox của game chặn.
Cách dùng: **fd kế thừa**.

```
app:
  fd = open("/var/mobile/Library/FFKernel/esp.shm", O_RDWR|O_CREAT)
  mmap(fd) -> esp_shared_t*
  posix_spawn_file_actions_adddup2(&fa, fd, 3)     // con nhận fd số 3
  setenv("ESP_SHM_FD", "3")

ffkerneld:   mmap(fd 3) -> ghi ent[], count, status, errmsg
libesp.dylib: mmap(fd 3) -> đọc ent[] để vẽ, ghi enabled/features/tick
```

Con đã có fd mở sẵn nên **không cần quyền mở đường dẫn** → game trong sandbox vẫn map được.

Chiều điều khiển: menu nổi trong game ghi `enabled` + `features` vào shm;
daemon đọc mỗi frame và bật/tắt việc tính toán. App cũng ghi được (cùng file).

---

## 3. Từng file làm gì

| File | Vai trò |
|---|---|
| `app/GameLauncher.m` | tìm Free Fire (LSApplicationWorkspace → fallback quét `/var/containers/Bundle/Application`), dựng env, `posix_spawn` kèm dylib, kill instance cũ |
| `app/DaemonCtl.m` | tạo/mmap shm, giữ fd, spawn `ffkerneld`, các hàm push trạng thái |
| `app/HomeViewController.m` | UI, nút LAUNCH, switch HUD, chẩn đoán |
| `daemon/main.c` | nhận fd + pid game, vòng lặp 60 Hz |
| `daemon/ffkrw.c` | load libkrw (dò jbroot roothide), read/write kernel + physical |
| `daemon/kcalib.c` | tự dò kernel base, kernproc, offset `proc/task/vm_map/pmap` |
| `daemon/mem.c` | VA→PA→đọc RAM game |
| `daemon/esp.c` | đọc matrix + list entity, world→screen, ghi shm |
| `inject/libesp.m` | UIWindow vẽ ESP + menu FF nổi trong game |

---

## 4. Đổi sang game khác

1. `app/GameLauncher.m` → sửa `FFBundlePrefixes()` và `FFAppNames()`.
2. `app/DaemonCtl.m` / `offsets.conf` → `game_proc` = tên process (tối đa 16 ký tự).
3. `daemon/esp.c` → phần đọc entity phụ thuộc engine của game (Unity/UE…). Phải viết lại
   theo engine tương ứng — hiện code đang theo layout Unity (il2cpp).

---

## 5. Lỗi thường gặp

| Hiện tượng | Nguyên nhân | Xử lý |
|---|---|---|
| Bấm LAUNCH, báo "Không tìm thấy Free Fire" | chưa cài game / bundle id khác | thêm bundle id vào `FFBundlePrefixes()` |
| Bấm LAUNCH, game không hiện | app chưa xuống nền kịp | bấm Home một lần; game đang chạy sẵn |
| Game hiện nhưng không có nút FF | dylib không load | xem `/tmp/ffgame.log`; kiểm tra `libesp.dylib` có trong bundle và đã ký |
| Có nút FF, HUD bật, không có line | chưa có `ent_pos` hoặc matrix | điền `ent_pos` + `matrix_off` (xem `docs/OFFSETS-V4.md`) |
| Tab Home: Kernel Bridge ✗ | libkrw chưa load | bật KRW trong Dopamine, respring, bấm Check |
| Self-Test R/W FAIL | offset kernel sai / thiếu `physmap_base` | xoá `/var/mobile/Library/FFKernel/calib.cache` rồi Check lại |
| ESP vẽ lệch theo chiều | game xoay ngang | dylib tự cập nhật `screen_w/h` theo bounds của nó; nếu vẫn lệch, kiểm `w2s_transpose` trong conf |

---

## 6. Ghi chú kỹ thuật

* `libesp.dylib` **không** đọc kernel. Nếu đọc từ trong process game, sandbox + thiếu quyền
  sẽ chặn libkrw → tách riêng `ffkerneld` (unsandboxed) là đường ổn định.
* `ffkerneld` là process riêng nên app xuống nền hay bị suspend cũng không ảnh hưởng.
* Mọi offset kernel đều **tự dò bằng đọc** — sai chỉ ra kết quả rỗng, không panic.
* Dylib chỉ vẽ. Không hook hàm game, không sửa memory game.
