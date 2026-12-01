# Contributing to TaxBrokerReport

Thank you for helping improve TaxBrokerReport. By participating, you agree to follow the
[Code of Conduct](CODE_OF_CONDUCT.md).

## Before starting

- Search existing issues before opening a new one.
- A bug report uses the bug report form and never holds personal data (no amounts, tax numbers,
  names or export files); a few made-up rows that show the problem are best.
- Use the epic template for a milestone or large body of work.
- Use the implementation issue template for focused work and link its parent epic.
- Discuss large architectural changes before implementation.
- The earlier Qt application is on the `main-legacy` branch (not in `main`). It is a reference for
  behavior only: nothing here may depend on it.

## Development workflow

Create a focused branch and keep each pull request limited to one coherent change. Follow the
broker-neutral architecture described in
[docs/developer/architecture/architecture.md](docs/developer/architecture/architecture.md) and the
current priorities in [docs/developer/architecture/plan.md](docs/developer/architecture/plan.md).

Run the relevant checks before opening a pull request:

```sh
scripts/build.sh dev
scripts/test.sh
scripts/format.sh --check
scripts/cppcheck.sh
```

For broader or higher-risk changes, also run `scripts/valgrind.sh`.

Every script, the CI jobs, coverage and the debug dumps are described in
[docs/developer/development/development.md](docs/developer/development/development.md).

To try the `taxbroker report` command line on the synthetic fixture, run
`scripts/report.sh --synthetic`; it writes the Doh-KDVP XML and the summary below `runtime/report/`.
`scripts/report.sh --help` prints the command's help.

The unit and integration tests check the generated XML against the FURS schemas with libxml2. The
Docker image has it, so the scripts never skip these checks. A native build without Docker still builds and
runs every test without libxml2: CMake prints a warning, and the schema checks show as skipped.
To run them natively, install libxml2 with its headers:

- Alpine: `apk add libxml2-dev`
- Debian or Ubuntu: `apt install libxml2-dev`
- Fedora: `dnf install libxml2-devel`
- macOS: the system SDK has it; otherwise `brew install libxml2`
- Windows (MSVC): `vcpkg install libxml2`, and configure CMake with the vcpkg toolchain file

The application itself does not use libxml2.

Native Windows and macOS builds run in CI only (the `Native build` jobs, see
[docs/developer/development/development.md](docs/developer/development/development.md));
development stays in Docker on every host.

## Test data and privacy

Do not commit real broker exports, credentials, account numbers, transaction IDs, or personal or
financial information. Tests and examples must use synthetic data. Data based on a real export must
be fully anonymized and reduced to the smallest useful fixture before it is shared.

## Pull requests

- Link the related issue or write `N/A` when the change is genuinely standalone.
- Add or update tests for behavioral changes.
- Update documentation when behavior, interfaces, or workflows change.
- Keep comments compact and use them only where the intent is not clear from the code.

Security vulnerabilities must follow the private process in [SECURITY.md](SECURITY.md).
