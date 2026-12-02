# Using Tax Broker Report

This guide covers installing, starting and making the reports. Before it, export your history from
the broker ([broker export](broker_export.md)); after it, import the files that the app made into
eDavki ([importing into eDavki](edavki.md)). Slovenian version:
[uporaba_aplikacije.md](../sl/uporaba_aplikacije.md). The pictures of the app show its Slovenian
version.

**Version 2.0.0 is a beta.** Try it, check every value in eDavki before you file, and report what
is wrong (see "Limits and support"). What it supports and its known limits are in the
[changelog](../../../CHANGELOG.md).

## What the program does

**Tax Broker Report** is a free, open-source tool for Slovenian investors. It turns broker exports
into XML files that you import into eDavki as a draft of the return:

- **Doh-KDVP**: capital gains from the sale of securities (shares, ETFs);
- **Doh-Div**: dividends;
- **Doh-DHO**: interest on bank deposits (bank interest above EUR 1,000);
- **Doh-Obr**: other interest (interest on cash at the broker, bond coupons).

It supports **Trade Republic** (a CSV file) and **Interactive Brokers** (a Flex Query, an XML
file). It is an unofficial community tool. It is not tax advice, and it is not affiliated with
FURS or any broker. You check every value and file the return yourself in eDavki: an XML file is
not a filed return.

## Install and start

The program works offline and needs no other software. The packages are for Linux (x86-64 and
arm64), Windows (64-bit, Windows 10 version 1903 or newer, and Windows 11) and macOS (11 or
newer, Apple silicon and Intel). Download the package and the `SHA256SUMS` file from the releases
page of the project on GitHub. The beta is a **pre-release**: the page does not mark it
**Latest**, so open the release itself.

When it starts, the program opens your browser on a one-time link (it works once, for 2 minutes).
If the browser does not open, copy the link that the program prints into it. Stop the program with
the "Quit the program" button in the page. It also stops by itself when you close its last browser
tab (after 10 seconds, so a reload keeps it), when nobody logs in within 3 minutes, and after 60
minutes without use.

### Linux

The packages are three files of the same build for each CPU. The programs are static and need no
libraries. Check the files first:
`sha256sum -c SHA256SUMS`. `uname -m` prints `x86_64` (Intel and AMD, the usual PC) or `aarch64`
(ARM, for example a Raspberry Pi 4 or newer). Take the files with that word in the name. The
examples use `x86_64`.

- **tar.gz:** `tar -xzf TaxBrokerReport-2.0.0-linux-x86_64.tar.gz`, then `./taxbroker_server` in the
  new folder.
- **deb (Debian, Ubuntu):** `sudo apt install ./TaxBrokerReport-2.0.0-linux-x86_64.deb`
  (`-linux-aarch64.deb` on ARM). It adds TaxBrokerReport to the application menu and the
  commands `taxbroker` and `taxbroker_server`.
- **AppImage:** `chmod +x TaxBrokerReport-2.0.0-linux-x86_64.AppImage`, then a double click, or
  run it. With arguments it runs the command line. It needs FUSE 2 (the `libfuse2` package) on some
  systems; `APPIMAGE_EXTRACT_AND_RUN=1` runs it without FUSE.

Start it from the application menu (deb), with a double click (AppImage) or with `taxbroker_server`
in a terminal; in a terminal Ctrl+C stops it too. The command line is `taxbroker report --help`,
and `taxbroker --version` prints the version.

To remove it: delete the unpacked folder (tar.gz), run `sudo apt remove taxbroker` (deb) or delete
the file (AppImage). The program keeps its own folders, which you delete yourself if you no longer
need them: `~/.local/share/taxbroker/` (the saved taxpayer details, only if you chose to save
them) and `~/.local/state/taxbroker/` (the log, which holds no amounts, names or paths).

### Windows

The Windows package is one zip, `TaxBrokerReport-2.0.0-windows-x86_64.zip`, plus `SHA256SUMS`.

1. Check the file. In PowerShell: `certutil -hashfile TaxBrokerReport-2.0.0-windows-x86_64.zip SHA256`
   prints a number that must equal the line of that file in `SHA256SUMS`.
2. Unpack the zip (right click, "Extract All") into a folder of your choice. Do not start the
   program from inside the zip.
3. Double click `taxbroker_server.exe`. A black window shows a link, and your browser opens on it
   (if the browser does not open, copy the link into it).
4. The programs are not signed with a developer certificate (the project is free and has no
   paid certificate yet). Windows therefore shows a blue window "Windows protected your PC"
   (SmartScreen) with "Unknown publisher" at the first start: click "More info", then "Run
   anyway". It appears only for the first start. Before that, check that you downloaded the file
   from the project's own page and that its SHA256 equals the line in `SHA256SUMS`, and run
   `gh attestation verify <file> --repo TheCodeFighter/TaxBrokerReport` to see that this
   repository built it.

Stop it with the "Quit the program" button or by closing the black window. The command line is
`.\taxbroker_console.exe report --help` in the folder (PowerShell). To remove it, delete the folder
and, if you no longer need them, `%LOCALAPPDATA%\TaxBrokerReport\` (the log, and the saved taxpayer
details; they are per computer and are not copied to other computers of a company network).

File names with letters such as `č`, `š` and `ž` work from Windows 10 1903. A path over 260
characters works only when the Windows setting `LongPathsEnabled` is on. A cloud file (for example
OneDrive "Files On-Demand") is downloaded when the program reads it.

### macOS

The macOS packages are two disk images, one for each CPU: `TaxBrokerReport-2.0.0-macos-arm64.dmg`
for a Mac with Apple silicon (M1 or newer) and `TaxBrokerReport-2.0.0-macos-x86_64.dmg` for an
Intel Mac (menu Apple, "About This Mac" shows the chip). The Apple silicon file does not run on an
Intel Mac; the Intel file also runs on Apple silicon through Rosetta (slower), but take the Apple
silicon one there.

1. Check the file: `shasum -a 256 TaxBrokerReport-2.0.0-macos-arm64.dmg` prints a number that must
   equal the line of that file in `SHA256SUMS`.
2. Open the `.dmg` and drag TaxBrokerReport to Applications.
3. Open TaxBrokerReport from Applications. Your browser opens on a one-time link. If it does not,
   run `/Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker_server` in the Terminal and
   copy the link it prints into the browser. The program has no icon in the Dock.
4. The app is not signed by a developer and not notarized by Apple yet, so macOS refuses the
   first start. On macOS 15 and newer: click "Done", open System Settings, Privacy & Security,
   scroll down to "Security", click "Open Anyway" and enter your password. On macOS 11 to 14:
   right click the app, choose "Open" and then "Open" again. It appears only for the first start.

The command line is `/Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker report --help`.
To remove it, drag TaxBrokerReport to the Trash and, if you no longer need it, delete
`~/Library/Application Support/TaxBrokerReport/` (the log and the saved taxpayer details).

### Check where a file comes from

Every file of a release (the packages and the `.sbom.cdx.json` files) is attested by GitHub
Actions of this repository: it was built from the tagged commit, not on a personal computer.
With the [GitHub CLI](https://cli.github.com) installed:

```sh
gh attestation verify TaxBrokerReport-2.0.0-windows-x86_64.zip --repo TheCodeFighter/TaxBrokerReport
```

A passing check prints `Verification succeeded!` and the workflow that built the file. Only files
of a published release have an attestation; a file of a CI run has none. Next to each platform's
packages is an SBOM, `TaxBrokerReport-<version>-<platform>.sbom.cdx.json` (CycloneDX): the list
of the libraries inside the programs with their versions. It is attested too: check it with
`gh attestation verify <file> --repo TheCodeFighter/TaxBrokerReport --predicate-type https://cyclonedx.org/bom`.

## Run a report

Open the **Report** page.

![The Report page with the form filled in](../images/app_01_porocilo_obrazec.png)

1. **Files.** For each broker add **all** the exports since the account was opened, not only the
   taxed year. The program builds the purchases by FIFO (first in, first out) over all the files,
   so every older purchase must be in them. Files may overlap: the duplicates are merged. The
   order sets the file number in the messages.
2. **Reporting year.** Choose the tax year.
3. **Type of filing.** Original or self-report (*samoprijava*). A self-report applies only to
   Doh-KDVP; the income forms are always originals.
4. **Taxpayer.** Enter the tax number (eight digits), name, address and the other details. Only
   Slovenian tax residents are supported. With "Remember my details" the program saves them in a
   private file on this computer (you can delete it there); without it nothing is saved.
5. **Other files (optional).** The ECB rates of the years 2016 to 2025 are built in. For a trade
   in a foreign currency in another year, add the ECB file of that year (how to get it is in
   "The ECB rate file" below). The reference files hold payer data and tax treaty
   texts; the built-in ones are used by default.
6. Click **Create the reports**. The program reads the files, merges the duplicates, checks the
   history, calculates FIFO and the tax, and writes the XML files.

If the inputs change after a run, the program marks the result as out of date: create the reports
again. If it cannot go on without an answer from you, it asks a question.

## The ECB rate file

The ECB rates of the years 2016 to 2025 are built in. You need an ECB file only for a trade in a
foreign currency from a year outside that period (for example 2026). Without it the program cannot
calculate that trade (see "When the report is blocked").

1. Open this address in a browser: `https://data-api.ecb.europa.eu/service/data/EXR/D..EUR.SP00.A?startPeriod=2025-01-01&endPeriod=2025-12-31&format=csvdata`
2. Replace both years (`2025`) with the year you need. The browser saves a CSV file.
3. Do not change the file or open it in Excel. Use one file for each year.
4. On the **Report** page add it under "Other files", "ECB exchange rate files".

The file must be the unmodified ECB Data Portal export (`csvdata`, dataset `EXR`) of one calendar
year. The wide `eurofxref-hist.csv` and a download with `detail=dataonly` are not accepted.

## The questions

The program never guesses. When the files alone do not say what is right, it asks you. The
questions are listed on the result page ("Answer the questions"); open each one, answer it, and
create the reports again. An answer stays only in the memory of the program while it runs (it is
never written to disk) and is used again when you create the reports again. For a question about
an investment, "Cancel the question" leaves it without an answer: the investment is then blocked in
the form and the result shows an error for it. Under "Your answers" you can delete an answer or a
cancel to be asked again.

![A question about a loss and the 30-day rule](../images/app_02_vprasanje.png)

### A loss and the 30-day rule

If you sold at a loss and bought the same investment within 30 days before or after the sale, the
loss does not count (the *pravilo navidezne odsvojitve*, the wash sale rule). The program sees the
purchases in your files, but not at other brokers or in other accounts. It asks whether you bought
or sold this investment elsewhere in those windows.

- **No:** the loss counts for the part that the purchases in the files do not block.
- **Yes:** the whole open loss of this investment is not deductible (`F10` false). This is the safe
  side: you pay more tax, never less. In eDavki, correct the part of the loss that the rule does
  not block.

### A split (the ratio)

The broker records that the number of units changed but does not say in what ratio. Enter the
ratio and the effective date from the company's announcement (new shares for old):

- 2 new for 1 old: enter 2 and 1 (10 units become 20);
- 1 new for 10 old (a reverse split): enter 1 and 10 (100 units become 10);
- "nine additional shares for every share held": each old share becomes 10, enter 10 and 1, not 9
  and 1.

Confirm that you checked the announcement. Do not continue if the announcement mentions cash,
another investment or a new ISIN: the program supports only splits and reverse splits with the same
ISIN.

### Corporate actions

- **Which rows are one action:** rows that may be one corporate action or several actions close
  together. Give each row an action number; rows with the same number are one action.
- **ISIN change:** did only the ISIN change (same issuer, same kind of share, no cash)? Yes: your
  units carry on under the new ISIN with their purchase dates and values (this is not a sale). No:
  it is a merger of two companies.
- **Merger of two companies:** as a rule it is a sale of the old shares at the market value of the
  new ones and a purchase of the new ones at that value on the same date. If FURS approved a
  deferral, it is not a sale and the new shares keep the dates and values of the old ones. Answer
  by your own tax position.
- **Quantity of a sale:** the sale is larger by less than 0.000001 units than the units left by
  your purchases, and the files do not show that it is rounding. Enter the quantity to use (at
  most the units left).

### Failed investments

When an investment has an error that would block a form (for example earlier purchases are
missing), the program asks: **leave out everything listed and make the form from the rest**, or
**make no XML file for this form**. Nothing is chosen for you. An investment you leave out is not in
the form: report it in eDavki by hand.

### Kind of investment and income

- **Kind of investment:** the export does not say whether the investment is a share or a similar
  security for Doh-KDVP. Choose capital gains or leave it out of the supported reports.
- **Kind of income:** a payment that the export does not classify: a dividend, deposit interest,
  interest on cash at the broker or a bond coupon.
- **Bond:** for a bond sold or matured in the year: an ordinary bond (regular coupons) or a
  discount or zero-coupon bond (issued below its nominal value). The interest of a discount bond
  is not calculated yet.
- **Deposit interest:** Doh-DHO is needed only if the interest of all your Slovenian and EU banks
  together is above EUR 1,000. The program counts only the interest in your files, so it asks
  whether the limit is passed together. Without an answer the form is made as for yes (from the
  interest in your files), and the question stays listed.

### Payer, country and treaty

- **Payer:** the reference files list different payers for the same ISIN. Pick the right one or
  skip: without a pick the payer facts stay empty, the report is still made, and you complete them
  in eDavki.
- **Payer country:** the sources differ. Pick a country, type another one (two letters, for example
  SI) or skip.
- **Tax treaty:** for the taxed dividends of a country you can claim relief under the double tax
  treaty. Enter the treaty text that goes into Doh-Div (up to 100 characters), or choose not to
  claim.

## When the report is blocked

The program blocks a form instead of guessing. It writes no file for the form that an investment
belongs to (Doh-KDVP for a sale in the year, Doh-Obr for a bond) when it:

- has **earlier purchases missing**: add the older exports of the broker, since the account was
  opened;
- has a **trade not in EUR** without an official ECB rate: add the ECB file of that year;
- has a **question without an answer**: answer it or leave the investment out;
- is an **instrument the program does not know** (for example a private fund): it asks for its
  kind; answer, or leave the investment out;
- is a **discount or zero-coupon bond** sold or matured: its interest is not calculated yet;
  report it in eDavki by hand.

Some investments are not blocked but left out on purpose. The result lists them, and you do not
put them in Doh-KDVP:

- **Crypto** is never in Doh-KDVP. Check whether you must file a separate return for it.
- **An ordinary bond** (regular coupons): its sale or maturity is not in Doh-KDVP; its coupons are
  in Doh-Obr.
- **Derivatives and margin** (options, futures, CFDs, warrants, leveraged products) are not
  supported and are in no form. The program warns; the return for them (Doh-IFI) is yours to
  file.

Errors are not hidden: the result lists them with the investment, the file and the row, so you can
find them. Where each such error is tied to one investment, the program asks whether to leave it
out so that you can make the form from the rest.

## Reading the result

The result page shows the status of each form (ready, no data, waiting for an answer, failed), the
number of errors and warnings, and the messages grouped by form.

![The result: the status of the forms and the messages](../images/app_03_rezultat.png)

- **Doh-KDVP:** a table of the investments with a sale in the year: how many units are in the form,
  how many units have a blocked loss (`F10`), and the sale dates. Units you held longer than the
  holding period are tax free and are not in the form; they are listed separately.
- **Doh-Div, Doh-DHO and Doh-Obr:** the income rows with the payer, the gross amount and the
  foreign tax in EUR at the official ECB rate of the day of receipt. A row for which you attach the
  proof of the foreign tax in eDavki is marked.
- **Fees and benefits:** for your information only; no form holds them.
- **Approximate tax to pay:** for your information only. FURS makes the real assessment.

Save each form with the "Save the file" button. The file is not filed yet: import it in eDavki,
check the values and file the return there. If the inputs change, the program marks the result as
out of date.

## Privacy

The program runs on your computer and sends nothing to the internet. Your trade files and tax data
stay here. The program saves only the taxpayer details, and only if you tick "Remember my details",
in a private file that you can delete. Answers to questions stay only in the memory of the
program and are forgotten when it stops. The log and the support report hold no amounts, names,
tax numbers or file names. Stop the program with the "Quit the program" button; results you have
not saved are lost.

## Limits and support

- **Supported brokers:** Trade Republic (CSV) and Interactive Brokers (Flex Query, XML). Revolut
  and eToro are not supported yet. Margin is not supported.
- **Only Slovenian tax residents.** Derivatives are not supported.
- **Support:** the **Support** page saves a support report (the program version, the status of
  each form, the message codes, and the ISINs and dates of the problems; no amounts, names, tax
  numbers or file names). Read it before you send it. The "Advanced" section sets the log level
  and saves the log. Questions and suggestions:
  [tax.brokerage.report@gmail.com](mailto:tax.brokerage.report@gmail.com).
- **Report a bug:** open an issue with the
  [bug report form](https://github.com/TheCodeFighter/TaxBrokerReport/issues/new?template=bug_report.yml).
  Never put personal data in it: no amounts, tax numbers, names or export files. Give the program
  version (the footer of the page), your system, the broker, the form, the text of the message the
  app shows (without amounts or names) and the steps, and, if you can, a few made-up rows that show
  the problem. The support report (it holds the message codes) goes only by e-mail, never in the
  issue. A security problem is never reported in public (see
  [SECURITY.md](../../../SECURITY.md)).
- **The ECB rates** of 2016 to 2025 are built in; another year needs its ECB file (see "The ECB
  rate file"). Doh-Div writes type `1` (dividend) for every payment: whether the payout of a
  foreign fund or ETF needs type `4` is not confirmed by FURS. Some Trade Republic bond rows
  (for example a redemption) are guesses, so check a report with bonds with extra care. The
  Windows and macOS packages are not signed.

## Earlier version

Versions 1.x were a Qt desktop application that read the Trade Republic PDF tax report and wrote
Doh-KDVP, Doh-Div and Doh-DHO. It is not maintained and gets no fixes. Its last release is
[v1.0.0-rc.1](https://github.com/TheCodeFighter/TaxBrokerReport/releases/tag/v1.0.0-rc.1) and its
code and documentation are on the
[main-legacy branch](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy). This
program replaces it: it reads the Trade Republic CSV export, so the PDF is not needed.
