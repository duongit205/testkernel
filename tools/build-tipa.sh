#!/usr/bin/env bash
# tools/build-tipa.sh — build FF Kernel .tipa (TrollStore)
# Chạy trên macOS có Xcode, hoặc Linux/macOS có SDK iPhoneOS trong $IOS_SDK.
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT="$PWD"
NAME="FFKernel"
BUNDLE="com.ff.kernel"
OUT="$ROOT/build"
APP="$OUT/$NAME.app"

if [ -z "${IOS_SDK:-}" ]; then
  if command -v xcrun >/dev/null 2>&1; then
    IOS_SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
  elif [ -n "${THEOS:-}" ] && ls "$THEOS"/sdks/iPhoneOS*.sdk >/dev/null 2>&1; then
    IOS_SDK="$(ls -d "$THEOS"/sdks/iPhoneOS*.sdk | sort -V | tail -1)"
    echo "==> dùng SDK của Theos: $IOS_SDK"
  else
    echo "!! Không tìm thấy SDK iPhoneOS." >&2
    echo "   macOS : cài Xcode / Command Line Tools" >&2
    echo "   Linux : export IOS_SDK=\$THEOS/sdks/iPhoneOS16.5.sdk" >&2
    exit 1
  fi
fi

MIN_IOS="${MIN_IOS:-15.0}"
ARCH="${ARCH:-arm64e}"

CC="$(command -v clang || true)"
[ -n "$CC" ] || { echo "!! thiếu clang" >&2; exit 1; }

# Linux/WSL: dùng llvm-strip trong toolchain Theos (GNU strip không hiểu Mach-O)
STRIP="strip"
if [ -x "${THEOS:-}/toolchain/linux/iphone/bin/llvm-strip" ]; then
  STRIP="$THEOS/toolchain/linux/iphone/bin/llvm-strip"
elif command -v llvm-strip >/dev/null 2>&1; then
  STRIP="$(command -v llvm-strip)"
fi

CFLAGS=(-arch "$ARCH" -miphoneos-version-min="$MIN_IOS" -isysroot "$IOS_SDK"
        -O2 -fPIC -fembed-bitcode-marker -DNDEBUG)
OBJCFLAGS=("${CFLAGS[@]}" -fobjc-arc -I"$ROOT/app" -I"$ROOT/shared" -framework UIKit -framework Foundation -framework QuartzCore)
DFLAGS=("${CFLAGS[@]}" -I"$ROOT/daemon" -I"$ROOT/shared")

rm -rf "$OUT"
mkdir -p "$APP" "$OUT/obj"

echo "==> [1/4] daemon: ffkerneld"
for f in daemon/*.c; do
  "$CC" "${DFLAGS[@]}" -c "$f" -o "$OUT/obj/$(basename "${f%.c}").o"
done
"$CC" "${DFLAGS[@]}" "$OUT"/obj/*.o -o "$APP/ffkerneld"
"$STRIP" -x "$APP/ffkerneld" 2>/dev/null || true
# binary con phải có platform-application để chạy root ngoài sandbox
if command -v ldid >/dev/null 2>&1; then
  ldid -S"$ROOT/app/entitlements.plist" "$APP/ffkerneld"
else
  echo "   (không có ldid — cài: brew install ldid / apt install ldid)"
fi

echo "==> [2/4] app: $NAME"
for f in app/*.m; do
  "$CC" "${OBJCFLAGS[@]}" -c "$f" -o "$OUT/obj/app_$(basename "${f%.m}").o"
done
"$CC" "${OBJCFLAGS[@]}" "$OUT"/obj/app_*.o -o "$APP/$NAME"
"$STRIP" -x "$APP/$NAME" 2>/dev/null || true

echo "==> [3/4] resources"
cp app/Info.plist "$APP/Info.plist"
cp offsets/offsets.conf "$APP/offsets.conf" 2>/dev/null || true
cp offsets/offsets-iphone11-ios16.1.1.conf "$APP/offsets-device.conf" 2>/dev/null || true
cp -R docs "$APP/docs" 2>/dev/null || true
printf 'APPL????' > "$APP/PkgInfo"
mkdir -p "$APP/Base.lproj/" 2>/dev/null || true

echo "==> [4/4] sign + package .tipa"
if command -v ldid >/dev/null 2>&1; then
  ldid -S"$ROOT/app/entitlements.plist" "$APP/$NAME"
else
  echo "   (bỏ qua ký — TrollStore sẽ tự ký khi cài)"
fi
mkdir -p "$APP/../Payload"
rm -rf "$OUT/Payload"; mkdir -p "$OUT/Payload"
cp -R "$APP" "$OUT/Payload/"
( cd "$OUT" && zip -qry "$NAME.tipa" Payload )

echo "==> arch check"
file "$APP/$NAME" | sed 's/^/    /'
file "$APP/ffkerneld" | sed 's/^/    /'

echo
echo "OK -> $OUT/$NAME.tipa"
ls -lh "$OUT/$NAME.tipa"
