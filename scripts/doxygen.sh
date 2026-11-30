#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

source "$script_dir/lib.sh"

usage() {
    cat <<'EOF_USAGE'
Usage: doxygen.sh [--check]

  Builds the API documentation of include/ and src/ with Doxygen inside the development
  container (settings: docs/developer/doxygen/Doxyfile). It starts from an empty build/doxygen
  and writes the HTML to build/doxygen/html and the warnings to build/doxygen/warnings.txt.
  Nothing is compiled.
  --check also fails when the warnings name a file of include/ (an undocumented public class,
  function or enum, or a broken comment). A data member or an enum value without a comment is not
  a failure: a comment is only written where it says more than the name and the type.
EOF_USAGE
}

check_only=false
warnings_file="$repo_root/build/doxygen/warnings.txt"

if [[ $# -gt 1 ]]; then
    echo "Too many arguments." >&2
    usage >&2
    exit 1
fi

if [[ $# -eq 1 ]]; then
    case "$1" in
        -h | --help)
            usage
            exit 0
            ;;
        --check)
            check_only=true
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 1
            ;;
    esac
fi

# The warnings of include/ that fail --check: everything except a data member or an enum value
# without a comment.
public_warnings() {
    grep 'warning:' "$warnings_file" | grep '/include/taxbroker/' |
        grep -Ev 'Member [^ ]+ \((variable|enumvalue)\) ' || true
}

ensure_dev_image
ensure_build_tree_writable

if ! compose run --rm -T dev doxygen --version >/dev/null 2>&1; then
    echo "==> Doxygen is missing from the development image. Rebuild it with: scripts/build.sh image" >&2
    exit 1
fi

reset_build_dir doxygen

echo "==> Building the API documentation..."
compose run --rm -T dev sh -c 'cd /workspace && doxygen docs/developer/doxygen/Doxyfile'

total_count=0
public_count=0

if [[ -f "$warnings_file" ]]; then
    total_count="$(grep -c 'warning:' "$warnings_file" || true)"
    public_count="$(public_warnings | wc -l)"
fi

echo "==> HTML: build/doxygen/html/index.html"
echo "==> Warnings: $total_count in total, $public_count in include/ (build/doxygen/warnings.txt)"

if [[ "$check_only" == true && "$public_count" -gt 0 ]]; then
    echo "==> Doxygen warnings in include/:" >&2
    public_warnings | sed 's|^/workspace/||' >&2
    exit 1
fi
