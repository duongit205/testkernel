# Profile: iPhone 11 (A13) — iOS 16.1.1 — roothide Dopamine 3.0.13-30

File này là bản `offsets.conf` đã set sẵn cho đúng máy của bạn.
Copy nó vào `/var/mobile/Library/FFKernel/offsets.conf` (hoặc dùng tab Settings trong app).

## Thông số máy

| Mục | Giá trị |
|---|---|
| Model | iPhone 11 (iPhone12,1) |
| Chip | A13 Bionic (T8030), **arm64e** |
| RAM | 4 GB |
| iOS | 16.1.1 (build 20B101) |
| Jailbreak | Dopamine **roothide** 3.0.13-30 (rootless + RootHide) |
| Kiểu cài app | `.tipa` qua TrollStore |

## Vì sao cấu hình này khác bản rootless thường

1. **arm64e + PAC**: hàm/clo hạy trên arm64e nên binary phải build `-arch arm64e`.
   Trỏ dữ liệu kernel (proc/task/pmap) là con trỏ thường, **không** bị ký PAC,
   nên `kread64()` trả về nguyên giá trị — không cần `ptrauth_strip`.
2. **Page size 16 KB** → `page_shift = 14`, dịch VA→PA đi từ `start_level = 1`
   (3 tầng bảng trang). Đây là lý do mặc định cũ để 14 là đúng cho máy bạn.
3. **roothide random hoá bootstrap root**: mỗi lần boot thư mục gốc đổi tên
   (`/var/containers/Bundle/Application/.jbroot-XXXXXXXXXXXX`).
   → **Không** hardcode `/var/jb`. Daemon đã được sửa để:
   - đọc `JBROOT` nếu có,
   - `readlink("/var/jb")` lấy đường dẫn thật,
   - glob các layout `.jbroot-*` trong `Bundle/Application`, `preboot`, `procursus`.
4. **TrollStore**: app cài qua TrollStore chạy với entitlement `platform-application`
   nên đọc được các path trên, và binary con `ffkerneld` spawn được từ bundle.

## Thứ tự cài (đúng thứ tự này)

1. **Dopamine roothide** cài xong, mở app Dopamine → kiểm tra đã "Jailbroken".
2. **TrollStore**: cài `FFKernel.tipa` → app xuất hiện trên SpringBoard.
   (Lần đầu mở: bấm "Trust"/cho phép.)
3. Mở **FFKernel** → tab **Home**. 4 mục phải xanh:
   - `iOS & Thiết bị` → thấy `iOS 16.1.1 • arm64e • iPhone12,1`
   - `Môi trường` → `Dopamine (RootHide)`
   - `Kernel Bridge` → đường dẫn libkrw tìm được (dạng `.jbroot-.../usr/lib/libkrw.dylib`)
   - `Self-Test R/W` → `kread/kwrite + phys map OK`
4. Chỉ khi cả 4 xanh thì switch **Enable HUD** mới bật được.

## Kernel Bridge báo đỏ thì làm gì

| Hiện tượng | Nguyên nhân | Cách xử lý |
|---|---|---|
| `khong load duoc libkrw` | roothide đổi root, hoặc libkrw chưa được cài | Mở Sileo (trong roothide) → cài lại `libkrw` / `ellekit`; reboot userspace rồi mở lại app |
| `khong tim thay kernel base` | krw load được nhưng đọc kernel fail | Restart daemon (tab Settings), nếu vẫn lỗi thì jailbreak lại bằng Dopamine |
| `khong do duoc offset struct proc` | cache cũ sai / build lạ | Xoá `/var/mobile/Library/FFKernel/calib.cache` rồi Restart daemon |
| `Self-Test` fail | pmap/ttep chưa khớp | Xoá `calib.cache`, Restart; xem log `/tmp/ffkerneld.log` |

Log daemon: `/tmp/ffkerneld.log` (mở bằng Filza hoặc `tail` qua SSH).

## Phần CÒN LẠI phải làm tay (không auto được)

`matrix_off`, `ent_pos`, `ent_hp` là **offset bên trong game Unity IL2CPP** (v4: xem `docs/OFFSETS-V4.md`).
Cái này phụ thuộc phiên bản app Free Fire VN đang cài, và **không thể tự dò** bằng kernel R/W.
Cần dump `UnityFramework` của đúng bản đang cài rồi chạy Il2CppDumper (Windows chạy được).
Xem `docs/OFFSETS.md` — quy trình 6 bước, làm 1 lần cho mỗi bản game.

Cho tới khi 4 offset đó đúng, daemon sẽ báo:
`resolve that bai: chua tim thay UnityFramework/matrix/list` và **không vẽ gì cả**
(đúng như cổng điều kiện bạn yêu cầu: chưa đạt thì tính năng không hoạt động).
