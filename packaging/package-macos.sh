#!/usr/bin/env bash
# Packs "PPUC Config Tool.app" into a zip, after ColorizingDMD's: Qt frameworks and plugins
# deployed with macdeployqt, the command line tool ppuc-config beside the app's executable,
# ad-hoc signed (no Developer ID, not notarised), checked for libraries loaded from outside the
# bundle, and started once.
#
# Usage: package-macos.sh <build dir> <output .zip>
#
# The build must be configured with -DPPUC_CONFIG_PACKAGE=ON. macdeployqt must belong to the Qt
# the build used: it is taken from MACDEPLOYQT, or from PATH.

set -euo pipefail

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 <build dir> <output .zip>" >&2
    exit 2
fi

here=$(cd "$(dirname "$0")" && pwd -P)
build_dir=$1
output=$(cd "$(dirname "$2")" && pwd -P)/$(basename "$2")
name="PPUC Config Tool"
app="${build_dir}/app/${name}.app"
cli="${build_dir}/cli/ppuc-config"
macdeployqt=${MACDEPLOYQT:-macdeployqt}

if [ ! -d "${app}" ] || [ ! -x "${cli}" ]; then
    echo "No ${app} or ${cli}: build the tool first (-DPPUC_CONFIG_PACKAGE=ON)." >&2
    exit 1
fi

# Qt's own installation must not stand in for anything missing from the package when it is
# started below (install-qt-action, for one, sets QT_PLUGIN_PATH).
unset QT_PLUGIN_PATH QT_QPA_PLATFORM_PLUGIN_PATH QML2_IMPORT_PATH

stage=$(mktemp -d)
trap 'rm -rf "${stage}"' EXIT
cp -R "${app}" "${stage}/"
bundle="${stage}/${name}.app"
mkdir -p "${bundle}/Contents/Resources"
cp "${here}/../LICENSE" "${bundle}/Contents/Resources/LICENSE"
cp "${here}/../THIRD-PARTY-NOTICES.md" "${bundle}/Contents/Resources/THIRD-PARTY-NOTICES.md"
# The command line tool links Qt Core and Qt Qml (Blockly's Lua generator): macdeployqt points
# it at the bundle's frameworks too.
cp "${cli}" "${bundle}/Contents/MacOS/ppuc-config"

# -appstore-compliant leaves out the plugins that use Qt WebEngine: Qt WebView's WebEngine backend
# would bring Chromium; the package has its macOS one (WebKit).
"${macdeployqt}" "${bundle}" -verbose=1 -appstore-compliant \
    -executable="${bundle}/Contents/MacOS/ppuc-config"
# The blocks editor's web view (Qt WebView, on macOS's WebKit) needs its plugin.
if otool -L "${bundle}/Contents/MacOS/${name}" | grep -q QtWebView; then
    if ! ls "${bundle}/Contents/PlugIns/webview/"libqtwebview_darwin*.dylib >/dev/null 2>&1; then
        echo "The bundle links Qt WebView but has not its plugin (PlugIns/webview)." >&2
        exit 1
    fi
fi
# Without a signature an arm64 binary does not start at all; ad-hoc is enough for that.
codesign --force --deep --sign - "${bundle}"
codesign --verify --deep --strict "${bundle}"

# Everything the app loads has to be inside the bundle or part of macOS.
leaks=$(find "${bundle}/Contents" -type f \( -perm -u+x -o -name '*.dylib' \) -print0 |
    xargs -0 otool -L 2>/dev/null |
    awk '/^\t/ && $1 !~ /^(@rpath|@executable_path|@loader_path|\/System\/|\/usr\/lib\/)/ {print $1}' |
    sort -u)
if [ -n "${leaks}" ]; then
    echo "The bundle loads libraries from outside itself:" >&2
    echo "${leaks}" >&2
    exit 1
fi

# The app starts, says which it is, and keeps running. A missing framework or plugin ends it at
# once. It runs without a display on the offscreen platform plugin, which is put into a copy of
# the bundle only for this check (the package has the Cocoa one).
qtpaths="$(dirname "$(command -v "${macdeployqt}")")/qtpaths"
check="${stage}/check/${name}.app"
mkdir -p "$(dirname "${check}")"
cp -R "${bundle}" "${check}"
cp "$("${qtpaths}" --query QT_INSTALL_PLUGINS)/platforms/libqoffscreen.dylib" \
    "${check}/Contents/PlugIns/platforms/"
codesign --force --deep --sign - "${check}"
QT_QPA_PLATFORM=offscreen "${check}/Contents/MacOS/${name}" --version
set +e
QT_QPA_PLATFORM=offscreen "${check}/Contents/MacOS/${name}" &
pid=$!
sleep 5
kill -0 "${pid}" 2>/dev/null
running=$?
kill "${pid}" 2>/dev/null
wait "${pid}" 2>/dev/null
set -e
if [ "${running}" -ne 0 ]; then
    echo "The packaged app did not keep running." >&2
    exit 1
fi
# The command line tool reads a game folder.
"${check}/Contents/MacOS/ppuc-config" info "${here}/../tests/fixtures/minimal-game" >/dev/null

rm -f "${output}"
# Without the extended attributes (a build machine's com.apple.provenance and the like would
# become __MACOSX entries); the signatures are inside the binaries.
ditto -c -k --norsrc --keepParent "${bundle}" "${output}"
echo "Wrote ${output}"
