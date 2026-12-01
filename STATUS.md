# STATUS — FF Kernel

Cập nhật: 2026-12-02 (giờ Bắc Kinh)
Thiết bị đích: **iPhone 11 (A13, arm64e) — iOS 16.1.1 (20B101) — Dopamine roothide 3.0.13-30 — TrollStore**

---

## 1. Phiên bản

| Mục | Nội dung |
|---|---|
| v1 | app + daemon (libkrw) + overlay SpringBoard (.deb), offsets.conf |
| v2 | vá máy thật: roothide path, `p_list`, self-calibration, sửa walk bảng trang, lớp physical |
| **v3 (hiện tại)** | **bỏ .deb** — gộp overlay thành `libesp.dylib` inject vào process game; **1 .tipa duy nhất** |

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

## 3. Đã kiểm / chưa kiểm (nói thẳng)

| Việc | Trạng thái |
|---|---|
| Toàn bộ C của daemon | **syntax-check sạch** (`gcc -fsyntax-only -Wall -Wextra`, 0 warning) |
| Logic `tools/build-tipa.sh` | **đã dry-run** với toolchain giả: ra đúng `Payload/FFKernel.app/` gồm 3 binary + plist + offsets, zip thành `.tipa` OK |
| Build 3 target bằng clang iOS SDK | **chưa chạy được ở đây** (sandbox Linux, không có iOS SDK) — chạy trên CI |
| Cài `.tipa` + spawn inject trên máy thật | **chưa verify** |
| Đọc/ghi kernel thật | **chưa verify** — self-test trong app sẽ báo |
| Offset Unity (matrix/list/hp/name) | **chưa có** — phải dump il2cpp đúng bản Free Fire |

## 4. Việc còn lại (đúng thứ tự)

1. Build trên GitHub Actions → tải `FFKernel-tipa` → cài TrollStore.
2. Mở app: 3 mục ở tab Home phải ✓ (môi trường / kernel bridge / self-test).
3. Bấm LAUNCH GAME → thấy nút **FF** nổi trong game = inject OK.
4. Dump `UnityFramework` (decrypt + Il2CppDumper) → điền `matrix_off`, `list_off`,
   `ent_hp`, `ent_name` vào `offsets.conf` → Restart daemon.
5. Bật HUD → line + box hiện.

## 5. Nguyên nhân đã loại trừ (đừng thử lại)

- Không dùng đường dẫn cứng `/var/jb/...` cho roothide (đổi mỗi lần boot).
- Không dựa vào symbol `allproc` (libkrw của Dopamine không có kallsyms) → tự dò.
- Không coi descriptor `0b11` ở L1/L2 là trang lá (bug v1).
- Không build overlay bằng Theos / không đóng gói `.deb` nữa (v3).
- Không dùng label `macos-14` trong workflow (repo bị chặn, job chết 2 giây).
