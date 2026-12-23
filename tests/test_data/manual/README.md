# Manual test files (Trade Republic and Interactive Brokers, 2022 to 2025, and a 2021 file)

Four synthetic Trade Republic exports and four synthetic Interactive Brokers exports (Flex Query
XML), one of each for every year (and a ninth, standalone Trade Republic file for developer mode,
see below), for trying the application by hand in the
browser and for checking the XML in eDavki. Every name, amount and date is made up. The browser
tests (`frontend/e2e/`) read these files and answer as the tables below say: change the files, this
README and those tests together. Each file has the rows of its own year, so together they are
one history, the way consecutive exports from the brokers are. Every ISIN of the Interactive
Brokers files is made up (`XX` and `XS` prefixes); the reference files know none of them.

Rules for these files:

- **Load all eight files and pick the year** (the four CSV files under Trade Republic, the four
  XML files under Interactive Brokers). A year needs the purchases of the earlier years (a
  sale without its purchase is an incomplete history, which is its own scenario below). To see one
  scenario alone, load only the files it needs.
- **Every supported or handled case has a row here.** A new feature adds its rows to the file of a
  year where it fits (see the skill `taxbrokerreport-development`, "Manual test files"), and a line
  to the tables below.
- **A case that would block every form is not here.** A row type the parser does not know blocks
  all forms of every year by design. Try that with a copy of a file.
- Foreign amounts use the real built-in ECB rates of the day, so the broker rate (`fx_rate`) is
  about the same as the official one. Use the taxpayer file `tests/test_data/cli/taxpayer.json`
  (all values made up, tax number `12345679`) or type any made-up details in the browser.

The Interactive Brokers files are written from the export contract in `docs/developer/architecture/architecture.md`
("Interactive Brokers export contract"): the trade rows have the attributes of a real export, but
the dividend, withholding tax, payment in lieu, broker interest, coupon and corporate-action rows
(`type` values and attributes) are **not yet confirmed on a real export**, because no real export
with such rows was available. If a real file shows another spelling, change the parser, these
files and the contract together.

Command line, with the answers of 2023 (the order is the order of the questions):

```sh
printf 'capital\n2 : 1\n\nyes\n1\ndividends\nordinary\nyes\nexclude\nexclude\n' | scripts/report.sh --year 2023 \
  --taxpayer tests/test_data/cli/taxpayer.json --trade-republic \
  tests/test_data/manual/trade_republic_2022.csv tests/test_data/manual/trade_republic_2023.csv \
  tests/test_data/manual/trade_republic_2024.csv tests/test_data/manual/trade_republic_2025.csv \
  --ibkr tests/test_data/manual/ibkr_2022.xml tests/test_data/manual/ibkr_2023.xml \
  tests/test_data/manual/ibkr_2024.xml tests/test_data/manual/ibkr_2025.xml
```

The source numbers in the messages follow the order Trade Republic files first, then Interactive
Brokers files, each as given (`source-0001` to `source-0004` are the CSV files, `source-0005` to
`source-0008` the XML files), the same as in the browser form.

Every year asks again the questions that its history needs (the app keeps no answers between
runs), so 2024 and 2025 also ask the classification of the unknown-class share and the split ratio.

## Instruments

| Name | ISIN | Rows | What it shows |
| --- | --- | --- | --- |
| Synthetic Basic Share | `XX0000000101` | buys 2022, sales 2022 and 2024 | FIFO over two lots, fees; the 2024 sale uses a lot that an earlier sale used in part |
| Synthetic Index Fund | `XX0000000102` | savings plan 2022, sale and distribution 2023 | savings-plan buys (`SAVINGS_PLAN_EXECUTED`), a sale over two lots, a distribution whose payer is not in the reference files |
| Synthetic Loss Share | `XX0000000103` | 2022 | loss with no purchase near it: the 30-day loss question |
| Synthetic Partly Blocked Share | `XX0000000104` | 2022, sale 2025 | loss with a purchase inside the 30 days that blocks 4 of 10 units: the question for the other 6 |
| Synthetic Blocked Share | `XX0000000105` | 2022 | loss fully blocked by a purchase in the files: no question, `F10` false |
| Synthetic December Share | `XX0000000106` | sale 2022-12-20, purchase 2023-01-05 | loss whose window reaches into January: with the 2023 file the purchase blocks it without a question; with the 2022 file alone the app asks |
| Synthetic Split Share | `XX0000000107` | buy 2022, split 2023, sales 2023 and 2025 | split without a ratio: the ratio question (answer 2 : 1) |
| Synthetic Reverse Split Share | `XX0000000108` | buy 2022, split 2024, sale 2024 | reverse split (answer 1 : 10) |
| Synthetic Quantity Share | `XX0000000109` | 2024 | 0.99999999 bought, 1 sold, no proof of rounding: the quantity question |
| Synthetic Rounding Share | `XX0000000110` | 2023 | three purchases of 0.333333334 units: the discarded digits prove rounding, no question, a warning |
| Synthetic Missing History Share | `XX0000000111` | 2025 | 1 bought, 2 sold: incomplete history, the exclusion question |
| Synthetic Dollar Share | `XX0000000112` | USD buys 2022 (one on a Saturday), sales 2022 and 2024 | trades in USD converted with the ECB rate of the day; the Saturday takes the rate of the Friday with a note; the 2024 sale is a loss with the loss question |
| Synthetic Token | `XX0000000114` | crypto 2023 | crypto: left out of Doh-KDVP by rule, listed in the excluded items |
| Synthetic Unknown Class Share | `XX0000000118` | blank asset class 2023 | classification question (answer `capital`), and its dividend asks the income type (`dividends`) |
| Synthetic Index Certificate | `XX0000000119` | derivative 2024 | derivative: left out of every form, not an investment of any form; one warning for the run with the count of its rows (2: the buy and the sale), no question |
| Synthetic Grouped Split Share | `XX0000000132` | buys 2025 (Trade Republic 10, Interactive Brokers 5), three split rows in 2025 (Trade Republic 2025-05-12 and 2025-05-20, Interactive Brokers 2025-05-14), sale 2025 | three nearby split rows of two brokers, one broker on two dates: the identity question (answer `1 1 2`), then one ratio question for each action (`2 : 1` and `2 : 1`) |
| Synthetic Ruble Share | `XX0000000121` | RUB 2023 (buy, sale and a dividend of 25.00 RUB on 2023-07-03) | the ECB has no ruble rate in 2023: `missing_exchange_rate`, the exclusion question of Doh-KDVP and a second one of Doh-Div (leave out: Doh-Div keeps its other rows and lists the ruble share; make no XML: no Doh-Div file; cancel: Doh-Div failed) |
| Synthetic Two Row Share | `XX0000000122` | buy 2022, one sale in two rows 2023 | two sale rows on one day |
| Synthetic Accumulating ETF | `XX0000000123` | savings plan and sale 2025 | sale over three lots |
| Synthetic Spare Change Share, Synthetic Saveback Share | `XX0000000127`, `XX0000000128` | 2025 | `BENEFITS_SPARE_CHANGE_EXECUTION` and `BENEFITS_SAVEBACK_EXECUTION` buys |
| Synthetic Private Fund | `XX0000000130` | 2024 | private-market buy and sell: skipped, only a cash amount |
| Synthetic Bond A 2025 | `XS0000000201` | USD bond, buy 2022, coupons 2022 to 2025, sale 2023, maturity 2025 | bond left out of Doh-KDVP, coupons in Doh-Obr, the bond-type question on a sale or maturity (`ordinary`), the maturity rows |
| Synthetic Bond B 2030 | `XS0000000202` | 2024 | a bond sold in the year; answer `discount` to see Doh-Obr blocked for it and the exclusion question |
| Synthetic US Share (IBKR) | `XX0000000115` | USD buy 2022, dividend 2022, payment in lieu 2023, split 2024, sale 2025 | an Interactive Brokers stock in USD: a dividend with 15 % withholding (`Dividends` and `Withholding Tax` rows with one `actionID`), a payment in lieu of a dividend (warning `substitute_dividend_payment`), a 2 : 1 split (`FS`) whose ratio is asked in 2025 (answer `2 : 1`), a sale of the 20 units after the split |
| Synthetic Two-Broker Split Share | `XX0000000116` | buy 10 on Trade Republic 2023-03-01, buy 5 on IBKR 2023-03-02, split rows 2024-06-10 (Trade Republic) and 2024-06-12 (IBKR, own `actionID`), sale of 30 on IBKR 2024-09-16 | one split booked by two brokers on two dates: one question asks whether the rows are one split (answer `yes`, then `2 : 1`), the split is applied once to the pool of 15 units (30 after it), and the warning `corporate_action_sources_mismatch_possible` says that the rows of 2024 come from two files |
| Synthetic Cross Broker Share | `XX0000000120` | buy 8 on Trade Republic 2023, buy 5 on IBKR 2024, sale of 10 on IBKR 2025 | one FIFO pool across two brokers: the sale uses the 8 Trade Republic units first, then 2 of the IBKR units |
| Synthetic Cross Broker Loss Share | `XX0000000138` | buy 10 @ 20 on Trade Republic 2024-03-04, sale of 4 @ 15 on Trade Republic 2024-12-16 (a loss), buy 4 @ 16 on IBKR 2025-01-08 | the 30-day loss rule across brokers: the purchase at the other broker 23 days after the sale replaces all 4 units, so 2024 asks nothing and the sale has `F10` false; 2025 has no sale and no row. With the Trade Republic files only, the replacement is missing and 2024 asks the loss question of this share (answer `no`: `F10` true) |
| Synthetic IB Bond 2025 (IBKR) | `XS0000000203` | USD bond buy 2023 with accrued interest, coupon 2023, maturity 2025 | an IBKR bond: left out of Doh-KDVP, the coupon is a Doh-Obr row, the bond-type question on the maturity (`ordinary`) |
| Synthetic Cash Takeover (IBKR) | `XX0000000133` | USD buy 2023-03-01 (10 @ 40), takeover for cash 2024-09-03 (`TC`, 10 units out, USD 500 in) | a takeover for cash is a sale on the date of the row: one Doh-KDVP sale in 2024, the warning `corporate_action_applied` (it may not be the date FURS counts), no question |
| Synthetic Renamed Share (IBKR) | `XX0000000134` and `XX0000000135` | buy 20 @ EUR 15 of the old ISIN 2023-03-01, sale of 5 of the old ISIN 2024-02-20 @ 16, ISIN change 2024-03-04 (`IC`, two rows of one action, 15 units), sale of 5 of the new ISIN 2024-06-03 @ 17, sale of 10 of the new ISIN 2025-03-03 @ 18 | the ISIN change question in 2024 and in 2025 (answer `yes`, `1 : 1`, an empty line for the date of the rows): the sale before the change stays listed under the old ISIN, the sale after it under the new ISIN, so the 2024 Doh-KDVP has two lists of one pool, each with its own purchase row of the units its sale uses |
| Synthetic Merged Share (IBKR) and Synthetic Acquirer (IBKR) | `XX0000000136` and `XX0000000137` | USD buy 2023-03-01 (10 @ 40) of the merged share, merger of two companies 2024-06-03 (`TC`, one action of two ISINs: 10 units of `XX0000000136` out with no cash, 4 units of `XX0000000137` in with the broker's `value` USD 520), sale of the 4 new units 2025-02-03 @ USD 140 | the merger question in 2024 and in 2025 (answer `taxable`, an empty line for the value of the rows, an empty line for the date): a sale of the merged share at USD 520 and a purchase of the acquirer at USD 520 / 4 = USD 130 on 2024-06-03, with the warning `corporate_action_applied` (FURS may count another date). The answer `deferred` instead carries the lot to the acquirer with its purchase of 2023-03-01 (see "Doh-KDVP rows") |
| Synthetic Fractional Share (IBKR) | `XX0000000139` | buy of 0.0004 units @ EUR 100 on 2025-03-10 (`notes="FP;P"`), commission EUR 0.00002, never sold | a fractional buy whose commission is below EUR 0.0001: the row is read and the fee is 0 (before, the whole trade was skipped with an `invalid_value` error on `ibCommission`). The shares stay held, so no form gets a row |
| Option on the US share (IBKR) | none | sale of one call 2024 | an `OPT` trade: a derivative, left out of every form with the warning `margin_or_leverage_rows_left_out` (Doh-IFI is yours to file) |
| Synthetic Slovenian Bond | `SI0031102153` | 2024, 2025 | a bond of a Slovenian issuer (the ISIN is borrowed from the reference files): its coupon is a normal Doh-Obr row; the 2024 coupon has tax in the export and gets the `slovenian_coupon_tax` warning |

## Income and other rows

| Rows | Years | What it shows |
| --- | --- | --- |
| Apple (US), Johnson & Johnson (US), Novartis (CH), TotalEnergies (FR) dividends | most years | foreign dividends in USD, CHF and EUR with foreign tax; the treaty text of the country is claimed; no tax (J&J) is a blank tax |
| Synthetic German Share (`DE0000000066`) dividend with tax | 2025 | a payer that is not in the reference files: the country `DE` comes from the ISIN (warnings `dividend_payer_not_found` with the country filled and `payer_country_from_isin`), the row has `PayerCountry` and `SourceCountry` `DE`, no payer name or address, and the treaty text of `DE`; no question |
| Krka (SI) dividend | 2022 to 2025 | a Slovenian payer deducts the tax itself: an excluded item, not in Doh-Div |
| Banco Bradesco (BR) dividend in BRL, with tax | 2022 | no treaty text for the country: the treaty question (`other` and a text, or `no`) |
| NVIDIA (US) dividend with tax | 2022, 2024 | two reference rows that differ: the payer question (pick a row or skip) |
| British American Tobacco (GB) dividend in GBP | 2023, 2025 | two reference rows that differ: the payer question |
| Distribution of a fund and a dividend of a yen share | 2022, 2023, 2024, 2025 | payer not in the reference files: the row is made, with a warning |
| A dividend without a name | 2025 | the row is made, the name is left empty |
| Interest on cash, monthly | 2022, 2023 (up to 2023-12-05) | Trade Republic interest before 2023-12-06 is Doh-Obr |
| One negative interest payment (-1.25, debit interest) | 2022 | not a row of Doh-Obr and not netted against the other payments; a warning `interest_payment_not_positive` |
| Interest on cash from 2023-12-06 (6.00 on the 6th, 6.50 on the 29th) | 2023 | from 2023-12-06 it is deposit interest (Doh-DHO); the total is EUR 12.50, so the app asks whether other banks bring it above EUR 1,000 |
| Interest on cash, monthly, with one payment of 0.00 and one of -2.40 | 2024 | total EUR 427.80, below EUR 1,000: the same question; the 0.00 and the -2.40 payment are not rows (not netted) and each gets a warning |
| Interest on cash, 12 payments of 95.00 | 2025 | EUR 1,140, above EUR 1,000: Doh-DHO is made without a question |
| Interactive Brokers: dividend USD 20.00 with USD 3.00 tax (15 %) of the US share | 2022 | one Doh-Div row, EUR 18.04 with EUR 2.71 tax at the rate of 2022-03-10 (1.1084); the country `US` comes from the export, the payer is not in the reference files (warning), the treaty text of `US` |
| Interactive Brokers: broker interest USD 5.00 (entity `IB-IE`) | 2022 | one Doh-Obr row of EUR 4.54 (rate 1.1005 of 2022-04-04), payer *Interactive Brokers Ireland Limited* from `broker_payers.csv` |
| Interactive Brokers: coupon USD 30.00 and accrued interest paid USD 5.00 | 2023 | one Doh-Obr coupon row of EUR 27.73 (rate 1.0819 of 2023-06-15); the accrued interest is not deducted (warning `coupon_accrued_interest_not_deducted`) |
| Interactive Brokers: payment in lieu of a dividend USD 2.00 | 2023 | one Doh-Div row of EUR 1.85 (rate 1.0809 of 2023-06-14) and the warning `substitute_dividend_payment`, which every year lists because the app lists the warnings of all files |
| Interactive Brokers: data fee EUR 4.00, deposit EUR 1,000.00 | 2025 | ignored rows (no tax meaning): no event and no message |
| Saveback, stock perk, referral, bonus | most years | benefits: information only, shown in the summary |
| Card payment, deposit, transfer, card fee | every year | ignored rows |
| `TAX_REFUND`, `WARRANT_EXERCISE`, `FIXED_INCOME` | 2022, 2023, 2025 | recognised but not supported: an error that is about no form, nothing else blocks |
| The last interest row of 2022 repeated at the top of 2023 | 2022, 2023 | an exact duplicate across two files is merged: counted once |
| Fees on trades (EUR and USD) | 2022, 2023, 2024 | fee totals in the summary, never in a form |

## Questions and answers

The answers below make every year succeed. The order is the order the command line asks them.

| Year | Questions in order | Answers | Result |
| --- | --- | --- | --- |
| 2022 | 30-day loss (Partly Blocked), 30-day loss (Loss Share), treaty text for BR, payer of NVIDIA | `yes`, `no`, `other` and a text such as `Article 10`, `1` | Doh-KDVP; Doh-Div 8 rows (one is the IBKR dividend); Doh-DHO no data; Doh-Obr 15 rows (12 interest payments, 2 coupons and the IBKR broker interest) |
| 2023 | class of the unknown share, split ratio, payer of BAT, type of the unknown dividend, bond type, deposit total, exclusion (ruble share) | `capital`; `2 : 1`, an empty line (the row date), `yes`; `1`; `dividends`; `ordinary`; `yes`; `exclude` | Doh-KDVP without the ruble share; Doh-Div 7 rows (one is the IBKR payment in lieu); Doh-DHO 1 row; Doh-Obr 15 rows (one is the IBKR coupon) |
| 2024 | class of the unknown share, bond type (Bond B), deposit total, reverse split ratio, payer of NVIDIA, one split of the two-broker share, 30-day loss (Dollar Share), quantity, ISIN change (renamed share), merger of two companies (merged share), exclusion (Doh-Obr, Bond B) (the cash takeover asks nothing) | `capital`; `discount`; `no`; `1 : 10`, an empty line, `yes`; `1`; `yes` (one split), `2 : 1`, an empty line (the row date), `yes`; `yes`; an empty line (the units left); `yes`, `1 : 1`, an empty line (the date of the rows); `taxable`, an empty line (the value of the rows, USD 520), an empty line (the date of the rows); `exclude` | Doh-KDVP generated with 10 lists for the nine investments with a sale (the certificate is not one of them; one is the cash takeover; the renamed share is two lists; one is the merged share), with the warning `corporate_action_sources_mismatch_possible` for the two-broker share and the warning `corporate_action_applied` for the takeover and for the merger; Doh-Div 5 rows; Doh-DHO no data; Doh-Obr 3 rows without Bond B; two warnings `margin_or_leverage_rows_left_out`, one for each broker (Trade Republic 2 rows, Interactive Brokers 1 row) |
| 2025 | class of the unknown share, split ratio, quantity (2024 sale), payer of BAT, which split rows of the grouped share are one action, split ratio of action 1, split ratio of action 2, bond type (maturity of Bond A), split ratio (IBKR US share), ISIN change (renamed share), merger of two companies (merged share), bond type (maturity of the IBKR bond), exclusion (missing history) | `capital`; `2 : 1`, an empty line, `yes`; an empty line; `1`; `1 1 2`; `2 : 1`, an empty line, `yes`; `2 : 1`, an empty line, `yes`; `ordinary`; `2 : 1`, an empty line, `yes`; `yes`, `1 : 1`, an empty line; `taxable`, an empty line, an empty line; `ordinary`; `exclude` | Doh-KDVP without the missing-history share, with the grouped share (40 units), the renamed share under its new ISIN, the acquirer (the new shares of the merger) and the warning `corporate_action_sources_mismatch_possible`; Doh-Div 8 rows; Doh-DHO 1 row; Doh-Obr 3 rows |

Other answers to try: `no` to a loss question writes `F10` true and `yes` writes `F10` false with a
warning; `cancel` blocks; a deposit answer `yes` in 2024 makes Doh-DHO from EUR 427.80; `skip` on a
payer question leaves the payer name and address empty with a warning (the country of the rows stays: `US` for NVIDIA, `GB` for BAT, and the treaty text with it); `exclude` on the unknown-class share removes it
(a warning says so).

## What the browser shows

Every question above has a screen in the browser, including the exclusion (failure) questions of
the ruble share, the missing-history share and Bond B. Nothing is preselected on
any screen.

| Year | Question screens | Result blocks |
| --- | --- | --- |
| 2022 | 30-day loss (2), treaty text (BR: text or no claim), payer (NVIDIA: two rows or skip) | Doh-Div rows (8) with the treaty text of each country, the IBKR dividend with its `US` country and no payer name, the Krka dividend in the excluded items, Doh-Obr rows grouped into interest on cash and bond coupons (15 rows, the IBKR interest among them), the fee block with Trade Republic and Interactive Brokers, benefits |
| 2023 | class of the unknown share, split ratio, payer (BAT), income type of the unknown dividend, bond type, deposit total (EUR 12.50, no cancel button) | the reminder to add other banks in the Doh-DHO card after `yes`, a payer that is not found in the rows, fees and benefits |
| 2024 | class, bond type (`discount`), deposit total (EUR 427.80), reverse split ratio, payer, one split of the two-broker share (both rows, `yes`, then the ratio), 30-day loss, quantity, ISIN change of the renamed share (the two rows of 2024-03-04, 15 units; yes, 1 : 1, the date), merger of the merged share (the two rows of 2024-06-03 with the value USD 520; taxable, the value, the date) | the renamed share in two Doh-KDVP lists (the sale of 2024-02-20 under `XX0000000134`, the sale of 2024-06-03 under `XX0000000135`); Doh-DHO no data after `no`, from EUR 427.80 and the reminder after `yes`; a coupon with tax in the export (evidence mark); the two warnings about left-out derivative rows (2 rows of Trade Republic, 1 row of Interactive Brokers) in the shared list |
| 2025 | class, split ratio, quantity, payer, identity question of the grouped share (three rows, each with its action number; the two shortcuts; `1 1 2`), two split ratios (`2 : 1`), bond type (Bond A), split ratio (IBKR US share, `2 : 1`), ISIN change of the renamed share (the two rows of 2024-03-04; yes, 1 : 1, the date), merger of the merged share (taxable, the value, the date), bond type (IBKR bond) | the cross-broker sale in Doh-KDVP, Doh-DHO above EUR 1,000 with no reminder, the dividend without a name, benefits |

Not reachable from a Trade Republic export, covered by the frontend tests: an interest payment of
an unknown type (the choice `other_interest` and its kinds) and fees with a missing exchange rate.

## Approximate tax to pay

After the fees and benefits the summary (and the result screen, "Približni davek za plačilo") shows
the approximate tax of each form with data and the total, with the answers of the table above. The
amounts come from `scripts/report.sh` and the browser tests check them as literals. The checks by hand:
Doh-DHO 2025 is (12 x 95.00 - 1,000.00) x 25 % = 35.00, the 2023 interest of EUR 12.50 is below the
allowance (0.00), and the 2024 dividends give a tax of 8.19, which is up to EUR 10 and so is shown
as "probably no tax to pay" and counts 0 in the total.

| Year | Doh-KDVP | Doh-Div | Doh-DHO | Doh-Obr | Total |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2022 | 43.02 | 16.11 | no data | 21.41 | 80.54 |
| 2023 | 28.23 | 15.36 | 0.00 | 31.40 | 74.99 |
| 2024 | 99.74 | 8.19 (not assessed) | no data | 12.20 | 111.94 |
| 2025 | 166.82 | 22.82 | 35.00 | 12.93 | 237.57 |

## Doh-KDVP rows to check in eDavki

| Year | ISIN | Rows (`F1`/`F6` date, `F3`/`F7` units, `F4`/`F9` EUR per unit, `F10`) |
| --- | --- | --- |
| 2022 | `XX0000000101` | purchase 2022-01-12 10 @ 10; purchase 2022-03-15 5 @ 20; sale 2022-06-14 15 @ 30, `F10` true |
| 2022 | `XX0000000104` | purchase 2022-01-20 10 @ 10; sale 2022-04-04 10 @ 8, `F10` false after the answer `yes` |
| 2022 | `XX0000000105` | purchase 2022-07-01 4 @ 10; sale 2022-09-01 4 @ 8, `F10` false (blocked by the purchase of 2022-09-15) |
| 2022 | `XX0000000112` | purchase 2022-03-10 6 @ 9.02201371 (10 USD at 1.1084); sale 2022-09-14 6 @ 14.01401401 (14 USD at 0.999) |
| 2023 | `XX0000000107` | purchase 2022-02-02 4 @ 50 (5 units at 100 become 10 units at 50); sale 2023-06-14 4 @ 70 |
| 2023 | `XX0000000110` | three purchases of 0.33333333; sale 2023-03-01 0.99999999 @ 36 |
| 2023 | `XX0000000122` | purchase 2022-10-04 7 @ 10; two sale rows on 2023-12-12: 4 @ 13 and 3 @ 13.5 |
| 2024 | `XX0000000101` | purchase 2022-03-15 5 @ 20 (the earlier 2022 sale used the other lot); sale 2024-02-20 5 @ 35 |
| 2024 | `XX0000000108` | purchase 2022-04-12 1 @ 50 (10 units at 5 become 1 unit at 50); sale 2024-10-08 1 @ 60 |
| 2024 | `XX0000000116` | purchase 2023-03-01 20 @ 25 (10 units at 50 become 20 units after the 2 : 1 split) and purchase 2023-03-02 10 @ 25 (Interactive Brokers, 5 units at 50 become 10); sale 2024-09-16 30 @ 30, `F10` true (gain EUR 150.00) |
| 2024 | `XX0000000109` | purchase 2024-02-06 0.99999999 @ 30; sale 2024-09-10 0.99999999 @ 36 (corrected from 1) |
| 2024 | `XX0000000133` | purchase 2023-03-01 10 @ 37.43916136 (USD 40 at 1.0684); sale 2024-09-03 10 @ 45.31037608 (USD 500 / 10 = USD 50 at 1.1035), `F10` true (gain about EUR 78.71) |
| 2024 | `XX0000000134` | purchase 2023-03-01 5 @ 15 (5 of the 20 units); sale 2024-02-20 5 @ 16, `F10` true (gain EUR 5.00); `F8` 5, then 0 |
| 2024 | `XX0000000135` | purchase 2023-03-01 5 @ 15 (bought as `XX0000000134`, `F2` `B`; the units of the next 5 of the 15 left at the change); sale 2024-06-03 5 @ 17, `F10` true (gain EUR 10.00); `F8` 5, then 0 |
| 2024 | `XX0000000136` | purchase 2023-03-01 10 @ 37.43916136 (USD 40 at 1.0684), `F2` `B`; sale 2024-06-03 10 @ 47.9616307 (USD 520 / 10 = USD 52 at 1.0842), `F10` true (gain about EUR 105.22) |
| 2024 | `XX0000000138` | purchase 2024-03-04 4 @ 20 (4 of the 10 units); sale 2024-12-16 4 @ 15, `F10` false (loss EUR 20.00, blocked by the IBKR purchase of 2025-01-08); `F8` 4, then 0 |
| 2025 | `XX0000000135` | purchase 2023-03-01 10 @ 15 (the last 10 units; the sales of 2024 are not listed); sale 2025-03-03 10 @ 18, `F10` true (gain EUR 30.00); the answer `no` instead asks the merger question for the renamed share |
| 2025 | `XX0000000137` | purchase 2024-06-03 4 @ 119.90407674 (USD 520 / 4 = USD 130 at 1.0842), `F2` `E`; sale 2025-02-03 4 @ 136.26630329 (USD 140 at 1.0274), `F10` true (gain about EUR 65.45); the answer `deferred` instead lists the purchase 2023-03-01 4 @ 93.5979034 (USD 400 / 4 = USD 100 at 1.0684), `F2` `E` |
| 2025 | `XX0000000115` | purchase 2022-02-15 20 @ 44.07227854 (10 units at USD 100, rate 1.1345, become 20 units after the 2 : 1 split); sale 2025-02-18 20 @ 57.43275582 (USD 60 at 1.0447), `F10` true |
| 2025 | `XX0000000120` | purchases 2023-05-09 8 @ 18 (Trade Republic) and 2024-03-12 2 @ 20 (Interactive Brokers, the 3 other units are not listed); sale 2025-03-11 10 @ 25, `F10` true |
| 2025 | `XX0000000104` | purchases 2022-01-20 10 @ 10 and 2022-04-20 4 @ 9; sale 2025-06-10 14 @ 12 |
| 2025 | `XX0000000123` | purchases 0.5, 0.5 and 0.2 units; sale 2025-09-02 1.2 @ 45 |
| 2025 | `XX0000000132` | purchase 2025-02-03 40 @ 10 (Trade Republic, 10 units at 40 become 40 units after the two 2 : 1 splits); sale 2025-09-15 40 @ 12, `F10` true (gain EUR 80.00); the Interactive Brokers purchase (5 units at 40, 20 units after the splits) is not used and not listed; warning `corporate_action_sources_mismatch_possible` |

## Developer mode (own file, year 2021)

`trade_republic_2021_developer_mode.csv` is not part of the 2022 to 2025 history. Load it **alone**
and pick the year **2021**. It has one instrument and two rows: `Synthetic Developer Share`
(`XX0000000131`), 2 units bought on 2021-02-01 @ 100 and 3 units sold on 2021-06-01 @ 120. The sale
needs 1 unit more than the purchase left, so the history is incomplete and nothing else is in the
file.

| Developer mode | What to do | Expected result |
| --- | --- | --- |
| Off | Load the file, year 2021, create the reports | Doh-KDVP failure question with the two normal choices (leave out, no XML); the error is `incomplete_history` for the 2021-06-01 sale |
| On (button at the bottom of the page) | Same, then choose the red third choice and press Confirm on the red screen | Doh-KDVP `generated`, UNSAFE marker, red notice, button "Save the UNSAFE Doh-KDVP file" saves `Doh-KDVP_2021_UNSAFE.xml` |
| On | Press Cancel on the red screen | The failure question comes back, no file |

Command line (answers: `developer`, then `confirm`):

```sh
printf 'developer\nconfirm\n' | taxbroker report --developer-export --year 2021 \
  --taxpayer tests/test_data/cli/taxpayer.json --trade-republic \
  tests/test_data/manual/trade_republic_2021_developer_mode.csv
```

(`scripts/report.sh` has no `--developer-export` option; use the browser, or the command above
inside the dev container.) The XML is for looking at only: eDavki may reject it, by design. The
smaller 2024 case with a purchase after the gap is `tests/test_data/cli/developer_export.csv`.

## Not in these files

- Units held more than 15 years (tax free): Trade Republic data cannot be that old. The unit tests
  cover the boundaries (`tests/unit`, the long-held cases).
- A Trade Republic header that repeats a column the parser reads (for example `price` twice):
  it blocks the whole file, so only the parser unit tests cover it.
- Rejected Interactive Brokers rows (a bad quantity, a missing ISIN, and so on): they block the
  capital form of every year, so they are in `tests/test_data/ibkr/rejected_rows.xml` and the
  parser tests. A file under the wrong broker (an XML file under Trade Republic, a CSV file under
  Interactive Brokers) gives a file error with its source number; the service tests cover it.
- Two split rows of one broker on one day with no broker action ID: the same identity question as
  the grouped share of 2025, so only the integration test
  `TwoSplitRowsOnOneDayAreGroupedAsOneActionInTheTerminal` covers it. A split that Interactive
  Brokers books in two accounts with one `actionID` is one action without a question (unit tests).
- Other answers to the identity question of 2025, to try by hand: `1 1 1` (one action: one ratio
  question with the three rows) and cancel (the investment is blocked with
  `corporate_action_ambiguous.cancelled`).
- A merger of two companies (`TC` rows of two ISINs, or the answer `no` to the ISIN change
  question): it blocks the investments (`unsupported_corporate_action`, key `.stock_merger`) and
  the exclusion question removes them. The integration tests
  `AnIsinChangeAnsweredNoIsAStockMerger` and the parser test `MergerWithSharesIsAStockMerger`
  cover it. Also not here: units left after a takeover for cash
  (`corporate_action_inconsistent`, key `.units_left_after_cash_merger`) and a trade across an ISIN
  change (`.trade_across_isin_change`): they block the investment and are covered by integration
  tests.
- A conflicting duplicate (the same transaction ID with different facts) rejects the whole group;
  see `tests/test_data/csv/merger/conflict.csv`.
- A row type the parser does not know, a CSV with a wrong header or
  a broken record: they block forms, so they are in `tests/test_data/csv/` and the parser tests.
