#!/bin/sh
# SPDX-License-Identifier: MIT
# Runs natively on Linux, or inside the explicitly selected local Lima builder.
set -eu
cd "$(dirname "$0")/.."
ARCH=${1:?Choose aarch64 or x86_64}
case "$ARCH" in aarch64|x86_64) ;; *) exit 2 ;; esac
[ "$(uname -s)" = Linux ] || { echo 'Run this wrapper on the Linux builder.' >&2; exit 2; }
: "${WORK:?Set an isolated work directory}"
: "${OFP_BUILD_DIR:?Set the ready-files directory}"
: "${OFP_PACKAGE_DIR:?Set the package directory}"
PYTHON=${PYTHON:-python3}
set --
RUNNER=
case "$(uname -m):$ARCH" in
  aarch64:aarch64|x86_64:x86_64) ;;
  aarch64:x86_64)
    set -- -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/linux-x86_64.cmake" -DCURL_INCLUDE_DIR=/usr/include/x86_64-linux-gnu
    RUNNER=qemu-x86_64
    command -v "$RUNNER" >/dev/null || { echo 'Install qemu-user on this builder for the x86 smoke check.' >&2; exit 2; } ;;
  *) echo 'Use a native builder for this architecture.' >&2; exit 2 ;;
esac
cmake -S . -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release -DOFP_BUILD_SDL2=ON -DOFP_BUILD_SERVER=OFF -DOFP_BUILD_TESTS=OFF -DOFP_DATA_DIR=data "$@"
cmake --build "$WORK/build" --target openfirepower --parallel "${JOBS:-3}"
OUT="$OFP_BUILD_DIR/OpenFirePower"
mkdir -p "$OUT/data" "$OFP_PACKAGE_DIR" "$WORK/qa"
cp "$WORK/build/openfirepower" "$OUT/"
for d in styles themes sounds maps music; do cp -R "data/$d" "$OUT/data/"; done
cp data/gamecontrollerdb.txt data/avatars.png "$OUT/data/"
cp LICENSE CREDITS.md THIRD-PARTY-NOTICES.md packaging/linux/README.txt "$OUT/"
cat > "$OUT/Play" <<'TXT'
#!/bin/sh
cd "$(dirname "$0")"
exec ./openfirepower "$@"
TXT
chmod +x "$OUT/Play"
( cd "$OUT" && $RUNNER ./openfirepower --version )
( cd "$OUT" && export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy SDL_RENDER_DRIVER=software OFP_TEST_PREF_PATH="$WORK/qa/"; $RUNNER ./openfirepower --smoke )
VER=$(sed -n 's/^#define OFP_VERSION "\(.*\)"/\1/p' src/common/net.h)
NAME=$("$PYTHON" scripts/release_assets.py name client linux "$ARCH" "$VER" tar.gz)
tar -czf "$OFP_PACKAGE_DIR/$NAME" -C "$OFP_BUILD_DIR" OpenFirePower
"$PYTHON" scripts/release_assets.py checksum "$OFP_PACKAGE_DIR/$NAME"
