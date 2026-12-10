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
- Assign an issue to yourself when you start working on it, so nobody else takes it too.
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

- Use made-up identifiers: ISINs such as `XX0000000001` or `US0000000001`, names such as
  "Synthetic Share", made-up transaction IDs. Use a real ISIN only when the case needs real
  reference data (for example a payer in `resources/reference/`).
- Use made-up amounts. A foreign amount that the test converts uses the real ECB rate of that day.

## Writing tests

A reader must be able to check each expected value against inputs they can see in the same test.

- Write every input row in full inside the test (a CSV line as a raw string, a struct with
  designated initializers). Do not build rows with a helper or start from a default row and
  change single fields.
- Use literal expected values, and put the arithmetic in a comment beside the check, for example
  `// 800.00 - 1,000.00 = loss 200.00`.
- Helpers do mechanical work only (parse a file, load a fixture, write a temporary file). Scenario
  values never come from a helper.
- One named scenario per test. No loops over tables of cases and no expectations that change
  with a condition.
- Write a broken input line in full, with a comment on what is wrong ("22 fields: the last one is
  missing"); do not cut characters off a valid line.
- Test at the lowest level that reaches the logic. Run the command line only when the test is
  about the command line.
- Readability comes before short test code: repeating a row in two tests is fine.

## Pull requests

- Link the related issue or write `N/A` when the change is genuinely standalone.
- Assign the pull request to yourself, the person doing the work.
- Add or update tests for behavioral changes.
- Update documentation when behavior, interfaces, or workflows change.
- Keep comments compact and use them only where the intent is not clear from the code.
- Do not write issue or pull request numbers, or words such as "as agreed", in source, tests,
  resources or docs. State the rule and its reason or source (a law, an official instruction, a
  file format). Issue numbers belong in the pull request text and the commit history. Records of
  evidence, such as which build was imported into eDavki, are the exception.

### Review comments

- Answer every review thread: what you changed (with the commit) or why you did not.
- The reviewer who opened a thread resolves it once satisfied. Do not resolve a reviewer's
  thread yourself, except when you applied their suggestion unchanged or they asked you to.
- You may resolve automated review comments (bots, code scanning) after fixing or answering them.
- A disagreement stays open until the maintainer decides.

Security vulnerabilities must follow the private process in [SECURITY.md](SECURITY.md).
