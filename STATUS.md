# STATUS — FF Kernel

Cập nhật: 2026-12-02 (giờ Bắc Kinh)
Thiết bị đích: **iPhone 11 (A13, arm64e) — iOS 16.1.1 (20B101) — Dopamine roothide 3.0.13-30 — TrollStore**

---

## 1. Phiên bản

| Mục | Nội dung |
|---|---|
| v1 | app + daemon (libkrw) + overlay SpringBoard (.deb), offsets.conf |
| v2 | vá máy thật: roothide path, `p_list`, self-calibration, sửa walk bảng trang, lớp physical |
| v3 | **bỏ .deb** — gộp overlay thành `libesp.dylib` inject vào process game; **1 .tipa duy nhất** |
| **v4 (hiện tại)** | **áp dump IL2CPP thật của FF VN**: thay list-scan chung chung bằng chuỗi `GameFacade → MatchGame → Dictionary<uint,ReplicationEntity>`, lọc entity theo `klass->name == "Player"`, đọc UserID/Team/Tên/IsDead, tự quét ma trận camera, thêm chế độ probe |

## 2. Thay đổi v3

1. **Bỏ hoàn toàn `overlay/` (tweak SpringBoard) và `.deb`**
   Vẽ ESP giờ nằm trong `inject/libesp.m`, được app inject vào game lúc spawn.

2. **`GameLauncher`** (mới)
   Tìm Free Fire qua `LSApplicationWorkspace`, fallback quét `/var/containers/Bundle/Application`;
   `posix_spawn` với `DYLD_INSERT_LIBRARIES` + `ESP_SHM_FD`; kill instance cũ trước khi spawn.

3. **Truyền shm bằng fd kế thừa** (`ESP_FD_NUM = 3`)
   Game nằm trong sandbox riêng vẫn mmap được vì fd đã mở sẵn — không cần cấp quyền path.

4. **`ffkerneld` nhận pid game từ app** (`ESP_GAME_PID`)
   Không phải dò tên process nữa; pid chết thì tự quay về dò theo tên.

5. **Menu nổi trong game** (`libesp.m`)
   Nút FF kéo được + panel bật/tắt Line / Box / Máu / Tên / Khoảng cách, ghi thẳng vào shm.

6. **Build script mới**: build 3 target (`FFKernel`, `ffkerneld`, `libesp.dylib`),
   cả `arm64e` + `arm64`, lipo, ký ldid, đóng gói `.tipa`. Bỏ `-fembed-bitcode-marker`
   (Xcode mới cảnh báo/lỗi).

7. **Workflow đổi sang `runs-on: macos-latest`** — repo trước bị chặn label `macos-14`,
   job chết ngay giây đầu.

## 2b. Thay đổi v4 (áp dump vào kernel)

1. `daemon/il2cpp.c` (mới): phân giải `GameFacade` qua slot metadata `0xBB4D150`,
   `static_fields = 0xB8`, `CurrentMatchGame = 0x8`, `LocalPlayerUserID = 0x58`;
   đọc `klass->name`, đọc `System.String`.
2. `daemon/esp.c` (viết lại): danh sách entity lấy từ `Dictionary<uint,ReplicationEntity>`
   (`+0xC0`) thay vì quét mảng trong `.data`; lọc object theo tên class `Player`;
   đọc `UserID (0x3F8)`, `TeamModeID (0x434)`, `OriginalNickName (0x498)`,
   `IsDead (0x7C)`; tự lọc mình / đồng đội / người chết; khoảng cách tính từ vị trí
   của chính mình.
3. `matrix_auto`: tự quét `__DATA` của UnityFramework tìm ma trận view-projection
   (kiểm bằng hàng w ≈ hướng -forward, tỉ lệ hàng 0/hàng 1 = 1/aspect), log ra
   `matrix_off` để pin lại.
4. `probe = 1`: in ra 6 ứng viên `Vector3` của struct Player + các cặp `u16` nghi là
   máu (cur/max) → điền `ent_pos`, `ent_hp` một lần là xong.
5. `shared/esp_ipc.h`: thêm `team`, `self`, `dead` vào `esp_ent_t`; dylib không in
   "0m" khi chưa biết khoảng cách.

## 3. Đã kiểm / chưa kiểm (nói thẳng)

| Việc | Trạng thái |
|---|---|
| Toàn bộ C của daemon | **syntax-check sạch** (`gcc -fsyntax-only -Wall -Wextra`, 0 warning) |
| Logic `tools/build-tipa.sh` | **đã dry-run** với toolchain giả: ra đúng `Payload/FFKernel.app/` gồm 3 binary + plist + offsets, zip thành `.tipa` OK |
| Build 3 target bằng clang iOS SDK | **chưa chạy được ở đây** (sandbox Linux, không có iOS SDK) — chạy trên CI |
| Cài `.tipa` + spawn inject trên máy thật | **chưa verify** |
| Đọc/ghi kernel thật | **chưa verify** — self-test trong app sẽ báo |
| Offset IL2CPP (GameFacade/MatchGame/Player) | **đã có** — lấy từ dump + kiểm bằng disassembler trên chính binary (xem docs/OFFSETS-V4.md) |
| Offset toạ độ + máu | **chưa có** — FF giữ ở engine native; probe 1 lần trên máy là ra (docs/OFFSETS-V4.md mục 2) |
| Ma trận camera | **tự quét được** (`matrix_auto`), hoặc pin `matrix_off` từ log |

## 4. Việc còn lại (đúng thứ tự)

1. Build trên GitHub Actions → tải `FFKernel-tipa` → cài TrollStore.
2. Mở app: 3 mục ở tab Home phải ✓ (môi trường / kernel bridge / self-test).
3. Bấm LAUNCH GAME → thấy nút **FF** nổi trong game = inject OK.
4. Vào trận → xem `/tmp/ffkerneld.log`:
   - có `GameFacade klass=...` + `Player klass=...` = chuỗi IL2CPP đúng;
   - lấy `matrix_off` từ dòng `matrix auto: ...` điền lại config;
   - chạy `probe` 1 lần để lấy `ent_pos` (vị trí) và `ent_hp` (máu).
5. Bật HUD → line + box hiện.

## 5. Nguyên nhân đã loại trừ (đừng thử lại)

- Không dùng đường dẫn cứng `/var/jb/...` cho roothide (đổi mỗi lần boot).
- Không dựa vào symbol `allproc` (libkrw của Dopamine không có kallsyms) → tự dò.
- Không coi descriptor `0b11` ở L1/L2 là trang lá (bug v1).
- Không build overlay bằng Theos / không đóng gói `.deb` nữa (v3).
- Không dùng label `macos-14` trong workflow (repo bị chặn, job chết 2 giây).
