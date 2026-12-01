# Build FF Kernel chỉ với Windows 11 (không cần Mac)

Máy bạn: Windows 11 + iPhone 11 (16.1.1). Build ra `.tipa` cần toolchain iOS — có **2 đường**,
cả hai đều không cần máy Mac.

---

## Đường A (khuyến nghị): GitHub Actions — bấm 1 nút là có .tipa

Repo đã có sẵn `.github/workflows/build.yml` chạy trên runner macOS của GitHub.

1. Tạo repo mới trên GitHub (private cũng được).
2. Upload **toàn bộ thư mục source** này lên (kéo-thả trên web GitHub cũng được, hoặc:
   ```powershell
   git init
   git add .
   git commit -m "ffkernel"
   git branch -M main
   git remote add origin https://github.com/<user>/<repo>.git
   git push -u origin main
   ```
3. Vào tab **Actions** → chọn `build-tipa` → **Run workflow**.
4. Đợi ~3-5 phút → vào run vừa xong → mục **Artifacts** → tải `FFKernel-tipa`.
5. Giải nén ra `FFKernel.tipa` → AirDrop / chuyển sang iPhone → mở bằng **TrollStore**.

> Mẹo: đừng commit `build/` — workflow tự build từ source.
> Repo private vẫn dùng được macOS runner (tính phút x10, repo nhỏ thì không đáng kể).

---

## Đường B: WSL2 (Ubuntu) + Theos — build được cả `.tipa` và tweak overlay

Cần cho phần **overlay vẽ ESP** (tweak SpringBoard), vì cái này phải build bằng Theos.

### B1. Cài môi trường (PowerShell → WSL)

```powershell
wsl --install -d Ubuntu
```
Mở Ubuntu, rồi:

```bash
sudo apt update
sudo apt install -y git make clang ldid zip unzip xz-utils libplist-utils fakeroot \
                    libssl-dev libxml2-dev libzstd-dev pkg-config

# Theos
export THEOS=$HOME/theos
git clone --recursive https://github.com/theos/theos.git $THEOS

# iOS SDK (Theos lấy sẵn bản mới nhất)
git clone --depth 1 https://github.com/theos/sdks.git /tmp/sdks
mkdir -p $THEOS/sdks && cp /tmp/sdks/iPhoneOS*.sdk -r $THEOS/sdks/
echo 'export THEOS=$HOME/theos' >> ~/.bashrc
echo 'export PATH=$THEOS/bin:$PATH' >> ~/.bashrc
source ~/.bashrc
```

### B2. Build app `.tipa`

```bash
cd /mnt/c/path/to/ffk-tipa            # sửa cho đúng chỗ bạn để source
export IOS_SDK=$THEOS/sdks/iPhoneOS16.5.sdk
bash tools/build-tipa.sh              # -> build/FFKernel.tipa
```

### B3. Build overlay (tweak SpringBoard) — **bắt buộc cho roothide**

Bản roothide random hoá bootstrap root nên tweak phải build bằng **roothide theos**:

```bash
git clone --recursive https://github.com/roothide/theos.git ~/theos-rh
export THEOS=~/theos-rh
cd overlay
make package FINALPACKAGE=1 THEOS_PACKAGE_SCHEME=rootless
# -> packages/*.deb
```

Cài: chuyển `.deb` sang máy → mở bằng **Sileo** trong roothide → Install → respring.

Nếu bạn build bằng theos thường (rootless), phải chuyển gói qua app **RootHide Patcher**
trước khi cài, nếu không tweak sẽ không được inject (path `/var/jb` không tồn tại trên roothide).

---

## Kiểm tra sau khi build

```bash
# xem kiến trúc — phải là arm64e
file build/FFKernel.app/FFKernel
file build/FFKernel.app/ffkerneld
```

Cả hai phải ghi `Mach-O 64-bit executable arm64e`. Nếu ra `arm64` thì thêm `ARCH=arm64e` khi chạy.

## Lỗi hay gặp

| Lỗi | Xử lý |
|---|---|
| `Không tìm thấy SDK iPhoneOS` | `export IOS_SDK=$THEOS/sdks/iPhoneOS16.5.sdk` (xem tên thật trong `$THEOS/sdks`) |
| `ldid: command not found` | `sudo apt install ldid` |
| `clang: error: unknown target triple 'arm64e-apple-ios'` | dùng clang của Theos: `export PATH=$THEOS/toolchain/linux/iphone/bin:$PATH` |
| Tweak không hook được | gói chưa chuyển cho roothide → build lại bằng roothide theos hoặc RootHide Patcher |
| App cài xong mở là crash | thiếu entitlement → phải ký bằng `ldid -Sapp/entitlements.plist` (script đã làm), và cài qua **TrollStore**, không cài bằng AltStore |
