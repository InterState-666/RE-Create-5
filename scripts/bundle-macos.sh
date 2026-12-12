#!/usr/bin/env bash
# Makes RE Create.app self-contained: Qt, the libraries it needs and (optionally) cmake go into the app, so it runs on a
# Mac without Homebrew or Qt. Run by the build (RECREATE_BUNDLE, on by default on macOS) after every link.
# Usage: scripts/bundle-macos.sh <RE Create.app> <macdeployqt> <Qt plugins folder> [cmake]
set -euo pipefail
APP="${1:?app}"; MACDEPLOYQT="${2:?macdeployqt}"; PLUGINS="${3:?Qt plugins folder}"; CMAKE="${4:-}"
CONTENTS="$APP/Contents"
[[ "$APP" == *.app && -d "$CONTENTS/MacOS" ]] || { echo "not an app: $APP" >&2; exit 1; }

# start clean: nothing of an older Qt stays behind
rm -rf "${CONTENTS:?}/Frameworks" "${CONTENTS:?}/PlugIns"

# Only the plugins the app uses. macdeployqt would also take the virtual keyboard and PDF ones, with all of Qt Quick.
args=()
for plugin in platforms/libqcocoa platforms/libqoffscreen styles/libqmacstyle iconengines/libqsvgicon \
              imageformats/libq{gif,icns,ico,jpeg,macheif,macjp2,svg,tga,tiff,wbmp,webp}; do
  [[ -f "$PLUGINS/$plugin.dylib" ]] || continue
  mkdir -p "$CONTENTS/PlugIns/$(dirname "$plugin")"
  cp -L "$PLUGINS/$plugin.dylib" "$CONTENTS/PlugIns/$plugin.dylib"
  chmod u+w "$CONTENTS/PlugIns/$plugin.dylib"
  args+=("-executable=$CONTENTS/PlugIns/$plugin.dylib")
done
[[ -f "$CONTENTS/PlugIns/platforms/libqcocoa.dylib" ]] || { echo "no Qt plugins in $PLUGINS" >&2; exit 1; }
for lib in /opt/homebrew/lib /usr/local/lib; do
  [[ -d "$lib" ]] && args+=("-libpath=$lib")
done
"$MACDEPLOYQT" "$APP" -no-plugins -always-overwrite "${args[@]}"
mkdir -p "$CONTENTS/Resources"
printf '[Paths]\nPlugins = PlugIns\n' > "$CONTENTS/Resources/qt.conf"

# cmake, for Preview in Recon: its program and its modules (it finds them next to itself)
if [[ -n "$CMAKE" ]]; then
  CMAKE="$(readlink -f "$CMAKE")"
  root="$(cd "$(dirname "$CMAKE")/.." && pwd)"
  share="$(ls -d "$root"/share/cmake* | head -1)"
  mkdir -p "$CONTENTS/Resources/CMake/bin" "$CONTENTS/Resources/CMake/share"
  rsync -a "$CMAKE" "$CONTENTS/Resources/CMake/bin/cmake"
  rsync -a --delete "$share/" "$CONTENTS/Resources/CMake/share/$(basename "$share")/"
fi

# nothing may still point outside the app (a library's own name does not count)
bad="$(find "$CONTENTS/MacOS" "$CONTENTS/Frameworks" "$CONTENTS/PlugIns" "$CONTENTS/Resources/CMake/bin" -type f 2>/dev/null | while read -r f; do
  file -b "$f" | grep -q Mach-O || continue
  id="$(otool -D "$f" | tail -1)"
  otool -L "$f" | tail -n +2 | awk '{print $1}' | grep -vE '^(/usr/lib/|/System/|@)' | grep -vxF "$id" | sed "s#^#$f needs #" || true
done)"
[[ -z "$bad" ]] || { echo "not self-contained:" >&2; echo "$bad" >&2; exit 1; }

# the changes above undo the signature: sign again (ad hoc), which also seals the resources
codesign --force --deep --sign - "$APP"
codesign --verify --deep --strict "$APP"
