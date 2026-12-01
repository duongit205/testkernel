# STATUS — FF Kernel (kernel-only ESP cho Free Fire)

Cập nhật: 2026-12-01 23:xx (giờ Bắc Kinh)
Thiết bị đích: **iPhone 11 (A13, arm64e) — iOS 16.1.1 (20B101) — Dopamine roothide 3.0.13-30 — cài qua TrollStore**

---

## 1. Phiên bản

| Mục | Trạng thái |
|---|---|
| v1 | dựng project: app + daemon (libkrw) + overlay SpringBoard, cấu hình bằng offsets.conf |
| **v2 (hiện tại)** | vá theo máy thật: roothide path, offset `p_list`, self-calibration, sửa walk bảng trang, thêm lớp physical |

## 2. Đã sửa trong v2

1. **`proc_list_next` sai (0x8 → 0x0)**
   `struct proc` mở đầu bằng `LIST_ENTRY(proc) p_list` → `le_next` ở `0x0`, `0x8` là `le_prev`.
   Bản cũ nhảy theo `le_prev` nên danh sách tiến trình đi ngược/loạn.

2. **roothide không có đường dẫn cố định**
   `ffkrw.c` giờ dò theo thứ tự: `JBROOT` → `readlink("/var/jb")` → glob
   `.jbroot-*` trong `Bundle/Application`, `preboot`, `procursus`. retry `krw_init` 4 lần
   (plugin có thể chưa sẵn sàng ngay sau respring).

3. **Không cần symbol `allproc` nữa — tự dò (`daemon/kcalib.c`)**
   - kernel base: quét slide, đọc `mach_header_64` (`0xfeedfacf` + `0x0100000c`).
   - kernproc: quét 96 MB từ kbase tìm chuỗi `kernel_task` trong `__DATA`.
   - `p_list/p_pid/p_comm`: đối chiếu chuỗi tiến trình với `sysctl KERN_PROC_ALL` của iOS.
   - `proc->task / task->map / vm_map->pmap / pmap->ttep / page_shift / start_level`:
     kiểm bằng bất biến `pa & 0x3FFF == va & 0x3FFF` trên 5 địa chỉ thật của daemon.
   - Kết quả cache ở `/var/mobile/Library/FFKernel/calib.cache` (xoá để dò lại).
   - **Toàn bộ chỉ đọc kernel** → sai offset cũng không panic, chỉ fail self-test.

4. **Sửa lỗi walk bảng trang (nghiêm trọng)**
   Với page 16 KB, descriptor **bảng** (L1/L2) cũng có bit `0b11`; code cũ coi `0b11` là
   trang lá → trả về PA *của bảng* thay vì PA *của trang* → ghi là hỏng dữ liệu kernel.
   Giờ: `lvl==3` = page, `0b01` = block, `0b11` ở L1/L2 = table → đi tiếp.

5. **Thêm lớp physical (`ffkrw_read_pa/write_pa`) + `physmap_base`**
   Sau khi dịch, địa chỉ là **vật lý**; `kread` của libkrw nhận **kernel VA**.
   Nên phải cộng `physmap_base` (symbol `gPhysBase`). Daemon tự thử lấy qua `kallsyms`,
   không có thì đọc `physmap_base` từ conf.

6. **Build trên Windows** (`docs/BUILD-WINDOWS.md`): GitHub Actions (khuyến nghị) hoặc WSL2 + Theos.

## 3. Đã kiểm / chưa kiểm (nói thẳng)

| Việc | Trạng thái |
|---|---|
| Toàn bộ C của daemon | **đã biên dịch syntax-check sạch** (`gcc -fsyntax-only -Wall -Wextra`, 0 warning) |
| Logic dò offset | viết theo bất biến + đối chiếu sysctl; **chưa chạy trên máy thật** |
| Build ra `.tipa` | **chưa build được ở đây** (sandbox Linux, không có iOS SDK) — build bằng CI/WSL |
| Đọc/ghi kernel thật | **chưa verify** — cần máy bạn: self-test trong app sẽ nói đúng/sai |
| Offset Unity (matrix/list/hp/name) | **chưa có** — phải dump il2cpp của đúng bản Free Fire VN |

## 4. Việc còn lại (theo thứ tự)

1. Build `.tipa` (CI) → cài TrollStore → xem 4 mục ở tab Home.
2. Lấy `physmap_base` cho 20B101 nếu self-test báo `ghi qua phys khong phan hoi`.
3. Dump `UnityFramework` (decrypt + Il2CppDumper trên Windows) → điền `matrix_off`, `list_off`.
4. Chạy lại self-test → bật Enable HUD.

## 5. Nguyên nhân đã loại trừ (đừng thử lại)

- Không dùng đường dẫn cứng `/var/jb/...`: roothide đổi mỗi lần boot.
- Không dựa vào `allproc` symbol: libkrw của Dopamine không export kallsyms.
- Không coi `0b11` ở L1/L2 là trang lá (bug v1).
- App phải cài bằng TrollStore (cần `platform-application`); sideload thường sẽ không đọc được path JB.
