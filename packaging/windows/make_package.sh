#!/usr/bin/env bash
# Makes the Windows package: one zip with a folder that holds the two programs, the licence, the
# third-party notices and a README. It runs in Git Bash on the Windows runner (and on a
# developer's Windows computer with Git Bash and 7-Zip) after the Release build; the programs are
# static (/MT), so no other file is needed.
#
# Usage: make_package.sh PROGRAM_DIR OUTPUT_DIR
#   PROGRAM_DIR  the folder with taxbroker.exe and taxbroker_server.exe (build/<dir>/src/Release)
#   OUTPUT_DIR   the folder for TaxBrokerReport-<version>-windows-x86_64.zip (made if it is missing)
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

for program in taxbroker.exe taxbroker_server.exe; do
    if [[ ! -f "$program_dir/$program" ]]; then
        echo "Missing: $program_dir/$program" >&2
        exit 1
    fi
done

# The version is the one the program prints, so the package name cannot differ from the program.
version_line="$("$program_dir/taxbroker.exe" --version | tr -d '\r')"
version="${version_line#TaxBrokerReport }"

if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "The version is not x.y.z: $version_line" >&2
    exit 1
fi

if [[ "$("$program_dir/taxbroker_server.exe" --version | tr -d '\r')" != "$version_line" ]]; then
    echo "taxbroker.exe and taxbroker_server.exe have different versions." >&2
    exit 1
fi

# 7-Zip is on the PATH of the GitHub runner; the usual install folder is the fallback.
seven_zip="$(command -v 7z || true)"

if [[ -z "$seven_zip" && -x "/c/Program Files/7-Zip/7z.exe" ]]; then
    seven_zip="/c/Program Files/7-Zip/7z.exe"
fi

if [[ -z "$seven_zip" ]]; then
    echo "7-Zip (7z) was not found." >&2
    exit 1
fi

folder="TaxBrokerReport-$version-windows-x86_64"
zip_name="$folder.zip"
mkdir -p "$work/$folder"

cp "$program_dir/taxbroker_server.exe" "$work/$folder/"
# The command-line program is named so that nobody takes it for the app and double clicks it.
cp "$program_dir/taxbroker.exe" "$work/$folder/taxbroker_console.exe"
cp "$repo_root/LICENSE" "$work/$folder/LICENSE.txt"
cp "$repo_root/THIRD_PARTY_NOTICES.txt" "$work/$folder/THIRD_PARTY_NOTICES.txt"
sed "s/@VERSION@/$version/g" "$script_dir/README.txt" >"$work/$folder/README.txt"

rm -f "$output/$zip_name"

# The paths of 7-Zip are Windows paths: cygpath turns the Git Bash ones.
(cd "$work" && "$seven_zip" a -tzip -mx=9 -bd "$(cygpath -w "$output/$zip_name")" "$folder" >/dev/null)

echo "Made $output/$zip_name"
