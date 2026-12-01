# Build trên Windows (không có Mac) — v3

Bản v3 **chỉ cần build 1 thứ**: file `.tipa`. Không còn `overlay` / `.deb` / Theos,
nên không cần WSL2, không cần macOS trên máy bạn.

---

## Đường A (khuyến nghị): GitHub Actions

1. Đưa repo lên GitHub (hướng dẫn từng bước trong `HUONG-DAN-GITHUB-BUILD-TIPA.txt`).
2. Tab **Actions** → `build-tipa` → **Run workflow**.
3. Đợi ~5–8 phút → mở lượt chạy → mục **Artifacts** → tải `FFKernel-tipa`.
4. Giải nén được `FFKernel.tipa` → chuyển sang iPhone → mở bằng **TrollStore** → Install.

Runner: `macos-latest` (đã đổi từ `macos-14` vì repo bị chặn label đó).
Script tự cài `ldid`, tự build cả `arm64e` + `arm64`.

---

## Đường B: build tay trên macOS (nếu có máy Mac)

```bash
xcode-select --install        # nếu chưa có Command Line Tools
brew install ldid
bash tools/build-tipa.sh      # -> build/FFKernel.tipa
```

Muốn đổi arch / min iOS:

```bash
ARCHS="arm64e" MIN_IOS=15.0 bash tools/build-tipa.sh
```

---

## Lỗi hay gặp

| Lỗi | Nguyên nhân | Xử lý |
|---|---|---|
| `The configuration 'macos-14-arm64-us-default' is not supported` | GitHub không cấp runner theo label đó cho repo | dùng `macos-latest` (workflow v3 đã đổi) |
| `! Không tìm thấy SDK iPhoneOS` | thiếu Xcode / CLT | `xcode-select --install`, hoặc build bằng CI |
| `!! thiếu lipo` | không phải macOS | build bằng CI |
| `Upload artifact` đỏ | `build/FFKernel.tipa` không sinh ra | xem log bước **Build .tipa** phía trên để biết target nào fail |
| Job đỏ ngay 2 giây, không có log bước nào | label runner sai | kiểm tra `runs-on` |
| Cài TrollStore báo lỗi chữ ký | thiếu `ldid` lúc build | CI tự cài; nếu vẫn lỗi, TrollStore vẫn ký lại được khi Install |
