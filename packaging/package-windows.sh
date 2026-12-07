#!/usr/bin/env bash
# Packs PPUC-Config-Tool.exe and ppuc-config.exe into a zip with everything they load, after
# ColorizingDMD's: Qt's DLLs and plugins through windeployqt, then every other DLL of the MSYS2
# prefix that the executables or Qt need (the GCC runtime, ICU, zstd, freetype, ...). Checks that
# nothing outside the folder and Windows itself is left to load, and that the app starts.
#
# Usage, in an MSYS2 UCRT64 shell: package-windows.sh <build dir> <output .zip>
#
# The build must be configured with -DPPUC_CONFIG_PACKAGE=ON. Needs the MSYS2 packages qt6-base
# (windeployqt6), qt6-multimedia (its FFmpeg plugin and FFmpeg's DLLs are picked up below),
# qt6-pdf, qt6-declarative (Qt Qml, Blockly's Lua generator), binutils (objdump, which comes with gcc) and zip of the UCRT64 environment.

set -euo pipefail

if [ "$#" -ne 2 ]; then
    echo "Usage: $0 <build dir> <output .zip>" >&2
    exit 2
fi
if [ -z "${MINGW_PREFIX:-}" ]; then
    echo "Run this in an MSYS2 MinGW shell (UCRT64)." >&2
    exit 1
fi

here=$(cd "$(dirname "$0")" && pwd -P)
build_dir=$1
output=$(cd "$(dirname "$2")" && pwd -P)/$(basename "$2")
exe="${build_dir}/app/PPUC-Config-Tool.exe"
cli="${build_dir}/cli/ppuc-config.exe"
prefix_bin="${MINGW_PREFIX}/bin"

if [ ! -f "${exe}" ] || [ ! -f "${cli}" ]; then
    echo "No ${exe} or ${cli}: build the tool first (-DPPUC_CONFIG_PACKAGE=ON)." >&2
    exit 1
fi

unset QT_PLUGIN_PATH QT_QPA_PLATFORM_PLUGIN_PATH QML2_IMPORT_PATH

stage=$(mktemp -d)
trap 'rm -rf "${stage}"' EXIT
package="${stage}/PPUC-Config-Tool"
mkdir -p "${package}"
cp "${exe}" "${cli}" "${package}/"
cp "${here}/../LICENSE" "${package}/LICENSE.txt"
cp "${here}/../THIRD-PARTY-NOTICES.md" "${package}/THIRD-PARTY-NOTICES.md"

windeployqt6 --release --no-translations --no-system-d3d-compiler --no-opengl-sw \
    "${package}/PPUC-Config-Tool.exe"

# The DLL names a file imports, from its import table (objdump reads the file only and cannot
# hang, unlike walking the dependencies by loading them).
imports_of() {
    objdump -p "$1" | awk '/DLL Name:/ {print $3}'
}

# The DLLs of the MSYS2 prefix, by lower-case name: Windows looks names up case-insensitively.
declare -A prefix_dlls
for dll in "${prefix_bin}"/*.dll; do
    name=$(basename "${dll}")
    prefix_dlls["${name,,}"]=${dll}
done

in_package() {
    [ -n "$(find "${package}" -maxdepth 1 -iname "$1" -print -quit)" ]
}

# Every DLL of the prefix that a shipped file imports, and those in turn, is copied beside the
# executables: a queue of the files to read, each read once.
queue=()
while IFS= read -r -d '' file; do
    queue+=("${file}")
done < <(find "${package}" -type f \( -iname '*.exe' -o -iname '*.dll' \) -print0)
while [ "${#queue[@]}" -gt 0 ]; do
    file=${queue[0]}
    queue=("${queue[@]:1}")
    while IFS= read -r name; do
        [ -n "${name}" ] || continue
        in_package "${name}" && continue
        source_dll=${prefix_dlls["${name,,}"]:-}
        [ -n "${source_dll}" ] || continue
        cp "${source_dll}" "${package}/"
        queue+=("${package}/$(basename "${source_dll}")")
    done < <(imports_of "${file}")
done

# Every DLL a shipped file imports must be in the folder or a Windows system DLL.
system_dirs=("$(cygpath -u "${SYSTEMROOT}")/System32" "$(cygpath -u "${SYSTEMROOT}")")
system_path="${system_dirs[0]}:${system_dirs[1]}"
timeout_bin=$(command -v timeout)
is_available() {
    local name=$1 dir
    # API set names (api-ms-*, ext-ms-*) are resolved by the loader, not found as files.
    case "${name,,}" in api-ms-* | ext-ms-*) return 0 ;; esac
    in_package "${name}" && return 0
    for dir in "${system_dirs[@]}"; do
        [ -n "$(find "${dir}" -maxdepth 1 -iname "${name}" -print -quit 2>/dev/null)" ] && return 0
    done
    return 1
}
missing=""
while IFS= read -r -d '' file; do
    while IFS= read -r name; do
        [ -n "${name}" ] || continue
        is_available "${name}" || missing+="${name} (needed by ${file#"${package}"/})"$'\n'
    done < <(imports_of "${file}")
done < <(find "${package}" -type f \( -iname '*.exe' -o -iname '*.dll' \) -print0)
missing=$(printf '%s' "${missing}" | sort -u)
if [ -n "${missing}" ]; then
    echo "The package lacks DLLs:" >&2
    echo "${missing}" >&2
    exit 1
fi

# The app starts and keeps running, without the MSYS2 prefix on PATH. The offscreen platform
# plugin is put into a copy only for this check; the package itself has the Windows one. A
# missing DLL or plugin ends the app at once; 124 is timeout's status for "still running".
check="${stage}/check"
cp -R "${package}" "${check}"
plugins=$(qtpaths6 --query QT_INSTALL_PLUGINS)
cp "$(cygpath -u "${plugins}")/platforms/qoffscreen.dll" "${check}/platforms/"
set +e
(cd "${check}" && PATH="${system_path}" QT_QPA_PLATFORM=offscreen "${timeout_bin}" 10 ./PPUC-Config-Tool.exe)
status=$?
set -e
if [ "${status}" -ne 124 ]; then
    echo "The packaged app did not keep running (exit status ${status})." >&2
    exit 1
fi
# The command line tool reads a game folder, with the DLLs shipped beside it.
(cd "${check}" && PATH="${system_path}" ./ppuc-config.exe info \
    "$(cygpath -w "${here}/../tests/fixtures/minimal-game")" >/dev/null)

rm -f "${output}"
(cd "${stage}" && zip -qr "${output}" PPUC-Config-Tool)
echo "Wrote ${output}"
