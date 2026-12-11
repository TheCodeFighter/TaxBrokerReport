<div align="center">

<img src="docs/assets/icon_round.svg" alt="TaxBrokerReport" width="238"/>

# TaxBrokerReport

**From broker export to eDavki draft, privately, on your own computer.**

Free, open-source tool for Slovenian investors. It turns Trade Republic and Interactive Brokers
exports into the FURS XML files for Doh-KDVP, Doh-Div, Doh-DHO and Doh-Obr.

[Slovenian version](README.sl.md) · [Download](#download) · [User guide](#user-guide) · [Developer documentation](#developer-documentation) · [Donate to Karitas](https://www.karitas.si/daruj/donacija/)

</div>

---

> **Beta.** Version 2.0.0 is a beta: try it, check every value in eDavki before you file, and
> [report what is wrong](https://github.com/TheCodeFighter/TaxBrokerReport/issues/new?template=bug_report.yml).
> What it supports and its known limits are in the [changelog](CHANGELOG.md).

## What it does

For one tax year, the program reads your broker exports and writes the forms you import into
eDavki as drafts.

| Form | Content |
| --- | --- |
| **Doh-KDVP** | Capital gains from shares and ETFs: FIFO over all files and brokers, units past the holding period left out, the 30-day loss rule (*pravilo navidezne odsvojitve*) |
| **Doh-Div** | Dividends, with payer data, foreign tax and treaty relief |
| **Doh-DHO** | Interest on deposits, with the EUR 1,000 limit |
| **Doh-Obr** | Other interest: interest on cash at the broker, bond coupons |

**Supported brokers:** Trade Republic (CSV) and Interactive Brokers (Flex Query, XML).

<p align="center"><img src="docs/user/images/app_demo_en.webp" alt="Short demo: load the exports, answer the questions, download the XML" width="520"/></p>

The program never guesses. When the files alone cannot decide, it asks you; when it cannot produce
a safe result, it blocks the report and tells you why. The checks of the XML in eDavki are recorded
in [verification.md](docs/developer/finance/verification.md).

## Why TaxBrokerReport

- **Private.** It works offline. Your exports and tax data never leave your computer. The browser
  app saves only the taxpayer details, only when you tick "Remember my details", in a private file
  on this computer that you can delete there.
- **Complete history.** FIFO runs over every export you give it, overlapping files included, across
  all your brokers, so older purchases count.
- **Free and open source.** MIT licensed; every line can be checked.
- **Slovenian and English.** The app and the guides are in both languages.

## Download

Download the [latest release](https://github.com/TheCodeFighter/TaxBrokerReport/releases/tag/v2.0.0)
([all releases](https://github.com/TheCodeFighter/TaxBrokerReport/releases)).
Version 2.0.0 is a **pre-release** (a beta), so the page does not mark it **Latest**. Each release
has its notes, and [CHANGELOG.md](CHANGELOG.md) ([CHANGELOG.sl.md](CHANGELOG.sl.md) in Slovenian)
lists what the program supports and its known limits. In the file names `<version>` is the version
number, for example `2.0.0`.

**Which file do I take?**

| Your computer | How to know | File to download |
| --- | --- | --- |
| **Windows** 10 (1903 or newer) or 11, 64-bit | Any recent PC | `TaxBrokerReport-<version>-windows-x86_64.zip` |
| **Mac with Apple silicon** | Apple menu → "About This Mac" shows "Chip: Apple M1" (or M2, M3, M4) | `TaxBrokerReport-<version>-macos-arm64.dmg` |
| **Mac with an Intel chip** | "About This Mac" shows "Processor: Intel" | `TaxBrokerReport-<version>-macos-x86_64.dmg` |
| **Linux, Debian or Ubuntu**, Intel or AMD | `uname -m` prints `x86_64` | `TaxBrokerReport-<version>-linux-x86_64.deb` |
| **Linux, Debian or Ubuntu**, ARM (for example Raspberry Pi 4 or newer) | `uname -m` prints `aarch64` | `TaxBrokerReport-<version>-linux-aarch64.deb` |
| **Other Linux**, Intel or AMD | `uname -m` prints `x86_64` | `TaxBrokerReport-<version>-linux-x86_64.AppImage` or `TaxBrokerReport-<version>-linux-x86_64.tar.gz` |
| **Other Linux**, ARM | `uname -m` prints `aarch64` | `TaxBrokerReport-<version>-linux-aarch64.AppImage` or `TaxBrokerReport-<version>-linux-aarch64.tar.gz` |

Also download `SHA256SUMS` to check the file. The `.sbom.cdx.json` files are lists of the libraries
inside the programs; you do not need them.

None of the packages are signed yet, so Windows and macOS may warn you when you open the app (see
[code signing](docs/developer/development/code_signing.md)). Steps for each system, the warnings,
and how to check where a file comes from, are in the
[usage guide](docs/user/en/app_usage.md#install-and-start).

## User guide

Slovenian is the primary language; every guide also exists in English. The essentials are also on
the **Manual** (*Navodila*) page of the app.

| Part | Slovenian | English |
| --- | --- | --- |
| Install, start, make a report, the questions, the result | [uporaba_aplikacije.md](docs/user/sl/uporaba_aplikacije.md) | [app_usage.md](docs/user/en/app_usage.md) |
| Export from Trade Republic and Interactive Brokers | [izvoz_iz_borze.md](docs/user/sl/izvoz_iz_borze.md) | [broker_export.md](docs/user/en/broker_export.md) |
| Import into eDavki and check each form | [edavki.md](docs/user/sl/edavki.md) | [edavki.md](docs/user/en/edavki.md) |

## Developer documentation

English only. Start with [CONTRIBUTING.md](CONTRIBUTING.md).

| Area | Documents |
| --- | --- |
| Finance | [tax rules](docs/developer/finance/tax_rules.md), [FIFO](docs/developer/finance/fifo.md), [calculations](docs/developer/finance/calculations.md), [reference data](docs/developer/finance/reference_data.md), [verification](docs/developer/finance/verification.md) |
| Architecture | [architecture](docs/developer/architecture/architecture.md), [plan](docs/developer/architecture/plan.md), [diagnostics](docs/developer/architecture/diagnostics.md) |
| Development | [build, run and tests](docs/developer/development/development.md), [making a release](docs/developer/development/release.md), [code signing](docs/developer/development/code_signing.md), [Docker setup](docker/docker_doc.md) |
| Debugging | [debugging](docs/developer/debugging/debugging.md), [logging](docs/developer/debugging/logging.md) |

## Earlier version

Versions 1.x were a Qt desktop application that read the Trade Republic PDF tax report and wrote
Doh-KDVP, Doh-Div and Doh-DHO. It is not maintained and gets no fixes. Its last release is
[v1.0.0-rc.1](https://github.com/TheCodeFighter/TaxBrokerReport/releases/tag/v1.0.0-rc.1) and its
code and documentation are on the
[main-legacy branch](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy). This
application replaces it: it reads the Trade Republic CSV export, so the PDF is not needed.

## Support the project

If this tool saves you time or money, please consider a donation to
[Karitas Slovenija](https://www.karitas.si/daruj/donacija/) to help families in need.

## Disclaimer

This is an unofficial community tool. It is not tax advice, and it is not affiliated with FURS or
any broker. You are responsible for checking every value in the generated files and for filing
your return in eDavki.

This software is provided "as is" under the [MIT License](LICENSE), without warranty of any kind.
The developer assumes no liability for tax errors, fines or omissions.

## Contributing and contact

Contributions are welcome. Read [CONTRIBUTING.md](CONTRIBUTING.md) and the
[Code of Conduct](CODE_OF_CONDUCT.md) first. Report security vulnerabilities privately by following
[SECURITY.md](SECURITY.md). Questions or suggestions:
[tax.brokerage.report@gmail.com](mailto:tax.brokerage.report@gmail.com).

TaxBrokerReport is available under the [MIT License](LICENSE).
