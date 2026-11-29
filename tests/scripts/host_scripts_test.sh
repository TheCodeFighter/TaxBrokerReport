#!/usr/bin/env bash
# Tests of the host scripts (scripts/*.sh) without Docker: a fake repository, a fake `docker` and
# fake browser openers. It runs on Linux and on macOS (there with the bash 3.2 of the system):
#   /bin/bash tests/scripts/host_scripts_test.sh
# A fake `uname` lets every case run on both systems. Expected values are written out in each case.
set -u

tests_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_root="$(cd -- "$tests_dir/../.." && pwd)"

# The physical path: on macOS the temp folder is below the link /var (or /tmp) to /private, and
# resolve_path follows links, so the expected paths must not contain one.
work="$(cd -P -- "$(mktemp -d "${TMPDIR:-/tmp}/tbr_host_scripts.XXXXXX")" && pwd)"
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

check_missing() {
    checks=$((checks + 1))
    if [[ -e "$2" ]]; then
        fail "$1: $2 exists but should not"
    fi
}

check_contains() {
    # check_contains <description> <text> <file>
    checks=$((checks + 1))
    if ! grep -qF -- "$2" "$3" 2>/dev/null; then
        fail "$1: [$2] not found in $3"
    fi
}

# ---- The fake repository ----------------------------------------------------------------------

repo="$work/repo"
fakes="$work/fakes"
tools="$work/tools"
rec="$work/rec"

mkdir -p "$repo" "$fakes" "$tools" "$rec"
cp -R "$source_root/scripts" "$repo/scripts"
cp -R "$source_root/docker" "$repo/docker"
mkdir -p "$repo/build/dev/src" "$repo/build/dev/tests" "$repo/build/frontend/dist" "$repo/logs"
: >"$repo/build/dev/build.ninja"
printf '#!/bin/sh\n' >"$repo/build/dev/src/taxbroker_server"
chmod 755 "$repo/build/dev/src/taxbroker_server"
printf 'TAXBROKER_FRONTEND_DIR:PATH=/workspace/build/frontend/dist\n' >"$repo/build/dev/CMakeCache.txt"
: >"$repo/build/frontend/dist/index.html"

# The real tools the scripts need. Everything else (xdg-open, open, wslview ...) is not on the PATH
# of a case unless the case puts a fake of it there.
for tool in env bash sh dirname basename id date seq sleep grep cat mkdir rm chmod find kill tr sort \
    head wc touch readlink cd pwd printf; do
    path="$(command -v "$tool" 2>/dev/null || true)"
    if [[ "$path" == /* ]]; then
        ln -sf "$path" "$tools/$tool"
    fi
done

# Scripts started through "#!/usr/bin/env bash" get the system bash (3.2 on macOS), not a newer
# one the runner may have first on its PATH (Homebrew).
ln -sf /bin/bash "$tools/bash"

make_fake() {
    # make_fake <name> <script body>
    printf '#!/bin/sh\n%s\n' "$2" >"$fakes/$1"
    chmod 755 "$fakes/$1"
}

# The fake docker: version 28.0.0 unless FAKE_DOCKER_VERSION says otherwise. Every call is
# recorded. The call that runs taxbroker_server writes the launch file like the real server and
# waits until a fake opener has recorded its call (at most 10 s), or 1 s when none is expected.
make_fake docker '
echo "$*" >>"$FAKE_REC/calls.txt"
case "$1" in
    version) echo "${FAKE_DOCKER_VERSION:-28.0.0}"; exit 0 ;;
esac
case "$*" in
    *taxbroker_server*)
        mkdir -p "$FAKE_REPO/runtime/launch"
        echo "<html></html>" >"$FAKE_REPO/runtime/launch/launch.html"
        n=0
        while [ "$n" -lt 100 ] && [ ! -e "$FAKE_REC/opened" ] && [ "${FAKE_EXPECT_OPEN:-0}" = 1 ]; do
            sleep 0.1
            n=$((n + 1))
        done
        [ "${FAKE_EXPECT_OPEN:-0}" = 1 ] || sleep 1
        ;;
esac
exit 0'

for opener in open xdg-open wslview; do
    make_fake "$opener" 'echo "$1" >>"$FAKE_REC/'"$opener"'.txt"; touch "$FAKE_REC/opened"; exit 0'
done
# explorer.exe returns 1 even when it opened the file.
make_fake explorer.exe 'printf "%s\n" "$1" >>"$FAKE_REC/explorer.exe.txt"; touch "$FAKE_REC/opened"; exit 1'
make_fake wslpath 'echo "$*" >>"$FAKE_REC/wslpath.txt"; printf "%s\n" "\\\\wsl.localhost\\Ubuntu\\tmp\\repo\\runtime\\launch\\launch.html"'
make_fake uname-linux 'echo Linux'
make_fake uname-darwin 'echo Darwin'

# run_case <uname name> <fake openers...>: runs the given command with the fakes on the PATH.
# Variables: case_status, case_output (file).
reset_case() {
    rm -rf "$rec" "$repo/runtime"
    mkdir -p "$rec"
}

# with_path <uname> <opener list> -- <command...>
with_path() {
    local uname_kind="$1"
    local openers="$2"
    shift 3
    local case_path="$work/case_path"
    local opener

    rm -rf "$case_path"
    mkdir -p "$case_path"
    ln -s "$fakes/docker" "$case_path/docker"
    ln -s "$fakes/uname-$uname_kind" "$case_path/uname"
    for opener in $openers; do
        ln -s "$fakes/$opener" "$case_path/$opener"
    done

    env -i HOME="$work" TMPDIR="$work" PATH="$case_path:$tools" \
        FAKE_REC="$rec" FAKE_REPO="$repo" \
        ${FAKE_DOCKER_VERSION:+FAKE_DOCKER_VERSION=$FAKE_DOCKER_VERSION} \
        ${FAKE_EXPECT_OPEN:+FAKE_EXPECT_OPEN=$FAKE_EXPECT_OPEN} \
        ${WSL_DISTRO_NAME:+WSL_DISTRO_NAME=$WSL_DISTRO_NAME} \
        "$@" >"$work/output.txt" 2>&1
    case_status=$?
}

run_sh_reuse() {
    # run.sh with the existing fake build, in the shell the runner has (bash 3.2 on macOS).
    with_path "$1" "$2" -- /bin/bash "$repo/scripts/run.sh" "${@:3}"
}

launch_path="$repo/runtime/launch/launch.html"

# ---- 1. macOS: open ---------------------------------------------------------------------------
reset_case
FAKE_EXPECT_OPEN=1 run_sh_reuse darwin "open xdg-open" --reuse-build
check_equal "1 macOS exit status" "0" "$case_status"
check_equal "1 macOS open.txt" "$launch_path" "$(cat "$rec/open.txt" 2>/dev/null)"
check_equal "1 macOS opens exactly one line" "1" "$(wc -l <"$rec/open.txt" 2>/dev/null | tr -d ' ')"
check_missing "1 macOS xdg-open.txt" "$rec/xdg-open.txt"

# ---- 2. WSL with wslview ----------------------------------------------------------------------
reset_case
WSL_DISTRO_NAME=Ubuntu FAKE_EXPECT_OPEN=1 run_sh_reuse linux "wslview explorer.exe wslpath xdg-open" --reuse-build
check_equal "2 WSL exit status" "0" "$case_status"
check_equal "2 WSL wslview.txt" "$launch_path" "$(cat "$rec/wslview.txt" 2>/dev/null)"
check_missing "2 WSL explorer.exe.txt" "$rec/explorer.exe.txt"
check_missing "2 WSL xdg-open.txt" "$rec/xdg-open.txt"

# ---- 3. WSL without wslview: explorer.exe with a Windows path ----------------------------------
reset_case
WSL_DISTRO_NAME=Ubuntu FAKE_EXPECT_OPEN=1 run_sh_reuse linux "explorer.exe wslpath xdg-open" --reuse-build
check_equal "3 WSL explorer exit status (explorer.exe itself returns 1)" "0" "$case_status"
check_equal "3 WSL wslpath.txt" "-w $launch_path" "$(cat "$rec/wslpath.txt" 2>/dev/null)"
check_equal "3 WSL explorer.exe.txt" '\\wsl.localhost\Ubuntu\tmp\repo\runtime\launch\launch.html' \
    "$(cat "$rec/explorer.exe.txt" 2>/dev/null)"
check_missing "3 WSL xdg-open.txt" "$rec/xdg-open.txt"

# ---- 4. Linux: xdg-open -----------------------------------------------------------------------
reset_case
FAKE_EXPECT_OPEN=1 run_sh_reuse linux "xdg-open open" --reuse-build
check_equal "4 Linux exit status" "0" "$case_status"
check_equal "4 Linux xdg-open.txt" "$launch_path" "$(cat "$rec/xdg-open.txt" 2>/dev/null)"
check_missing "4 Linux open.txt" "$rec/open.txt"

# ---- 5. Linux: no opener at all ---------------------------------------------------------------
reset_case
run_sh_reuse linux "" --reuse-build
check_equal "5 no opener exit status" "0" "$case_status"
check_contains "5 no opener message" "No browser opener found" "$work/output.txt"
check_missing "5 no opener: no recording" "$rec/opened"

# ---- 6. --no-browser --------------------------------------------------------------------------
for kind in darwin linux; do
    reset_case
    run_sh_reuse "$kind" "open xdg-open" --reuse-build --no-browser
    check_equal "6 $kind --no-browser exit status" "0" "$case_status"
    check_missing "6 $kind --no-browser open.txt" "$rec/open.txt"
    check_missing "6 $kind --no-browser xdg-open.txt" "$rec/xdg-open.txt"
done

# ---- 7. is_windows_drive_path -----------------------------------------------------------------
# lib.sh turns on set -e, -u and pipefail; the checks need them off.
source "$repo/scripts/lib.sh"
set +e +u +o pipefail
is_windows_drive_path /mnt/c/Users/x/repo && result=true || result=false
check_equal "7 /mnt/c/Users/x/repo" "true" "$result"
is_windows_drive_path /home/x/repo && result=true || result=false
check_equal "7 /home/x/repo" "false" "$result"
is_windows_drive_path /mnt/data/repo && result=true || result=false
check_equal "7 /mnt/data/repo" "false" "$result"

# ---- 8. ensure_build_outputs_executable -------------------------------------------------------
: >"$repo/build/dev/tests/taxbroker_unit_tests"
chmod 644 "$repo/build/dev/tests/taxbroker_unit_tests"
[[ -x "$repo/build/dev/tests/taxbroker_unit_tests" ]] && before=executable || before=not_executable
check_equal "8 mode before" "not_executable" "$before"
ensure_build_outputs_executable
[[ -x "$repo/build/dev/tests/taxbroker_unit_tests" ]] && after=executable || after=not_executable
check_equal "8 mode after" "executable" "$after"

# ---- 9. Docker version check ------------------------------------------------------------------
reset_case
FAKE_DOCKER_VERSION=27.5.1 run_sh_reuse linux "xdg-open" --reuse-build
check_equal "9 old Docker exit status" "1" "$case_status"
check_contains "9 old Docker message" "Docker Engine 28.0 or later is needed (found 27.5.1)" "$work/output.txt"

# ---- 10. bash 3.2: scripts with lists that can be empty ---------------------------------------
reset_case
with_path linux "" -- /bin/bash "$repo/scripts/test.sh" --reuse-build --suite unit
check_equal "10 test.sh exit status" "0" "$case_status"
check_contains "10 test.sh calls ctest" "ctest" "$rec/calls.txt"

reset_case
mkdir -p "$repo/tests/test_data/cli" "$repo/resources/ecb"
for name in tests/test_data/cli/taxpayer.json tests/test_data/cli/report_fixture.csv \
    tests/test_data/cli/report_income_fixture.csv tests/test_data/cli/report_ecb_rates.csv; do
    : >"$repo/$name"
done
with_path linux "" -- /bin/bash "$repo/scripts/report.sh" --reuse-build --synthetic
check_equal "10 report.sh exit status" "0" "$case_status"
checks=$((checks + 1))
if grep -E 'run --rm  ' "$rec/calls.txt" >/dev/null 2>&1; then
    fail "10 report.sh: the compose run line has an empty argument"
fi
check_contains "10 report.sh runs the CLI" "taxbroker report --year 2024" "$rec/calls.txt"

# ---- 11. resolve_path -------------------------------------------------------------------------
mkdir -p "$work/p/a/b"
ln -s a/b "$work/p/link"
check_equal "11 resolve_path of a missing file below a folder" "$work/p/a/b/new/f.txt" \
    "$(resolve_path "$work/p/a/../a/./b/new/f.txt")"
check_equal "11 resolve_path of a link to a folder" "$work/p/a/b" "$(resolve_path "$work/p/link")"
check_equal "11 resolve_path of .. above a link" "$work/p/a/b/y" "$(resolve_path "$work/p/link/x/../y")"
# link -> a/b, so link/../y is a/y (".." goes up from the target of the link, like realpath -m).
check_equal "11 resolve_path of .. right after a link" "$work/p/a/y" "$(resolve_path "$work/p/link/../y")"
mkdir -p "$work/q"
ln -s "$work/p/a/b" "$work/q/abs_link"
check_equal "11 resolve_path of an absolute link and a missing file" "$work/p/a/b/new.txt" \
    "$(resolve_path "$work/q/abs_link/new.txt")"
check_equal "11 resolve_path of a relative path" "$work/p/a/b" "$(cd "$work/p" && resolve_path link)"
check_equal "11 resolve_path of /" "/" "$(resolve_path /)"

# ---- 12. smoke_native_package.sh: the --signed option -----------------------------------------
# The script stops on its arguments before it needs a Windows or macOS tool.
: >"$work/TaxBrokerReport-0.0.0-windows-x86_64.zip"
: >"$work/TaxBrokerReport-0.0.0-macos-arm64.dmg"

with_path linux "" -- /bin/bash "$repo/scripts/smoke_native_package.sh" --signed
check_equal "12 --signed without a file: exit status" "1" "$case_status"
check_contains "12 --signed without a file: message" "PACKAGE_FILE is missing." "$work/output.txt"
check_contains "12 --signed without a file: usage" \
    "Usage: smoke_native_package.sh [--signed | --signed-test] PACKAGE_FILE" "$work/output.txt"

with_path linux "" -- /bin/bash "$repo/scripts/smoke_native_package.sh" --bogus \
    "$work/TaxBrokerReport-0.0.0-windows-x86_64.zip"
check_equal "12 unknown option: exit status" "1" "$case_status"
check_contains "12 unknown option: message" "Unknown option: --bogus" "$work/output.txt"

with_path linux "" -- /bin/bash "$repo/scripts/smoke_native_package.sh" \
    "$work/TaxBrokerReport-0.0.0-windows-x86_64.zip" "$work/TaxBrokerReport-0.0.0-macos-arm64.dmg"
check_equal "12 two files: exit status" "1" "$case_status"
check_contains "12 two files: message" "Only one PACKAGE_FILE is allowed." "$work/output.txt"

with_path linux "" -- /bin/bash "$repo/scripts/smoke_native_package.sh" --signed \
    "$work/TaxBrokerReport-0.0.0-macos-arm64.dmg"
check_equal "12 --signed with a dmg: exit status" "1" "$case_status"
check_contains "12 --signed with a dmg: message" \
    "--signed and --signed-test check a Windows zip only (the macOS app is signed ad hoc)." \
    "$work/output.txt"

with_path linux "" -- /bin/bash "$repo/scripts/smoke_native_package.sh" --signed-test \
    "$work/TaxBrokerReport-0.0.0-macos-arm64.dmg"
check_equal "12 --signed-test with a dmg: exit status" "1" "$case_status"
check_contains "12 --signed-test with a dmg: message" \
    "--signed and --signed-test check a Windows zip only (the macOS app is signed ad hoc)." \
    "$work/output.txt"

[[ -n "${KEEP_OUTPUT:-}" ]] && cat "$work/output.txt"
echo "==> $checks checks, $failures failed."
[[ "$failures" -eq 0 ]]
