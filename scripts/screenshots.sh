#!/usr/bin/env bash
# Takes the pictures of the app for the user guide: Chromium of the e2e container loads the
# synthetic manual files (tests/test_data/manual) into the static server and saves the pages as PNG
# files in the ignored runtime/screenshots/. The maintainer copies the chosen ones to
# docs/user/images/. Run it again after a change of the screens.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"

source "$script_dir/lib.sh"

usage() {
    cat <<'EOF2'
Usage: screenshots.sh

  Needs build/static (scripts/build.sh prod), the frontend packages (scripts/frontend.sh install)
  and the e2e image (scripts/build.sh e2e-image). Nothing is built here. The pictures go to
  runtime/screenshots/ (app_01_porocilo_obrazec.png, app_02_vprasanje.png, app_03_rezultat.png,
  app_04_navodila.png, app_00_pozdravna_stran.png).
EOF2
}

if [[ $# -gt 0 ]]; then
    usage
    [[ "$1" == "-h" || "$1" == "--help" ]] && exit 0
    exit 1
fi

if ! docker image inspect taxbrokerreport-e2e >/dev/null 2>&1; then
    echo "==> The taxbrokerreport-e2e image is missing. Build it with: scripts/build.sh e2e-image" >&2
    exit 1
fi

ensure_build_tree_writable

if [[ ! -x "$repo_root/build/static/taxbroker_server" ]]; then
    echo "==> build/static/taxbroker_server is missing. Build it with: scripts/build.sh prod" >&2
    exit 1
fi

if [[ ! -d "$repo_root/frontend/node_modules/playwright-core" ]]; then
    echo "==> The frontend packages are missing. Install them with: scripts/frontend.sh install" >&2
    exit 1
fi

rm -rf "$repo_root/runtime/screenshots"
mkdir -p "$repo_root/runtime/screenshots"

echo "==> Taking the screenshots..."
compose run --rm -T -e HOME=/tmp -e TBR_SHOTS_DIR=/workspace/runtime/screenshots \
    -w /workspace/frontend e2e npx vitest run -c vitest.screenshots.config.ts

echo "==> The pictures are in runtime/screenshots/"
