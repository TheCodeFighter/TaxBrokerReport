#!/usr/bin/env bash
# Checks that every relative link of the Markdown files of the project points to a file or a
# folder that exists, and that no file names a document by its old path (docs/<name>.md).
# It needs only bash and grep, so it runs on the host and in CI without the development image.
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")/.."

failed=0
checked=0

# Tracked and new (not yet added) files, so a check before `git add` sees the new documents; a file
# that was deleted in the working tree is skipped.
mapfile -t listed < <(git ls-files --cached --others --exclude-standard '*.md' | sort -u |
    grep -vE '^(legacy-QT-GUI|tmp)/')

files=()

for candidate in "${listed[@]}"; do
    if [[ -f "$candidate" ]]; then
        files+=("$candidate")
    fi
done

for file in "${files[@]}"; do
    dir="$(dirname "$file")"

    # Every `](target)` of an inline link; images included.
    while IFS= read -r target; do
        case "$target" in
            http://* | https://* | mailto:* | '#'*) continue ;;
        esac

        path="${target%%#*}"
        path="${path%% *}"

        if [[ -z "$path" ]]; then
            continue
        fi

        checked=$((checked + 1))

        if [[ ! -e "$dir/$path" ]]; then
            echo "$file: broken link: $target" >&2
            failed=1
        fi
    done < <(grep -oE '\]\([^)]+\)' "$file" | sed -E 's/^\]\(//; s/\)$//' || true)
done

# The documents moved into docs/user and docs/developer; no file may use the old flat path.
old_paths="$(git grep -nE --untracked 'docs/[a-z_]+\.md' -- . ':!legacy-QT-GUI' ':!tmp' || true)"

if [[ -n "$old_paths" ]]; then
    echo "Old document path (docs/<name>.md):" >&2
    echo "$old_paths" >&2
    failed=1
fi

if [[ "$failed" -ne 0 ]]; then
    exit 1
fi

echo "==> $checked relative links in ${#files[@]} Markdown files resolve; no old document path"
