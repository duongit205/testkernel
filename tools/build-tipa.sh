#!/usr/bin/env bash
# tools/build-tipa.sh — build FF Kernel thành MỘT .tipa duy nhất (v3)
#
# Sản phẩm trong bundle:
#   FFKernel        app UI (spawn game + spawn daemon)
#   ffkerneld       helper đọc kernel (không cài qua Sileo)
#   libesp.dylib    dylib inject vào process game để vẽ ESP
#
# Chạy được trên macOS (Xcode / Command Line Tools). Không cần Theos.
set -euo pipefail

cd "$(dirname "$0")/.."
ROOT="$PWD"
NAME="FFKernel"
OUT="$ROOT/build"
APP="$OUT/Payload/$NAME.app"
MIN_IOS="${MIN_IOS:-15.0}"
ARCHS="${ARCHS:-arm64e arm64}"

# ---------- SDK ----------
if [ -z "${IOS_SDK:-}" ]; then
  if command -v xcrun >/dev/null 2>&1; then
    IOS_SDK="$(xcrun --sdk iphoneos --show-sdk-path)"
  elif [ -n "${THEOS:-}" ] && ls "$THEOS"/sdks/iPhoneOS*.sdk >/dev/null 2>&1; then
    IOS_SDK="$(ls -d "$THEOS"/sdks/iPhoneOS*.sdk | sort -V | tail -1)"
  else
    echo "!! Không tìm thấy SDK iPhoneOS." >&2
    echo "   macOS: cài Xcode hoặc Command Line Tools (xcode-select --install)" >&2
    exit 1
  fi
fi
echo "==> SDK: $IOS_SDK"

CC="${CC:-$(xcrun --sdk iphoneos --find clang 2>/dev/null || command -v clang || echo "")}"
[ -n "$CC" ] || { echo "!! thiếu clang" >&2; exit 1; }
LIPO="${LIPO:-$(xcrun --find lipo 2>/dev/null || command -v lipo || echo "")}"
[ -n "$LIPO" ] || { echo "!! thiếu lipo (macOS có sẵn)" >&2; exit 1; }

rm -rf "$OUT"
mkdir -p "$APP" "$OUT/obj"

# ---------- version check (v4.2) ----------
VER_H="$(sed -n 's/^#define FF_VERSION_STR *"\(.*\)"/\1/p' app/FFVersion.h)"
BLD_H="$(sed -n 's/^#define FF_BUILD_STR *"\(.*\)"/\1/p' app/FFVersion.h)"
PLIST_VER="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' app/Info.plist 2>/dev/null || true)"
PLIST_BLD="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' app/Info.plist 2>/dev/null || true)"
echo "==> version: FFVersion.h ${VER_H} (${BLD_H}) | Info.plist ${PLIST_VER} (${PLIST_BLD})"
if [ -n "$PLIST_VER" ] && { [ "$VER_H" != "$PLIST_VER" ] || [ "$BLD_H" != "$PLIST_BLD" ]; }; then
  echo "!! FFVersion.h va Info.plist KHONG KHOP — sua lai truoc khi build" >&2
  exit 1
fi
[ -n "$VER_H" ] || { echo "!! khong doc duoc FF_VERSION_STR trong app/FFVersion.h" >&2; exit 1; }

# ---------- helper: build 1 sản phẩm, lipo mọi arch ----------
# $1 = tên ra (không arch), $2 = cờ compile, $3 = cờ link, $4.. = source
build_bin() {
  local target="$1"; shift
  local cflags="$1"; shift
  local ldflags="$1"; shift
  local slices=()
  local arch

  for arch in $ARCHS; do
    local objs=()
    local src
    for src in "$@"; do
      local base
      base="$(basename "$src")"
      base="${base%.c}"; base="${base%.m}"; base="${base%.mm}"
      local obj="$OUT/obj/${target}.${base}.${arch}.o"
      # shellcheck disable=SC2086
      "$CC" -target "${arch}-apple-ios${MIN_IOS}" -isysroot "$IOS_SDK" $cflags -c "$src" -o "$obj"
      objs+=("$obj")
    done
    local bin="$OUT/obj/${target}.${arch}"
    # shellcheck disable=SC2086
    "$CC" -target "${arch}-apple-ios${MIN_IOS}" -isysroot "$IOS_SDK" $ldflags "${objs[@]}" -o "$bin"
    slices+=("$bin")
  done

  if [ "${#slices[@]}" -eq 1 ]; then
    cp "${slices[0]}" "$OUT/obj/$target"
  else
    "$LIPO" -create "${slices[@]}" -output "$OUT/obj/$target"
  fi
  echo "    -> $target ($("$LIPO" -archs "$OUT/obj/$target"))"
}

CFLAGS_COMMON="-O2 -fPIC -DNDEBUG -Wall -Wno-unused-parameter"

# ---------- 1. ffkerneld ----------
echo "==> [1/5] ffkerneld (đọc kernel)"
build_bin ffkerneld \
  "$CFLAGS_COMMON -I$ROOT/daemon -I$ROOT/shared" \
  "" \
  daemon/*.c

# ---------- 2. app ----------
echo "==> [2/5] $NAME (app)"
build_bin "$NAME" \
  "$CFLAGS_COMMON -fobjc-arc -I$ROOT/app -I$ROOT/shared" \
  "-framework UIKit -framework Foundation -framework QuartzCore -framework CoreGraphics" \
  app/*.m

# ---------- 3. dylib inject ----------
echo "==> [3/5] libesp.dylib (vẽ trong process game)"
build_bin libesp \
  "$CFLAGS_COMMON -fobjc-arc -I$ROOT/shared" \
  "-dynamiclib -install_name @rpath/libesp.dylib -framework UIKit -framework Foundation -framework QuartzCore -framework CoreGraphics" \
  inject/libesp.m

# ---------- 4. đóng gói bundle ----------
echo "==> [4/5] bundle"
cp "$OUT/obj/$NAME"      "$APP/$NAME"
cp "$OUT/obj/ffkerneld"  "$APP/ffkerneld"
cp "$OUT/obj/libesp"     "$APP/libesp.dylib"
chmod 0755 "$APP/$NAME" "$APP/ffkerneld"
chmod 0755 "$APP/libesp.dylib"

cp app/Info.plist "$APP/Info.plist"
cp offsets/offsets.conf "$APP/offsets.conf"
cp offsets/offsets-iphone11-ios16.1.1.conf "$APP/offsets-device.conf" 2>/dev/null || true
cp -R docs "$APP/docs" 2>/dev/null || true
printf 'APPL????' > "$APP/PkgInfo"
mkdir -p "$APP/Base.lproj"

# ---------- 5. ký + zip ----------
echo "==> [5/5] ký & đóng gói"
if command -v ldid >/dev/null 2>&1; then
  ldid -S"$ROOT/app/entitlements.plist" "$APP/$NAME"
  ldid -S"$ROOT/app/entitlements.plist" "$APP/ffkerneld"
  if [ -f "$ROOT/inject/entitlements.plist" ]; then
    ldid -S"$ROOT/inject/entitlements.plist" "$APP/libesp.dylib"
  else
    ldid -S "$APP/libesp.dylib"
  fi
  echo "    đã ký bằng ldid"
else
  echo "    !! thiếu ldid — TrollStore sẽ tự ký khi cài (brew install ldid)"
fi

rm -f "$OUT/$NAME.tipa"
( cd "$OUT" && zip -qry "$NAME.tipa" Payload )

echo ""
echo "==> BUILD VERSION: $VER_H ($BLD_H)  — TrollStore phai hien dung so nay"
echo ""
echo "==> kiểm tra"
file "$APP/$NAME"        | sed 's/^/    /'
file "$APP/ffkerneld"    | sed 's/^/    /'
file "$APP/libesp.dylib" | sed 's/^/    /'
echo ""
echo "OK -> $OUT/$NAME.tipa"
ls -lh "$OUT/$NAME.tipa"
