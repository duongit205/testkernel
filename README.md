# FF Kernel v3 — một file `.tipa` duy nhất

ESP (line + box) cho Free Fire, đọc dữ liệu **qua kernel R/W** (libkrw / Dopamine),
vẽ đè lên game bằng **dylib inject vào chính process game**.

**Không còn `.deb`, không cần Sileo, không cài tweak.** Cài TrollStore là xong.

Thiết bị đích: iPhone 11 (A13 · arm64e) — iOS 16.1.1 — Dopamine **roothide** 3.0.13-30.

---

## Kiến trúc

```
        ┌──────────────── FFKernel.app  (TrollStore, unsandboxed) ─────────────┐
        │                                                                      │
        │  UI 4 tab  ──bấm LAUNCH GAME──┐                                      │
        │                               │                                      │
        │  tạo + mmap esp.shm (giữ fd)  │                                      │
        └───────────────┬───────────────┴──────────────────────────────────────┘
                        │ posix_spawn (dup2 fd → 3)          │ posix_spawn (dup2 fd → 3)
                        ▼                                    ▼
              ffkerneld (helper)                     FreeFire + libesp.dylib
              libkrw → kernel → RAM game             vẽ line/box/HP/tên
                        │                                    ▲
                        └──────► esp_shared_t (shm) ─────────┘
                                 (ent, count, enabled, features)
```

| Thành phần | Nằm ở đâu | Việc |
|---|---|---|
| `FFKernel` | binary chính của app | UI, spawn game kèm dylib, spawn daemon |
| `ffkerneld` | trong `FFKernel.app/` | đọc kernel + RAM game, ghi kết quả vào shm |
| `libesp.dylib` | trong `FFKernel.app/` | chạy **trong process game**, vẽ ESP + menu nổi |
| `esp_shared_t` | `/var/mobile/Library/FFKernel/esp.shm` | vùng nhớ chung, truyền qua **fd kế thừa** |

Vì cả 2 tiến trình con nhận **fd đã mở sẵn** từ app, dylib nằm trong sandbox của game
vẫn mmap được — không cần quyền truy cập đường dẫn, không cần cài gì thêm.

---

## Build (không cần Mac — dùng GitHub Actions)

Workflow có sẵn: `.github/workflows/build.yml` — runner `macos-latest`, tự cài `ldid`,
chạy `tools/build-tipa.sh`, xuất artifact **FFKernel-tipa**.

Chi tiết từng bước: `HUONG-DAN-GITHUB-BUILD-TIPA.txt`.

Build tay trên macOS:

```bash
brew install ldid
bash tools/build-tipa.sh          # -> build/FFKernel.tipa
```

Script build ra cả 2 kiến trúc (`arm64e` + `arm64`), lipo thành 1 binary, ký `ldid`,
đóng gói thành `.tipa`.

---

## Cài & dùng

1. Cài `FFKernel.tipa` bằng **TrollStore**.
2. Mở app → tab **Home**:
   * `Dopamine (RootHide)` ✓
   * `Kernel Bridge` ✓ (daemon nói chuyện được với libkrw)
   * `Self-Test R/W` ✓ (đọc/ghi thử RAM của chính nó)
3. Chưa đạt → tab **Settings**: dán `offsets.conf` đúng build iOS → `Lưu` → `Restart daemon`.
4. Bật **Enable HUD** → bấm **▶ LAUNCH GAME**.
   * App tự spawn Free Fire kèm dylib → game mở, có nút **FF** nổi ở góc.
   * Bấm nút FF trong game để bật/tắt Line / Box / Máu / Tên / Khoảng cách.
5. Muốn tắt: bấm **■ Tắt game** trong app, hoặc thoát game.

> Quan trọng: **luôn mở game bằng nút LAUNCH GAME**, đừng bấm icon Free Fire ngoài
> màn hình Home — mở kiểu đó game không có dylib nên không có ESP.

---

## Cấu trúc repo

```
ffk-tipa/
├── app/            UIKit app (Home / Build / Account / Settings) + GameLauncher
├── daemon/         ffkerneld — libkrw, tự dò kernel, il2cpp.c phân giải entity
├── inject/         libesp.m — dylib vẽ ESP + menu trong game
├── shared/         esp_ipc.h — layout vùng nhớ chung
├── offsets/        offsets.conf (calibrate theo build iOS + bản game)
├── tools/          build-tipa.sh
├── docs/           OFFSETS-V4.md (đọc cái này), OFFSETS.md, KIEN-TRUC-V3.md, BUILD-WINDOWS.md
├── test/           test_chain.c — chạy thử cả chuỗi IL2CPP bằng bộ nhớ giả (không cần máy)
└── .github/        workflow build .tipa
```

---

## Giới hạn thật (nói thẳng)

* **Chưa chạy thử trên máy thật** — phần C của daemon đã syntax-check sạch, phần
  inject/UI viết theo API chuẩn nhưng chưa verify trên thiết bị. Bước 1 là xem 3 mục
  ở tab Home có ✓ hết không.
* **Offset IL2CPP đã có** (v4): daemon đi đúng chuỗi `GameFacade → MatchGame →
  Dictionary<uint,ReplicationEntity>`, lọc object theo `klass->name == "Player"`.
  Danh sách người chơi, UserID, team, tên, trạng thái chết đọc được ngay.
* **Còn 2 offset phải lấy trên máy** (`ent_pos`, `ent_hp`): FF giữ toạ độ trong
  `Transform` native và máu trong replication, không có field managed. Bật `probe = 1`,
  vào trận 1 lần, xem `/tmp/ffkerneld.log` rồi điền — hướng dẫn: `docs/OFFSETS-V4.md`.
* **Chỉ hỗ trợ kiểu "spawn"**, không hỗ trợ attach vào game đang chạy sẵn.
* Game có anti-cheat/kiểm tra inject thì có thể crash khi spawn — cái này tuỳ bản game.
* Chỉ đọc dữ liệu để vẽ. Không hook, không sửa logic game.
