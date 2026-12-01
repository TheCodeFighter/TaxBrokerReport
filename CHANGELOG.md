# Changelog

Each release has its own section, in English here and in Slovenian in
[CHANGELOG.sl.md](CHANGELOG.sl.md). The section of a version is also the text of its release on
GitHub, so its links are full addresses.

## 2.0.0 (beta)

**This is a beta.** Try it, check every value in eDavki before you file, and report what is wrong
(see "Found a bug?"). The stable release follows after the beta tests.

TaxBrokerReport turns the exports of your brokers into the XML files that you import into eDavki as
a draft of your return. It is a new application: it runs on your own computer, works offline and
sends nothing to the internet.

### Highlights

- **Four forms:** Doh-KDVP (capital gains), Doh-Div (dividends), Doh-DHO (deposit interest) and
  Doh-Obr (other interest: cash at the broker, bond coupons). Each form is made, or blocked with a
  reason, on its own.
- **Two brokers:** Trade Republic (CSV) and Interactive Brokers (Flex Query, XML). You can load
  several files and both brokers in one run.
- **FIFO over your whole history**, across all files and brokers, with the 30-day loss rule
  (*pravilo navidezne odsvojitve*) and the holding period (15 years; 20 years for a sale before
  2022).
- **It asks, it does not guess.** Open points (a loss, a split ratio, the kind of an investment, a
  payer) are questions in the app; when it cannot produce a safe result it blocks the report and
  says why.
- **Slovenian and English**, in the app and in the guides.
- **Packages for Linux, Windows and macOS**, with a checksum file and a build attestation for every
  file.

### Supported tax years and forms

| Form | XML schema | eDavki draft import checked for tax years |
| --- | --- | --- |
| Doh-KDVP | `Doh_KDVP_9` | 2023, 2024, 2025 |
| Doh-Div | `Doh_Div_3` | 2024, 2025 |
| Doh-DHO | `Doh_DHO_4` | 2024, 2025 |
| Doh-Obr | `Doh_Obr_2` | 2022, 2024, 2025 |

- A report can be made for any tax year, with the same schemas. The exchange rates of the ECB for
  2016 to 2025 are built in; a trade in a foreign currency in another year (2026) needs the ECB file
  of that year (the user guide shows how).
- Every check is recorded in [verification.md](https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/docs/developer/finance/verification.md).
  A draft import shows that eDavki accepts the file; it does not show the tax that eDavki will
  calculate.

### Known limits

- **Brokers:** only Trade Republic and Interactive Brokers. Revolut and eToro are not supported yet.
  Derivatives (Doh-IFI) are not supported; their rows are left out with a warning. Margin is not
  supported.
- **Only Slovenian tax residents.**
- **Doh-Div type code:** the app writes type `1` (dividend) for every payment. Whether the payout
  of a foreign fund or ETF needs type `4` is not confirmed by FURS.
- **Trade Republic bonds:** the purchase, the coupon and the maturity rows of a bond follow the
  shapes of one real export; some other bond rows (for example a redemption) are only guesses.
  Check a report that has bonds with extra care.
- **Unsigned programs:** the Windows and macOS packages are not signed, so the first start shows a
  warning. The user guide has the steps and shows how to check where a file comes from.
- **Draft rows to complete:** a dividend or coupon whose payer is not in the built-in reference
  files is written with empty payer facts and a warning; you complete them in eDavki.

Details are in "Limits and support" of the
[user guide](https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/docs/user/en/app_usage.md#limits-and-support).

### Found a bug?

Open an issue with the
[bug report form](https://github.com/TheCodeFighter/TaxBrokerReport/issues/new?template=bug_report.yml).
Never put personal data in it: no amounts, tax numbers, names or export files. Give the text of
the message the app shows (without amounts or names) and, if you can, a few made-up rows that show
the problem. The support report of the app (the **Support** page, it also holds the message codes)
is for e-mail only:
[tax.brokerage.report@gmail.com](mailto:tax.brokerage.report@gmail.com). A security problem is
never reported in public (see
[SECURITY.md](https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/SECURITY.md)).

### The earlier Qt application

Versions 1.x were a Qt desktop application that read the Trade Republic PDF tax report. It is not
maintained and gets no fixes. Its last release is
[v1.0.0-rc.1](https://github.com/TheCodeFighter/TaxBrokerReport/releases/tag/v1.0.0-rc.1) and its
code and documentation are on the
[main-legacy branch](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy). This
application replaces it and reads the Trade Republic CSV, so the PDF is not needed.

### Disclaimer

This is an unofficial community tool. It is not tax advice and it is not affiliated with FURS or any
broker. You are responsible for checking every value in the generated files and for filing your
return in eDavki. The software is provided "as is" under the MIT License, without warranty of any
kind.
