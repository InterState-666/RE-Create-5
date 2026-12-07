#!/usr/bin/env bash
# Builds RE Create in Release mode and packages it as a .dmg.
# Usage: scripts/package-macos.sh [qt prefix]   (defaults to $(brew --prefix qt))
set -euo pipefail
cd "$(dirname "$0")/.."

QT_PREFIX="${1:-${QT_PREFIX:-}}"
# Homebrew Qt is built for the current architecture only; set ARCHS="arm64;x86_64" with a universal Qt
ARCHS="${ARCHS:-$(uname -m)}"
if [[ -z "$QT_PREFIX" ]] && command -v brew >/dev/null; then
  QT_PREFIX="$(brew --prefix qt 2>/dev/null || true)"
fi
CMAKE_ARGS=(-S . -B build-release -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=$ARCHS")
if [[ -n "$QT_PREFIX" ]]; then
  CMAKE_ARGS+=("-DCMAKE_PREFIX_PATH=$QT_PREFIX")
fi

cmake "${CMAKE_ARGS[@]}"
cmake --build build-release --config Release -j
(cd build-release && QT_QPA_PLATFORM=offscreen ctest --output-on-failure)

MACDEPLOYQT="$(command -v macdeployqt || true)"
if [[ -z "$MACDEPLOYQT" && -n "$QT_PREFIX" ]]; then
  MACDEPLOYQT="$QT_PREFIX/bin/macdeployqt"
fi
if [[ ! -x "$MACDEPLOYQT" ]]; then
  echo "macdeployqt not found: pass the Qt prefix (e.g. ~/Qt/6.8.0/macos) as the first argument" >&2
  exit 1
fi

"$MACDEPLOYQT" "build-release/RE Create.app" -dmg
VERSION="$(grep -m1 -E '^project\(RECreate VERSION' CMakeLists.txt | sed -E 's/.*VERSION ([0-9.]+).*/\1/')"
mv "build-release/RE Create.dmg" "build-release/RE-Create-${VERSION}.dmg"
echo "Created build-release/RE-Create-${VERSION}.dmg"
