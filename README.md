# FF Kernel — .tipa cho TrollStore (kernel R/W, không inject game)

App + daemon đọc RAM game Free Fire **qua kernel primitive** (libkrw / Dopamine),
overlay vẽ ESP (line + box) trên SpringBoard. **Không dylib nào nằm trong process game.**

```
app  ──spawn──► ffkerneld ──(libkrw)──► kernel ──► RAM FreeFire
  ▲                  │
  └── mmap ─────► /var/mobile/Library/FFKernel/esp.shm ◄── mmap ── SpringBoard overlay
                   (app bật/tắt + features)              (chỉ đọc để vẽ)
```

| Phần | Việc | Detect |
|---|---|---|
| `app/` | UI, kiểm tra môi trường, bật HUD, sửa offsets | — |
| `daemon/` | tìm pid → task → vm_map → đọc entity → ghi shm | thấp |
| `overlay/` | dylib vào SpringBoard, không vào game | thấp (AC quét game) |

## Cấu trúc

```
ffk-tipa/
├── app/            UIKit app (Home / Build / Account / Settings)
├── daemon/         ffkerneld — kernel R/W reader, ghi shared memory
├── shared/         esp_ipc.h — layout shm dùng chung
├── overlay/        tweak SpringBoard (bản vẽ ESP)
├── offsets/        offsets.conf (calibrate theo build)
├── tools/          build-tipa.sh
└── docs/OFFSETS.md hướng dẫn tự lấy offsets
```

## Build

```bash
# macOS + Xcode
brew install ldid
bash tools/build-tipa.sh            # -> build/FFKernel.tipa

# đổi arch / min iOS
ARCH=arm64 MIN_IOS=15.0 bash tools/build-tipa.sh
```

Overlay (cần Theos):

```bash
cd overlay && make package FINALPACKAGE=1
```

## Cài & chạy

1. Cài `FFKernel.tipa` bằng TrollStore.
2. Cài `com.ff.kerneloverlay_*.deb` bằng Sileo (Dopamine rootless) → respring.
3. Mở app → **Home**:
   * `Dopamine (RootHide)` phải ✓
   * `Kernel Bridge` ✓ = daemon đã nói chuyện được với kernel
   * `Self-Test R/W` ✓ = đọc/ghi thử RAM của chính daemon thành công
4. Chưa đạt → **Settings**: dán `offsets.conf` đúng build của bạn → `Lưu` → `Restart daemon`.
5. Đạt hết → bật **Enable HUD** → mở Free Fire. Line + box sẽ vẽ lên.

## Giới hạn thật (không hứa hão)

* **Offsets là phần bạn phải calibrate.** Không có bộ offset nào dùng chung cho mọi
  build iOS + mọi phiên bản game. Self-test chỉ nói "read/write được", không nói
  "đúng struct game".
* Free Fire dùng **Unity IL2CPP**: cần đúng `matrix_off`, `list_off`, và chuỗi con trỏ
  tới entity. Các giá trị mẫu trong `offsets.conf` là chỗ để trống có chủ đích (=0).
* Game có server authority: ESP/aim là client-side đọc → OK. Tiền/level thì server giữ.
* iOS 17+ / Dopamine hỗ trợ kém — bám 15.0–16.6.1.
* Overlay cần jailbreak để vào SpringBoard. Nếu máy chỉ có TrollStore (không JB)
  thì app vẫn chạy nhưng không vẽ được lên game.

## Calibrate

Xem `docs/OFFSETS.md`.

---

## v2 — đã fit cho iPhone 11 / iOS 16.1.1 / roothide

Máy đích: **iPhone 11 (A13, arm64e), iOS 16.1.1 (20B101), Dopamine roothide 3.0.13-30, cài qua TrollStore.**

Thay đổi chính (chi tiết + việc còn lại: `STATUS.md`):

- `daemon/kcalib.c` — **tự dò** kernel base / kernproc / `p_list` / `p_pid` / `p_comm` /
  `proc->task` / `task->map` / `vm_map->pmap` / `pmap->ttep`. Không cần symbol `allproc`
  (libkrw của Dopamine không có kallsyms). Chỉ đọc kernel → sai cũng không panic.
- `daemon/ffkrw.c` — dò libkrw theo layout **roothide** (`JBROOT` → `readlink(/var/jb)` →
  glob `.jbroot-*`), retry `krw_init`.
- `daemon/mem.c` — sửa `proc_list_next` về `0x0` (`le_next`), sửa walk bảng trang cho page 16 KB
  (L1/L2 `0b11` là **bảng**, không phải trang lá), thêm lớp đọc/ghi physical qua `physmap_base`.
- `offsets/offsets-iphone11-ios16.1.1.conf` — profile sẵn cho máy bạn.
- `docs/DEVICE-iphone11-ios16.1.1.md` — thứ tự cài + bảng lỗi thường gặp.
- `docs/BUILD-WINDOWS.md` — build `.tipa` bằng GitHub Actions hoặc WSL2 + Theos (không cần Mac).
