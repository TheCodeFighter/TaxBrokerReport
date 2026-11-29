#!/usr/bin/env bash
# Checks one Windows zip or macOS dmg on the runner that built it. It runs in Git Bash on Windows
# and in the macOS bash 3.2, so it uses no newer bash feature (no associative arrays, no mapfile).
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd -- "$script_dir/.." && pwd)"

usage() {
    cat <<'EOF2'
Usage: smoke_native_package.sh [--signed | --signed-test] PACKAGE_FILE

  Checks the package that packaging/windows/make_package.sh (a .zip) or
  packaging/macos/make_package.sh (a .dmg) made, on the system that built it (not in Docker):

    - the name, and the files inside (a zip: one folder; a dmg: the app, the link, the texts)
    - `--version` of both programs is `TaxBrokerReport <version>`
    - the report CLI on the synthetic fixture equals the golden Doh-KDVP_2024.xml
    - the server (a new log and launch file, no browser): it prints its link, the four files of
      the real frontend answer 200 (index.html is not the placeholder page), the login works,
      and the Quit request stops it with exit code 0 and removes the launch file
    - a dmg also: the ad hoc signature (`codesign --verify --strict`), the Info.plist (`plutil
      -lint`, the version, the minimum macOS 11.0, the bundle id), the CPU of the programs
      (`lipo -archs`), and a stop by SIGTERM

  --signed (a Windows zip only): both programs must also carry a valid Authenticode signature
  by SignPath Foundation (`Get-AuthenticodeSignature`), as in a release. The macOS app is signed
  ad hoc, so --signed with a dmg is an error.

  --signed-test (a Windows zip only): the trial run, signed with SignPath's test certificate.
  Both programs must carry a signature with a signer, but its status is not checked (Windows does
  not trust a test certificate).

  The summary names every check that failed.
EOF2
}

signed=0
package_file=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h | --help)
            usage
            exit 0
            ;;
        --signed)
            signed=1
            ;;
        --signed-test)
            signed=2
            ;;
        -*)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 1
            ;;
        *)
            if [[ -n "$package_file" ]]; then
                echo "Only one PACKAGE_FILE is allowed." >&2
                usage >&2
                exit 1
            fi

            package_file="$1"
            ;;
    esac

    shift
done

if [[ -z "$package_file" ]]; then
    echo "PACKAGE_FILE is missing." >&2
    usage >&2
    exit 1
fi

if [[ ! -f "$package_file" ]]; then
    echo "Not a file: $package_file" >&2
    exit 1
fi

if [[ "$signed" -ne 0 && "$package_file" != *.zip ]]; then
    echo "--signed and --signed-test check a Windows zip only (the macOS app is signed ad hoc)." >&2
    exit 1
fi

package_file="$(cd -- "$(dirname -- "$package_file")" && pwd)/$(basename -- "$package_file")"
fixture_dir="$repo_root/tests/test_data/cli"

work="$(mktemp -d)"
mount_dir=""
# The process id of a running server: set while check_server waits for it, so an early exit
# does not leave it running (it holds its log file, and rm of the work folder fails on Windows).
server_pid=""

cleanup() {
    if [[ -n "$server_pid" ]]; then
        kill -9 "$server_pid" >/dev/null 2>&1 || true
        wait "$server_pid" >/dev/null 2>&1 || true
    fi

    if [[ -n "$mount_dir" ]]; then
        hdiutil detach -quiet "$mount_dir" >/dev/null 2>&1 || true
    fi

    rm -rf "${work:?}"
}
trap cleanup EXIT

failures=0

pass() {
    echo "  ok: $1"
}

fail() {
    echo "  FAILED: $1" >&2
    failures=$((failures + 1))
}

# check "description" command...: runs the command and reports it.
check() {
    local description="$1"
    shift

    if "$@" >/dev/null 2>&1; then
        pass "$description"
    else
        fail "$description"
    fi
}

version="$(sed -n 's/^project(TaxBrokerReport VERSION \([0-9.]*\).*/\1/p' "$repo_root/CMakeLists.txt")"

if [[ -z "$version" ]]; then
    echo "The version was not found in CMakeLists.txt." >&2
    exit 1
fi

case "$(uname -s)" in
    MINGW* | MSYS* | CYGWIN*)
        system="windows"
        ;;
    Darwin)
        system="macos"
        ;;
    *)
        echo "Unsupported system: $(uname -s) (Windows and macOS only)." >&2
        exit 1
        ;;
esac

# native_path PATH: the path as the program wants it (a Windows path with forward slashes in Git
# Bash; the path itself on macOS).
native_path() {
    if [[ "$system" == "windows" ]]; then
        cygpath -m "$1"
    else
        echo "$1"
    fi
}

# The expected name and the programs of the package.
if [[ "$system" == "windows" ]]; then
    cpu="x86_64"
    expected_name="TaxBrokerReport-$version-windows-x86_64.zip"
    cli_name="taxbroker_console.exe"
    server_name="taxbroker_server.exe"
else
    case "$(uname -m)" in
        arm64) cpu="arm64" ;;
        x86_64) cpu="x86_64" ;;
        *)
            echo "Unsupported CPU: $(uname -m)" >&2
            exit 1
            ;;
    esac

    expected_name="TaxBrokerReport-$version-macos-$cpu.dmg"
    cli_name="taxbroker"
    server_name="taxbroker_server"
fi

echo "==> The package of version $version for $system"

if [[ "$(basename -- "$package_file")" == "$expected_name" ]]; then
    pass "file name $expected_name"
else
    fail "file name is $(basename -- "$package_file"), expected $expected_name"
fi

# ---- 1. Unpack and list the files.
echo "==> Files"
program_dir=""

if [[ "$system" == "windows" ]]; then
    seven_zip="$(command -v 7z || true)"

    if [[ -z "$seven_zip" && -x "/c/Program Files/7-Zip/7z.exe" ]]; then
        seven_zip="/c/Program Files/7-Zip/7z.exe"
    fi

    if [[ -z "$seven_zip" ]]; then
        echo "7-Zip (7z) was not found." >&2
        exit 1
    fi

    mkdir -p "$work/unpacked"
    "$seven_zip" x -y -bd "-o$(cygpath -w "$work/unpacked")" "$(cygpath -w "$package_file")" >/dev/null

    top="$(ls -1 "$work/unpacked")"

    if [[ "$top" == "TaxBrokerReport-$version-windows-x86_64" ]]; then
        pass "one folder TaxBrokerReport-$version-windows-x86_64"
    else
        fail "the zip holds: $top"
    fi

    program_dir="$work/unpacked/TaxBrokerReport-$version-windows-x86_64"
    expected_files="$(printf '%s\n' LICENSE.txt README.txt THIRD_PARTY_NOTICES.txt taxbroker_console.exe taxbroker_server.exe)"
else
    mount_dir="$work/mount"
    mkdir -p "$mount_dir"
    hdiutil attach -nobrowse -readonly -quiet -mountpoint "$mount_dir" "$package_file"

    # The app is copied out of the image and run from the copy, as a user runs it from Applications.
    mkdir -p "$work/applications"
    cp -R "$mount_dir/TaxBrokerReport.app" "$work/applications/"
    program_dir="$work/applications/TaxBrokerReport.app/Contents/MacOS"
    expected_files="$(printf '%s\n' Applications LICENSE.txt README.txt THIRD_PARTY_NOTICES.txt TaxBrokerReport.app)"
fi

# The C order (capitals first) of the expected list, whatever the locale of the shell.
if [[ "$system" == "windows" ]]; then
    actual_files="$(LC_ALL=C ls -1 "$program_dir")"
else
    actual_files="$(LC_ALL=C ls -1 "$mount_dir")"
fi

if [[ "$actual_files" == "$expected_files" ]]; then
    pass "the files are exactly the expected ones"
else
    fail "the files are: $actual_files"
fi

if [[ "$system" == "macos" ]]; then
    check "Applications is a link to /Applications" test "$(readlink "$mount_dir/Applications")" = "/Applications"
fi

# ---- 2. The programs.
echo "==> Programs"
cli="$program_dir/$cli_name"
server="$program_dir/$server_name"

for program in "$cli" "$server"; do
    # Windows writes CR LF on its text streams: the CR is not part of the version.
    if [[ "$("$program" --version | tr -d '\r')" == "TaxBrokerReport $version" ]]; then
        pass "$(basename -- "$program") --version"
    else
        fail "$(basename -- "$program") --version"
    fi
done

# A release zip: both programs carry a valid Authenticode signature of SignPath Foundation. A trial
# zip (--signed-test): a signature with a signer from the test certificate, whose status is
# not trusted by Windows (never HashMismatch or NotSigned).
if [[ "$signed" -ne 0 ]]; then
    if [[ "$system" != "windows" ]]; then
        echo "--signed and --signed-test need Windows (Authenticode)." >&2
        exit 1
    fi

    for program in "$cli" "$server"; do
        # The path goes through an environment variable, so a quote in it cannot break the command.
        signature="$(TBR_SIG_PATH="$(native_path "$program")" MSYS2_ENV_CONV_EXCL="TBR_SIG_PATH" powershell.exe -NoProfile -Command \
            "\$s = Get-AuthenticodeSignature -LiteralPath \$env:TBR_SIG_PATH; \$s.Status.ToString() + '|' + \$s.SignerCertificate.Subject" |
            tr -d '\r' || true)"
        status="${signature%%|*}"

        signer="${signature#*|}"

        if [[ "$signed" -eq 1 && "$status" == "Valid" && "$signature" == *"SignPath Foundation"* ]]; then
            pass "$(basename -- "$program") is signed by SignPath Foundation (Authenticode Valid)"
        elif [[ "$signed" -eq 2 && ( "$status" == "Valid" || "$status" == "UnknownError" || "$status" == "NotTrusted" ) && -n "$signer" ]]; then
            pass "$(basename -- "$program") has a test signature (status $status)"
        else
            fail "$(basename -- "$program") signature: $signature"
        fi
    done
fi

# A report of the synthetic fixture equals the golden file, byte by byte. The program runs with a
# new HOME and its own log file, so that its log does not go to the real folder of this computer
# (Windows takes that folder from the system, not from HOME).
home="$work/home"
mkdir -p "$home"

if HOME="$home" TBR_LOG_FILE="$(native_path "$work/cli.log")" MSYS2_ENV_CONV_EXCL="TBR_LOG_FILE" \
    "$cli" report --year 2024 \
    --taxpayer "$(native_path "$fixture_dir/taxpayer.json")" --out "$(native_path "$work/out")" \
    --trade-republic "$(native_path "$fixture_dir/report_fixture.csv")" >/dev/null &&
    cmp -s "$work/out/Doh-KDVP_2024.xml" "$fixture_dir/Doh-KDVP_2024.golden.xml"; then
    pass "the report equals the golden Doh-KDVP_2024.xml"
else
    fail "the report differs from the golden file"
fi

# ---- 3. No build machine folder in the programs (the runner's checkout, build and vcpkg folders).
for program in "$cli" "$server"; do
    # -i: a Windows path in a program may have a lowercase drive letter.
    paths="$(grep -a -c -i -e 'D:\\a\\' -e 'D:/a/' -e '/Users/runner/' "$program" || true)"

    if [[ "$paths" == "0" ]]; then
        pass "$(basename -- "$program") names no runner folder"
    else
        fail "$(basename -- "$program") has $paths line(s) with a runner folder"
    fi
done

# ---- 4. The server.
# check_server LABEL STOP: starts the server with new folders and no browser, waits for its link,
# fetches the four files of the frontend, logs in, then stops it by the Quit request (STOP is
# api; a signal from Git Bash would kill a Windows program hard) or by SIGTERM (STOP is term),
# and checks the exit code 0 and that the launch file is gone.
check_server() {
    local label="$1"
    local stop="$2"

    local server_home="$work/home_$label"
    local runtime="$work/run_$label"
    local output="$work/server_$label.out"
    local launch_file="$runtime/launch.html"
    mkdir -p "$server_home" "$runtime"

    # The file exists before the server starts: the background redirect below can be slower than
    # the first read of the loop (Git Bash on Windows), and a missing file ends the script (-e).
    : >"$output"

    # TBR_LAUNCH_FILE: no browser is started (as in the Docker start); the folder must exist. The
    # Windows paths are written the way Windows wants them and are not converted by Git Bash.
    HOME="$server_home" TBR_SERVER_PORT=0 \
        TBR_LAUNCH_FILE="$(native_path "$launch_file")" \
        TBR_LOG_FILE="$(native_path "$work/server_$label.log")" \
        MSYS2_ENV_CONV_EXCL="TBR_LAUNCH_FILE;TBR_LOG_FILE" \
        "$server" >"$output" 2>&1 &
    local pid=$!
    server_pid="$pid"

    local port=""
    local token=""
    local attempt

    for attempt in $(seq 1 100); do
        port="$(sed -n 's#^Open http://127.0.0.1:\([0-9]*\)/.*#\1#p' "$output" | head -n 1 || true)"
        token="$(sed -n 's#^Open http://127.0.0.1:[0-9]*/\#token=\([0-9a-f]*\) in your browser.*#\1#p' "$output" | head -n 1 || true)"
        [[ -n "$port" && -n "$token" ]] && break
        sleep 0.2
    done

    if [[ -z "$port" || -z "$token" ]]; then
        fail "$label server printed no link: $(cat "$output")"
        kill -9 "$pid" 2>/dev/null || true
        server_pid=""

        return
    fi

    pass "$label server printed its link"

    local base="http://127.0.0.1:$port"
    local path

    # index.html of the real frontend loads the script; the placeholder page does not.
    if curl -s "$base/" | grep -q "assets/app.js"; then
        pass "$label GET / is the real frontend (it names assets/app.js)"
    else
        fail "$label GET / is not the real frontend"
    fi

    for path in "" assets/app.js assets/app.css assets/logo.webp; do
        if [[ "$(curl -s -o /dev/null -w '%{http_code}' "$base/$path")" == "200" ]]; then
            pass "$label GET /$path is 200"
        else
            fail "$label GET /$path"
        fi
    done

    # The login of the page: the token of the link in a POST, the cookie in the answer.
    local jar="$work/cookies_$label.txt"
    local login_status
    login_status="$(curl -s -o /dev/null -w '%{http_code}' -c "$jar" -X POST \
        -H "Origin: $base" -H "X-TaxBroker: 1" -H "Content-Type: application/json" \
        --data "{\"token\":\"$token\"}" "$base/api/session" || true)"

    if [[ "$login_status" == "204" ]]; then
        pass "$label login with the link token is 204"
    else
        fail "$label login status $login_status"
    fi

    local exit_code=0

    if [[ "$stop" == "api" ]]; then
        local quit_status
        quit_status="$(curl -s -o /dev/null -w '%{http_code}' -b "$jar" -X POST \
            -H "Origin: $base" -H "X-TaxBroker: 1" "$base/api/quit" || true)"

        if [[ "$quit_status" == "200" ]]; then
            pass "$label Quit request is 200"
        else
            fail "$label Quit request status $quit_status"
        fi
    else
        kill -TERM "$pid"
    fi

    wait "$pid" || exit_code=$?
    server_pid=""

    if [[ "$exit_code" -eq 0 ]]; then
        pass "$label exits with 0 after the stop"
    else
        fail "$label exit code $exit_code after the stop"
    fi

    if [[ ! -e "$launch_file" ]]; then
        pass "$label launch file is gone"
    else
        fail "$label launch file is still there"
    fi
}

echo "==> The server"
check_server quit api

# ---- 5. macOS: the signature, the property list, the CPU, a stop by signal.
if [[ "$system" == "macos" ]]; then
    echo "==> macOS bundle"
    app="$work/applications/TaxBrokerReport.app"
    plist="$app/Contents/Info.plist"

    check "codesign --verify --strict" codesign --verify --strict "$app"
    check "plutil -lint Info.plist" plutil -lint "$plist"
    check "the icon file is there" test -f "$app/Contents/Resources/taxbroker.icns"

    for pair in "CFBundleShortVersionString:$version" "CFBundleVersion:$version" \
        "LSMinimumSystemVersion:11.0" "CFBundleExecutable:taxbroker_server" \
        "CFBundleIdentifier:io.github.thecodefighter.taxbrokerreport"; do
        key="${pair%%:*}"
        expected="${pair#*:}"
        actual="$(plutil -extract "$key" raw -o - "$plist" 2>/dev/null || true)"

        if [[ "$actual" == "$expected" ]]; then
            pass "$key is $expected"
        else
            fail "$key is '$actual', expected '$expected'"
        fi
    done

    for program in taxbroker taxbroker_server; do
        archs="$(lipo -archs "$app/Contents/MacOS/$program")"

        if [[ "$archs" == "$cpu" ]]; then
            pass "$program is $cpu only"
        else
            fail "$program has CPUs '$archs', expected '$cpu'"
        fi
    done

    echo "==> The server, stopped by SIGTERM"
    check_server term term
fi

echo
if [[ "$failures" -eq 0 ]]; then
    echo "All package checks passed."
else
    echo "$failures package check(s) FAILED." >&2
    exit 1
fi
