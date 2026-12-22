#!/bin/bash
set -euo pipefail

app=${1:?Expected an installed app bundle}
contents="$app/Contents"
executable="$contents/MacOS/$(basename "$app" .app)"
# The Homebrew Qt frameworks live in separate formulae. Let macdeployqt
# resolve plugin @rpath references via the common prefix during deployment.
libs="$(brew --prefix)/lib"
install_name_tool -add_rpath "$libs" "$executable"
deploy_args=(-qmldir=desktop/qml -libpath="$libs" -no-strip -no-codesign)
if [[ -x "$contents/MacOS/kadrio-ffmpeg" ]]; then
    deploy_args+=("-executable=$contents/MacOS/kadrio-ffmpeg")
fi
macdeployqt "$app" "${deploy_args[@]}"
if otool -l "$executable" | grep -F "path $libs (offset" >/dev/null; then
    install_name_tool -delete_rpath "$libs" "$executable"
fi
test -s "$contents/PlugIns/platforms/libqcocoa.dylib"
test -s "$contents/Resources/qml/QtMultimedia/qmldir"
# macdeployqt can report unresolved libraries while returning success.
find "$contents" -type f \( -name '*.dylib' -o -perm -111 \) -print0 |
    xargs -0 otool -L | awk '/^[[:space:]]/ {print $1}' | sort -u |
    while read -r lib; do
        case "$lib" in
            /opt/homebrew/*|/usr/local/*|/Users/*) echo "External dependency $lib"; exit 1 ;;
            @rpath/Qt*.framework/*) test -f "$contents/Frameworks/${lib#@rpath/}" ;;
        esac
    done
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app"
