#!/usr/bin/env bash
# The release notes of one version from a changelog file (CHANGELOG.md, CHANGELOG.sl.md).
#   scripts/release_notes.sh <changelog> <version>        prints the section of that version
#   scripts/release_notes.sh --beta <changelog> <version> exits 0 when the heading says (beta)
# The section starts at the heading `## <version>` or `## <version> (beta)` and ends before the
# next `## ` heading. The heading itself and the blank lines around the text are not printed.
# It needs only bash and awk (the release job and a Mac run it the same way).
set -euo pipefail

beta=false

if [[ "${1:-}" == "--beta" ]]; then
    beta=true
    shift
fi

if [[ $# -ne 2 ]]; then
    echo "Usage: scripts/release_notes.sh [--beta] <changelog> <version>" >&2
    exit 2
fi

changelog="$1"
version="$2"

if [[ ! -f "$changelog" ]]; then
    echo "$changelog does not exist" >&2
    exit 1
fi

# The heading of the version: `## 2.0.0` or `## 2.0.0 (beta)`, nothing else on the line.
heading="$(awk -v version="$version" '
    $1 == "##" && $2 == version && (NF == 2 || (NF == 3 && $3 == "(beta)")) { print; exit }
' "$changelog")"

if [[ -z "$heading" ]]; then
    echo "$changelog has no section $version" >&2
    exit 1
fi

if [[ "$beta" == true ]]; then
    [[ "$heading" == *"(beta)" ]]
    exit
fi

notes="$(awk -v version="$version" '
    /^## / {
        if (inside) { exit }
        if ($2 == version) { inside = 1 }
        next
    }
    inside { print }
' "$changelog" | awk '
    NF { started = 1 }
    started { lines[++count] = $0 }
    END {
        while (count > 0 && lines[count] !~ /[^[:space:]]/) { count-- }
        for (i = 1; i <= count; i++) { print lines[i] }
    }
')"

if [[ -z "$notes" ]]; then
    echo "$changelog: the section $version is empty" >&2
    exit 1
fi

printf '%s\n' "$notes"
