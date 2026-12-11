#!/usr/bin/env bash
# Makes the macOS package: TaxBrokerReport.app (the server as the app, the command line program
# next to it) in a .dmg with a link to /Applications, the README, the licence and the notices.
# It runs on the macOS runner (bash 3.2 and the system tools sips, iconutil, codesign, hdiutil)
# after the Release build; the CPU of the package is the CPU of this computer, which built it.
#
# The app is signed ad hoc (no developer identity): an arm64 program does not start without a
# signature. It is not notarized, so the README tells how to open it the first time.
#
# Usage: make_package.sh PROGRAM_DIR OUTPUT_DIR
#   PROGRAM_DIR  the folder with taxbroker and taxbroker_server (build/<dir>/src)
#   OUTPUT_DIR   the folder for TaxBrokerReport-<version>-macos-<arm64|x86_64>.dmg (made if missing)
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd -- "$script_dir/../.." && pwd)"

case "${1:-}" in
    -h | --help)
        sed -n '2,/^set -euo/p' "${BASH_SOURCE[0]}" | sed '$d' | sed 's/^# \{0,1\}//'
        exit 0
        ;;
esac

if [[ $# -ne 2 ]]; then
    echo "Usage: make_package.sh PROGRAM_DIR OUTPUT_DIR" >&2
    exit 1
fi

program_dir="$(cd -- "$1" && pwd)"
mkdir -p "$2"
output="$(cd -- "$2" && pwd)"

work="$(mktemp -d)"
trap 'rm -rf "${work:?}"' EXIT

for program in taxbroker taxbroker_server; do
    if [[ ! -f "$program_dir/$program" ]]; then
        echo "Missing: $program_dir/$program" >&2
        exit 1
    fi
done

case "$(uname -m)" in
    arm64)
        cpu="arm64"
        arch_text="Apple Silicon (M1 or newer)"
        arch_text_sl="Mac z Applovim procesorjem (Apple Silicon, M1 ali novejši)"
        ;;
    x86_64)
        cpu="x86_64"
        arch_text="Intel"
        arch_text_sl="Mac z Intelovim procesorjem"
        ;;
    *)
        echo "Unsupported CPU: $(uname -m) (arm64 and x86_64 are supported)." >&2
        exit 1
        ;;
esac

# The version is the one the program prints, so the package name cannot differ from the program.
version_line="$("$program_dir/taxbroker" --version)"
version="${version_line#TaxBrokerReport }"

if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "The version is not x.y.z: $version_line" >&2
    exit 1
fi

if [[ "$("$program_dir/taxbroker_server" --version)" != "$version_line" ]]; then
    echo "taxbroker and taxbroker_server have different versions." >&2
    exit 1
fi

dmg_name="TaxBrokerReport-$version-macos-$cpu.dmg"

# ---- 1. The icon: the project image as a square, then the ten sizes of an iconset.
square="$work/square.png"
sips -s format png "$repo_root/docs/assets/icon.png" --out "$square" >/dev/null
width="$(sips -g pixelWidth "$square" | awk '/pixelWidth/ {print $2}')"
height="$(sips -g pixelHeight "$square" | awk '/pixelHeight/ {print $2}')"
side="$width"

if [[ "$height" -lt "$width" ]]; then
    side="$height"
fi

sips --cropToHeightWidth "$side" "$side" "$square" >/dev/null

iconset="$work/taxbroker.iconset"
mkdir -p "$iconset"

for size in 16 32 128 256 512; do
    double=$((size * 2))
    sips -z "$size" "$size" "$square" --out "$iconset/icon_${size}x${size}.png" >/dev/null
    sips -z "$double" "$double" "$square" --out "$iconset/icon_${size}x${size}@2x.png" >/dev/null
done

# ---- 2. The app bundle.
app="$work/dmg/TaxBrokerReport.app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp "$program_dir/taxbroker_server" "$program_dir/taxbroker" "$app/Contents/MacOS/"
chmod 0755 "$app/Contents/MacOS/taxbroker_server" "$app/Contents/MacOS/taxbroker"
iconutil -c icns "$iconset" -o "$app/Contents/Resources/taxbroker.icns"
sed "s/@VERSION@/$version/g" "$script_dir/Info.plist.in" >"$app/Contents/Info.plist"
plutil -lint "$app/Contents/Info.plist" >/dev/null

# The hardened runtime option is on from the start, so the later signing with a Developer ID
# changes only the identity. The two programs are signed first, then the bundle.
codesign --force --options runtime --sign - "$app/Contents/MacOS/taxbroker"
codesign --force --options runtime --sign - "$app/Contents/MacOS/taxbroker_server"
codesign --force --options runtime --sign - "$app"

# ---- 3. The disk image: the app, a link to /Applications and the texts.
ln -s /Applications "$work/dmg/Applications"
cp "$repo_root/LICENSE" "$work/dmg/LICENSE.txt"
cp "$repo_root/THIRD_PARTY_NOTICES.txt" "$work/dmg/THIRD_PARTY_NOTICES.txt"
sed -e "s/@VERSION@/$version/g" -e "s/@ARCH_TEXT@/$arch_text/g" \
    -e "s/@ARCH_TEXT_SL@/$arch_text_sl/g" "$script_dir/README.txt" >"$work/dmg/README.txt"

rm -f "$output/$dmg_name"

# hdiutil sometimes fails with "Resource busy" on a busy computer (seen on CI runners): up to three
# tries.
for attempt in 1 2 3; do
    if hdiutil create -quiet -volname "TaxBrokerReport $version" -srcfolder "$work/dmg" \
        -fs HFS+ -format UDZO -imagekey zlib-level=9 "$output/$dmg_name"; then
        break
    fi

    rm -f "$output/$dmg_name"

    if [[ "$attempt" -eq 3 ]]; then
        echo "hdiutil create failed three times." >&2
        exit 1
    fi

    echo "hdiutil create failed (try $attempt); trying again in 10 s." >&2
    sleep 10
done

echo "Made $output/$dmg_name"
