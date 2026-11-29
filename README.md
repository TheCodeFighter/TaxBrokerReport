# TaxBrokerReport

<p align="center">
  <img src="docs/assets/icon.jpg" alt="TaxBrokerReport Icon" width="200"/>
</p>

**TaxBrokerReport** is a free, open-source tool for Slovenian investors. It turns broker CSV
exports into FURS XML files that you import into eDavki.

> [!WARNING]
>
> ## This project is currently under major reconstruction
>
> ### The legacy codebase, together with the full legacy documentation, is available on the [main-legacy branch](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy)
>

## Status

Today the `taxbroker report` command line writes the forms **Doh-KDVP** (capital gains),
**Doh-Div** (dividends), **Doh-DHO** and **Doh-Obr** (interest) for one tax year from **Trade
Republic** CSV exports and **Interactive Brokers** Flex Query XML files. The points below describe
the capital gains form:

- shares and funds (ETFs) bought and sold in EUR;
- units held longer than the holding period are left out as tax free and listed in the summary;
- the 30-day loss rule (*pravilo navidezne odsvojitve*): a loss that a purchase of the same
  investment within 30 days before or after the sale blocks in full is written with `F10` false,
  also across a split;
- questions in the terminal: when the files alone cannot decide a loss, the command asks whether,
  within 30 days of the sale, you also traded the investment anywhere not in your files (another
  broker or account, or after the export), and for a split it asks the ratio and the effective
  date from its announcement and applies the split to the earlier purchases. The answers are
  used only in that run and are never saved. When each problem that blocks the report is tied
  to a single investment (one or several, for example earlier purchases are missing), the
  command also asks, once, whether to write Doh-KDVP without all of them or to write none;
- the XML imports into eDavki as a draft; the checks so far are recorded in
  [docs/verification.md](docs/verification.md).

The tool blocks a report instead of guessing. No XML is written when an investment sold in the
year is crypto, a private fund, a bond or a derivative, has a merger, misses earlier purchases, has
a trade that is not in EUR, or has a question without an answer (with `--no-input`, or when you end
the input). When each such problem except an unanswered question is tied to a single
investment (one or several), the command asks whether to leave all of them out instead.
`scripts/report.sh --command-help` lists every case.

Not yet available: a published release. CI builds the packages for Linux (x86-64 and arm64),
Windows (x86-64) and macOS (Apple Silicon and Intel); see "Install on Linux", "Install on Windows"
and "Install on macOS". A release has the two Windows programs signed (see
[docs/code_signing.md](docs/code_signing.md)); the CI packages and the macOS app are not.

## Why TaxBrokerReport

- **Private:** it works offline. Your exports and your tax data never leave your computer. The
  browser app saves only the taxpayer details, only when you tick "Remember my details", in a
  private file on this computer that you can delete there.
- **Free and open source:** MIT licensed, every line can be checked.
- **Whole history:** FIFO runs over all the exports you give it, overlapping files included, so
  older purchases count, across all the brokers you give it.

## Install on Linux

The Linux packages are three files from the same build for each CPU, plus `SHA256SUMS`. CI
makes them for every change to `main` (the artifacts `taxbroker-linux-x86_64-<commit>` and
`taxbroker-linux-aarch64-<commit>` of the CI run); the first published release comes with the
beta. They need no installation of libraries (the programs are static). Check the files first:
`sha256sum -c SHA256SUMS`.

Which CPU you have: `uname -m` prints `x86_64` (Intel and AMD, the usual PC) or `aarch64`
(ARM, for example a Raspberry Pi 4 or newer or an ARM server). Take the files with that word in
the name; the `.deb` calls them `amd64` and `arm64`. The examples use `x86_64`.

- **tar.gz:** `tar -xzf taxbroker-2.0.0-linux-x86_64.tar.gz`, then `./taxbroker_server` in the
  new folder.
- **deb (Debian, Ubuntu):** `sudo apt install ./taxbroker_2.0.0_amd64.deb` (`_arm64.deb` on
  ARM). It adds TaxBrokerReport to the application menu and the commands `taxbroker` and
  `taxbroker_server`.
- **AppImage:** `chmod +x TaxBrokerReport-2.0.0-x86_64.AppImage`, then a double click, or run it.
  With arguments it runs the command line (`./TaxBrokerReport-2.0.0-x86_64.AppImage report --help`).
  It needs FUSE 2 (the `libfuse2` package) on some systems; `APPIMAGE_EXTRACT_AND_RUN=1` runs it
  without FUSE.

Start it from the application menu (deb), with a double click (AppImage) or with
`taxbroker_server` in a terminal: it
opens your browser on a one-time link (it works once, for 2 minutes). If the browser does not
open, copy the link that `taxbroker_server` prints into it. Stop it with the "Quit the program"
button in the page, or Ctrl+C or closing the window of the terminal it runs in. It also stops by
itself when you close its last browser tab (after 10 seconds, so a reload keeps it), when nobody
logs in within 3 minutes, and after 60 minutes without use. The command line
is `taxbroker report --help`; `taxbroker --version` prints the version.

To remove it: delete the unpacked folder (tar.gz), run `sudo apt remove taxbroker` (deb) or
delete the file (AppImage). The program keeps its own folders, which you delete yourself if you no
longer need them: `~/.local/share/taxbroker/` (the saved taxpayer details, only if you chose to
save them) and `~/.local/state/taxbroker/` (the log, which holds no amounts, names or paths). The
packages hold the disclaimer below in their README and licence files.

## Install on Windows

The Windows package is one zip, `TaxBrokerReport-2.0.0-windows-x86_64.zip`, for 64-bit Windows 10
(version 1903 or newer) and Windows 11, plus `SHA256SUMS`. CI makes it for every pull request and
every change to `main` (the artifact `taxbroker-windows-x86_64-<commit>`); the first published
release comes with the beta. It needs no installation and no other software.

1. Check the file. In PowerShell: `certutil -hashfile TaxBrokerReport-2.0.0-windows-x86_64.zip SHA256`
   prints a number that must equal the line of that file in `SHA256SUMS`.
2. Unpack the zip (right click, "Extract All") into a folder of your choice. Do not start the
   program from inside the zip.
3. Double click `taxbroker_server.exe`. A black window shows a link, and your browser opens on it
   (the link works once, for 2 minutes; if the browser does not open, copy the link into it).
4. The programs of a release are normally signed by SignPath Foundation (right click the `.exe`,
   Properties, Digital Signatures; the release notes say if a release is not signed). Windows can still show "Windows protected your PC"
   (SmartScreen) for a new version that few people have started yet: click "More info", then "Run
   anyway". It appears only for the first start. A file from the CI artifacts of a commit is not
   signed, so its first start always shows it.

Stop it with the "Quit the program" button in the page or by closing the black window; it also
stops by itself as described above. The command line is `.\taxbroker_console.exe report --help` in the
folder (PowerShell). To remove it, delete the folder and, if you no longer need them,
`%LOCALAPPDATA%\TaxBrokerReport\` (the log, which holds no amounts, names or paths, and the saved
taxpayer details, only if you chose to save them; they are per computer and are not copied to
other computers of a company network).

File names with letters such as `č`, `š` and `ž` work from Windows 10 1903. A path over 260
characters works only when the Windows setting `LongPathsEnabled` is on. A cloud file (for
example OneDrive "Files On-Demand") is downloaded when the program reads it.

## Install on macOS

The macOS packages are two disk images, one for each CPU, plus `SHA256SUMS`, for macOS 11 or
newer: `TaxBrokerReport-2.0.0-macos-arm64.dmg` for a Mac with Apple silicon (M1 or newer) and
`TaxBrokerReport-2.0.0-macos-x86_64.dmg` for an Intel Mac (menu Apple, "About This Mac" shows the
chip). The Apple silicon file does not run on an Intel Mac; the Intel file also runs on Apple
silicon through Rosetta (slower), but take the Apple silicon one there. CI makes them for every
change to `main` (the artifacts `taxbroker-macos-arm64-<commit>` and
`taxbroker-macos-x86_64-<commit>`); the first published release comes with the beta.

1. Check the file: `shasum -a 256 TaxBrokerReport-2.0.0-macos-arm64.dmg` prints a number that must
   equal the line of that file in `SHA256SUMS`.
2. Open the `.dmg` and drag TaxBrokerReport to Applications.
3. Open TaxBrokerReport from Applications. Your browser opens on a one-time link (it works once,
   for 2 minutes; if it does not open, run
   `/Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker_server` in the Terminal and copy
   the link it prints into the browser). The program has no icon in the Dock.
4. The app is not signed by a developer and not notarized by Apple yet, so macOS refuses the
   first start. On macOS 15 and newer: click "Done", open System Settings, Privacy & Security,
   scroll down to "Security", click "Open Anyway" and enter your password. On macOS 11 to 14:
   right click the app, choose "Open" and then "Open" again. It appears only for the first start.

Stop it with the "Quit the program" button in the page; it also stops by itself as described
above. The command line is
`/Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker report --help`. To remove it, drag
TaxBrokerReport to the Trash and, if you no longer need it, delete
`~/Library/Application Support/TaxBrokerReport/` (the log, which holds no amounts, names or paths,
and the saved taxpayer details, only if you chose to save them).

## Check where a file comes from

Every file of a release (the packages and the `.cdx.json` files) is attested by GitHub Actions of
this repository: it was built from the tagged commit, not on a personal computer. With the
[GitHub CLI](https://cli.github.com) installed:

```sh
gh attestation verify TaxBrokerReport-2.0.0-windows-x86_64.zip --repo TheCodeFighter/TaxBrokerReport
```

A passing check prints `Verification succeeded!` and the workflow that built the file. Only
files of a published release have an attestation; a file of a CI run has none. Next to each
platform's packages is an SBOM, `taxbroker-<version>-<platform>.cdx.json` (CycloneDX): the list of
the libraries inside the programs with their versions. It is attached to the packages as well:
`gh attestation verify <file> --repo TheCodeFighter/TaxBrokerReport --predicate-type
https://cyclonedx.org/bom`.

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
no amounts, names or file names); see [docs/logging.md](docs/logging.md).

More detail: [docker/docker_doc.md](docker/docker_doc.md) (the Docker setup),
[docs/development.md](docs/development.md) (builds, tests, checks and debug dumps),
[docs/code_signing.md](docs/code_signing.md) (what is signed and how to check it) and
[docs/logging.md](docs/logging.md) (logging).

## Disclaimer

This is an unofficial community tool. It is not tax advice, and it is not affiliated with FURS or
any broker. You are responsible for checking every value in the generated files and for filing
your return in eDavki.

This software is provided "as is" under the [MIT License](LICENSE), without warranty of any kind.
The developer assumes no liability for tax errors, fines or omissions.

## Contributing and support

Contributions are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) and the
[Code of Conduct](CODE_OF_CONDUCT.md) before contributing. Report security vulnerabilities
privately by following [SECURITY.md](SECURITY.md).

Questions or suggestions: [tax.brokerage.report@gmail.com](mailto:tax.brokerage.report@gmail.com).

If this tool saves you time or money, please consider a donation to
[Karitas Slovenija](https://www.karitas.si/daruj/donacija/) to help families in need.

TaxBrokerReport is available under the [MIT License](LICENSE).
