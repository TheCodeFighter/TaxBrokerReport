# Code signing

Which files of a release are signed, by whom, and how to check a file.

## What is signed

| File | Signature |
| --- | --- |
| `taxbroker_console.exe` and `taxbroker_server.exe` in the Windows zip of a release | Authenticode, by SignPath Foundation |
| `TaxBrokerReport.app` in the two macOS disk images | ad hoc (no developer identity), not notarized |
| Linux packages (tar.gz, deb, AppImage) | none; they start the same signed or not |

Files of a pull request or of `main` (the CI artifacts) are never signed. The only exception is
the zip of a manual trial run of Release: it has a test signature that Windows does not trust and
is not meant for users. Every file of a release
also has a GitHub build attestation and a line in `SHA256SUMS` (see "Check a file").

Free code signing is provided by [SignPath.io](https://signpath.io), certificate by
[SignPath Foundation](https://signpath.org).

## Why macOS is only signed ad hoc

A Developer ID signature and Apple's notarization need a paid Apple Developer Program membership
(about USD 99 a year). The project is free of charge, so the macOS app keeps the ad hoc signature
that an arm64 program needs to start, with the hardened runtime on. The README tells how to open
the app the first time ("Open Anyway"). Only the signing identity would change if a membership is
ever paid for.

## Roles (SignPath policy)

- **Committers and reviewers:** the contributors of this repository; changes go in through pull
  requests that the repository owner reviews.
- **Approver:** the repository owner. Every signing request needs the owner's approval in SignPath,
  and the GitHub environment `release` needs the owner's approval too.

A release is signed with the SignPath Foundation certificate only from a pushed tag `v<version>`
(only the owner can push one) after the whole CI and the `Production` workflow passed, by the
workflow `release.yml` and the signing policy `release-signing`. A manual trial run of the same
workflow uses the separate policy `test-signing` (a test certificate, never shown to users). The
signing token is a secret of the environment `release` and is read by one job only.

## Privacy

The program sends no data to another computer. It listens on `127.0.0.1` (your own computer) by
default, and on another address only if `TBR_SERVER_HOST` is set (the Docker development setup
uses `0.0.0.0` inside its container). It reads the files you choose; it makes no network request to any other address. The only thing that
reaches the signing service is the build of the program, never your data.

## Check a file

- Signature (Windows): right click the `.exe`, Properties, Digital Signatures; the signer is
  SignPath Foundation. In PowerShell: `Get-AuthenticodeSignature .\taxbroker_server.exe`.
- Checksum: compare the file with its line in `SHA256SUMS` (`certutil -hashfile <file> SHA256` on
  Windows, `shasum -a 256 <file>` on macOS, `sha256sum <file>` on Linux).
- Origin (every file, including Linux): `gh attestation verify <file> --repo
  TheCodeFighter/TaxBrokerReport` shows that GitHub Actions of this repository built it from the
  tagged commit.
