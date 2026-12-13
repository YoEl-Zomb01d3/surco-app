#!/usr/bin/env bash
# Builds dist/Surco-x86_64.AppImage from a release build.
# Usage (from the project folder): tools/make_appimage.sh
# Needs tools/bin/appimagetool (https://github.com/AppImage/appimagetool/releases).
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
ninja -C build-release
rm -rf build-release/AppDir
DESTDIR="$PWD/build-release/AppDir" cmake --install build-release --prefix /usr >/dev/null
APP=build-release/AppDir
cp packaging/linux/surco.desktop "$APP/surco.desktop"
cp assets/icon.png "$APP/surco.png"
ln -sf surco.png "$APP/.DirIcon"
cat > "$APP/AppRun" <<'RUN'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
exec "$HERE/usr/bin/surco" "$@"
RUN
chmod +x "$APP/AppRun"
mkdir -p dist
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 tools/bin/appimagetool -n "$APP" dist/Surco-x86_64.AppImage
echo "listo: dist/Surco-x86_64.AppImage"
