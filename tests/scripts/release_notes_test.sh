#!/usr/bin/env bash
# Tests of scripts/release_notes.sh: each case writes its own changelog, runs the script and
# checks the exit code, the output and the message. It runs on Linux and on macOS (there with the
# bash 3.2 of the system):
#   /bin/bash tests/scripts/release_notes_test.sh
# Expected values are written out in each case.
set -u

tests_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
script="$(cd -- "$tests_dir/../../scripts" && pwd)/release_notes.sh"

work="$(mktemp -d "${TMPDIR:-/tmp}/tbr_release_notes.XXXXXX")"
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

run_script() {
    # run_script <name> <arguments...>: sets code, and writes <name>.out and <name>.err
    local name="$1"
    shift
    "$script" "$@" > "$work/$name.out" 2> "$work/$name.err"
    code=$?
}

cat > "$work/changelog.md" <<'EOF2'
# Changelog

## 2.0.0 (beta)

First beta.

- Four forms.
- Slovenian and English.

Known limits: none.

## 1.9.0

Older text.

## 1.8.0
EOF2

# ---- 1. A beta section: the text between its heading and the next heading ----------------------
run_script case1 "$work/changelog.md" 2.0.0
check_equal "1: exit code" 0 "$code"
check_equal "1: output" "First beta.

- Four forms.
- Slovenian and English.

Known limits: none." "$(cat "$work/case1.out")"
check_equal "1: stderr" "" "$(cat "$work/case1.err")"

# ---- 2. The section after it is a plain version ------------------------------------------------
run_script case2 "$work/changelog.md" 1.9.0
check_equal "2: exit code" 0 "$code"
check_equal "2: output" "Older text." "$(cat "$work/case2.out")"

# ---- 3. A version that is not in the file ------------------------------------------------------
run_script case3 "$work/changelog.md" 2.0.1
check_equal "3: exit code" 1 "$code"
check_equal "3: output" "" "$(cat "$work/case3.out")"
check_equal "3: stderr" "$work/changelog.md has no section 2.0.1" "$(cat "$work/case3.err")"

# ---- 4. The version 2.0 is not 2.0.0 ----------------------------------------------------------
run_script case4 "$work/changelog.md" 2.0
check_equal "4: exit code" 1 "$code"

# ---- 5. A section without text ----------------------------------------------------------------
run_script case5 "$work/changelog.md" 1.8.0
check_equal "5: exit code" 1 "$code"
check_equal "5: stderr" "$work/changelog.md: the section 1.8.0 is empty" "$(cat "$work/case5.err")"

# ---- 6. --beta: yes for the (beta) heading, no for a plain one ---------------------------------
run_script case6a --beta "$work/changelog.md" 2.0.0
check_equal "6: beta heading" 0 "$code"
run_script case6b --beta "$work/changelog.md" 1.9.0
check_equal "6: plain heading" 1 "$code"
run_script case6c --beta "$work/changelog.md" 2.0.1
check_equal "6: missing section" 1 "$code"
check_equal "6: missing section stderr" "$work/changelog.md has no section 2.0.1" "$(cat "$work/case6c.err")"

# ---- 7. A missing file and a wrong call --------------------------------------------------------
run_script case7a "$work/none.md" 2.0.0
check_equal "7: missing file" 1 "$code"
check_equal "7: missing file stderr" "$work/none.md does not exist" "$(cat "$work/case7a.err")"
run_script case7b 2.0.0
check_equal "7: one argument" 2 "$code"

echo "$checks checks, $failures failure(s)."

if [[ "$failures" -ne 0 ]]; then
    exit 1
fi
