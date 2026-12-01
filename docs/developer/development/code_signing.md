# Code signing

Which files of a release are signed, by whom, and how to check a file.

## What is signed

| File | Signature |
| --- | --- |
| `taxbroker_console.exe` and `taxbroker_server.exe` in the Windows zip of a release | none for now (see "Why Windows is not signed") |
| `TaxBrokerReport.app` in the two macOS disk images | ad hoc (no developer identity), not notarized |
| Linux packages (tar.gz, deb, AppImage) | none; they start the same signed or not |

Files of a pull request or of `main` (the CI artifacts) are never signed. Every file of a release
has a GitHub build attestation and a line in `SHA256SUMS` (see "Check a file"); that is the check
of where a file comes from.

## Why Windows is not signed

SignPath Foundation (free code signing for open source projects) turned the application down on
2026-11-30: the project does not yet show enough public visibility (stars, forks, contributors,
outside mentions). The Windows programs therefore ship without an Authenticode signature, and
Windows shows "Unknown publisher" and SmartScreen at the first start; the user guide says what to
click. `release.yml` has no signing job: the repository allows only actions of GitHub, and GitHub
checks every `uses:` before a run starts, so the SignPath action in a switched-off job still
stopped the first release (`startup_failure`). The project can apply again once it is better
known, or use a paid SignPath subscription; then "Bring signing back" and the rest of this page
apply.

## Bring signing back

1. Restore the job `sign-windows` and its two steps in `attest` (download and use the signed
   package, the `signed_windows` output and the signed text of the notes) from the git history of
   `.github/workflows/release.yml` (commit of TBR-0184), and use the current commit hash of the
   SignPath action.
2. In Settings, Actions, General, allow exactly that action at that commit hash (not `@*`), and
   again at each hash update.
3. Set the secret `SIGNPATH_API_TOKEN` and the variables `SIGNPATH_ORGANIZATION_ID` and
   `SIGNPATH_PROJECT_SLUG` in the environment `release` (required reviewer: the maintainer).
4. Keep `packaging/windows/signpath-artifact-configuration.xml` and
   `scripts/smoke_native_package.sh --signed` / `--signed-test` (both stay in the repository),
   run a trial with the policy `test-signing`, then change the README texts and the user guide
   back.

## Why macOS is only signed ad hoc

A Developer ID signature and Apple's notarization need a paid Apple Developer Program membership
(about USD 99 a year). The project is free of charge, so the macOS app keeps the ad hoc signature
that an arm64 program needs to start, with the hardened runtime on. The README tells how to open
the app the first time ("Open Anyway"). Only the signing identity would change if a membership is
ever paid for.

## When signing is back: roles (SignPath policy)

- **Committers and reviewers:** the contributors of this repository; changes go in through pull
  requests that the repository owner reviews.
- **Approver:** the repository owner. Every signing request needs the owner's approval in SignPath,
  and the GitHub environment `release` needs the owner's approval too.

A release is signed with the SignPath Foundation certificate only from a pushed tag `v<version>`
(only the owner can push one) after the whole CI and the `Production` workflow passed, by the
release workflow and the signing policy `release-signing`. A manual trial run of the same
workflow uses the separate policy `test-signing` (a test certificate, never shown to users). The
signing token is a secret of the environment `release` and is read by one job only.

## Privacy

The program sends no data to another computer. It listens on `127.0.0.1` (your own computer) by
default, and on another address only if `TBR_SERVER_HOST` is set (the Docker development setup
uses `0.0.0.0` inside its container). It reads the files you choose; it makes no network request to any other address. When signing is on, the only thing that
reaches the signing service is the build of the program, never your data.

## Check a file

- Signature (Windows, only once signing is switched on): right click the `.exe`, Properties,
  Digital Signatures; the signer is SignPath Foundation. In PowerShell:
  `Get-AuthenticodeSignature .\taxbroker_server.exe`.
- Checksum: compare the file with its line in `SHA256SUMS` (`certutil -hashfile <file> SHA256` on
  Windows, `shasum -a 256 <file>` on macOS, `sha256sum <file>` on Linux).
- Origin (every file, including Linux): `gh attestation verify <file> --repo
  TheCodeFighter/TaxBrokerReport` shows that GitHub Actions of this repository built it from the
  tagged commit.
