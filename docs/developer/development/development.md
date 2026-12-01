# Development

How to build, check and debug TaxBrokerReport. The Docker setup itself is described in
[docker/docker_doc.md](../../../docker/docker_doc.md); how to contribute is in
[CONTRIBUTING.md](../../../CONTRIBUTING.md). Logging is described in [logging.md](../debugging/logging.md).

## Workflow

The C++20 build requires Boost headers for checked 256-bit exact arithmetic. The development Docker
image installs `boost-dev`; production needs no additional Boost runtime library.

Run `scripts/format.sh` before opening a pull request. The `Format check` job of the `CI` workflow
runs `scripts/format.sh --check` on every PR to `main` (all files, about 9 s), so unformatted code
fails CI and should be fixed before merge. To make Git reject unformatted commits and pushes locally,
run `scripts/install_hooks.sh` once; it wires the repo-local hooks in `.githooks/`. `pre-commit`
checks only the staged C++ files and `pre-push` only the files changed by the pushed commits (about
1 s), both in the working tree: a file fixed but not staged, or a push of a branch that is not
checked out, is checked as the working tree has it, and CI catches the rest. `commit-msg` checks
the message format. The hooks also run with the bash 3.2 that macOS ships. `scripts/format.sh`
also takes files: `scripts/format.sh [--check] [--] FILE...` (paths from the repository root);
`--` with no file after it runs nothing.

The `CI` GitHub Actions workflow runs on every pull request to `main` and after changes reach
`main`. It builds the development image once and compiles the Debug backend once. The tests,
Valgrind and Cppcheck jobs load that build and compile nothing, so the failing category stays
visible. The jobs and timings are described in [docker/docker_doc.md](../../../docker/docker_doc.md).

The workflows are split by purpose, as reusable workflows that the entry workflows call, so one
push is still one run with one dev image and one build tree: `ci.yml` (the entry: `Dev image` and
`Development build`) calls `tests.yml`, `analysis.yml` (Valgrind, Cppcheck), `native.yml` (the
Windows and macOS development builds, the host script tests), `checks.yml` (fuzzing, format,
frontend) and `coverage.yml`; `production.yml` (the entry: the packages) calls `browser-tests.yml`.
A called job's check is named `<calling job> / <job>`. The `main` ruleset **Required CI checks**
requires these:

| Check | Workflow |
| --- | --- |
| **Dev image**, **Development build** | `ci.yml` |
| **Tests / Required tests** | `tests.yml` |
| **Analysis / Valgrind**, **Analysis / Cppcheck** | `analysis.yml` |
| **Checks / Fuzz (Trade Republic parser)**, **Checks / Fuzz (IBKR parser)**, **Checks / Format check**, **Checks / Doxygen**, **Checks / Frontend** | `checks.yml` |
| **Coverage / Coverage (current)**, **Coverage / Coverage (baseline)**, **Coverage / Coverage** | `coverage.yml` |
| **Production image (Linux x86_64)**, **Browser tests / Chromium** | `production.yml`, `browser-tests.yml` (see "Packages" below) |

The other called jobs are not required: `Analysis / Valgrind (<part>)`, `Native / Development
build (<platform>)` and `Native / Host scripts (<os>)`. **Required issue reference** is a separate
workflow; it requires the pull request's `Related issue` section to contain an issue reference or
exactly `N/A`.

## Build and run

For now the tool is built and run in Docker on Linux. You need Docker Engine and Docker Compose.

```sh
scripts/build.sh image                # build the development image once
scripts/report.sh --synthetic         # try it on the synthetic example data
scripts/report.sh --command-help      # the options, the taxpayer file and every blocked case
```

For your own report, put your Trade Republic exports (CSV) and Interactive Brokers exports (Flex
Query XML) and a taxpayer file below the ignored `runtime/` folder, then run:

```sh
scripts/report.sh --year 2025 --taxpayer runtime/taxpayer.json \
  --trade-republic runtime/export.csv --ibkr runtime/flex_query.xml
```

Give your whole history, not only the tax year. The XML and a readable summary are written to
`runtime/report/2025/`. Use `--self-report` for a self-report (*samoprijava*) of Doh-KDVP; the
income forms are always originals. The command asks its questions in the terminal; `--no-input`
asks nothing and lists the open questions instead. `--developer-export` is for developers: when a
sale has no purchase history, it adds one more choice that writes an unsafe `Doh-KDVP_YYYY_UNSAFE.xml`
after one confirmation (eDavki may reject it, or the tax may be wrong).

`--support-report` also writes `support_YYYY.json`, a small file for a problem report: the version, the status of
each form and every diagnostic code with its ISIN and row. It holds no amounts, names, tax numbers or
file names; read it before you send it. The "Support" page has a "Save support report" button for the same file, and an "Advanced" section for the log level.

If something fails, run the command again with `--log-level info` and send the log file (it holds
no amounts, names or file names); see [logging.md](../debugging/logging.md).

## Build scripts

Every script that builds or checks the code starts from an empty build folder, so a local pass
means a CI pass. Each script owns one folder below `build/` and deletes only that one: `build/dev`
(`build.sh dev`, `test.sh`, `valgrind.sh`, `run.sh`), `build/cppcheck`, `build/debug-tools` (dump
scripts) and `build/coverage`. `debug_tests.sh` stays incremental in `build/test-debug`.

```sh
scripts/build.sh image          # build only the development image (docker-build also does)
scripts/build.sh dev            # clean Debug build of build/dev
scripts/test.sh --reuse-build   # use the existing build/dev, compile nothing
```

A script that needs the image stops with a hint when it is missing. `test.sh`, `valgrind.sh` and
`cppcheck.sh` accept `--reuse-build`, which uses the existing `build/dev` as it is and fails clearly
when it is missing. CI uses the same flag in the jobs that follow the build job.

Options can come in any order, so `scripts/report.sh --trade-republic runtime/export.csv
--self-report` works: a file option (`--trade-republic`, `--ibkr`, `--ecb-rates`,
`--reference-files`) takes the paths after it up to the next option. For Tab completion of the
script options, years and paths in bash or zsh, add this line to
`~/.bashrc` or `~/.zshrc` (in zsh after `compinit`):

```sh
source /path/to/TaxBrokerReport/scripts/completion.bash
```

A path completes only the folders and the files of the kind the script takes: `.csv` for the
Trade Republic scripts, `.json` for a taxpayer file and `.xml` for `dump_ibkr_parse.sh`.

## Frontend

The browser interface is in `frontend/` (Preact 10, TypeScript, Vite; the choice and the rules
are in the "Frontend" section of [architecture.md](../architecture/architecture.md)). Everything runs in the dev
container, so no Node is needed on the host.

```sh
scripts/frontend.sh             # npm ci, type check, Vitest tests, build, size and content check
scripts/frontend.sh test        # one step: install | typecheck | test | build | check
scripts/frontend.sh --rebuild-all build   # npm ci again first, even when node_modules looks current
scripts/run.sh                  # builds build/dev and the frontend, embeds it in the server, runs it
scripts/run.sh --reuse-build-backend   # keeps build/dev; builds the frontend, rebuilds the server
scripts/run.sh --reuse-build-frontend  # keeps build/frontend/dist; builds build/dev from scratch
scripts/run.sh --reuse-build           # keeps both: builds nothing, runs the existing server
scripts/build.sh prod           # the production image builds and embeds it in its own stage
```

- **Development loop.** Change a file in `frontend/src`, run `scripts/run.sh --reuse-build-backend`
  again: the frontend builds in a few seconds, then the server is rebuilt with it (only what
  changed is compiled) and a new login link opens. After a C++ change only, use
  `--reuse-build-frontend` (`build/dev` is built from scratch and embeds the existing
  `build/frontend/dist`). `--reuse-build` does both: nothing is built and the existing server runs
  again, which needs a server that an earlier `scripts/run.sh` built. Each flag fails clearly when
  what it reuses is missing. With no flag, `run.sh` rebuilds everything. The plain C++ build
  (`build.sh dev`, `test.sh`, `valgrind.sh`, `coverage.sh`) does not embed the frontend and needs
  no Node; the server then serves only a placeholder page.
- **Production build.** The `frontend` stage of `docker/Dockerfile` runs `npm ci --ignore-scripts`
  and `npm run build`; the builder stage embeds the four files with `-DTAXBROKER_FRONTEND_DIR`.
- **Packages.** `frontend/package.json` has exact versions and `package-lock.json` is committed.
  `scripts/frontend.sh build` (so also `run.sh`) installs when `node_modules` is missing or
  `package-lock.json` is newer than it (after a pull); `--rebuild-all` installs every time.
  Install only with `npm ci --ignore-scripts`, so no install script runs. To change a package,
  edit `package.json`, run `npm install --ignore-scripts` in the container
  (`docker compose run ... -w /workspace/frontend dev`, with `-e HOME=/tmp`), run `npm audit`, and
  commit the lock file. Vite is on the 7 line and Vitest on the 4 line, the newest that work
  together and have no known advisory (checked with `npm audit`).
- **Size budget.** Not compressed: `assets/app.js` 192 KiB (it holds the guide text of the Manual page), `assets/app.css` 16 KiB,
  `assets/logo.webp` 12 KB, `index.html` 4 KB. `scripts/frontend.sh check` fails above them.
- **Logo.** `frontend/src/assets/logo.webp` is made once from `docs/assets/icon.jpg`, with
  ImageMagick in a throwaway container (ImageMagick is not part of any image):

  ```sh
  docker run --rm -v "$PWD":/w -w /w alpine:3.24 sh -c \
    'apk add --no-cache imagemagick imagemagick-webp imagemagick-jpeg >/dev/null &&
     magick docs/assets/icon.jpg -resize 192x192 -quality 80 -define webp:method=6 \
       frontend/src/assets/logo.webp'
  ```

- **Texts.** The texts of the interface are in `frontend/src/i18n/ui_texts.ts`, Slovenian and
  English together. Never copy a diagnostic text there: it comes from `GET /api/messages`.

## Browser tests

`frontend/e2e/` has end-to-end tests: Chromium drives the real page against the real static
`taxbroker_server` (the binary of `scripts/build.sh prod`, frontend embedded). They check what the
unit tests cannot: the login, the form, every question screen, the results and the downloads.
`playwright-core` is used as a library from Vitest (its own config, `vitest.e2e.config.ts`), so
`npm test` never starts a browser. Chromium is the Alpine package in a separate Docker stage
(`e2e`), because Playwright's own Firefox and WebKit builds need glibc.

```sh
scripts/build.sh e2e-image      # once: the dev image plus Chromium (needs the dev image)
scripts/e2e.sh                  # builds the production image and installs the packages, then runs the tests
scripts/e2e.sh --reuse-build    # uses build/static and frontend/node_modules as they are
scripts/e2e.sh "E5"             # only the tests whose name matches (Vitest -t)
```

The `e2e` image is built on the local dev image and keeps that base: run `scripts/build.sh e2e-image`
again after `scripts/build.sh image`.

- **One server per scenario.** The server keeps the answers of a session for the next run (a new
  run is a restart), so every scenario starts its own server, with its own empty log and profile
  folders, and logs in once with the printed link (it works once). One Chromium serves a file.
- **Inputs.** The year walk-throughs load the files of `tests/test_data/manual/` and answer as its
  README says, so the tests keep the README true: change the files and the tests together. Small
  cases write their CSV inside the test; a renamed or edited copy of a manual file is made in the
  test too (`renamed`, `edited` in `support/files.ts`).
- **Limits** (`limits.e2e.ts`). The upload limits are tested at the real numbers: 32 and 33
  files, and a file of exactly 100 MiB (104,857,600 bytes) and one byte more, which the page
  refuses and the server refuses with 413 when the page check is bypassed. The large files are
  written to a new folder in the system temp folder by `tradeRepublicFileOfSize` (header and
  deposit rows with unique IDs, padded to the size) and deleted in a `finally`; the repository
  never holds them. Writing, uploading and reading 100 MiB takes about 2 s and the server peaks
  at about 400 MB, so these tests run in every `Browser tests` run.
- **No polling.** `quality.e2e.ts` (F15) counts the requests of the page while it waits on a
  question and on a finished result: there must be none, so the page never polls.
- **Selectors** are roles and the visible Slovenian texts of `ui_texts.ts` (a question by its
  title, a form by its code). The answer words of a question (`other_activity`,
  `exclude_failed_instruments`) are the `value` of its radio buttons. The page has no test
  attributes. A failed test saves a screenshot to the ignored `runtime/e2e/`.
- **Debugging.** Print `await page.locator("main:not([hidden])").ariaSnapshot()` to see what the
  page offers. A page in the background does not draw: call `bringToFront()` before acting on it.

## Release package (Linux)

`packaging/linux/` and `docker/Dockerfile` (stage `package`) make three Linux x86-64 packages from
the two static binaries of the production image, plus the SBOM and `SHA256SUMS`:

```sh
scripts/package.sh                      # makes the five files in build/package
scripts/smoke_package.sh build/package  # checks them (Docker, curl and tar are needed)
```

The output is always in `build/package/` of the checkout (the folder is emptied at every run;
`build/` is ignored by git). The packages are of the CPU of the computer that runs the script (the
image is built there, natively; no emulation). After a run it holds exactly these five files,
with the version of `CMakeLists.txt` in the names:

```text
build/package/taxbroker-2.0.0-linux-x86_64.tar.gz
build/package/taxbroker_2.0.0_amd64.deb
build/package/TaxBrokerReport-2.0.0-x86_64.AppImage
build/package/taxbroker-2.0.0-linux-x86_64.cdx.json
build/package/SHA256SUMS
```

On an arm64 computer (for example the `ubuntu-24.04-arm` runner) the names are
`taxbroker-2.0.0-linux-aarch64.tar.gz`, `taxbroker_2.0.0_arm64.deb` and
`TaxBrokerReport-2.0.0-aarch64.AppImage`; the AppImage runtime of the matching CPU is downloaded
(its SHA-256 for each CPU is in the Dockerfile).

To try the result by hand, for example `sudo apt install ./build/package/taxbroker_2.0.0_amd64.deb`
or `chmod +x build/package/TaxBrokerReport-2.0.0-x86_64.AppImage`, then run it. The script prints
the folder listing when it ends.

- **Contents.** The tar.gz is one folder (`taxbroker`, `taxbroker_server`, `LICENSE`,
  `THIRD_PARTY_NOTICES.txt`, `README.txt`). The `.deb` puts the programs, the licence files and
  the notices in `/usr/lib/taxbroker/`, links in `/usr/bin/`, a menu entry, a 256 x 256 icon and a
  `copyright` file; it has no maintainer script and no `Depends` (the programs are static). The
  AppImage is the type 2 runtime (a numbered release, downloaded once in the Dockerfile and checked
  by SHA-256; `APPIMAGE_RUNTIME_NOTICES.txt` lists its licences) followed by a SquashFS image of
  the AppDir; `AppRun` starts the server without arguments and the command line with arguments.
  No tool of the AppImage project that needs glibc is used. The disclaimer is in the `README.txt`
  of the tar.gz and the AppImage, in the `copyright` file and the description of the `.deb`, and
  on the start-failure page. The XSD files are not shipped (only the tests use them).
- **Reproducible.** The time of every file is the time of the last commit (`SOURCE_DATE_EPOCH`),
  the owner is root, the order is sorted, gzip stores no name. `make_packages.sh` runs in a new
  container at every `scripts/package.sh`, so two runs on the same commit give the same
  `SHA256SUMS`; the binaries come from the cached builder stage, so a new compile of the same
  source may still differ in the binary.
- **Smoke check.** `scripts/smoke_package.sh` uses a new `HOME` and runtime folder outside the
  checkout and a fake `xdg-open` first in `PATH`, so no browser opens. It checks the sums, the tar
  entries and modes, the `.deb` in a clean `ubuntu:24.04` container without network (pinned by
  digest; install, `--version`, the report against the golden Doh-KDVP file, the menu entry,
  removal), the AppImage in the same container (extract and run, no FUSE), and the server of the
  tar.gz and the AppImage (start, the page and the three assets, SIGHUP, SIGTERM, exit code 0, the
  launch file gone). The menu entry is validated by `desktop-file-validate` while the packages
  are made.
- **CI.** All packages are built and checked by their own workflow,
  `.github/workflows/production.yml` (`Production`). It runs on every pull request and every push
  to `main`, next to `CI`, and can be started by hand on any branch (Actions, `Production`, `Run
  workflow`); the release workflow calls it too. Its checks are named `Production image
  (<platform>)` and `Browser tests / Chromium` (the file `browser-tests.yml`, called after the Linux jobs). One run page lists the five package artifacts (30 days, every run, pull requests too):
  `taxbroker-linux-x86_64-<commit>`, `taxbroker-linux-aarch64-<commit>`,
  `taxbroker-windows-x86_64-<commit>`, `taxbroker-macos-arm64-<commit>` and
  `taxbroker-macos-x86_64-<commit>`, each with its `SHA256SUMS`. The tests and packages of each
  platform:

  | Job | Linux x86-64 | Linux arm64 | Windows x86-64 | macOS arm64 | macOS x86-64 |
  | --- | --- | --- | --- | --- | --- |
  | Debug build, unit and boundary tests | `Tests / Required tests` (unit), `Development build` (boundary) | no | `Native / Development build (Windows x86_64)` | `Native / Development build (macOS arm64)` | `Native / Development build (macOS x86_64)` |
  | Integration tests (Debug) | `Tests / Required tests` | no | `Native / Development build (Windows x86_64)` | `Native / Development build (macOS arm64)` | `Native / Development build (macOS x86_64)` |
  | Release build, unit and integration tests | `Production image (Linux x86_64)` | `Production image (Linux arm64)` | `Production image (Windows x86_64)` | `Production image (macOS arm64)` | `Production image (macOS x86_64)` |
  | Package, smoke test, artifact | `Production image (Linux x86_64)` | `Production image (Linux arm64)` | `Production image (Windows x86_64)` | `Production image (macOS arm64)` | `Production image (macOS x86_64)` |
  | Parse pool measurement (by hand) | `scripts/profile.sh` (Docker) | no | `Parse pool (Windows x86_64)` | `Parse pool (macOS arm64)` | `Parse pool (macOS x86_64)` |

  The Windows and macOS `Development build` and `Production image` jobs run the integration tests
  without the server suites (`ServerTest`, `ServerRunTest`, `ServerStopTest`): those are built on
  Linux only (POSIX headers; they put the launch file, the log and the profile in a test folder
  through the XDG variables, which macOS ignores and Windows replaces by the system's folder).
  Valgrind, fuzzing, coverage, Cppcheck, the format check and the browser tests (Chromium against
  the Linux x86-64 server) run on Linux x86-64 only. The job names above are kept stable, so a
  ruleset can name them as required checks.
- **Linux jobs.** The job `linux` of `production.yml` runs on `ubuntu-latest`
  (`Production image (Linux x86_64)`) and `ubuntu-24.04-arm` (`Production image (Linux arm64)`).
  Each builds the production image,
  checks the hardening of the programs (`file`, `readelf`), runs the unit and integration tests on
  the Release build (`scripts/build.sh release-tests`: the Dockerfile stage `release-tests`, the
  optimized code with the hardening options and the real frontend, which the Debug jobs do not
  test), makes the packages with `scripts/package.sh` and checks them with
  `scripts/smoke_package.sh`. The static binaries for the browser tests are x86-64 only; the
  `Browser tests / Chromium` job of `Production` waits for the two Linux jobs, not for Windows and macOS,
  and builds the dev image and the browser test image itself (`CI` does not share its dev image
  with another workflow). There is no Debug build on Linux arm64: its Release build runs the same unit and integration tests.
- **Windows and macOS packages.** The job `Frontend files` (`frontend`) builds the four
  frontend files with the Dockerfile stage `frontend-dist`; the job `Check for related changes`
  (`changes`) skips the Windows and macOS jobs in a pull request that changes only `docs/` or
  Markdown files (a `frontend/` change runs them: the packages embed the frontend). Then one job
  per package (job `native`: `windows-2022` x86-64, `macos-26` arm64, `macos-15-intel` x86-64;
  the Intel label is the last Intel image GitHub offers, retired in 2027, one field of the matrix)
  builds Release
  with vcpkg and no cache, runs the unit, boundary and integration tests on that Release build,
  checks the programs (Windows: `dumpbin` for Control Flow Guard, CET, ASLR and no dependency on
  the C runtime DLLs; macOS: `minos 11.0`, the CPU with `lipo`, only system libraries with
  `otool -L`, no link warning about a newer macOS version; both: no build machine folder in the
  programs), makes the package (`packaging/windows/make_package.sh`: one zip with the two `.exe`,
  the licence, the notices and the README; `packaging/macos/make_package.sh`:
  `TaxBrokerReport.app` signed ad hoc in a `.dmg` with a link to Applications), checks it with
  `scripts/smoke_native_package.sh` (the files, `--version`, the report against the golden
  Doh-KDVP file, the server with the real frontend, the login, the Quit request and exit code 0;
  macOS also the signature, the property list and a stop by SIGTERM) and uploads it with its
  `SHA256SUMS`. The Release build sets `_MSVC_STL_HARDENING` (Visual Studio 2022 17.14 or newer is
  required), the libc++ fast hardening mode, `/Brepro` and the path maps that keep the build
  folders out of the programs. The Windows programs carry an icon and version information
  (`resources/windows/`), the app has the bundle id `io.github.thecodefighter.taxbrokerreport` and
  the minimum macOS 11.0. The packages of a pull request or of `main` are never signed (no secrets
  in those workflows); only `release.yml` signs the Windows programs (see "Release" and
  `docs/developer/development/code_signing.md`). The README of each package tells how to open the first start.
- **Release.** The steps of a release (version, changelogs, checks, tag, publishing) are in
  [release.md](release.md). `.github/workflows/release.yml` runs on a pushed tag `v<version>`: it checks that
  the tag is `v` plus the version of `CMakeLists.txt`, then runs the whole CI and the `Production`
  workflow in parallel (both `workflow_call`; the coverage jobs run on pull requests only), and
  makes a draft GitHub Release from the packages that `Production` built and checked: nine package files (Linux
  x86-64 and arm64: tar.gz, deb, AppImage each; the Windows zip; the two macOS dmg files), five
  SBOM files (one per platform) and one `SHA256SUMS` over the 14, written after every artifact's
  own sums were checked. The notes are the section of the version in `CHANGELOG.md` and
  `CHANGELOG.sl.md` (`scripts/release_notes.sh`, tested by `tests/scripts/release_notes_test.sh`) and
  a fixed text; a missing section fails the job, and a `(beta)` heading makes it a pre-release. The
  workflow publishes nothing: the maintainer publishes the draft in GitHub. The artifact download drops the
  executable bit of the AppImage, so the README tells users to `chmod +x` it.
- **Code signing (Windows).** The job `sign-windows` of `release.yml` runs after `ci` and
  `production`, only when the repository variable `SIGN_WINDOWS` is `true` (a job `if` cannot read
  an environment variable). It has the environment `release` and is the only job that reads
  `secrets.SIGNPATH_API_TOKEN` (and the variables `SIGNPATH_ORGANIZATION_ID` and
  `SIGNPATH_PROJECT_SLUG`). It uploads the zip, submits it to SignPath (signing policy
  `release-signing` for a tag, `test-signing` for a manual trial, manual approval, artifact configuration in
  `packaging/windows/signpath-artifact-configuration.xml`), checks the signed zip with
  `scripts/smoke_native_package.sh --signed` (both `.exe` Authenticode `Valid`, signer SignPath
  Foundation; `--signed-test` for the trial: a signature with a signer, status not checked) and uploads it with new sums (`signed-taxbroker-windows-x86_64-<commit>`). `attest`
  then uses that folder in place of the unsigned one, so the release `SHA256SUMS` and the
  attestations are of the signed zip; the names and the 15 files do not change. A skipped job (switch
  off) lets the release go through with the zip as built, and the notes say it is unsigned; a failed
  one stops it. macOS stays signed ad hoc (no paid Apple membership) and Linux is not signed.
  **Trial run:** start `Release` by hand (Actions, "Run workflow", branch `main`). It builds,
  signs with the test certificate (policy `test-signing`) and checks the zip, and keeps `signed-taxbroker-windows-x86_64-<commit>` for 3 days; it
  checks no tag and attests and drafts nothing. SignPath Foundation turned the project down on 2026-11-30 (not enough public visibility), so
  `SIGN_WINDOWS` stays unset, the Windows zip ships unsigned and the README texts and the user guide
  say so. A tag does not wait for the switch. Do the trial and set `SIGN_WINDOWS` only after a new
  application (or a paid plan) is approved, and then change those texts back.
  **Settings by hand (GitHub and SignPath):**
  1. Settings, Rules, Rulesets: "Release tags" for the tags `v*`: restrict creations, updates and
     deletions, block force pushes; bypass: the repository admin role only.
  2. Settings, Environments, `release`: required reviewer the maintainer; deployment branches and
     tags: `v*` and `main`; secret `SIGNPATH_API_TOKEN`; variables `SIGNPATH_ORGANIZATION_ID` and
     `SIGNPATH_PROJECT_SLUG`. The variable `SIGN_WINDOWS` (`true`) is a repository variable, set
     only once SignPath has approved (not yet).
  3. Settings, General, Releases: "Enable release immutability".
  4. SignPath: the application (repository URL, MIT licence, `docs/developer/development/code_signing.md` as the
     code-signing policy page, MFA on GitHub and SignPath), the project, the artifact
     configuration, the signing policies `release-signing` and `test-signing`, both with manual approval, and
     the GitHub trusted build system.
- **Supply chain.** Every download of a build is pinned by a hash that cannot move: the Alpine
  base image by the digest of its multi-arch index (every `FROM` in `docker/Dockerfile`;
  Dependabot raises the tag and the digest together), spdlog, csv-parser, nlohmann_json, pugixml
  and GoogleTest by `URL` + `URL_HASH` (the library versions and hashes are variables at the top
  of the dependency part of `CMakeLists.txt`), lcov and the AppImage runtime by SHA-256 in the
  Dockerfile. The CMake configure writes the SBOM (CycloneDX 1.6, `packaging/sbom.cdx.json.in`,
  `taxbroker.cdx.json` in the build folder; no timestamp or serial number, so it is reproducible):
  the libraries with versions, licences and hashes, and the musl and GCC runtime (Linux) or the
  static Microsoft runtime (Windows). It ships next to each package as
  `taxbroker-<version>-<platform>.cdx.json` and is in that platform's `SHA256SUMS`.
  `scripts/check_sbom.sh` (needs `jq`; tested by `tests/scripts/sbom_check_test.sh`) runs in every
  `Production` job and compares the SBOM with `THIRD_PARTY_NOTICES.txt`, so a changed library
  version must be changed in the notices, the CMake variable and the script's table together. On
  a tag, the `attest` job of `release.yml` (the only job with `id-token`, `attestations` and
  `artifact-metadata` write permissions; it runs no built code) attests the provenance of all 14
  files and the SBOM of each platform on its packages (`actions/attest`); the draft is made from
  the files it attested. `gh attestation verify <file> --repo TheCodeFighter/TaxBrokerReport`
  checks one. Pull request and `main` runs make no attestation.
- **The server stops** by itself (3 minutes without a login, 60 minutes without use, 10 seconds
  after the last browser tab closed; the last one only for a native start, not in Docker), from the
  "Quit the program" button (`POST /api/quit`), and on SIGINT, SIGTERM and SIGHUP; see R21 and R22
  in `docs/developer/architecture/architecture.md`.

## Static analysis

Run Cppcheck against all active project-owned C++ source and header files:

```sh
scripts/cppcheck.sh
```

The analysis uses CMake's compile database to cover `src/`, `tests/`, `tools/`, and all headers they
include. It also checks every header in `include/` and `src/` directly so currently unreferenced
headers are not missed. Third-party dependencies are intentionally excluded. Cppcheck findings
fail the `Cppcheck` job of the `CI` workflow.

The script configures `build/cppcheck` from scratch to create the compile database. With
`scripts/cppcheck.sh --reuse-build` it uses the compile database of the existing `build/dev`
instead, as the CI job does.

## API docs

`scripts/doxygen.sh` builds the API documentation of `include/` and `src/` with Doxygen inside the
development container (settings: `docs/developer/doxygen/Doxyfile`; nothing is compiled):

```sh
scripts/doxygen.sh           # HTML in build/doxygen/html, warnings in build/doxygen/warnings.txt
scripts/doxygen.sh --check   # also fails when a file of include/ has a warning
```

The comments are plain sentences; the first sentence is the short description. A declaration
(function, class, struct, enum, enum value, member) is described with `///` directly above it, or
with a trailing `///<` on the same line for an enum value or a member. A member or enum value
gets a comment only when it says more than its name and type (a unit or scale, what none means, a
rule). `/** */` is not used, and `//` stays for notes inside a function body. A public class,
function or enum in `include/taxbroker/` without a comment is a warning, and the `Doxygen` job of
`checks.yml` fails on it; a member or enum value without a comment is not. The warnings of `src/`
are listed but do not fail the check.

## Memory checks

Run every C++ executable under Valgrind inside the development container:

```sh
scripts/valgrind.sh
```

The script builds `build/dev` from scratch and runs the unit tests, integration tests, backend
server, and the Trade Republic and exact-arithmetic dump tools from that one build. The dump tools
use synthetic test data. Valgrind reports invalid memory access and fails on definite or indirect
memory leaks. Each test executable is started once to avoid Valgrind startup overhead for every
test discovered by CTest. With `scripts/valgrind.sh --reuse-build` it runs the existing `build/dev`
as it is and compiles nothing.

Some unit tests make a large allocation fail on purpose to check the out-of-memory errors. They use
a hook that replaces the global `operator new` of the test binary
(`tests/support/large_allocation_hook.hpp`). Valgrind replaces `operator new` of the binary with
its own, so in the normal Valgrind run the hook never runs: these tests probe for it and skip. A
second, short unit test run of `--part regular` starts the same binary with
`--soname-synonyms=somalloc=nouserintercepts`, which leaves the binary's own `operator new` alone,
and runs only these tests, selected by `RunningOutOfMemory` or `AllocationHook` in their names.
That run sets `TBR_REQUIRE_ALLOCATION_HOOK=1`, so a test that cannot use the hook fails instead of
skipping. Leaks and invalid memory access are checked in both runs; only a `new` freed with
`free()` goes unreported in those tests. A new test with the hook starts with
`SKIP_IF_ALLOCATION_HOOK_IS_UNAVAILABLE();` and has one of the two words in its name.

Unit test suites named `*LargeInputTest` read inputs of several megabytes (today an 11 MB and a
21 MB ECB rate file) and take minutes under Valgrind. Each belongs to one part of
`scripts/valgrind.sh`:

| Part | Suite | Related files (besides the shared ones) |
| --- | --- | --- |
| `csv` | `CsvTextReaderLargeInputTest` | `tests/unit/csv_text_reader_test.cpp` |
| `ecb` | `EcbRateFileLargeInputTest` | the ECB rate loader and its header, `resources/ecb/`, the message table, `tests/unit/ecb_rate_file_test.cpp` |
| `reference` | `ReferenceDataLargeInputTest` | the reference loader and its header, `resources/reference/`, the message table, `tests/unit/reference_catalogue_test.cpp` |
| `messages` | `DiagnosticMessagesLargeInputTest` | the message table, `resources/i18n/`, `tests/unit/diagnostic_messages_test.cpp` |

`--part regular` runs everything except every `*LargeInputTest` suite, so a new large test cannot
slip into it. `--part csv|ecb|reference|messages` runs only that suite, and `--part all` (the
default) runs all of it. A test with a large input goes into a `*LargeInputTest` suite and into
one part in `large_suite_of_part` of the script.

The `Valgrind` job of the `CI` workflow runs `--part regular` for pull requests and after changes
reach `main`, on the build that the `Development build` job made. The `Valgrind (<part>)` jobs
run one large-input part each on every push to `main`. A pull request runs a part only when it
changes a file of that part, the CSV reader, a `CMakeLists.txt`, `docker/`, the Valgrind script
or the CI workflow. These jobs are not required checks.

## Performance

Measure a `report` run with:

```sh
scripts/profile.sh
```

The script builds `build/profile` from scratch (a static Release build with symbols, only the
`taxbroker` executable), runs each workload five times for the wall time (median) and the peak
memory, and once under Callgrind for the instruction count (`Ir`) and the cost of each stage. The
instruction count is the number to compare between two changes: it varies by well under 0.01%,
while times on a shared machine do not. Everything is written to the ignored
`runtime/profile/<workload>/` (`large_<rows>/` for the large workload): `time.txt`, `stages.txt`
(the stage table), `top.txt` (the 15 most expensive functions, inclusive and exclusive),
`callgrind.out` and the generated forms in `out/`. `--reuse-build` keeps `build/profile`,
`--no-callgrind` skips the Callgrind run, `--runs N` sets the timing runs. `--cpus N` runs the
measuring container on the first N CPUs only (a Docker CPU set, folder suffix `_cpus<N>`): the
app never starts more parse workers than the CPUs it may use. The default parse worker limit is
1, so `--cpus` changes nothing until the limit is raised. `--parse-workers N` (1 to 16) sets the
limit for the measured runs through `TBR_PARSE_WORKERS` (folder suffix `_workers<N>`).

The variable `TBR_PARSE_WORKERS` works on every run of `taxbroker` and `taxbroker_server`, with no
rebuild: a whole number from 1 to 16 (decimal digits only) is the most files parsed at the same
time. Not set or empty keeps the default; any other value keeps the default and logs one warning
that names the variable and never the value. Each run logs one line with the counts
(`Stage parse: workers <used> of limit <limit>, files <n>`); the workers used are also bounded by
the file count and the hardware threads.

Workloads (all for the year 2024):

| Workload | Input |
| --- | --- |
| `synthetic` | the files of `scripts/report.sh --synthetic` (14 events, one answer) |
| `mixed` | the eight manual files of `tests/test_data/manual/` (4 Trade Republic and 4 Interactive Brokers, 210 events), answered as their README says (13 calculations) |
| `large` | a generated Trade Republic export, `--rows N` (default 50,000): 20 rows for each weekday, ending on 2024-12-31, buys, sales, dividends and interest; only the years before 2024 grow with `N` |
| `multi` | `--files N` (default 4) generated Trade Republic exports of `--rows N` rows each, like `large`, each with its own instruments and transaction IDs (not part of `all`) |
| `custom` | your own files: `--trade-republic`, `--ibkr`, `--taxpayer`, `--year`, `--no-input` |

Numbers of the first measurement (one development machine, musl, static; instructions in millions):

| Workload | Wall before | Wall after | Peak memory | Instructions before | Instructions after |
| --- | ---: | ---: | ---: | ---: | ---: |
| `synthetic` | 11 ms | 10 ms | 10.6 MB | 75.2 | 34.0 |
| `mixed` | 41 ms | 36 ms | 18.1 MB | 237.6 | 148.1 |
| `large`, 5,000 rows | 73 ms | 60 ms | 22.3 MB | 496.2 | 337.0 |
| `large`, 50,000 rows | 593 ms | 456 ms | 134.1 MB | 3,395.2 | 2,131.2 |

The generated forms were identical before and after (`cmp` on the `mixed` and 50,000-row output).
Going from 5,000 to 50,000 rows, the instructions grow 6.3 times, the parse and merge stages
about 10 times, so nothing grows faster than the input.

Where the instructions go now:

- **Built-in ECB rates:** every run scans the ten built-in files (85,000 rows) once, 20 M
  instructions, to know each year's first and last date and its row count (59% of `synthetic`).
  The first lookup of a year parses it, about 14 M for each year a run uses. A precomputed
  summary of the files would remove the scan.
- **Trade Republic rows:** about 16,000 instructions for each row (CSV reading, a read of each
  field, the number reader).
- **Merge:** about 13,000 instructions for each event (ordering and the duplicate check).
- **Every answer to a question is a new calculation** of the whole report, about 7 M
  instructions each in `mixed`.
- Reference files (4.4 M), the logger set-up (0.8 M) and writing the output files (0.01 M) are
  small.

Sequential parse against the parse pool, measured with a worker limit of 4 (the first default of
the pool; the default on Linux is now 1, which is the `--cpus 1` column). Median of 5 runs, three rounds
for `multi`; 16 CPUs; "parse and merge" is the time of that stage in the run log:

| Workload | `--cpus 1` wall | Pool wall | `--cpus 1` parse and merge | Pool parse and merge | Peak memory |
| --- | ---: | ---: | ---: | ---: | ---: |
| `mixed` (8 small files) | 35 ms | 34 ms | 3 ms | 2 ms | 18.3 MB |
| `large`, 50,000 rows (1 file) | 443 ms | 448 ms | 300 ms | 304 ms | 134.4 MB |
| `multi`, 4 files of 50,000 rows | 2,032 to 2,054 ms | 2,254 to 2,434 ms | 1,368 to 1,382 ms | 1,577 to 1,691 ms | 504.8 MB |

The forms are byte-identical in both modes and to the build before the pool. Small files and a
single file cost the same in both modes. Four large files are parsed about 15% slower on the pool
than one after the other (also with `--cpus 4`: 2,400 to 2,482 ms), so on this build the pool
gives no gain, which is why the default limit is 1. The cause is not measured; a likely one
is that the parsers allocate memory at the same time and the musl allocator serialises them. The
limit stays 1 on Linux because real exports are small.

Windows and macOS (system allocators) are measured by the workflow `Parse pool (native
measurement)` (`.github/workflows/parse-pool.yml`, script `scripts/parse_pool_measure.sh`). It
builds `taxbroker` in Release on `windows-2022`, `macos-26` (Apple Silicon) and `macos-15-intel`
(Intel), generates 4 files of 50,000 rows (`scripts/profile_input.sh`, the same data as the
`multi` workload), and runs the same report
with `TBR_PARSE_WORKERS=1` and `=4` one after the other in every pair of runs, 5 pairs in each of
3 rounds. It writes the median of each mode and round, their ratio (workers 4 / workers 1) and
`forms identical: yes|no` (every written file compared byte by byte) to the job summary, and
fails when a run fails or a form differs. Start it by hand (Actions, `Parse pool (native
measurement)`, `Run workflow`, optional files, rows and runs) or locally on a built program:

```sh
scripts/parse_pool_measure.sh --bin build/static/taxbroker --out runtime/parse_pool
```

A platform gets a default limit of 4 only when the pool is faster in all three rounds (ratio
below 0.9) and the forms are identical; otherwise it stays 1. Measured on the CI runners
(4 files of 50,000 rows, Release, median of 5 runs per mode and round; the time is the whole
`report` run):

| Platform | CPUs | Round | 1 worker | 4 workers | Ratio 4 / 1 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Windows (`windows-2022`, x86-64) | 4 | 1 | 2,298 ms | 1,926 ms | 0.838 |
| Windows | 4 | 2 | 2,282 ms | 1,908 ms | 0.836 |
| Windows | 4 | 3 | 2,267 ms | 1,923 ms | 0.848 |
| macOS (`macos-26`, arm64) | 3 | 1 | 1,211 ms | 1,167 ms | 0.964 |
| macOS | 3 | 2 | 1,541 ms | 1,618 ms | 1.050 |
| macOS | 3 | 3 | 1,618 ms | 1,485 ms | 0.918 |

The forms were identical on both. Windows is about 16% faster on the pool in every round, so its
default limit is 4. On macOS the pool is at best 8% faster and slower in round 2, and the rounds
differ by up to a third among themselves, so the gain is smaller than the noise of the runner: its
default stays 1, as on Linux.

macOS on Intel (`macos-15-intel`) is measured by the same workflow (job `Parse pool (macOS
x86_64)`), but no run is in the table yet: its default stays 1 (the macOS default) until the three rounds
show a faster pool.

`ParseModeEquivalenceTest` (the whole application on the manual test files, once per parse mode)
is its own program, `taxbroker_parse_mode_tests`, so the native Windows and macOS jobs build and
run it without the Linux-only server suites.

Under Valgrind a run is about 40 to 60 times slower. The built-in rates are scanned and parsed
once per process, so a command-line run pays the scan every time, while a test program that
calls the command line hundreds of times pays it once.

## Native builds (Windows and macOS)

Development stays in Docker on every host: the scripts run the Linux dev image, also under Docker
Desktop on Windows and macOS. There is no native build script. Native builds exist only in CI.
Docker compiles only the Linux code, so the Windows and macOS branches (the secure private file,
`BCryptGenRandom`, `getentropy`) and MSVC itself would never be built without them.

The `Development build (Windows x86_64)`, `Development build (macOS arm64)` and `Development build
(macOS x86_64)` jobs of `native.yml` build the backend without
Docker and run the tests. The runner labels are fixed (`windows-2022` with MSVC, `macos-26` with
AppleClang on arm64) and are raised by hand: a `latest` label moves to a new image without notice.

- **Dependencies:** `vcpkg.json` lists Boost (headers, Asio, Beast, Multiprecision) and libxml2
  (tests only, without its default features). vcpkg itself is fetched at the commit that
  `builtin-baseline` names (one commit, no history) and bootstrapped, so the versions do not move
  with the runner image. spdlog, csv-parser, nlohmann_json, pugixml and GoogleTest come from
  `FetchContent`, as in Docker. To raise the vcpkg baseline, change `builtin-baseline` in
  `vcpkg.json` only; the jobs read it from there.
- **Cache:** the built vcpkg packages are cached per runner image, triplet, vcpkg commit and
  `vcpkg.json` and the overlay triplets; there is no fallback to an older key. The fetch of vcpkg
  and the optional cache are one composite action, `.github/actions/vcpkg-setup`, which the
  release package jobs use without the cache.
- **Triplets:** `x64-windows-static` (the static C runtime, `/MT`, as the release is built) and
  `arm64-osx` (and `x64-osx` for the Intel package). The macOS triplets are our own copies in
  `cmake/vcpkg-triplets/` (passed as `VCPKG_OVERLAY_TRIPLETS`) with the deployment target 11.0, so
  the vcpkg libraries are built for the same macOS version as the programs. `macos-26` is arm64
  only.
- **Build:** a Debug build in `build/native` of `taxbroker_unit_tests`, `taxbroker` and
  `taxbroker_server`. Windows uses the Visual Studio 17 2022 generator, macOS the default one.
  `CMAKE_REQUIRE_FIND_PACKAGE_LibXml2=ON` makes a missing libxml2 fail the job, so the XSD tests
  never skip silently. MSVC builds with `/W4 /WX /utf-8 /sdl /guard:cf`, links with `/guard:cf
  /CETCOMPAT /DEPENDENTLOADFLAG:0x800`, and macOS with deployment target 11.0, the same settings
  the release will use.
- **Tests:** `ctest -L '^unit$'` and `-L '^boundary$'`, each test with `--timeout 120`, and
  `TBR_REQUIRE_ALLOCATION_HOOK=1` (the out-of-memory tests fail instead of skipping when the
  allocation hook does not run). Integration tests, Valgrind, Cppcheck, coverage and the format
  check stay Linux only.
- **Programs:** `taxbroker --version` and `taxbroker_server --version` must exit with 0. On
  Windows `dumpbin` must show Control Flow Guard and CET compatibility, on macOS `otool` must show
  `minos 11.0`.
- **Skips:** a pull request that changes only `frontend/`, `docs/` or Markdown files skips the
  steps (the job still passes). A push to `main` and the release workflow always run every step.
- **Line ends:** `.gitattributes` has `* -text`, so Git never changes a line end: a Windows
  checkout would otherwise turn every file into CRLF and change the embedded resources and the
  golden files.

### Tests that are skipped natively

A test that checks Linux-only behaviour is skipped with a reason that starts with
`Not built yet:` (browser opening and the rest of that work). The per-platform folders are built
and tested on every platform. `grep -rn '"Not built yet:' tests` lists them. A mode or link check is never
skipped: on Windows the same rules are checked on the access list, the owner, symbolic links and
junctions (`tests/unit/windows_private_file_test.cpp`).

| Test | Where | Reason |
| --- | --- | --- |
| `StateFolderTest.FolderWhoseModeCannotBeChangedIsRefused...` | Windows, macOS | the test needs procfs, which exists on Linux only |
| `ReportCommandTest` (three "file that cannot be read" tests) | Windows | a file mode of none does not stop the owner from reading on Windows, so the test cannot make an unreadable file |
| `WindowsPrivateFileTest` symbolic link tests, `WindowsPrivateFolderTest` owner tests | Windows | only when the runner may not make a symbolic link or set another owner |

The POSIX mode and symbolic link tests of the profile store, the launch file and the state folder
are built on Linux and macOS only; their Windows counterparts (access list, owner, link, junction)
are in `tests/unit/windows_private_file_test.cpp`.

The out-of-memory tests run natively with `TBR_REQUIRE_ALLOCATION_HOOK=1`; a platform whose
allocation hook cannot work gets a listed `Not built yet:` skip instead of a silent one.

### Folders, file names and the Windows manifest

- **Folders:** Linux uses the XDG folders, macOS `~/Library/Application Support/TaxBrokerReport/`
  (from `HOME`), Windows `%LOCALAPPDATA%\TaxBrokerReport\` from `SHGetKnownFolderPath`. The tests of
  the Linux XDG rules run on Linux (and the POSIX ones on macOS), and each platform has its own
  tests with literal paths. On Windows no test writes through the real known folder: a test writes
  to an explicit file (`TBR_LOG_FILE`, `ProfileStore(file, location)`, `ServerConfig::mLaunchFile`)
  and the folder choice is tested by comparing paths. On macOS a test that writes uses a temporary
  `HOME`.
- **Server integration tests:** `ServerTest`, `ServerStopTest`, `ServerRunTest` and
  `ServerMixedRunTest` build and run on Linux only. They put the launch file, the log and the
  profile in a test folder through the XDG variables; macOS ignores them and Windows takes the
  folder from the system, which a test cannot change (`tests/CMakeLists.txt` adds the four files
  only on Linux). The native jobs build the unit tests, the other integration tests and the two
  programs; the opener, the socket handle and the console close have unit tests of their own
  there.
- **UTF-8:** `resources/windows/taxbroker.manifest` (the active code page UTF-8 and long paths) is
  linked into `taxbroker`, `taxbroker_server` and both test programs, so `argv`, `path::string()` and
  spdlog's file names are UTF-8 on Windows 10 version 1903 or newer. `utf8FromPath` and
  `pathFromUtf8` give the same bytes on every platform for file names. The Windows job checks that
  the shipped programs carry the manifest.
- **Console:** the command line switches the console to UTF-8 for the run and puts the old code
  pages back at the end (`ConsoleCodePage`). A Ctrl+C during a question ends the program without
  the restore, and the console stays in UTF-8.

### Known limits on Windows

- The server socket sets `SO_EXCLUSIVEADDRUSE`, so no other program can take its port. A port
  held that way cannot be bound again while connections accepted on it are still active: with a
  fixed `TBR_SERVER_PORT`, a quick restart may get "the port is in use" for a short time. The
  default port 0 picks a new port at every start.
- The profile file is put in place with `MoveFileExW`, which fails while another program (a virus
  scanner, the browser reading the launch file) holds the target open without delete sharing. The
  old file then stays, the temporary file is deleted, and the save reports an error: no data is
  lost.
- Closing the console window stops the server like Ctrl+C. Windows ends the process about 5
  seconds after the close event, whatever the handler does, so the server waits at most 4 seconds
  for its clean end (launch file removed, log shut down). Logoff and shutdown are not handled: Windows does not send them to a
  console program that loads `user32.dll`, and the shell opener loads it. The launch file then
  stays behind; its link no longer works, and the next start writes a new file.
- The GitHub Windows runner runs as an administrator, so no test runs as a standard user. That is
  checked by hand with `icacls` before the first Windows package.

### App window

The native server opens the app in an app window of a Chromium browser (`src/server/app_window.cpp`,
`docs/developer/architecture/architecture.md` R6) and falls back to a tab of the default browser. The CMake option
`TAXBROKER_APP_WINDOW` (default `ON`) selects it; `-DTAXBROKER_APP_WINDOW=OFF` builds the server
that opens only a tab, as `TAXBROKER_STATIC` selects a static link. Every script and CI job keeps
the default. The unit tests use fake browsers (scripts in a temporary `PATH`, a fake `open` on
macOS); the start of a real browser on Windows and macOS is checked by hand, as it opens a window.
`scripts/smoke_package.sh` puts a fake `google-chrome-stable` and a fake `xdg-settings` first in
`PATH`, so the real browsers of the computer never open.

### Known limits on every platform

- The app window needs Chrome, Edge, Brave or Chromium. With only Safari or Firefox (or a snap
  browser on Linux) the app opens a tab. The macOS Dock shows the browser's icon, not the logo.
- The app window gets its icon from a hidden file
  `<data home>/applications/<app_id>.desktop` (on Linux `~/.local/share/applications`) that the
  server writes at the start: the desktop takes the icon of a Wayland window from a file named
  like the window's `app_id` (`msedge-__run_user_1000_taxbroker_launch.html-Default` for Edge), not
  from the page. The id follows the browser and the path of the launch file; it is measured for
  Edge and unconfirmed for Chrome, Brave and Chromium. The file stays when the app is removed. The
  icon `taxbroker` comes from the deb package; a tar.gz start has none.
- A save in Chrome, Edge, Brave or Chromium asks where to put the file (the save dialog of the
  browser); an app window has no toolbar that would show a download. Any other browser saves in
  its download folder, and the page says so.
- The app window keeps a private browser profile in `<state folder>/browser` (on Linux
  `~/.local/state/taxbroker/browser`), tens of MB after some starts. It can be deleted while the
  app is closed.

- The launch file is a user-only file with the link token in it. A user who set `.html` files to
  open in an editor gets the page source in that editor, token included. The printed link is the
  way in; the user guide says so. No code can change it, as the file is the user's own.

## Docker on Windows and macOS hosts

The scripts run on the host and start the Linux dev image through Docker. A developer on Windows
or macOS uses Docker Desktop (Engine 28.0 or later: `run.sh` stops with an older one, because it
would publish the port to the local network).

- **macOS:** the scripts run with the `/bin/bash` 3.2 and the BSD tools of the system. No
  Homebrew bash or GNU tools are needed. `scripts/run.sh` opens the launch file with `open`.
- **Windows:** use WSL2 with Docker Desktop's WSL integration, and run the scripts in the WSL
  distribution. Clone the repository in the WSL file system (`~/...`), not under `/mnt/c`: the
  launch file with the one-time link is created with mode `0600`, and a Windows drive does not keep
  it (`run.sh` prints a warning there). `run.sh` opens the launch file with `wslview` (package
  `wslu`, optional) or else with `explorer.exe` and the Windows path from `wslpath -w`.
- **Linux:** `xdg-open`.
- With no opener found, `run.sh` prints "No browser opener found" and the one-time link stays in
  the server output; `--no-browser` does the same on purpose.

Host script rules, so that they stay portable: no `find -executable`, no `realpath -m` (use
`resolve_path` of `scripts/lib.sh`), no `nproc` on the host (use `host_cpu_count`), no `\+` in a
basic regular expression (use `grep -E`), and a list that can be empty is expanded as
`${list[@]+"${list[@]}"}` (an empty list is an error under `set -u` in bash 3.2).

`tests/scripts/host_scripts_test.sh` checks this without Docker: a fake repository, a fake
`docker` and fake openers. It runs in CI on `ubuntu-24.04` and on `macos-26` (job `Host scripts`,
only when `scripts/**`, `tests/scripts/**`, `docker/docker-compose.yml` or the CI workflow
change, and always on `main`). Locally: `bash tests/scripts/host_scripts_test.sh`. A real Docker
Desktop cannot run in CI, so the real image build, the browser opening and the loopback-only port are checked by hand
(`tmp/EXECUTION_PLAN.md`, line 6.6).

## Test suites

Unit and integration tests live in `tests/unit/` and `tests/integration/`, respectively, and use
separate executables. Every discovered CTest test has its corresponding `unit` or `integration`
label. Run both suites, one suite, or a filtered selection:

```sh
scripts/test.sh
scripts/test.sh --suite unit
scripts/test.sh --suite integration
scripts/test.sh --suite integration StatementMergerIntegrationTest
scripts/test.sh --suite boundary
```

`scripts/test.sh` builds `build/dev` from scratch first. Add `--reuse-build` (for example
`scripts/test.sh --reuse-build --suite unit`) to run the existing `build/dev` as it is without
compiling.

Inside the development container, `ctest --test-dir /workspace/build/dev -L unit` and
`ctest --test-dir /workspace/build/dev -L integration` select the same suites. CI runs them in
separate steps on the shared build, including integration tests after a unit-test failure when the
build was loaded. The **Required tests** check still requires both suites to pass. The two
`boundary` tests of the public API call `cmake --build` on a probe file, so CI runs them in the
build job, after the build tree is uploaded, where the tree is fresh.

### Property tests

Three unit test files check rules that must hold for any input, on 100 to 200 generated cases each:
`statement_merger_property_test.cpp` (the merge result does not depend on the order of the input
files), `fifo_basis_property_test.cpp` (allocated plus remaining basis is the original basis) and
`fifo_matcher_property_test.cpp` (stock never goes negative without an `incomplete_history` error).
The numbers come from a small generator with a fixed seed (`tests/support/property_random.hpp`), so
every run is the same. A failure prints the seed of its case; set `PROPERTY_SEED` in that file to
the printed seed and the failing case runs first. Each check is a function with its own tests that
feed it a result with a deliberately broken rule and expect a report, so a check that can no longer
fail is caught by the normal test run.

## Fuzzing

`scripts/fuzz.sh` fuzzes the Trade Republic parser (the default) and the Interactive Brokers
parser with libFuzzer (`tests/fuzz/`). It builds
`build/fuzz` from scratch with Clang, AddressSanitizer and UndefinedBehaviorSanitizer (the CMake
option `TAXBROKER_BUILD_FUZZERS`; that build has no unit tests), then runs the target in the
development container:

```sh
scripts/fuzz.sh                  # 60 seconds, fixed libFuzzer seed 1
scripts/fuzz.sh --seconds 600
scripts/fuzz.sh --replay runtime/fuzz/crash-<hash>
scripts/fuzz.sh --target ibkr        # the Interactive Brokers Flex Query XML parser
scripts/fuzz.sh --target multipart   # the multipart reader of the local server
scripts/fuzz.sh --target answers     # the JSON readers of the answer, delete and upload calls
scripts/fuzz.sh --target ecb         # the ECB rate file reader
scripts/fuzz.sh --target reference   # the payer, relief statement and broker payer files
scripts/fuzz.sh --target taxpayer    # the taxpayer JSON of the CLI file and the profile call
```

The two server targets take untrusted bytes from the browser; the last three read files the user
supplies. They are run by hand (the CI jobs fuzz the two parsers only); a crash or a sanitizer
report is the finding. `multipart` also stops when a part lies outside the body, a file part is
over the limit or there are more than 33 parts.
Replay a finding with the same `--target`.

A finding prints a `Replay with:` line for each saved input. `--replay` also takes the
`/workspace/runtime/fuzz/...` path that libFuzzer prints and an absolute path on the host.

Each input is parsed as a CSV file (Trade Republic) or as XML text (Interactive Brokers). The run
stops when one of these fails:

- the program crashes or a sanitizer reports an error;
- one input takes longer than 10 seconds (saved as `timeout-<hash>`);
- an accepted trade has a sign that disagrees with its side (`SELL` must have negative source units,
  `BUY` positive) or stores no positive units or amount;
- a record row has neither an event nor an error diagnostic. Cash rows that the parser ignores on
  purpose (card and transfer types) are the only exception, and the check gives up after a
  file-level error because the parser then discards the rows. In an Interactive Brokers file the
  rows are the `Trade`, `CashTransaction` and `CorporateAction` elements, found by the line of
  their start tag. The exceptions are the rows the parser counts in a file-level notice (not an
  execution, not a single booking, a currency conversion), the cash types that are not income,
  the cash dividend rows of corporate actions and crypto without an ISIN. A payment row (a
  dividend, a tax) counts as an event. Two rows on one line count once, so the check is weaker
  there; every seed has one row per line.

The Trade Republic seeds are the synthetic CSV files under `tests/test_data` and the small
one-row files in `tests/fuzz/seeds`: one for each kind of row, and one for each way the parser
rejects a row (a share or amount with the wrong sign, a record with the wrong field count, an
unknown or unsupported type, a missing datetime). A parser that stops rejecting one of them breaks a check on the first run;
the fuzzer's own changes then look for new cases around them. The Interactive Brokers seeds are
the synthetic XML files under `tests/test_data/ibkr` and 28 small files in
`tests/fuzz/ibkr_seeds` (one for each kind of row and each way a row is rejected), with the
dictionary `tests/fuzz/ibkr.dict`. New inputs are kept in
`runtime/fuzz/corpus` and a failing input in `runtime/fuzz/crash-<hash>` (the folder is ignored by
Git). The next local run starts from that kept corpus too, so two local runs differ even with seed
1; delete `runtime/fuzz/corpus` to start from the seeds only, as CI does. Never put a real export
in the seeds. The leak check of AddressSanitizer is off because it reports a leak at exit even for
an empty program on Alpine (musl); Valgrind covers leaks.

The two checks are in `tests/support/parser_checks.hpp` and read only the broker-neutral result.
The list of rows to account for is per broker: `trade_republic_rows_to_check.hpp` and
`ibkr_rows_to_check.hpp`, written out on purpose so that a change in a parser's own list shows as
a finding. Unit tests (`parser_checks_test.cpp`, `ibkr_rows_to_check_test.cpp`) feed them a wrong
result and the fixtures. The CI job `Fuzz (Trade Republic parser)` runs `scripts/fuzz.sh --seconds
240` in parallel with the other jobs and uploads a failing input as the artifact `fuzz-findings`;
`Fuzz (IBKR parser)` runs `scripts/fuzz.sh --target ibkr --seconds 240` and uploads
`fuzz-findings-ibkr`. Both are required checks. A failure on
an unrelated pull request is still a real parser bug (the run is time-bound, so a faster runner
tries more inputs): download the artifact, reproduce it with
`scripts/fuzz.sh [--target ibkr] --replay FILE` and fix the parser first, in its own pull
request.

## Debug tests in VS Code

Open this repository locally in VS Code, install Microsoft's **C/C++** extension, and use the
**Docker: debug unit tests** or **Docker: debug integration tests** profile. The build, GDB, and test
process all run inside the existing development Docker image. See the
[debugging guide](../debugging/debugging.md) for breakpoints, stepping, and inspecting variables.

## Test coverage

Run the test suite with coverage instrumentation inside the development container:

```sh
scripts/coverage.sh
```

Each run deletes `build/coverage` and builds it from scratch, so removed or stashed sources cannot
leak into the reports. The script needs the development image and never builds it.

The script keeps its instrumented build separate from the normal development build and writes:

- an HTML report to `coverage/html/index.html`;
- the machine-readable LCOV report to `coverage/lcov.info`;
- a short summary and exact line-coverage metrics to `coverage/summary.txt` and
  `coverage/metrics.env`.

The same reports are also written to `coverage/unit/` and `coverage/integration/` for each suite.
Counters are reset between suites, and all three reports use the same production-code denominator
(`include/` and `src/`, excluding tests and dependencies). Combined coverage is the union of covered
lines, not an average or sum of the two suite percentages.

The `Coverage (current)` and `Coverage (baseline)` jobs of the `CI` workflow measure the pull-request
commit and its exact base commit in parallel, and the `Coverage` job compares them. Its job
summary and pull-request comment show unit, integration, and combined coverage against the base.
All three HTML reports are available in one artifact. Only a decrease in combined coverage triggers
the existing warning; it does not currently block merging.

## Debug dumps

Parser warnings and errors intended for the local browser UI are not extracted from log text. Each
parse returns structured diagnostics, and the API layer can serialize them using the versioned JSON
contract documented in [architecture.md](../architecture/architecture.md). To inspect the current Trade
Republic parser output and diagnostics locally, run:

```sh
scripts/dump_tr_parse.sh
```

Generated debug files are written below `runtime/`, which is ignored by Git.

To inspect splits from a local Trade Republic export:

```sh
scripts/dump_exact_arithmetic.sh
# Or supply another repository-relative CSV:
scripts/dump_exact_arithmetic.sh tmp/another-export.csv
# After checking a split's CSV row and verified new/old share counts:
scripts/dump_exact_arithmetic.sh --split-row ROW NEW_SHARES OLD_SHARES
```

The default input is `tmp/TransactionExport.csv`; output stays in the ignored
`runtime/debug/exact_arithmetic.txt` and is also printed in the terminal. Only scripts, helpers and
synthetic fixtures are committed.
The dump shows only instruments with split rows: split dates and source rows, factor comparisons,
units before/after the split, and each open purchase lot's exact cost and readable price per unit.
Trades are read internally to reconstruct the position before each split; purchase and sale
transactions and unrelated instruments are not printed. TR's exported split quantity field is shown as evidence, not interpreted
as a verified ratio. The tool shows separate what-if previews for two readings of that field
(added units or total units after the action), plus an imaginary 1 new / 2 old comparison. These
previews do not change the inspected position or establish the real factor. Supply `--split-row` for a local preview; without it, the position after that
action remains unresolved. A trade in a foreign currency also stops this tool: it passes no rate
table, so it leaves the position unresolved. Only `taxbroker report` converts foreign trades.
This tool previews arithmetic; full action validation and tax reporting remain later processor
work. Use `--output runtime/path.txt` to choose another local output file.

The Trade Republic parse/merge dumps also retain each quantity source text and discarded digits
in their local text output.

To split a local Trade Republic export into three inputs and inspect the merged result, run:

```sh
scripts/dump_tr_merge.sh
```

The script writes the split CSVs below `runtime/debug/tr_merge_inputs/` and the human-readable
merged result to `runtime/debug/tr_merged_debug.txt`. The tracked script accepts alternate relative
paths; generated financial data must remain below the ignored `runtime/` directory.

For a separate text file containing only parser and merger diagnostics, run:

```sh
scripts/dump_tr_diagnostics.sh
```

The default output is `runtime/diagnostics/tr_merge_diagnostics.txt`, also ignored by Git.
To inspect the same three files used by the merge dump, supply them in request order:

```sh
scripts/dump_tr_diagnostics.sh runtime/debug/tr_merge_inputs/tr_merge_part_1.csv \
    runtime/debug/tr_merge_inputs/tr_merge_part_2.csv \
    runtime/debug/tr_merge_inputs/tr_merge_part_3.csv
```

Use `--output runtime/path.txt` before the CSV paths to choose another local output file.

To check how the Interactive Brokers parser reads a Flex Query XML file, run it on the file. It
writes only counts, never a value: the events and rows per kind, and the diagnostics per severity
and message key (default output `runtime/debug/ibkr_parse_counts.txt`):

```sh
scripts/dump_ibkr_parse.sh tmp/IBKR/export_1.xml tmp/IBKR/export_2.xml
```

To inspect FIFO matching for one year, run:

```sh
scripts/dump_tr_fifo.sh --year 2024
```

The default year is the previous calendar year, the default input is `tmp/TransactionExport.csv`
and the default output is `runtime/debug/tr_fifo_<year>.txt`. Several CSVs can be supplied in
request order, as for the diagnostics dump, and `--output runtime/path.txt` chooses another file.
The output starts with counts per instrument status and the number of loss-making matches, then
lists each instrument's status, the event it stopped at, its in-year matches (units, basis, sale
value, gain) and its open lots at 31 December. Amounts are exact values shown rounded to eight
decimals, without fees. After the instruments, the file shows the Doh-KDVP filing rows (`F1` to
`F10`, with `F8` the running stock), each blocked ISIN with its reason and the sales it names, and
the units left out because they are past the holding period. While any ISIN is blocked there is no
report, so the listed rows leave out every blocked ISIN as a preview of the tool, not a choice the
user made. Before the rows, a "CORPORATE ACTIONS" part lists each corporate action of an ISIN
whose pool stopped at one: its date, rows and state (for example `WaitingForRatio`, or
`WaitingForEarlierAction` for a later action). The tool has no answers, so a ratio question stays
open. Then a "LOSS RULE (30 days)" part lists each sale of the year with a loss:
its window, loss units, units blocked by known purchases, open units, state and the purchases it
takes (units and dates only). The tool does not ask, so it treats the open units as blocked
(`assumed_blocked_units`, state `Decided`) and gives a warning per ISIN; the CLI asks instead. The file
contains private financial data and must remain local.

To write the Doh-KDVP XML for one year, run:

```sh
scripts/dump_tr_kdvp.sh --year 2025
scripts/dump_tr_kdvp.sh --synthetic --year 2025
```

The defaults are those of the FIFO dump; the output is `runtime/debug/tr_kdvp_<year>.xml`. With
`--synthetic` the input is the synthetic `tests/test_data/csv/kdvp_dump_fixture.csv` (trades in
2025) and the output `runtime/debug/tr_kdvp_synthetic_<year>.xml`. `--tax-number NNNNNNNN` sets
the taxpayer's tax number (default `12345679`, made up; use your own for an eDavki draft import),
and `--self-report` writes the self-report workflow code `I` (`SamoPrijava`) in Doh-KDVP. Blocked
ISINs are left out, so with a blocked ISIN the file is not a complete return, and the tool prints a warning;
the FIFO dump shows the reasons. The file from the real export contains private financial data
and must remain local.

The diagnostics text retains structured source locations without dumping event payloads. It may still contain
private identifiers and must remain local; it is not the application's JSON contract.
