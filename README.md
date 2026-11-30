<div align="center">

<img src="docs/assets/icon.jpg" alt="TaxBrokerReport" width="160"/>

# TaxBrokerReport

**From broker export to eDavki draft, privately, on your own computer.**

Free, open-source tool for Slovenian investors. It turns Trade Republic and Interactive Brokers
exports into the FURS XML files for Doh-KDVP, Doh-Div, Doh-DHO and Doh-Obr.

[Slovenian version](README.sl.md) · [User guide](#user-guide) · [Developer documentation](#developer-documentation) · [Donate to Karitas](https://www.karitas.si/daruj/donacija/)

</div>

---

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

## Install

Packages are built by CI for Linux (x86-64 and arm64), Windows (x86-64) and macOS (Apple silicon
and Intel); the first published release comes with the beta. None of the packages are signed yet, so Windows
and macOS may warn you when you open the app (see
[code signing](docs/developer/development/code_signing.md)). Steps for each system, and how to
check where a file comes from, are in the [usage guide](docs/user/en/app_usage.md#install-and-start).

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
| Development | [build, run and tests](docs/developer/development/development.md), [code signing](docs/developer/development/code_signing.md), [Docker setup](docker/docker_doc.md) |
| Debugging | [debugging](docs/developer/debugging/debugging.md), [logging](docs/developer/debugging/logging.md) |

The earlier Qt application and its documentation are on the
[main-legacy branch](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy).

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
