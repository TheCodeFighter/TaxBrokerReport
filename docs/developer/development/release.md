# Making a release

The steps of a release, in order. `.github/workflows/release.yml` builds, checks and drafts it;
this page is what a person does before and after. How the packages are built and checked is in
[development.md](development.md#release-package-linux); signing is in
[code_signing.md](code_signing.md).

A release never publishes itself. A pushed tag `v<version>` makes a **draft** GitHub Release; the
maintainer reads it and publishes it by hand.

## 1. Change the version (a normal pull request)

In `CMakeLists.txt`:

- `project(TaxBrokerReport VERSION <x.y.z> ...)`: the only place where the number is written. The
  footer of the app, the log, the support report, `--version`, the package names, the SBOM and the
  Windows and macOS version fields all read it. It is always three numbers: a `.deb` version and the
  Windows and macOS number fields cannot hold a suffix such as `-beta.1`.
- `set(TBR_RELEASE_STAGE "beta")`: `beta` while the release is a beta, an empty string `""` for a
  stable release. The footer, the log start line and the support report then show `2.0.0 (beta)`
  or `2.0.1`; the packages and `--version` never carry it.

In the changelogs, add the section of the new version at the top, in both files:

- `CHANGELOG.md` (English) and `CHANGELOG.sl.md` (Slovenian): a heading `## <x.y.z>` (a beta:
  `## <x.y.z> (beta)`) and the text of the release. The text becomes the release notes on GitHub, so
  its links are full addresses, not relative paths. A beta has the supported tax years, the known
  limits and how to report a bug; keep them true.
- The heading and `TBR_RELEASE_STAGE` must agree: `release.yml` fails when the changelog says
  `(beta)` and the stage is empty, or the other way round, and when one changelog has no section.
  A `(beta)` heading makes the release a GitHub **pre-release** (the page never marks it **Latest**).

The tests hold the version and the stage as literals (the footer, `--version`, the log start
line, the support report and the browser test): `git grep -nF '2.0.0'` in `tests/` and
`frontend/` finds them; change them in the same pull request.

Merge the pull request. If someone tags a version that `CMakeLists.txt` does not have, `check-tag`
fails at once and nothing is built.

## 2. Check `main`

All of this is green on the merged commit that will be tagged:

- CI and `Production` on `main` (the same jobs the tag runs again);
- `scripts/format.sh --check`, `scripts/test.sh`, `scripts/cppcheck.sh`, `scripts/doxygen.sh --check`,
  `scripts/valgrind.sh --part all`, `scripts/frontend.sh check`;
- `scripts/build.sh prod` and `scripts/e2e.sh`;
- `scripts/package.sh` and `scripts/smoke_package.sh build/package`;
- `scripts/check_doc_links.sh`.

## 3. Check by hand

- **eDavki.** Run the release build on your own export (never record or paste its values) and import
  the four XML files into eDavki as drafts. A draft is never submitted.
- **Licences.** Each package holds `LICENSE` and `THIRD_PARTY_NOTICES.txt` (the Linux smoke script
  checks them; open the Windows zip and the macOS `.dmg` of the draft by hand). The notices match the
  library versions in `CMakeLists.txt` (spdlog, csv-parser, nlohmann json, pugixml) and the
  frontend libraries that are in the built files (Preact only; the other npm packages are build and
  test tools).
- **Texts.** The README files and the user guides name the right file names and say what is true for
  this release (beta or stable, signed or not).

## 4. Tag

On the merged `main` commit (the maintainer does this; the tag rules allow only the admin):

```sh
git tag -a v<x.y.z> -m "TaxBrokerReport <x.y.z>"
git push origin v<x.y.z>
```

The workflow runs the whole CI and `Production`, attests every file and makes the draft with 15
files: nine packages, five SBOM files and `SHA256SUMS`. The notes are the changelog sections (English,
then Slovenian) and a fixed text about the files. Watch the run in Actions; a failed run leaves no
release, so fix the cause and move on (an already pushed tag is not moved: make the fix in a new pull
request and tag the next version, or ask the admin to delete the tag).

## 5. Publish and check

1. Open the draft in GitHub (Releases), read the title, the notes and the file list (15 files).
2. Publish it. A beta stays marked **Pre-release**.
3. Check the published release:
   - the links in `README.md`, `README.sl.md` and the user guides open it;
   - one downloaded package starts, and its footer, `taxbroker --version`, the log start line and the
     support report show the version (the footer, the log and the report with `(beta)` for a beta;
     `--version` never). Do it on Linux and on Windows or macOS;
   - `gh attestation verify <file> --repo TheCodeFighter/TaxBrokerReport` passes for one file.
4. Tick the release in the project plan, and close the issues that the release finishes.
