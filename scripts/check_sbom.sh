#!/usr/bin/env bash
# Checks the SBOM (CycloneDX JSON) that CMake wrote for a build: the format version, the serial
# number (urn:uuid:<uuid>, the attestation action needs it), the version of the application, the
# exact list of components of its platform, and that the version of every library is the one on its
# line in THIRD_PARTY_NOTICES.txt. Prints each failure to stderr and exits 1 when there is one. It
# needs jq. It runs on Linux, macOS (bash 3.2) and Windows (Git Bash), so it keeps to the basics of
# bash. When a library changes, update the table below, packaging/sbom.cdx.json.in and
# THIRD_PARTY_NOTICES.txt together.
set -u

usage() {
    cat <<'EOF2'
Usage: check_sbom.sh SBOM_FILE NOTICES_FILE VERSION

  SBOM_FILE     the taxbroker.cdx.json that the CMake configure wrote (or a package's copy)
  NOTICES_FILE  THIRD_PARTY_NOTICES.txt
  VERSION       the project version, for example 2.0.0
EOF2
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
    usage
    exit 0
fi

if [[ $# -ne 3 ]]; then
    usage >&2
    exit 1
fi

sbom="$1"
notices="$2"
version="$3"

if ! command -v jq >/dev/null 2>&1; then
    echo "jq is needed to check the SBOM." >&2
    exit 1
fi

if ! jq -e . "$sbom" >/dev/null 2>&1; then
    echo "$sbom is not valid JSON." >&2
    exit 1
fi

failures=0

# The jq of Windows may end its lines with CRLF; a value must not carry the carriage return.
jqr() {
    jq "$@" | tr -d '\r'
}

fail() {
    echo "SBOM: $1" >&2
    failures=$((failures + 1))
}

spec_version="$(jqr -r '.specVersion // ""' "$sbom")"

if [[ "$spec_version" != "1.6" ]]; then
    fail "specVersion is '$spec_version', expected 1.6"
fi

serial="$(jqr -r '.serialNumber // ""' "$sbom")"

if ! [[ "$serial" =~ ^urn:uuid:[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$ ]]; then
    fail "serialNumber is '$serial', expected urn:uuid:<uuid> (the attestation action needs it)"
fi

app_version="$(jqr -r '.metadata.component.version // ""' "$sbom")"

if [[ "$app_version" != "$version" ]]; then
    fail "the application version is '$app_version', expected $version"
fi

platform="$(jqr -r '[.metadata.component.properties[]? | select(.name == "taxbroker:platform") | .value][0] // ""' "$sbom")"
libraries="Boost Preact csv-parser nlohmann_json pugixml spdlog"

case "$platform" in
    linux-x86_64 | linux-aarch64) expected="$libraries gcc-runtime musl" ;;
    windows-x86_64) expected="$libraries msvc-runtime" ;;
    macos-arm64 | macos-x86_64) expected="$libraries" ;;
    *)
        fail "the platform is '$platform', expected linux-x86_64, linux-aarch64, windows-x86_64, macos-arm64 or macos-x86_64"
        expected=""
        ;;
esac

if [[ -n "$expected" ]]; then
    actual="$(jqr -r '.components[]?.name' "$sbom" | LC_ALL=C sort | tr '\n' ' ')"
    wanted="$(printf '%s\n' $expected | LC_ALL=C sort | tr '\n' ' ')"

    for name in $expected; do
        case " $actual " in
            *" $name "*) ;;
            *) fail "missing component $name for $platform" ;;
        esac
    done

    for name in $actual; do
        case " $wanted " in
            *" $name "*) ;;
            *) fail "unexpected component $name for $platform" ;;
        esac
    done

    # A component listed twice: the version check above reads only the first one.
    duplicates="$(jqr -r '.components[]?.name' "$sbom" | LC_ALL=C sort | uniq -d | tr '\n' ' ')"

    for name in $duplicates; do
        fail "component $name is listed more than once"
    done
fi

# The text of the notices line that must hold the version of each component.
check_notices() {
    local name="$1" text="$2"
    local component_version

    component_version="$(jqr -r --arg name "$name" '[.components[]? | select(.name == $name) | .version][0] // ""' "$sbom")"

    if [[ -z "$component_version" ]]; then
        return
    fi

    if ! grep -qF -- "${text//@V@/$component_version}" "$notices"; then
        fail "$name $component_version is not in $notices (expected the text '${text//@V@/$component_version}')"
    fi
}

check_notices spdlog "spdlog @V@"
check_notices csv-parser "(csv-parser) @V@"
check_notices nlohmann_json "(nlohmann/json) @V@"
check_notices pugixml "pugixml @V@"
check_notices Preact "Preact @V@"
check_notices musl "musl libc @V@"
check_notices gcc-runtime "GCC @V@ runtime"

case "$platform" in
    linux-*) check_notices Boost "@V@ on Linux" ;;
    windows-* | macos-*) check_notices Boost "@V@ on Windows and macOS" ;;
esac

if [[ "$failures" -ne 0 ]]; then
    echo "SBOM check failed ($failures problem(s))." >&2
    exit 1
fi

echo "SBOM check passed: $platform, version $version."
