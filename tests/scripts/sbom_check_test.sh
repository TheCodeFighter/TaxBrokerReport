#!/usr/bin/env bash
# Tests of scripts/check_sbom.sh: each case writes its own SBOM (only the fields the script reads)
# and a small notices file, runs the script and checks the exit code and the message. It runs on
# Linux and on macOS (there with the bash 3.2 of the system):
#   /bin/bash tests/scripts/sbom_check_test.sh
# Expected values are written out in each case.
set -u

tests_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
script="$(cd -- "$tests_dir/../../scripts" && pwd)/check_sbom.sh"

work="$(mktemp -d "${TMPDIR:-/tmp}/tbr_sbom_check.XXXXXX")"
trap 'rm -rf "$work"' EXIT

failures=0
checks=0

fail() {
    echo "FAIL: $1" >&2
    failures=$((failures + 1))
}

check_equal() {
    # check_equal <description> <expected> <actual>
    checks=$((checks + 1))
    if [[ "$2" != "$3" ]]; then
        fail "$1: expected [$2] but got [$3]"
    fi
}

check_contains() {
    # check_contains <description> <text> <file>
    checks=$((checks + 1))
    if ! grep -qF -- "$2" "$3"; then
        fail "$1: [$2] not found in $3"
    fi
}

check_empty() {
    # check_empty <description> <file>
    checks=$((checks + 1))
    if [[ -s "$2" ]]; then
        fail "$1: $2 is not empty: $(cat "$2")"
    fi
}

# The lines of THIRD_PARTY_NOTICES.txt that the script looks for.
notices="$work/notices.txt"
cat >"$notices" <<'EOF2'
spdlog 1.15.3
CSV for C++ (csv-parser) 2.5.2
JSON for Modern C++ (nlohmann/json) 3.12.0
pugixml 1.16
Preact 10.29.8
Boost (1.84.0 on Linux, 1.92.0 on Windows and macOS)
musl libc 1.2.6
GCC 15.2.0 runtime libraries: GCC Runtime Library Exception 3.1
EOF2

# run_check <case name> <sbom file> <version>: runs the script, keeps its exit code in $code and
# its two outputs in $work/<case name>.out and .err.
run_check() {
    "$script" "$2" "$notices" "$3" >"$work/$1.out" 2>"$work/$1.err"
    code=$?
}

# ---- 1. A Linux x86-64 SBOM with the eight components and the right version: passes ------------
cat >"$work/case1.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.84.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case1 "$work/case1.json" 2.0.0
check_equal "1: exit code" 0 "$code"
check_empty "1: stderr" "$work/case1.err"
check_contains "1: stdout" "SBOM check passed: linux-x86_64, version 2.0.0." "$work/case1.out"

# ---- 2. A macOS arm64 SBOM: the six libraries, Boost 1.92.0, no runtime: passes -----------------
cat >"$work/case2.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"macos-arm64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.92.0"},
  {"name":"Preact","version":"10.29.8"}]}
EOF2
run_check case2 "$work/case2.json" 2.0.0
check_equal "2: exit code" 0 "$code"
check_empty "2: stderr" "$work/case2.err"

# ---- 3. spdlog 1.15.4 (the notices say 1.15.3): fails and names spdlog ---------------------------
cat >"$work/case3.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.4"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.84.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case3 "$work/case3.json" 2.0.0
check_equal "3: exit code" 1 "$code"
check_contains "3: stderr" "spdlog 1.15.4 is not in" "$work/case3.err"

# ---- 4. The application version is 1.9.0, the project version 2.0.0: fails and names both -------
cat >"$work/case4.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"1.9.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.84.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case4 "$work/case4.json" 2.0.0
check_equal "4: exit code" 1 "$code"
check_contains "4: stderr" "the application version is '1.9.0', expected 2.0.0" "$work/case4.err"

# ---- 5. The pugixml component is missing: fails and names pugixml --------------------------------
cat >"$work/case5.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"Boost","version":"1.84.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case5 "$work/case5.json" 2.0.0
check_equal "5: exit code" 1 "$code"
check_contains "5: stderr" "missing component pugixml for linux-x86_64" "$work/case5.err"

# ---- 6. A macOS SBOM with a musl component: fails and names musl ---------------------------------
cat >"$work/case6.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"macos-arm64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.92.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"}]}
EOF2
run_check case6 "$work/case6.json" 2.0.0
check_equal "6: exit code" 1 "$code"
check_contains "6: stderr" "unexpected component musl for macos-arm64" "$work/case6.err"

# ---- 7. specVersion 1.5 instead of 1.6: fails ----------------------------------------------------
cat >"$work/case7.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.5","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.84.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case7 "$work/case7.json" 2.0.0
check_equal "7: exit code" 1 "$code"
check_contains "7: stderr" "specVersion is '1.5', expected 1.6" "$work/case7.err"

# ---- 8. A file that is not JSON: fails -----------------------------------------------------------
printf '{' >"$work/case8.json"
run_check case8 "$work/case8.json" 2.0.0
check_equal "8: exit code" 1 "$code"
check_contains "8: stderr" "is not valid JSON" "$work/case8.err"

# ---- 9. A Linux SBOM with Boost 1.92.0 (the Windows and macOS version): fails and names Boost ----
cat >"$work/case9.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.92.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case9 "$work/case9.json" 2.0.0
check_equal "9: exit code" 1 "$code"
check_contains "9: stderr" "Boost 1.92.0 is not in" "$work/case9.err"
check_contains "9: stderr" "'1.92.0 on Linux'" "$work/case9.err"

# ---- 10. spdlog is listed twice (1.15.3 and 9.9.9): fails and names spdlog ----------------------
cat >"$work/case10.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"urn:uuid:3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"spdlog","version":"9.9.9"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.84.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case10 "$work/case10.json" 2.0.0
check_equal "10: exit code" 1 "$code"
check_contains "10: stderr" "component spdlog is listed more than once" "$work/case10.err"

# ---- 11. No serialNumber (the attestation action refuses such a file): fails --------------------
cat >"$work/case11.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.84.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case11 "$work/case11.json" 2.0.0
check_equal "11: exit code" 1 "$code"
check_contains "11: stderr" "serialNumber is '', expected urn:uuid:<uuid>" "$work/case11.err"

# ---- 12. serialNumber is a bare UUID without the urn:uuid: prefix: fails ------------------------
cat >"$work/case12.json" <<'EOF2'
{"bomFormat":"CycloneDX","specVersion":"1.6","serialNumber":"3e671687-395b-41f5-a30f-a58921a69b79","version":1,
 "metadata":{"component":{"type":"application","name":"TaxBrokerReport","version":"2.0.0",
   "properties":[{"name":"taxbroker:platform","value":"linux-x86_64"}]}},
 "components":[
  {"name":"spdlog","version":"1.15.3"},
  {"name":"csv-parser","version":"2.5.2"},
  {"name":"nlohmann_json","version":"3.12.0"},
  {"name":"pugixml","version":"1.16"},
  {"name":"Boost","version":"1.84.0"},
  {"name":"Preact","version":"10.29.8"},
  {"name":"musl","version":"1.2.6"},
  {"name":"gcc-runtime","version":"15.2.0"}]}
EOF2
run_check case12 "$work/case12.json" 2.0.0
check_equal "12: exit code" 1 "$code"
check_contains "12: stderr" "serialNumber is '3e671687-395b-41f5-a30f-a58921a69b79', expected urn:uuid:<uuid>" "$work/case12.err"

echo "$checks checks, $failures failure(s)."

if [[ "$failures" -ne 0 ]]; then
    exit 1
fi
