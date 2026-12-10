# Reporting year and trade history (capital gains)

## What this document explains

The user chooses one calendar year for the tax report. Only results from that year appear in the
report, but the app must still read older trades to calculate those results correctly.

The app first combines the imported files, removes duplicates, and sorts all events as described
in [`architecture.md`](../architecture/architecture.md). Detailed FIFO and corporate-action rules belong in
[`fifo.md`](fifo.md). Currency conversion, rounding, and broker-fee rules belong in
[`calculations.md`](calculations.md). Application diagnostics and independent XML result statuses
belong in [`diagnostics.md`](../architecture/diagnostics.md).

## Useful terms

- **Selected year**: the calendar year chosen by the user.
- **Tax date**: the date that decides which tax year an event belongs to. In the code, this is
  `EventMetadata::mTaxDate`.
- **Ledger**: the full ordered history of buys, sales, and corporate actions.
- **FIFO**: shares bought first are treated as sold first.
- **FIFO match**: an internal link between one sale and the units it uses from one purchase. It
  is used for the purchase value, holding periods and the loss rule. It is never a Doh-KDVP row.
- **Filing row**: one purchase or sale row in the Doh-KDVP *popisni list*, as defined in
  [Doh-KDVP filing rows](#doh-kdvp-filing-rows).
- **Corporate action**: an event such as a share split, reverse split, merger, or spin-off.

## Main rule

The selected year controls what appears in the report. It does not limit the older history used in
the calculation.

For a selected year `Y`:

- the year starts on 1 January;
- the year ends on 31 December; and
- both dates are included.

The tax date controls these limits. A broker timestamp must not move an event into another tax
year.

The app must accept any supported reporting year. It must reject an invalid year before processing
starts. It must not silently replace an invalid year with the current year or another value.

The selected-year input is a required integer from 2000 through 9999, inclusive. There is no
restriction to the current year. Missing values, values below 2000 and larger integers produce
`invalid_reporting_year` before ledger preparation. Validate the integer before converting it to
`std::chrono::year`, whose narrower representation must not wrap a rejected selection.

## How the report is built

Every report run starts with an empty ledger:

1. Combine, deduplicate, and sort all imported events.
2. Process every buy, sale, and relevant corporate action up to the end of the selected year.
3. Use older buys and sales to build the correct FIFO position.
4. Add a sale to the report only when it happened in the selected year. An earlier purchase
   appears only as a purchase row for the units that in-year sales use.
5. Include every in-year capital sale for each processable ISIN. [`fifo.md`](fifo.md) defines the
   explicit incomplete-history exception. How units past the holding period are listed is open
   (see [Long-held investments](#long-held-investments)).

Each report run rebuilds its own ledger. Running a report for one year must not change the result
of a later run for another year.

| Event date | What the app does |
| --- | --- |
| Before the selected year | Process it to build the correct history. Do not report an earlier sale. List an earlier purchase only with the units that in-year sales use. |
| During the selected year | Process it and report any required result. |
| After the selected year | Do not add it to the ledger or report it. |

There is one limited exception for loss eligibility. Keep the adjacent-year events needed for the
30-day loss check in a separate analysis view. December of the preceding year can affect a January
sale, and January of the following year can affect a December sale. Relevant acquisitions,
disposals, and supported corporate actions establish replacement quantities in that view. They do
not add later events to the selected year's FIFO ledger or report.

## Older trades and corporate actions

All supplied buys and sales before the selected year are part of the history. An older sale uses
up FIFO shares even though that sale does not appear in the selected-year report.

Corporate actions before or during the selected year are applied at the correct point in time
when building its FIFO ledger. Corporate actions after the selected year do not change that ledger
or its closing position. An action in the following year may still be used in the separate 30-day
loss-eligibility check when it affects replacement quantities; it is not applied to the selected
year's inventory or reported as an event in that year. The corporate-action rules decide how
quantities, values, and purchase dates change.

Dividends and interest do not create FIFO shares. They can appear in their reports only when their
tax date is inside the selected year.

## Doh-KDVP filing rows

The app keeps two separate models:

- **Internal FIFO matches** link each sale to the purchase units it uses. They decide the purchase
  value, holding periods and the loss rule. They are never written to XML as they are.
- **Filing rows** are the purchase and sale rows of the Doh-KDVP *popisni list* for one ISIN. They
  are built from the in-year sales and their FIFO matches.

### What the official instructions say

Section 11 of the Doh-KDVP instructions (`doh_odm_kdvp_25.n.sl.pdf` for 2025 and later; the same
text is in `doh_odm_kdvp_20.n.sl.pdf`):

> *V popisni list se vpišeta ločeno za vsako vrsto vrednostnega papirja oziroma investicijskega
> kupona vsaka pridobitev in vsaka odsvojitev vrednostnega papirja oziroma investicijskega kupona.
> Posamezna pridobitev vrednostnega papirja oziroma investicijskega kupona se vpiše v samostojno
> vrstico tako, da se izpolnijo stolpci 1, 2, 3, 4, 5 in 8 ter 11. Posamezna odsvojitev
> vrednostnega papirja oziroma investicijskega kupona se vpiše v samostojno vrstico tako, da se
> izpolnijo stolpci 6, 7, 8, 9 in 10.*
>
> *Popisni list se izpolnjuje za tiste vrednostne papirje oziroma investicijske kupone, ki so bili v
> koledarskem letu odsvojeni pred potekom petnajstih let od dneva, ko so bili pridobljeni.*
>
> *V stolpec 3 se vpiše količina pridobljenih vrednostnih papirjev oziroma investicijskih kuponov v
> posameznem poslu, razvidna iz obračuna o opravljenem poslu pridobitve oziroma iz drugega
> dokumenta, iz katerega je razvidna pridobitev.*
>
> *V stolpec 8 se vpiše izračunana zaloga vrednostnih papirjev oziroma investicijskih kuponov.
> Zaloge istovrstnega kapitala se vodijo po metodi zaporednih cen (FIFO).*

In short: each purchase and each sale is its own row; a purchase row fills F1 to F5 (and F11), a
sale row fills F6, F7, F9 and F10; both fill F8, the stock calculated by FIFO. A list is needed
only for an investment sold in the year. The schema allows either `Purchase` or `Sale` in a row,
followed by `F8`.

### Project rule: list only the units this year's sales use

For selected year `Y`, the app writes a *popisni list* only for an ISIN with at least one sale in
`Y`. The list contains:

- **One sale row for each sale in `Y`**, with the sale quantity (`F7`) and unit value (`F9`). A
  sale that uses several purchases stays one sale row. `F7` leaves out units past the holding
  period ([Long-held investments](#long-held-investments)), and a sale with only such units has no
  row. The only other exception is a sale whose loss the 30-day rule blocks only in part: it has
  one row for each run of units with the same `F10` ([The 30-day loss
  rule](#the-30-day-loss-rule)), and the quantities add up to the listed units of the sale.
- **One purchase row for each purchase that a sale in `Y` uses.** `F1` and `F4` come from that
  purchase. `F3` is the number of its units used by all sales in `Y` together, not the full
  purchase quantity, and again without units past the holding period.
- **A lot a split or reverse split changed** lists the units after the split (`F3`) and `F4` =
  the exact basis of those units over their number, rounded once to 8 decimals, half away from
  zero ([`calculations.md`](calculations.md)), with the original purchase date (`F1`). The split
  itself has no row. A purchase that sales of `Y` use both before and after a split has one row
  for each run of the same state, all at the purchase position, in the order the sales use them;
  `F4` is the price of that state. After a split and a reverse split that cancel, units sold
  before, between and after them are three rows, so a FIFO over the rows keeps each sale's gain.
- **No row for a sale before `Y`.** It was reported in its own year. The purchase units it used
  are left out of the purchase rows. Its gain or loss counts only in that year: a capital loss
  reduces only the gains of the same tax year and is not carried forward (ZDoh-2 Article 97), so
  an earlier-year loss neither appears in nor blocks the list of `Y`. The one exception in Article
  97, third paragraph (a loss on shares bought before new shares from a capital increase out of
  company funds), follows a corporate action that the app does not support and blocks.
- **No row for unused units.** Units still held at the end of `Y` appear in the list of the year
  in which they are sold.
- Rows follow the ledger order (tax date, timestamp, input sequence). A purchase row sits at its
  purchase position.
- `F8` is the running total of the listed purchase units minus the listed sale units. Every sale
  uses only earlier purchases, so `F8` is never negative, and it is 0 after the last sale row.
- `F2` (way of purchase) is `B` (*nakup*, purchase) for every broker purchase, and `E` for the
  new shares of a merger of two companies ("Merger of two companies"). `A`
  (*vložek kapitala*) is a capital contribution to one's own company and is not used.
- `F10` exists only on sale rows. It is `true` (*Da*) unless the 30-day loss rule blocks the loss,
  and `false` (*Ne*) for the blocked part ([The 30-day loss rule](#the-30-day-loss-rule)). A
  profitable sale gets `true`. The only exception is the developer-mode export of a sale with
  unknown purchase value ([`fifo.md`](fifo.md)), which leaves `F10` out.

This is simpler for the user than repeating the full history every year. It differs from a literal
reading of section 11: `F3` (and `F7` when units are past the holding period) is not always the
confirmation quantity, and `F8` is the stock of the listed units, not the whole holding. The gains do not change: a FIFO over the listed rows uses the
same units as the internal matches. This reading must be confirmed with an eDavki draft import
before release. eDavki imports such a list as a draft (scenario S1 in
[`verification.md`](verification.md), 2026-10-27); a draft does not show the calculation.

If the unit value of a split lot does not fit `F4` (a `UnitPrice`, at most
EUR 92,233,720,368.54775807), the ISIN is blocked (`corporate_action_unrepresentable`, key
`.unit_value`).

### Example: one sale uses two purchases

Selected year 2024:

| Date | Event | Internal FIFO matches |
| --- | --- | --- |
| 2024-01-10 | Buy 10 units at EUR 10. | |
| 2024-02-10 | Buy 20 units at EUR 20. | |
| 2024-03-10 | Sell 15 units at EUR 30. | 10 units from the 2024-01-10 purchase, 5 from the 2024-02-10 purchase. |

2024 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 |
| --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2024-01-10 | 10 | 10 | 10 |
| 2 | Purchase | 2024-02-10 | 5 | 20 | 15 |
| 3 | Sale | 2024-03-10 | 15 | 30 | 0 |

Gain: 15 × 30 − (10 × 10 + 5 × 20) = 450 − 200 = EUR 250. The sale is one row of 15, not two
sale rows of 10 and 5. The 15 unused units of the 2024-02-10 purchase are not listed.

### Example: a purchase partly sold in an earlier year

| Date | Event | Internal FIFO matches |
| --- | --- | --- |
| 2022-03-01 | Buy 15 units at EUR 10. | |
| 2023-05-10 | Sell 4 units at EUR 12. | 4 units from the 2022-03-01 purchase; 11 remain. |
| 2024-06-20 | Sell 6 units at EUR 14. | 6 units from the 2022-03-01 purchase; 5 remain. |

2023 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 |
| --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2022-03-01 | 4 | 10 | 4 |
| 2 | Sale | 2023-05-10 | 4 | 12 | 0 |

2024 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 |
| --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2022-03-01 | 6 | 10 | 6 |
| 2 | Sale | 2024-06-20 | 6 | 14 | 0 |

Gains: 2023 is 4 × (12 − 10) = EUR 8; 2024 is 6 × (14 − 10) = EUR 24. The 2023 sale is not
repeated in 2024. The purchase of 15 is split across years as 4 + 6, and its 5 unsold units are
not listed yet: 4 + 6 + 5 = 15.

### Example: stock left after the year

| Date | Event | Internal FIFO matches |
| --- | --- | --- |
| 2024-02-01 | Buy 10 units at EUR 10. | |
| 2024-05-01 | Sell 4 units at EUR 12. | 4 units from the 2024-02-01 purchase. |
| 2024-08-01 | Buy 5 units at EUR 11. | |
| 2024-10-01 | Sell 8 units at EUR 13. | 6 units from the 2024-02-01 purchase, 2 from the 2024-08-01 purchase. |
| 2025-01-15 | Sell 3 units at EUR 15. | 3 units from the 2024-08-01 purchase. |

2024 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 |
| --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2024-02-01 | 10 | 10 | 10 |
| 2 | Sale | 2024-05-01 | 4 | 12 | 6 |
| 3 | Purchase | 2024-08-01 | 2 | 11 | 8 |
| 4 | Sale | 2024-10-01 | 8 | 13 | 0 |

Gains: 4 × (12 − 10) = EUR 8 and 6 × (13 − 10) + 2 × (13 − 11) = 18 + 4 = EUR 22, so EUR 30
in total. The 2024-02-01 purchase is one row of 10 (4 + 6) although two sales use it. The 3 units
still held on 31 December are not listed for 2024.

2025 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 |
| --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2024-08-01 | 3 | 11 | 3 |
| 2 | Sale | 2025-01-15 | 3 | 15 | 0 |

Gain: 3 × (15 − 11) = EUR 12.

### Example: a split before the sale

| Date | Event | Internal FIFO matches |
| --- | --- | --- |
| 2024-03-01 | Buy 10 units at EUR 100. | |
| 2024-06-03 | Split 2 : 1 (confirmed): 20 units, EUR 50 a unit. | |
| 2024-09-02 | Sell 20 units at EUR 60. | 20 units from the 2024-03-01 purchase. |

2024 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 |
| --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2024-03-01 | 20 | 50 | 20 |
| 2 | Sale | 2024-09-02 | 20 | 60 | 0 |

Gain: 20 × (60 − 50) = EUR 200, the same as 1,200 − 1,000 from the unsplit purchase. The purchase
row shows the units after the split, the date of the original purchase and `F4` = EUR 1,000 / 20.
There is no row for the split.

### Example: one purchase sold before and after a split

| Date | Event | Internal FIFO matches |
| --- | --- | --- |
| 2023-05-02 | Buy 10 units at EUR 100. | |
| 2024-02-01 | Sell 4 units at EUR 120. | 4 units from the 2023-05-02 purchase (old units). |
| 2024-06-03 | Split 2 : 1 (confirmed): the 6 left become 12 units at EUR 50. | |
| 2024-09-02 | Sell 12 units at EUR 55. | 12 units from the 2023-05-02 purchase (new units). |

2024 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 |
| --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2023-05-02 | 4 | 100 | 4 |
| 2 | Purchase | 2023-05-02 | 12 | 50 | 16 |
| 3 | Sale | 2024-02-01 | 4 | 120 | 12 |
| 4 | Sale | 2024-09-02 | 12 | 55 | 0 |

Gains: 4 × (120 − 100) = EUR 80 and 12 × (55 − 50) = EUR 60. The units before the split and the
units after it are two rows of the same purchase, so a FIFO over the rows gives the same gains.
`F8` counts the listed units as they are in each row, old and new together; it is a running total
of the rows, not a number of the same shares.

### Example: a loss blocked in part

FURS example 10 ([FURS examples](#furs-examples)) a year later, with prices. Selected year 2024:

| Date | Event | Internal FIFO matches |
| --- | --- | --- |
| 2023-02-01 | Buy 50 units at EUR 20. | |
| 2023-12-12 | Buy 10 units at EUR 20. | |
| 2024-01-05 | Sell 40 units at EUR 10. | 40 units from the 2023-02-01 purchase. |

All 40 units are sold at a loss. The 2023-12-12 purchase blocks 10 of them; after the user answers
that nothing else was bought or sold, the other 30 keep their loss (*NE-10 DA-30*). 2024 filing
rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 | F10 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2023-02-01 | 40 | 20 | 40 | |
| 2 | Sale | 2024-01-05 | 10 | 10 | 30 | false |
| 3 | Sale | 2024-01-05 | 30 | 10 | 0 | true |

Losses: 10 × (10 − 20) = −EUR 100 (blocked) and 30 × (10 − 20) = −EUR 300. The two sale rows have
the same date and `F9`, and 10 + 30 is the sold 40. The source sale, the total units and `F8` do
not change.

The blocked units are loss units only, taken in FIFO order, and the rows follow FIFO order. When
a sale first uses profitable units and then loss units, the profitable row comes first. Example:
10 units bought at EUR 10 and 10 at EUR 20, 15 sold at EUR 18 on 2024-03-11, 8 units bought on
2024-03-20. The 5 units from the EUR 20 purchase are the loss (−EUR 10) and the 8 new units block
all 5. Rows: purchase 10 at EUR 10 (F8 10); purchase 5 at EUR 20 (F8 15); sale 10 at EUR 18,
`F10` true (F8 5); sale 5 at EUR 18, `F10` false (F8 0).

## Currency conversion and fees

Foreign values are converted separately on the tax date that applies to them. The official rate is
the ECB reference rate, which *Banka Slovenije* republishes as its daily rates, in the form
`1 EUR = rate in the foreign currency`. The app has the rates of the years 2016 to 2025 built in,
and the user can load an ECB file per year to add a year or to replace a built-in year
([`calculations.md`](calculations.md), "Official ECB rate files"). A foreign trade without a rate
stops the FIFO pool of its ISIN, which the user can exclude.

Asking the user to type an official rate, and the optional use of a broker rate instead, are
planned and not available yet ([`calculations.md`](calculations.md), "Asking the user for official
rates"). A broker rate is never presented as an official rate.

Broker fees are shown only as selected-year information, grouped by broker and original currency.
They use a broker-provided conversion rate when one is available and never ask the user for an
official rate. A broker or overall EUR total is shown only when all fees included in that total
can be converted. Fees never change a FURS purchase value, sale value, income amount, or XML
field. The exact rules and error scopes are in [`calculations.md`](calculations.md).

## Long-held investments

Slovenian rules use these holding periods. The **sale date** decides, not the purchase date:
ZDoh-2Z (*Uradni list RS*, no. 39/2022, in use from 1 January 2022) changed Article 96 of ZDoh-2
from 20 to 15 years, and the FURS instructions apply the 20 years to a sale before 1 January 2022
whenever the units were bought.

| Sale date | Holding period for the tax exemption |
| --- | --- |
| 1 January 2022 and later | 15 years from the purchase date |
| 31 December 2021 and earlier | 20 years from the purchase date |

The period ends on the anniversary of the purchase date. A sale on the anniversary is still inside
the period, and a sale on the next day is past it. For example, units bought on 2009-03-10 are
inside the 15 years on 2024-03-10 and past them on 2024-03-11. A purchase on 29 February has its
anniversary on 28 February in a year without that day. The app only reports the rows; FURS works
out the tax from the dates. The boundary decides only which units the app leaves out of the rows
(see below). eDavki imports the rows on both sides of each boundary as a draft (scenarios S3, S4,
P1 and P2 in [`verification.md`](verification.md), 2026-10-27), but a draft does not show whether
a row is taxed, so the boundary itself rests on the FURS wording.

Example of the sale date rule: units bought on 2004-05-01 and sold on 2021-06-01 are held 17
years, which is inside the 20 years, so the sale is taxed. The same units sold on 2022-01-03 are
past the 15 years that apply to a sale from 2022, so the sale is exempt.

Official eDavki guidance says that a Doh-KDVP return is not required for capital sold after the
applicable holding period. Section 11 of the instructions limits the *popisni list* to securities
sold "*pred potekom petnajstih let od dneva, ko so bili pridobljeni*" (before 15 years from the day
they were bought).

So units past the holding period get no row at all. A sale may use both older and newer units
(FIFO takes the oldest first). The app then leaves the older units out of both the purchase rows
(`F3`) and the sale row (`F7`), so `F8` stays the running total of the listed units and never goes
below zero. A sale that uses only older units has no row, and an ISIN whose sales of the year all
use only older units has no list. The units left out stay visible beside the report, never in the
XML.

Example (sale in 2025, so 15 years): buy 2 units on 2005-04-01 and 2 units on 2020-04-01, then
sell 3 units on 2025-06-02. FIFO takes the 2 units from 2005, which are past the 15 years and tax
free, and 1 unit from 2020. The list has two rows: purchase 2020-04-01, `F3` 1, `F8` 1; sale
2025-06-02, `F7` 1, `F8` 0.

A loss on units past the period cannot reduce the tax base (ZDoh-2 Article 96, third paragraph),
so it is left out with them and the loss check covers only the listed units. Lowering `F7` below
the sold quantity of the broker confirmation imports as a draft in eDavki (scenario S2 in
[`verification.md`](verification.md), 2026-10-27); a draft does not show the calculation.

The holding period never changes:

- which FIFO shares are used by a sale; or
- how a sale containing both older and newer shares is split into FIFO matches.

## The 30-day loss rule

The Slovenian `pravilo navidezne odsvojitve` is also called the deemed-disposal, shadow-trade, or
wash-sale rule. It decides whether a reported loss may reduce taxable gains. It does not cancel the
sale or return sold shares to the ledger.

For a sale at a loss on date `D`, check the full period from 30 days before the sale through 30
days after the sale. Both end dates and the sale date are included: 61 days.

The loss cannot reduce taxable gains to the extent that the taxpayer acquires the same or
substantially identical replacement investment during that period. The same applies when the
taxpayer obtains a right or an obligation to buy it. Replacement quantities matter: a replacement
of 4 units does not automatically disallow a loss on all 10 units sold.

### How the app applies the rule

The source is the FURS guidance *Dobiček iz kapitala – pravilo navidezne odsvojitve kapitala*
(January 2015, see "Official sources") and its 23 examples. The app reads it as follows; this
reading gives the FURS result in all 23 examples (maintainer decision, 2026-10-27):

1. **FIFO first.** The FIFO matches decide the purchase value of each sale and which units are
   sold. Only the units of loss-making matches within the holding period are loss units. A
   profitable match is not checked, and a loss on units past the holding period cannot reduce the
   tax base ([Long-held investments](#long-held-investments)), so it is not checked either. A gain
   of zero is not a loss.
2. **The sale's own purchase is no replacement.** A sale's original date is the purchase date of
   its first FIFO lot. A purchase counts as a replacement only when it is dated after that date
   (FURS examples 7, 17 and 23: a quick sale of part of a new purchase keeps its loss), or when
   it comes after the sale: a rebuy later on the day of the sale counts even when the sale's
   first lot was bought that day (maintainer decision; the FURS examples have no
   times of day). A purchase
   after the original date counts with its full quantity, even when the same sale sells some of
   its units: in FURS example 2 the second sale of 50 uses 25 old and 25 new units, and the whole
   new purchase of 50 blocks its loss, because the holding is 25 before that purchase and 25 after
   the sale.
3. **A sale that empties the holding keeps its loss against earlier purchases.** When no unit is
   left right after the sale, only purchases after it count (FURS examples 14 and 18; example 9
   shows a purchase after such a sale).
4. **Earliest loss first, each unit once.** Loss sales are taken in ledger order. Each takes the
   unused units of its replacements, earliest purchase first, up to its loss units (FURS examples
   11, 16, 17 and 19). A unit used once is never used again.
5. **Across years.** Every report rebuilds the whole history, so the loss sales of earlier years
   take their replacements first, and nothing is remembered between runs. A sale after 31
   December never takes a replacement before a sale of the selected year. Purchases in the
   following January (up to 30 January) are replacement candidates only: they never enter the
   selected year's FIFO ledger, closing stock or report rows.
6. **Only the same ISIN.** Substantially identical capital under another ISIN, rights and
   obligations to buy, and purchases by related persons (a family member or a company in which
   the taxpayer has the required interest; ZDoh-2 has a separate rule for them, not limited to the
   window) are not checked and not asked (in practice only the
   same ISIN matters). Names and symbols never identify a replacement.
7. **Units only.** A replacement is counted by its units; its currency and price are not needed.
   Units are compared across every confirmed split and reverse split of the ISIN: a trade dated before the split's effective date is in the units before it, a trade on or after that date in the units after it. The holding after each sale (rule 3) is changed at each split and rounded once, as the FIFO lots are, and each replacement is counted in the units of the sale, rounded up to 8 decimals (the safe side: at most 0.00000001
   unit more is blocked). Example: 12 units bought, 10 sold at a loss on 2 May, split `2 / 1` on
   10 May, 6 units bought on 20 May: the 6 new units are 3 units of the sale, so 3 of its 10 loss
   units are blocked. A split row after 31 December inside the window of a December loss is
   asked too, and used only for this comparison when its date is after 31 December
   ([`fifo.md`](fifo.md)).
   Until such a split row has a confirmed ratio, the sale stays blocked with the error of its
   ratio question. A merger after 31 December inside the window blocks that ISIN
   (`corporate_action_not_applied`, key `.loss_window`), because the units before and after it
   cannot be compared. A broker may book an action up to 10 days after it took effect, so a
   split row up to 10 days after the window end is asked and a merger row there blocks too
   (an action that took effect inside the window may be booked late). A row more than 10 days
   after the window end, or after 30 January, stays outside: the loss-analysis view ends there.
   Example: 200 units bought, 100 sold at a loss on 2024-12-10 (window to 2025-01-09), a reverse
   split `1 / 10` that took effect on 2025-01-06 and was booked on 2025-01-15, 10 new units bought
   on 2025-01-08: the row is asked, and the 10 new units are 100 old ones, so all 100 loss units
   are blocked. Compared in the old units, only 10 would be.

The check covers all supplied brokers and accounts. Checking only the last buy before the sale is
not enough; the legacy app's shortcut of checking only the last earlier buy must not be copied.

### The question to the user

The app sees only the supplied files. An export's first or last trade does not prove that it is
complete. When the known replacements do not block all loss units of a sale, the open units need
the user's answer. The question is as simple as possible: one
`loss_eligibility_confirmation_required` request per ISIN with every sale of the year whose loss
the files cannot decide: "Within 30 days before or after the sale, did you also buy or sell this
investment anywhere that is not in your files: at another broker, in another account, or after the
last day of your export?" A rebuy after the export date, or after a run made less than 30 days
after a December sale, is not in the files either. The frontend
and the CLI show all of them together as one checklist.

- `no_other_activity`: the open units keep their loss.
- `other_activity`: every open unit is treated as blocked (`F10` `false`). This is the safe side,
  more tax and never less; the user corrects the deemed disposal in eDavki. The answer does not
  ask for the quantities of the other activity. One `loss_eligibility_unresolved` warning per
  ISIN (key `.other_activity`) stays with the result, so the user still sees after the question is
  gone that the whole open loss was treated as not deductible.
- Cancel: each open sale gets a blocking `loss_eligibility_unresolved` error. When every
  other error that blocks capital gains also names its own investment, the capital exclusion
  question lists it: exclude it, or write no Doh-KDVP ([`diagnostics.md`](../architecture/diagnostics.md)).

While a question is open, capital gains is `needs_input` and has no XML; unrelated reports
continue. An unanswered question is never written as `true` or `false`, and developer mode cannot
bypass it. The one exception is a caller that does not ask: the debug tools treat the open
units as if the answer were `other_activity` (`F10` `false`, the safe side) and give one
`loss_eligibility_unresolved` warning per ISIN. The CLI asks the question in the terminal. The question data (sale dates, transactions, units, windows, known replacements) is
defined in [`diagnostics.md`](../architecture/diagnostics.md); a changed fact, such as a purchase added in a new
file, is a new question.

### Doh-KDVP rows

`F10` is written on every sale row: `true` when none of the row's units is a blocked loss unit
(a profitable sale included), `false` when the rule blocks the loss of all of them. The writer
does not perform the eligibility calculation.

A sale whose rule blocks only part of its listed units (for example `NE-10 DA-30`, or a blocked
loss next to profitable units of the same sale) is written as several sale rows with the same
source sale date and unit value (`F9`). The loss units of the sale, in FIFO order, take the
blocked quantity first (`F10` false); every other listed unit has `F10` true; neighbouring units
with the same `F10` are one row. The quantities add up to the listed units of the sale (`F7`
without units past the holding period), the sale is not matched twice, and `F8` stays the running
total of the rows. Examples: [A loss blocked in part](#example-a-loss-blocked-in-part).

### Evidence retained after exclusions

Excluding an ISIN or classified item removes its report rows, not its trades from the loss
analysis. Because only the same ISIN is a replacement, excluding another ISIN never changes a loss.
Exclusion neither restores replacement quantities already allocated to an earlier loss nor makes
unreliable facts usable; the capital exclusion question keeps these rules.

### FURS examples

Every purchase is followed by its quantity, every sale (O) by its quantity and the FURS result:
`NE` units whose loss is blocked, `DA` units whose loss may reduce gains (with no other
activity). The synthetic processor tests reproduce each one (`tests/unit/loss_eligibility_test.cpp`).

| Example | History (2007 and 2008) | FURS result |
| --- | --- | --- |
| 1 | 12.12. 50; O 5.1. 50; 7.7. 50; O 14.7. 50 | DA-50; DA-50 |
| 2 | 12.12. 50; O 5.1. 25; 7.7. 50; O 14.7. 50 | DA-25; NE-50 |
| 3 | 12.12. 50; O 5.1. 25; 31.1. 20; 7.7. 50; O 14.7. 50 | NE-20 DA-5; NE-50 |
| 4 | 12.12. 50; 5.1. 50; 5.2. 50; 5.3. 50; O 15.4. 100; 5.5. 20 | NE-20 DA-80 |
| 5 | 1.1. 100; 1.4. 100; O 15.4. 100 | NE-100 |
| 6 | 12.12. 50; O 5.1. 50 | DA-50 |
| 7 | 12.12. 50; O 5.1. 25 | DA-25 |
| 8 | 12.12. 50; O 5.1. 25; 31.1. 50 | NE-25 |
| 9 | 12.12. 50; O 5.1. 50; 31.1. 50 | NE-50 |
| 10 | 1.2.2007 50; 12.12. 10; O 5.1. 40 | NE-10 DA-30 |
| 11 | 1.1. 200; O 10.3. 100; O 15.3. 100; 20.3. 100 | NE-100; DA-100 |
| 12 | 1.1. 200; O 10.3. 200; 15.3. 100 | NE-100 DA-100 |
| 13 | 1.1. 50; 31.3. 50; 2.4. 50; O 10.4. 50 | NE-50 |
| 14 | 1.9.2007 100; 17.9.2007 100; 18.9.2007 100; 4.2. 100; 5.2. 100; O 5.2. 500 | DA-500 |
| 15 | 24.9.2007 100; 18.12. 50; 26.12. 25; O 6.1. 100 | NE-75 DA-25 |
| 16 | 24.9.2008 600, 350, 50, 500; O 15.11. 600; O 19.11. 350; O 19.11. 50; O 21.11. 500; 5.12. 550; O 12.12. 550 | NE-550 DA-50; DA-350; DA-50; DA-500; DA-550 |
| 17 | 29.5. 10, 4, 10; O 18.6. 22; O 10.7. 2; 16.7. 3; 19.7. 5; O 6.8. 8; 8.8. 10; O 18.9. 10 | NE-3 DA-19; NE-2; NE-8; DA-10 |
| 18 | 25.7. 120; 26.7. 20; 2.8. 400; 2.8. 400; 8.8. 600; O 17.8. 1540 | DA-1540 |
| 19 | 1.2. 500; O 10.3. 100; O 15.3. 100; 20.3. 100 | NE-100; DA-100 |
| 20 | 24.9.2007 100; O 3.2. 100; 10.2., 11.2., 12.2., 13.2. 50 each | NE-100 |
| 21 | 24.9.2007 100; O 3.2. 100; 10.2., 11.2., 12.2., 13.2. 10 each | NE-40 DA-60 |
| 22 | 1.2. 100; O 3.2. 100; 10.4. 10 | DA-100 |
| 23 | 1.2. 100; O 3.2. 30; 10.4. 10 | DA-30 |

Dates are day and month; December dates are in 2007 and the others in 2008 unless a year is
given. FURS example 13 prints a stock of 10 after its second purchase; it is 100.

### Quantitative and year-boundary examples

All examples assume a loss, the same investment, and the answer `no_other_activity` where a
question is asked:

| History | Result |
| --- | --- |
| Buy 50 on 12 December 2023; sell all 50 on 5 January 2024; no replacement. | All 50 units remain eligible despite the recent acquisition; FURS example 1 covers complete liquidation. |
| Buy 100 in September 2023; sell 4 on 20 December 2024 at a loss; buy 4 on 5 January 2025. | All 4 replacement units are ineligible, without a question, and the sale's 2024 closing FIFO position remains unchanged by the January buy. |
| Buy 50 earlier and 10 on 12 December 2023; sell 40 on 5 January 2024 leaving 20. | Apply FURS example 10: 10 units are ineligible and 30 eligible: two sale rows ([A loss blocked in part](#example-a-loss-blocked-in-part)). |
| Buy 200 earlier; sell 100 on 10 March and 100 on 15 March; buy 100 on 20 March. | The first loss uses the 100 replacement units; the second cannot reuse them (FURS example 11). |
| Sell 10 at a loss on 20 December 2023; buy 10 on 5 January 2024; sell 10 at a loss on 10 January 2024. | The December loss takes the January purchase, in the 2023 report and again when the 2024 report rebuilds the history; the January loss has no known replacement. |

The legacy app is used only to confirm the meaning of the Doh-KDVP field: `true` means that the
loss may reduce taxable gains.

## Corporate actions that change the ISIN

Sources, read in November 2026: the FURS information *Obresti, dividende in dobiček iz kapitala*
(15th edition, August 2026), the FURS information *Odlog ugotavljanja davčne obveznosti*
(March 2026), and the Doh-KDVP schema `Doh_KDVP_9.xsd` (`typeGainType`).

- A taxable sale includes *"zamenjava kapitala (tudi v primeru združitev in delitev gospodarskih
  družb)"*. Not a sale: *"zamenjava vrednostnih papirjev z istovrstnimi papirji istega izdajatelja,
  pri kateri se ne spreminjajo razmerja med družbeniki in kapital izdajatelja ter ni denarnega
  toka"*.
- A deferral of the tax is possible for the exchanges, mergers and divisions of ZDDPO-2 chapters
  VII.2 and VII.3 (Directive 2009/133/EC: companies of member states of the EU). The company
  notifies the transaction for all shareholders and the taxpayer notifies the deferral; with a
  deferral the new shares keep the purchase date and the purchase value of the old ones
  (ZDoh-2 Article 100, fifth and sixth paragraphs). Without it a share exchange is a taxable sale
  (ZDoh-2 Article 100, second paragraph, point 2). For a company that ends, the sale date is the
  date of the decision to end it (*datum sklepa o prenehanju*), which a broker export does not
  give.
- Doh-KDVP `F2` `E` is *"zamenjava kapitala ob statusnih spremembah družbe"*. The app writes `E`
  on the purchase rows of the new shares of a merger of two companies (see below) and `B` on every
  other purchase.

| Case | Example | Tax | What the app does |
| --- | --- | --- | --- |
| Takeover for cash | 10 units out, EUR 500 in, no new shares | A sale at the cash paid | Reports the sale on the date of the broker's row, with a warning that FURS may count another date. No question. |
| ISIN change of the same issuer, no cash | A new ISIN after a rename or a technical exchange, the same units or a ratio | Not a sale | Asks one question; after "same issuer" the lots carry on under the new ISIN. |
| Merger of two companies (shares for shares, with or without cash) | 10 shares of A become 4 shares of B | A sale at the market value of the new shares, unless FURS granted a deferral | Asks one question (a sale at the market value of the new shares, or the deferral FURS decided). |

**Takeover for cash.** One row (per broker account) of the action: the units of one ISIN leave and
cash comes, no row of another ISIN. The app treats it as a sale of those units at the cash paid
divided by the units (rounded once to 8 decimals) on the date of the row, converted like any sale.
Doh-KDVP lists it as a sale row. Units still held after the last row of the takeover of that day
mean that a row is missing (for example another broker's): `corporate_action_inconsistent`, key
`.units_left_after_cash_merger`, and no sale of that ISIN is reported. Example: 10 units bought on
2023-03-01 at EUR 40 (basis 400), taken over on 2024-09-03 for EUR 500: one sale of 10 units at
EUR 50, gain EUR 100. Broker A bought 6 units at EUR 10 and sends the row (10 units, EUR 150);
broker B bought 4 units at EUR 12 and sends none: one pool, FIFO takes 6 and 4, basis
60 + 48 = 108, gain 42.

**ISIN change of the same issuer.** The units of one ISIN leave and the units of another come in,
rows of one action. The app asks whether it is the same issuer, the same kind of share and no
cash, with the ratio of new to old units (1 / 1 when the number of units does not change) and the
date, between the dates of the rows. The ratio must be the one the rows show, the units that came
in over the units that left, reduced (20 out and 40 in is 2 / 1); the question offers it and
another ratio is rejected. After "same issuer" the trades and actions of the old ISIN
move to the new ISIN: one FIFO pool and one loss-rule history continue under the new ISIN. Each
lot keeps its purchase date and exact purchase value; with a ratio other than 1 / 1 the units
change like after a split (`fifo.md`). The old ISIN has no trades after the date. A trade of the
old ISIN on or after the date, or of the new ISIN before it, does not fit one change:
`corporate_action_inconsistent`, key `.trade_across_isin_change`, for both ISINs. The 30-day rule
sees the two ISINs as one investment. Doh-KDVP lists a sale under the ISIN and name it had on its
date: a sale before the change under the old ISIN, a sale after it under the new one. The two
lists share one FIFO pool, so a purchase that both use is a purchase row in each list with only
the units that list's sales use, and `F8` runs inside each list. The purchases keep their original
dates, `F2` `B` and, after a ratio other than 1 / 1, the units after the change with `F4` = exact
value / units. "Not the same issuer" is a merger of two
companies, which is asked next (see "Merger of two companies"). Example: 20 units of the old ISIN bought on 2023-03-01 at EUR 15, the ISIN changes on
2024-03-04 (`1 : 1`), 20 units sold on 2025-03-03 at EUR 18: the 2025 Doh-KDVP has the new ISIN,
the purchase of 2023-03-01 (20 units at EUR 15.00000000) and the sale (20 at EUR 18), gain EUR 60.
With rows of 20 units out and 40 in (`2 : 1`) the purchase is 40 units at EUR 7.50000000. The question is asked only when a sale
of the selected year (or units that leave in another ISIN change or merger of the year) is of either ISIN and the date is at most 30 days after 31 December. Whether
FURS accepts the new ISIN under `F2` `B`, and a purchase split over the two lists, is unconfirmed
until an eDavki draft import.

Example with sales on both sides: 20 units bought on 2024-01-10 at EUR 10, 10 sold on 2024-02-20
at EUR 12 under the old ISIN, the ISIN changes on 2024-03-04, 10 sold on 2024-05-06 at EUR 13
under the new ISIN. The 2024 Doh-KDVP has two lists: the old ISIN with a purchase row of 10 units
at EUR 10 and the first sale, the new ISIN with a purchase row of the other 10 units at EUR 10 and
the second sale.

Known limits (both block and never report a wrong value):

- A trade of the old ISIN on the day of the change, before the broker's row, is "on or after the
  date" and blocks both ISINs (`.trade_across_isin_change`). The date can only be one of the rows'
  dates, often a single day, and the export's time of day is not compared.
- Chained changes (A to B, then B to C) are carried out only for the changes that matter: a change
  matters when either of its ISINs has a sale in the year, and units that leave in another ISIN
  change or merger of the year count as a sale. If B to C is in the selected year, A to B is
  asked as well. If only C is sold and B to C is in an earlier year than the selected one, the
  change A to B is not carried out, its row stays in the pool of C and blocks C.

**Merger of two companies.** The shares of one ISIN (A) leave and the shares of another ISIN (B)
come in, rows of one action (exactly one ISIN out and one in; any other shape stays
`unsupported_corporate_action`, key `.stock_merger`), with or without cash. The app asks how it is
taxed, with the dates of the rows (the answer's date is between them) and, for a sale, the market
value of all new units in the currency of the rows (the broker's `value`, when it gives one, is
offered but never used without the answer) and the cash the rows show:

- **Sale (taxable, the rule).** Every unit of A is sold on the answered date at (value + cash) /
  units of A, and B is bought on the same date at value / units of B, each price rounded once to 8
  decimals. The sale is an ordinary sale for the 30-day rule (purchases of A count; receiving B is
  not a purchase of A); the holding period of B starts on the date. `F2` of the purchase rows of B
  is `E`. Units of A still held after the sale mean that a row is missing:
  `corporate_action_inconsistent`, key `.units_left_after_stock_merger`. Warning
  `corporate_action_applied.stock_merger`: FURS may count another date (the date of the decision).
- **Deferral (FURS decided it).** The lots of A carry on under B with the ratio of the units that
  came in over the units that left, and keep their purchase dates and exact values, like an ISIN
  change with a ratio (`fifo.md`); the purchase rows have `F2` `E`. A trade of A on or after the
  date or of B before it blocks (`.trade_across_isin_change`). Cash paid with a deferral is taxed
  as a sale of part of the old lots; that is not supported:
  `unsupported_corporate_action`, key `.stock_merger_deferral_with_cash`.

The question is asked when a row of the merger is in the selected year, or when a sale of the
selected year is of either ISIN and the date is at most 30 days after 31 December. Units that leave
in another ISIN change or merger of the selected year count as such a sale, so a merger of an
earlier year is asked when the new shares are exchanged again in the selected year. An ISIN change answered "not the
same issuer" is asked this question too, without cash or value. Examples (EUR): 10 units of A
bought on 2023-03-01 at 40; on 2024-06-03 they become 4 units of B, answer sale with value 520: the
2024 Doh-KDVP has A with the purchase (10 at 40.00000000, `F2` `B`) and the sale (10 at
52.00000000), gain 120; with cash 30 the sale is 10 at 55.00000000, gain 150. B is sold on
2025-02-03 at 140: the 2025 Doh-KDVP has B with the purchase of 2024-06-03 (4 at 130.00000000,
`F2` `E`) and the sale (4 at 140), gain 40. With the deferral the same B sale lists the purchase of
2023-03-01 (4 at 100.00000000, `F2` `E`) and gain 160. Whether FURS accepts `E` for the new shares
of a taxable merger, which date it counts and whether a deferral applies to companies outside the
EU are unconfirmed (see the open questions to FURS).

## Empty selected years

A valid year with no reportable results is successful and returns an empty result. The app must
not create placeholder events or copy events from another year.

Examples include:

- no supplied event happened in the selected year;
- the selected year contains only buys or corporate actions; or
- all supplied events happened after the selected year.

Older events are still processed when they are needed to build the ledger. Missing required
history or another processing error is still an error. An empty year alone is not an error.

When there are no reportable capital sales and no unresolved blocking problems, capital gains
returns `no_data`, with reason `no_selected_year_disposals`, and no XML. The later GUI explains:
"No Doh-KDVP return is needed for [year] based on the supplied data." Purchases and supported
corporate actions alone do not require this return. Dividend and interest results remain independent.
The absence of source sales is a preparation fact, not proof that rejected or unclassified events
are harmless; later processing must resolve their scope before assigning the final report status.

## Files covering several years

One imported file may contain events from before, during, and after the selected year. The same
history may also be spread across several files.

File boundaries have no tax meaning. The app must first merge and deduplicate the events, then
apply the reporting-year rules. The result must be the same whether the history came from one file
or several files, and regardless of the order in which parsers finished.

A file must not be rejected or skipped only because its first or last event is outside the
selected year.

## Example across several years

Assume the selected year is 2024 and all rows refer to the same investment.

| Date | Event | Ledger result | 2024 report |
| --- | --- | --- | --- |
| 2008-05-10 | Buy 10 shares at EUR 5. | Hold 10 shares bought in 2008. | No row of its own; see the 2024-06-20 sale. |
| 2023-03-01 | Sell 4 shares at EUR 6. | Use 4 shares from the 2008 buy; 6 remain. | Nothing because the sale was before 2024. |
| 2023-09-01 | Buy 8 shares at EUR 40. | Hold 6 older and 8 newer shares. | No row of its own; see the 2024 sales. |
| 2024-02-01 | Trade Republic records a split. Its announcement says 2 new shares for 1 old share. | The user confirms `2 / 1`; hold 12 older and 16 newer adjusted shares (EUR 20 a share). | Nothing. |
| 2024-06-20 | Sell 20 shares at EUR 25. | FIFO uses 12 older and 8 newer shares; 8 newer shares remain. | One sale row of 8 (`F9` 25). The 12 shares from 2008 are past 15 years: no row, listed beside the report. |
| 2024-12-20 | Sell 4 shares at EUR 15. | Use 4 newer shares (a loss of 4 × (15 − 20) = EUR 20); 4 remain at year-end. | One sale row of 4 (`F9` 15), `F10` false: the January replacement buy means it cannot reduce taxable gains. |
| 2025-01-05 | Buy 4 shares of the same investment at EUR 16. | Check it only for the 30-day loss rule in the 2024 run. | Nothing. |
| 2025-02-10 | Sell 2 shares at EUR 22. | Ignore it in the 2024 run. | Nothing. |

2024 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 | F10 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2023-09-01 | 12 | 20 | 12 | |
| 2 | Sale | 2024-06-20 | 8 | 25 | 4 | true |
| 3 | Sale | 2024-12-20 | 4 | 15 | 0 | false |

The purchase row lists the 12 shares the two sales use (8 + 4) after the split, at EUR 40 / 2 =
EUR 20. Gains: 8 × (25 − 20) = EUR 40 and 4 × (15 − 20) = −EUR 20.

The 2024 closing position is 4 shares. A separate 2025 report starts again from the full history
and processes the January buy and February sale normally.

2025 filing rows:

| Row | Type | Date | Quantity (F3/F7) | Unit value EUR (F4/F9) | F8 | F10 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Purchase | 2023-09-01 | 2 | 20 | 2 | |
| 2 | Sale | 2025-02-10 | 2 | 22 | 0 | true |

The February sale uses 2 of the 4 shares left from the 2023 purchase (EUR 20 a share after the
split), not the January buy: 2 × (22 − 20) = EUR 4. The January buy has no row because no sale of
the year uses it, and the 2024 sales are not listed.

## Date-boundary examples

For a 2024 report:

- 31 December 2023 is processed as older history and is not reported;
- 1 January 2024 is processed and may be reported;
- 31 December 2024 is processed and may be reported;
- 1 January 2025 is not added to the 2024 ledger or report; and
- a qualifying January 2025 buy may still be checked for a December 2024 loss when it is within
  the 30-day period.

## Supported tax categories and user classification

These rules cover a Slovenian-resident individual using ordinary TR or IBKR brokerage accounts.
Only Slovenian tax residents are supported (the taxpayer file must say `isResident: true`). FURS
asks a resident for Doh-KDVP and, above EUR 1,000, Doh-DHO. A nonresident is not obliged to file
Doh-KDVP or Doh-DHO, may file Doh-KDVP only with every sale of the year, and files Doh-Div and
Doh-Obr only for income paid by a payer that is not a Slovenian payer of tax. The app does not
model source-of-income rules or treaty reductions for a nonresident (FURS public call for the 2025
returns).
Business activity, individual investment accounts (INR), and Slovenian retail government bonds
are outside the current import scope. The latter are not part of the supported TR/IBKR workflow;
do not add their special allowance or a dedicated input flow to this implementation. If such data
appears, preserve it, explain the missing support, and request classification or explicit exclusion
rather than treating it as an ordinary bond coupon.

Classify the legal instrument and income, not just the broker name or its CSV category:

| Category | Processing and output |
| --- | --- |
| Shares, investment-fund units, and other supported ownership capital | Historical FIFO and selected-year disposals in Doh-KDVP. |
| Dividends | Selected-year gross income and foreign tax in Doh-Div, subject to the settled Slovenian withholding rule below. |
| Qualifying Slovenian/EU bank-deposit interest | Shared annual allowance and Doh-DHO when a return is required. |
| IBKR cash interest | Other-interest category in Doh-Obr; no bank-deposit allowance. |
| Ordinary bond coupons | Bond-interest category in Doh-Obr, also for a Slovenian issuer (see "Interest forms and the annual deposit allowance": the payer does not withhold on a listed bond); separate from broker cash interest in the model and summary. |
| Ordinary debt-security disposals | No taxable capital gain or deductible capital loss in Doh-KDVP; retain the source and explain the exclusion. A bond is a *rule exclusion*: every bond with a purchase, sale or maturity row in the selected year gets an entry in `excludedItems` (no warning: a tax rule leaves it out on purpose) with the units bought, sold and matured and the maturity date, and it is skipped by FIFO, the corporate-action stage, the loss rule and the Doh-KDVP builder. A Trade Republic bond maturity, its cancellation and its payout (also a corrected one) are parsed as information-only redemption events (units out or back, amount paid or taken back, tax) and are never a sale (`architecture.md`, "Trade Republic bond rows"). Matured units are added up by sum (units out minus units back), never by row order. Bonds are a separate category outside capital gains: the application lists every bond and reports only the bond interest (coupons), in Doh-Obr. |
| Discount or zero-coupon debt | Interest may arise on disposal or redemption; require instrument terms and acquisition data. Until these calculations are implemented, return `unsupported_tax_treatment` rather than silently excluding possible interest. A bond with a sale or maturity in the year asks its type (`ordinary`, or `discount_or_zero_coupon` meaning issued below its nominal value; the wording is unconfirmed against FURS): a discount or zero-coupon answer, or no answer, stops Doh-Obr for that bond, while an ordinary bond with a sale only gets a warning, because the accrued interest received at a sale is Doh-Obr income that is not calculated yet (see "Accrued interest" in the Doh-Obr form contract; `diagnostics.md`, "Choosing whether to exclude failed other-interest ISINs"). |
| Ordinary private crypto disposals | Left out of Doh-KDVP for every year: crypto never belongs in this form. Every crypto instrument with a trade or corporate-action row in the selected year gets an entry in `excludedItems` and no warning (a tax rule leaves it out on purpose; the summary tells the user to check whether a separate crypto return applies); it is skipped by every capital stage. The tax treatment of crypto disposals depends on the year and is unconfirmed here; confirm it against the official FURS guidance (below) before relying on it. Business activity and tokens qualifying as securities or derivatives are not covered by this exclusion. |
| Derivatives and margin | *Izvedeni finančni instrumenti* (options, futures, CFDs, warrants, leveraged and knock-out products) and margin borrowing (*finančni vzvodi*) have their own return (Doh-IFI) and rules. They are not supported, **for any broker**: the rows are left out of every form with one warning per broker and run that says the files hold one or more such rows, that they are not reported and that the user files Doh-IFI themselves. They never block a form and are never asked about. The warning counts the left-out rows dated in the selected year, plus any row whose date could not be read, for each broker; rows that two overlapping files both hold count once. A parser leaves such a row out before it becomes an event: Trade Republic does so for a trading row of class `DERIVATIVE` (a certificate, for example), and Interactive Brokers for its option, futures and CFD trades and for margin interest. A derivative that reaches the capital stage is a bug, not a block. Interactive Brokers exports hold many of these rows (see "IBKR extension" in `plan.md` and "Interactive Brokers export contract" in `architecture.md`). |
| Unknown instruments and private-market events | Ask for classification and required facts; cash movements alone do not establish a purchase quantity or cost basis. |
| Broker benefits (saveback, stock perks, bonuses, referrals) | Information only: no units, lot, classification request or form. They are shown as totals by broker, type and currency in the benefit summary (`calculations.md`). Purchase rows come only from trades (date, units, unit price); a benefit never lowers a purchase value. eDavki applies the standard costs (*normirani stroški*) itself, so the application never writes them. |

Known broker facts may suggest a classification but cannot resolve contradictory source evidence.
Import retains otherwise valid trade/action facts when a broker class is missing, unrecognized or
contradictory. Keep every original class label and source; file boundaries and row order cannot
choose the tax treatment. The instrument stays unresolved until the classification stage resolves
it. This preservation does not relax required ISIN, numeric or date validation, or the separate
whole-group rejection rule for conflicting broker transaction identities.

A missing display name does not block tax reporting for a valid ISIN-identified event. Retain the
original blank and warn; presentation uses the first non-empty supplied name for that same ISIN
under the documented source ordering. If no name is available, leave the name empty.

A `tax_classification_required` request identifies the investment or standalone event, all relevant
sources, proposed treatment if justified, and `missingFields`. Offer `capital_gains`, `dividends`,
`bank_deposit_interest`, `other_interest`, or `exclude_from_supported_reports`. Other interest also
requires a subtype such as `broker_cash` or `bond_coupon`. No option is preselected for an unknown
instrument. Classification does not let the user choose an arbitrary tax rate or claim an exemption.

**Implemented for trade investments.** A trade investment whose asset class is missing, not
recognized or different between rows (or files) gets one question, with one option from
`capital_gains` and `exclude_from_supported_reports` and no preselected choice. The question data
is the ISIN, the name and the class labels of its rows as the files gave them (a blank label stays
blank), sorted without repeats; another label set is another question. It is asked for every
unknown investment with a trade or corporate action up to 31 December of the selected year, a sale
or not, because its class error blocks capital gains either way. Income payments have their own
question, below.

- `capital_gains` keeps the investment in FIFO and Doh-KDVP as shares or fund units, and the answer
  is listed among the recorded decisions.
- `exclude_from_supported_reports` leaves it out of every capital stage and lists it in
  `excludedItems` with the reason `user_choice` and its original class labels; a warning
  `tax_category_not_reported` (key `.user_choice`) tells the user to report it themselves if it is
  taxable.
- `cancel` is not an exclusion: a blocking `tax_classification_unknown` error (key `.cancelled`)
  stays, and the capital failure question lists it.
- Until it is answered, the question's own blocking error (key `.confirmation_required`) is linked
  to it, so capital gains is `needs_input`, while the investment's loss and ratio questions are
  still asked.

**Implemented for income payments.** An interest row that is neither a cash interest row nor a
bond coupon (its class is a share, a fund or any other label) is kept as an interest payment of
unknown type, and so is a dividend of an instrument with any row whose class is not a share or a
fund (blank, not recognized, a bond, crypto, a derivative or a private fund; one such row makes
every dividend of that instrument unknown, because the rows disagree or are not shares). Each such
payment dated in the selected year gets its own question, because payments of one instrument can
be different things; payments with the same date, amount and facts are one question. The question
data is the receipt date, the name, the ISIN (none when the file gave none), the broker and
transaction ID when known, the class labels as the files gave them, and the gross amount and
currency; a changed fact is another question, so an old answer never applies to it. The options
are `dividends`, `bank_deposit_interest`, `other_interest` (with the subtype `broker_cash` or
`bond_coupon`) and `exclude_from_supported_reports`, with no preselected choice. Without an ISIN,
`dividends` and `bond_coupon` are not offered, because a Doh-Div row and a coupon need the ISIN.
Income is never capital gains. An answer sends the payment through the rules of its form
(payer by ISIN, a Slovenian dividend payer excluded, the deposit allowance); `exclude_from_supported_reports`
lists it in `excludedItems` (one entry per payment, without `isin` when the file gave none) with
the reason `user_choice` and a warning `tax_category_not_reported` (key `.user_choice_income`; key
`.user_choice_income_missing_isin` when the payment is of a share, fund or bond, which should have
an ISIN, so the user checks the export). Until it is answered the question's error
(key `.income_confirmation_required`) blocks every form the payment can belong to (Doh-Div,
Doh-DHO and Doh-Obr, or only the last two without an ISIN), so they are `needs_input`. A cancel is
not an exclusion: the error with the key `.income_cancelled` stays without a request and those
forms fail. The parse error about the interest type of such a row stays an error but no longer
blocks by itself. The payer of a payment answered as deposit or broker-cash interest is the
broker that holds the cash, as for any other cash interest of that broker. A payment outside the
selected year is not asked. Whether the tax of an answered payment was blank or an explicit zero
is kept, and both mean no foreign tax.

The parse and merge errors about the class of such an investment (a missing, unrecognized or
conflicting class on a row it was built from, and the merger's class conflict of its ISIN) stay in
the result as errors but no longer block: this stage gives the blocking error. An unknown class
of an investment with nothing up to 31 December has no question and no blocking error. Every other
parse or merge error still blocks.

The missing-field list is specific to the selected treatment: for capital it includes an ISIN,
acquisition/disposal dates, units and unit values/currencies; for income it includes gross income,
receipt date, the amount and its currency, and the foreign tax and its currency. The payer
identity, payer country and source country are wanted but optional: when the app cannot find
them the report is still made and the user completes them in eDavki (see "Payer lists" below). A
blank tax is not missing: it means no foreign tax was paid (0). Bond treatment also requires
issuer/instrument identity and coupon-versus-discount information. Unsupported required
fields or calculations remain visible even after classification.

Apply classification to the complete instrument history only when the confirmed treatment is the
same; heterogeneous income events require event-specific choices. Store the decision
and original classification in the current run. Explicit exclusions stay visible in a separate
`excludedItems` list with sources, category and reason; they never masquerade as a processed event.
A bond and a crypto instrument are listed there too, with the basis `tax_rule`; an unknown-class
exclusion has the basis `user_choice`.
This list is distinct from per-report capital and other-interest `excludedInvestments`. A known outside-scope category gives a
warning without blocking unrelated reports. Unanswered unknown classifications leave every
potentially affected report `needs_input`. Cancellation alone is not an exclusion or a successful
empty result.

### IBKR row kinds and forms

How the rows of an Interactive Brokers Flex Query XML export (`architecture.md`, "Interactive
Brokers export contract") reach the forms. The trade rows are confirmed on a real export; the cash
and corporate-action names are unconfirmed until a real file has such rows.

| IBKR row | Form or result |
| --- | --- |
| Trades (`assetCategory`): `STK` (common, preferred, ADR, REIT), `STK` `ETF`, `FUND` | Doh-KDVP, by the FIFO rules above. |
| Trades: `BOND`, `BILL` | A bond: outside Doh-KDVP, listed in `excludedItems`; its coupons go to Doh-Obr. |
| Trades: `OPT`, `FUT`, `FOP`, `FSFOP`, `FSOPT`, `CFD`, `FXCFD`, `WAR`, `IOPT` | Derivatives: left out of every form; one warning per broker and run for all of them (Doh-IFI is the user's own). |
| Trades: `CASH` (currency conversion) | Not a disposal of a security: ignored with an info, no form. |
| Trades: `CRYPTO` | The crypto rule above. |
| Cash: `Dividends`, `Withholding Tax` | Doh-Div, one payment per `isin` and `actionID` (gross, foreign tax). |
| Cash: `Payment In Lieu Of Dividends` | Doh-Div like a dividend, with a warning "substitute payment, check". The borrower pays it, not the company, so it may not be a dividend under ZDoh-2: unconfirmed, a question for FURS. |
| Cash: `Broker Interest Received` | Doh-Obr, other interest; payer = the IBKR entity of the account (`broker_payers.csv`). |
| Cash: `Broker Interest Paid` | Margin interest: left out with one warning. |
| Cash: `Bond Interest Received` / `Bond Interest Paid` | Doh-Obr bond coupon / the accrued-interest warning. |
| Cash: fees, commission adjustments, deposits and withdrawals | Not a form; fee summary only. |
| Trades: closed lots (`Lot`) | Ignored: IBKR's own matching is never used; FIFO is rebuilt from the executions. |
| Corporate actions: forward and reverse splits | The ratio question (the text of the action is evidence only). |
| Corporate actions: `TC` of one ISIN, units out and cash in | A sale at the cash paid, on the date of the row ("Corporate actions that change the ISIN"). |
| Corporate actions: `IC`, and `FS` or `RS` whose action has two ISINs | The ISIN change question; the lots carry on under the new ISIN after "same issuer". |
| Corporate actions: `TC` of two ISINs (one out, one in) | The stock merger question: a sale at the market value of the new shares, or a deferral ("Merger of two companies"). |
| Corporate actions: `TC` of more than two ISINs, spin-offs, rights, tenders, stock and choice dividends, others | `unsupported_corporate_action` (`.stock_merger` for a merger of more than two ISINs). |
| Corporate actions: bond and T-bill maturity | Information only (redemption event). |
| Transfers | Not read (no FIFO effect; missing buys show as `incomplete_history` at a sale). |

A dividend reversal or a withholding correction can be in a later file than its dividend, so the
parser keeps one row per cash row, and one broker-neutral step after the merger nets the rows of
each payment before they reach the income stage; a net of zero or less is left out with a warning
(the FURS answer on zero-income rows applies).

## Payer lists, settled Slovenian tax and foreign-tax relief

Maintain a reference list of Slovenian companies and a payer catalogue converted from the
`ib-edavki` project (MIT licence; revision, files, formats and counts are in
[`reference_data.md`](reference_data.md)). Do not claim that it covers every issuer or ETF in
existence. Record the upstream project and revision for every row. The catalogue is a data
resource, not a reason to infer missing tax facts. Ship it as a standalone, versioned resource
with the licence notice; processing must work offline without the other project or the legacy
tree.

Entries associate exact instrument identifiers with legal payer name, address, tax/registration
identifier when available and residence country. Instrument kind and a verification date are kept
where a source has them (the imported rows have neither); the ISIN identifies an ETF share class. Store
verified source-country and treaty references separately, with their own sources and effective
dates. Match exact identifiers; names, exchange location, trading currency, broker country and an
ISIN prefix alone do not prove payer residence or tax treatment.
When no entry is found for the ISIN, the income row keeps the amount and the ISIN, leaves the
payer name, address and numbers empty, and the result warns the user to complete them in eDavki
(the report is not blocked). The payer country and the source country of the row still come from
the cascade below ("Payer country of an income row"). When the ISIN has several entries and every one has the residence
country `SI`, the payer of a dividend is a Slovenian company that deducts the tax itself: nothing is asked and
the income is an excluded item, whichever entry is meant. When the entries disagree otherwise
(for example `SI` and `FR`), the app never guesses between them: it offers the user the entries, listed with their facts, and a skip choice
for each payer. The facts of the picked entry are used. A skipped or unanswered payer (for
example with `--no-input`) gives the same row as "not found": the report is still made, with a
warning, and the user completes the payer in eDavki. The question never blocks and never makes
the form `needs_input`. The pick is a recorded decision for that ISIN and that set of entries; a
changed set is a new question. Payer facts the payment evidence gives are used. An entry is a suggestion that the user confirms; it has
no validity dates, and a payer whose facts change is a new entry that conflicts with the old one.
A catalogue entry may prefill verified metadata, but never overrides contradictory payment evidence.

For dividends, distinguish foreign tax from Slovenian final withholding.
A Slovenian company deducts the final tax itself when it pays a dividend to a tax resident, so
such a payment needs no Doh-Div. For a bond coupon this does not hold for a listed bond or a bond
of the Republic of Slovenia (see "Interest forms and the annual deposit allowance"), so a coupon of
a Slovenian issuer is reported like any other. A dividend whose payer is found by exact identifier, or picked by the
user, with the residence country `SI`, or whose identifier has several entries that all have `SI`,
is omitted from the form. Retain it in `excludedItems` with
reason `slovenian_tax_settled` and its source, without a warning. No payment evidence is
needed. An ISIN prefix, a name or a currency alone never makes a payer Slovenian. A payer that is
not found is reported as described above. A safely isolated Doh-Obr ISIN may use the explicit
other-interest exclusion/failure choice in `diagnostics.md`. Explicit classification exclusion
also remains available under its existing rules.
This exception does not remove the payer's capital trades or
replace the separate Doh-DHO deposit-interest threshold.

A Doh-Div row needs only the ISIN and the gross amount of the payment. The payer's name, address,
country and tax number are optional for making the row: the reference files fill them when they
have the ISIN; otherwise they stay empty, the row is still made, and a warning tells the user to
complete them in eDavki before filing. A missing payer never blocks Doh-Div and asks no question.

A payer found by exact identifier, or several rows with the same facts, fills the payer facts of
every dividend row of the ISIN without a question; the result lists the reference row. The source
country of a Doh-Div row is the payer country of the cascade below, and empty when no step gives
one. A Doh-Div
row with a foreign tax makes a treaty claim when the reference files give the treaty text of its
payer country (see below); without a claim the `ReliefStatement` element is left out. It is the
treaty paragraph and article, never a yes or no (FURS written answer to the developer contact,
2026-11-17; the earlier `false` is not written any more, and a draft import without the element is
still to be checked, `verification.md`). When any row has a foreign tax above 0, the result warns once that the user
attaches the evidence of the payment and the tax in eDavki (`foreign_tax_evidence_required`).

For reportable foreign income, retain the gross payment and actual foreign tax separately, both in
EUR at the official ECB rate of the receipt date. A blank source tax is a foreign tax of 0 (no tax
paid) and gives no warning; the row keeps that it was blank. Trade Republic writes no explicit
`0` tax on a dividend, so a blank dividend tax means none was withheld. Blank and explicit zero
interest tax are the same and give no warning. A
company or ETF list helps prepare a foreign-tax relief claim; membership does not establish relief.
Record the withholding country, amount/currency, payment evidence and any applicable verified
treaty provision. Do not replace actual tax with a catalogue percentage, subtract it from gross
income, or describe the entire payment as exempt merely because a tax treaty exists. FURS decides
the allowable credit. Fund-level withholding is not automatically tax paid by the investor.

**Payer country of an income row.** A dividend and a bond coupon take one country, which is both
the payer country (`PayerCountry`, `Country`) and the source country (`SourceCountry`, `Country2`).
The sources are:

- the countries the broker's export gives for the payments of the ISIN (`issuerCountryCode` of an
  Interactive Brokers row), read in upper case; a value that is not an ISO 3166-1 country (`XS`,
  `EU`, `XX`, a three-letter code, empty) is no country;
- the residence country of the reference row used for the payer.

When the sources name one country (all payments agree, and the reference row agrees with them),
that is the country, without a question. Where there is no export country, the first of these
steps that has a country is used:

1. the residence country of the reference row used for the payer;
2. the one country of all reference rows of the ISIN when they disagree on the payer and the user
   skipped the question or did not answer it, and all of them give the same country;
3. the first two letters of the ISIN, when they are an ISO 3166-1 country. The result warns once
   per ISIN and form (`payer_country_from_isin`) that the country is taken from the ISIN and must be
   checked in eDavki;
4. none: the row has no country, no treaty claim and no question.

**The country question.** When the sources name two or more different countries for one ISIN and
form (two export countries, or an export country and the country of the reference row in use), the
app does not choose: it asks (`income_details_required`, never blocking). The candidates are those
countries, each with where it comes from (the export, the reference row, or both). The user picks a
candidate, types any other ISO 3166-1 country code, or skips.

- A picked or typed country is the payer and source country of every row of the ISIN, without a
  warning. It then goes through the same steps as any country (the treaty claim, the treaty
  question).
- A skip, a cancel, no answer or no input (`--no-input`) gives **no country** (never the ISIN
  prefix) and one warning per ISIN and form (`payer_country_unresolved`): the user completes the
  country in eDavki. A reference row in use keeps its name and address; the row has no country and
  no number.
- The number of a reference row belongs to the country of that row. It is kept only when the chosen
  country is the row's own country; for another country, or without a country, the row has no
  number (Doh-Obr then warns `interest_payer_number_missing`; a chosen `SI` has the existing
  `slovenian_payer_tax_number_missing` warning).
- The country is asked after the payer: while the payer question of the ISIN (several reference rows
  that disagree) is open, no country question is asked; it follows in the next round, with the
  country of the row the user picked. Until then, two or more different export countries give no
  country and the warning `payer_country_unresolved` (never the ISIN prefix). A skipped payer
  question uses the export countries only.
- A reference row of a Slovenian payer on a form that leaves such a payer out (Doh-Div) is not
  asked: the dividend stays excluded as `slovenian_tax_settled`, whatever the export says, and its
  rows are not written.
- A chosen `SI` is only the country of the row. It never makes a payer Slovenian and never removes
  or adds the exclusion.

When all sources agree and nothing is asked, the program writes only a log line with the country's
source (no diagnostic and no warning).

The name, address and number still come from the reference row used. The exclusion of a Slovenian
dividend payer (`slovenian_tax_settled`) is decided only by the reference rows: an export country
`SI` never makes a payer Slovenian and an export country of another country never removes that
exclusion. The ISIN prefix is a last resort for the country only; it never makes a payer Slovenian.
When the payer is not found and a country is known, the warning says so
(`dividend_payer_not_found.country_known`, `interest_payer_not_found.country_known`): the name,
address and number are missing, the country is filled.

**Treaty claim on dividends.** A foreign tax paid on a dividend means the treaty of the payer
country applies, and eDavki needs the treaty text to apply the relief. So a row with a foreign tax
above 0 and a payer country other than `SI` gets a claim, without a question and without a
warning, when the
reference files give one treaty text for that country (`relief_statements.csv`; several rows with
the same text count as one, and the first row is the claim's reference row). A reference or typed
text is used without the spaces and no-break spaces at its start and end, and the limits apply to
the text without them. The claim writes the text as the `ReliefStatement` value. A country with
foreign tax and no usable text (no row, rows with different texts, or a text that no claim may
carry) gives one question that never blocks: the user types the treaty text (1 to 100 characters,
valid UTF-8, no control characters, not the word `true` or `false`) or makes no claim, and no answer
is no claim. Rows without foreign tax, rows without a payer country, rows of the country `SI` and rows of other countries keep
`false`. The gross and the foreign tax never change. Unconfirmed: the reference rows have no
effective dates, so the app cannot check that the treaty text applies on the income date; the user
checks it in eDavki.

The result lists the evidence the user must attach when filing a foreign-tax claim in eDavki.
XML generation does not mean evidence was attached or a return was filed. Missing facts needed
to establish an amount or claim block that form through `income_details_required`; the separate
task of attaching already identified evidence does not block a valid XML download. Retain all
confirmed metadata and treatment decisions as recorded answers while the app is open (see
`diagnostics.md`, "Structured user-decision contract"); a changed source fact or reference-data
revision makes a different question that needs a new answer.

## Doh-Div form contract

Checked on 9 November 2026 against the schema and the instructions FURS publishes (see "Sources").
Only the schema and the instructions were read; no eDavki import was done.

**Schema.** `resources/xml/schemas/Doh_Div_3.xsd`, SHA-256
`9a78d1e56f3b964498002d559878cc7cf3058e51c772d04070a9a5c12e245ac3`, namespace
`http://edavki.durs.si/Documents/Schemas/Doh_Div_3.xsd`. It imports `EDP-Common-1.xsd` next to it.
Every element is optional and the text fields have no length limit; the app writes the elements
below and checks what the form needs.

**Document.** `Envelope` holds `edp:Header` (as for Doh-KDVP), `edp:Signatures` and `body`. `body`
has no `edp:bodyContent`: it holds `Doh_Div`, then one `Dividend` per payment, as siblings.
`Doh_Div` has, in this order: `Period` (the year), `EmailAddress` and `PhoneNumber` when known,
`IsResident`, `SelfReport` (always `false`: the form is always filed as an original).
`ResidentCountry`, `Locked`, `WfTypeU` and `Notes` are not written.

**One `Dividend` row per payment, in model order:**

| Field | Source | Rule |
| --- | --- | --- |
| `Date` | Receipt date | `xs:date`, inside the reporting year. |
| `PayerTaxNumber` | Slovenian tax number of the payer | Left out when not known; eight digits. |
| `PayerIdentificationNumber` | The payer's tax or other number | Left out when not known. Never the ISIN. |
| `PayerName`, `PayerAddress` | Payer facts | Left out when not known. |
| `PayerCountry` | Payer's residence country | Left out when not known; two capital letters. |
| `Type` | Kind of payment | `1` for every payment (see below). |
| `Value` | Gross dividend in EUR | Two decimals, greater than zero after rounding. |
| `ForeignTax` | Foreign tax in EUR | Two decimals, `0.00` when none was withheld. |
| `SourceCountry` | Payer's country | Left out when not known; two capital letters. |
| `ReliefStatement` | Treaty claim | The treaty text with a claim (rows with foreign tax only), otherwise left out. |

**Numbers.** `Value` and `ForeignTax` are `Amount_Type`: a decimal with two fraction digits and no
limit on the digits before them. They are rounded once from the four-decimal EUR amount, halves
away from zero, and never reduced by each other. The gross is not netted against the tax.

**Type code.** The instructions list 1 dividend, 2 hidden profit distribution, 3 profit on
profit-sharing debt securities and 4 income from a distribution of an investment fund (except as
interest). The app writes `1` for every payment, as the earlier app did. Unconfirmed: whether a
distribution of a foreign fund or ETF is `4`; the FURS chatbot could not say. It is a known limit
of the 2.0.0 beta; ask FURS before the stable release.

**Rows the form cannot hold.** The writer never repairs a value. A gross that rounds to `0.00` or
less, a negative tax, a date outside the year, a country that is not two capital letters, a payer
tax number that is not eight digits, text that is not valid XML, and a treaty claim on a row
without foreign tax or with a text that no claim may carry (see "Treaty claim on dividends") or
with spaces at its start or end each stop the file with `xml_value_out_of_range` for Doh-Div and
its field; the other forms are not affected.

**Still open.** The type code of a fund distribution, and that eDavki applies the relief from the
treaty text (a draft shows no calculation). A draft import accepted `ReliefStatement` `false`, the
treaty text and a row without payer facts (with content errors the user completes); a row without
the element is not tried yet. All are listed in `verification.md`.

## Interest forms and the annual deposit allowance

Generate one result per FURS form: Doh-KDVP, Doh-Div, Doh-DHO and Doh-Obr. The last two are
independent. Ordinary bond coupons and broker cash interest have distinct report-model subtypes
but share one Doh-Obr document, using the appropriate interest-type codes. Do not create two
independent ordinary-interest returns for the same taxpayer and year simply to separate subtypes.

If a bond-income error can be isolated safely to a complete ISIN (a coupon without an official
rate, or a bond that is a discount or zero-coupon bond or whose type was not given), prompt the
user to exclude all listed failed ISINs from Doh-Obr or block Doh-Obr, following
`other_interest_failure_resolution_required` in `diagnostics.md`. Before the answer, other interest
is `needs_input`. Exclusion removes all selected-year Doh-Obr income for those ISINs across brokers,
preserving valid income from other instruments and broker cash interest. Record the excluded names,
ISINs and reasons beside the result; use `no_data` if no rows remain. Choosing to block the form
produces `failed` with no XML. Neither choice changes Doh-DHO, Doh-Div, Doh-KDVP or source evidence.
Missing identity, non-isolatable errors and final XML failures retain their normal error scope.

FURS guidance treats IBKR cash interest as other interest. Trade Republic interest received from
6 December 2023 is included in the qualifying bank-deposit total; earlier TR interest belongs in
Doh-Obr. Mixed or unverified product data requires classification rather than a blanket broker-wide
rule. A payment is never prorated: the receipt date of each payment alone decides the form, so
one payment received on or after 6 December 2023 is deposit interest as a whole, even if it covers
days before it. When an export crosses the licence change inside one payment and shows the amounts,
use the source breakdown. The income receipt date determines the year; interest credited in
January is not silently moved into December because it accrued then.

A payment of zero or less (for example debit interest), or one that rounds to EUR 0.00, is never a
row, never counts for the allowance and is never netted against other payments; a warning lists it.

The issuer of an ordinary coupon bond is the payer of its coupons, looked up by ISIN as for
dividends. FURS says that for interest on coupon bonds with the source in Slovenia the payer usually
calculates the 25 % income tax and withholds it with the interest, so no return is needed. The
exception is a bond of a company established in Slovenia that has no option to exchange it for
shares and is admitted to an organised market or traded on a multilateral trading facility in an EU
or OECD state, and a bond of the Republic of Slovenia issued under the public finance law: the
payer does not withhold on these, and the resident files Doh-Obr (FURS public call for the 2025
returns, and the FURS answer in the eDavki assistant). A bond bought through a broker is traded on a
market or facility in practice, so the app does not leave a coupon out because its issuer has the
residence country `SI`: it is a Doh-Obr row with the issuer's facts. A coupon of an unlisted
Slovenian bond that the payer taxed already would be reported twice; the app has no listing data
yet (a column of the reference file can carry it later), so the user checks it. A coupon of an `SI`
issuer with a tax above 0 in the export gets the warning `slovenian_coupon_tax`: that tax is a
Slovenian withholding, not foreign tax, so the user either leaves the coupon out or removes the tax
in eDavki. Retail bonds of the Republic of Slovenia stay out of scope (above). Which payer a foreign coupon needs in Doh-Obr
(the issuer or the paying broker) is unverified until a draft import.

For years from 2022, the ordinary interest rate is 25%; for 2020 and 2021 it is 27.5%; earlier
supported years use their verified rule. These rates explain treatment, not amounts deducted from
the gross income in XML. FURS assesses the final tax.

Aggregate all imported qualifying deposit interest for the selected year in EUR after the
conversion rules in `calculations.md`. The allowance is EUR 1,000 across qualifying banks, not per
broker, account, or payment. If the known qualifying total is at or below EUR 1,000, prepare no
Doh-DHO from that data unless the user says that other banks bring the year's total above it. A
total of zero asks nothing and gives `no_data`. A total above EUR 1,000 on its own generates
Doh-DHO without a question. In between (above zero and at most EUR 1,000) the app asks one yes/no
question: is the total, together with the interest from your other Slovenian or EU banks, above
EUR 1,000? Yes: generate Doh-DHO from the imported interest and tell the user to add the other
banks' interest in eDavki. No: return `no_data` with reason `below_deposit_interest_threshold`
and say that Doh-DHO is not needed below EUR 1,000 of yearly interest. An unanswered question
(for example `--no-input`) makes Doh-DHO as for yes, with the same warning, and the open request never
blocks it.

The question explains: "Imported qualifying interest is EUR [amount]. Include qualifying interest
from your other Slovenian/EU bank accounts when checking the EUR 1,000 annual limit. This imported
total alone does not establish that you have no filing obligation." The app does not take the
amounts of other banks. When the total is above EUR 1,000, Doh-DHO holds all reportable
imported amounts, not just the excess; FURS applies the allowance.

Examples: TR EUR 900 and the user answers no: no Doh-DHO; TR EUR 900 and the user answers yes
(another EU bank paid EUR 200): Doh-DHO with the TR EUR 900, and the user adds the other bank's
EUR 200 in eDavki; exactly EUR 1,000 does not require a return.
IBKR cash interest of EUR 20 belongs in Doh-Obr independently of those totals. Ordinary foreign
bond coupons do not use the deposit allowance.

Doh-DHO used verified legacy behavior as a reference (see "Doh-DHO form contract"). Doh-Obr,
including bond coupons, is new work. Start with synthetic broker-neutral fixtures, official form
instructions and the applicable XSD. Track real broker-export and eDavki acceptance verification separately when no live bond
example is available; passing synthetic tests must not be described as live verification.

## Doh-DHO form contract

Checked on 10 November 2026 against the schema, the XML instructions and the XML template that FURS
publishes (see "Sources"). Only these files were read; no eDavki import was done.

**Schema.** `resources/xml/schemas/Doh_DHO_4.xsd`, SHA-256
`bd881dc02d004be3ac2864278d6acabbfae86ec7db672e3ec9a1b566faa1e2be`, namespace
`http://edavki.durs.si/Documents/Schemas/Doh_DHO_4.xsd`, identical to the file online. It imports
`EDP-Common-1.xsd` next to it. Version 5 does not exist. Every element is optional; the
instructions make most fields required, so the writer checks what the form needs.

**Document.** `Envelope` holds `edp:Header` (as for Doh-KDVP), `edp:Signatures` and `body` with
`edp:bodyContent` and `Doh_DHO`. `Doh_DHO` has, in this order: `Doh_DHO_TaxPayerData` (`Email` and
`PhoneNumber` when known, `SelfReport` (always `false`), `IsResident`), one
`Doh_DHO_InterestEarned` per model row (at most 999) and `Doh_DHO_Totals`. `WfTypeU`, `Notes`,
`ResidentCountry` (the template writes `SI`), the country names, `Doh_DHO_Attachment` and the
late-submission elements are not written.

**One `Doh_DHO_InterestEarned` row per model row, in model order:**

| Field | Source | Rule |
| --- | --- | --- |
| `TaxID` | Slovenian tax number of the bank | Left out when not known; eight digits. |
| `IDeu` | The bank's tax or other number in its EU state | Left out when not known. |
| `Title`, `Address` | Payer name and address | Left out when not known; 1 to 50 and 1 to 100 characters. |
| `PayerCountryCode` | Payer's country | Left out when not known; two capital letters. |
| `InterestType` | Kind of interest | `1` (deposits at banks in Slovenia and other EU states). |
| `InterestEarned` | Sum of the payments in EUR | Two decimals, greater than zero after rounding. |
| `ForeignTaxPaid` | Foreign tax in EUR | Two decimals, `0.00` when none; left out for a payer country `SI`. |
| `SourceCountryCode` | Source country | Left out when not known; two capital letters. |

**Numbers.** `InterestEarned`, `ForeignTaxPaid` and the totals are a decimal that is not negative,
with two fraction digits and at most 12 digits in all (the largest is `9999999999.99`). Each row
amount is rounded once from the four-decimal EUR sum, halves away from zero. The totals are the
sums of the rounded row amounts, so they always equal the rows (`calculations.md`). `Year` is the
reporting year, 2006 or later.

**Slovenian payer.** The instructions say the foreign tax must stay empty when the payer country is
`SI`. The writer leaves it out and stops the file when the row has a foreign tax that is above 0
after rounding.

**EU states only.** The instructions allow Doh-DHO only for payers and sources in an EU state;
another country imports but gives a critical error at submission (such interest belongs in
Doh-Obr, type 3). The writer does not check the membership: the routing decides the form, and
Trade Republic (`DE`) is the only bank that reaches it today. A bank outside the EU needs a check
before it is added.

**Treaty column.** The instructions list a column to claim an exemption under an international
treaty (DA/NE), but the schema has no element for it, so it cannot be written.

**Rows the form cannot hold.** The writer never repairs a value. A payer tax number that is not
eight digits, a name or address that is empty or too long, a country that is not two capital
letters, an interest that rounds to `0.00` or less, a negative tax, an amount or a total above the
largest value, more than 999 rows, a year before 2006, a foreign tax on a Slovenian payer and text
that is not valid XML each stop the file with `xml_value_out_of_range` for Doh-DHO and its field;
the other forms are not affected.

**Still open.** Nothing about the import itself: a draft import accepted a file without
`ResidentCountry`, without country names and with a row without payer facts, with the content
errors for the missing payer facts that the warning already names (`verification.md`).

## Doh-Obr form contract

Checked on 2 November 2026 against the files FURS publishes on the eDavki Doh-Obr page (see
"Sources"). Only the schema and the instructions were read. No eDavki import was done, and no
real bond export was available, so this section records what the official files say, not how
eDavki behaves. Where the files are silent or disagree the point is marked unconfirmed.

FURS answered 13 written questions of the developer on 2026-11-17 (a written answer to the
developer contact). The rules below that cite it are confirmed by that answer; the Slovenian text
of the answer is not copied into the repository.

**Schema.** `resources/xml/schemas/Doh_Obr_2.xsd`, SHA-256
`3fd134e0a4ccf6af58d820f69a52b267c5a5f0f5434451d4ad9808201b1891a6`, namespace
`http://edavki.durs.si/Documents/Schemas/Doh_Obr_2.xsd`. It imports `EDP-Common-1.xsd`
(`resources/xml/schemas/`, identical to the file online). Version 1 of the schema has other
`Interest` fields and there is no version 3. The schema makes every element optional and has no
total; the instructions make most fields required, so the writer enforces them (the schema alone
accepts an empty document).

**Document.** `Envelope` holds `edp:Header` (taxpayer `taxNumber` and `taxpayerType` `FO`,
workflow), `edp:Signatures` and `body` with `edp:bodyContent` and `Doh_Obr`. `Doh_Obr` has, in
this order: `SelfReport`, `WfTypeU`, `Notes`, `Period` (the year, for example `2025`),
`DocumentWorkflowID` (one character: `O` original, `P` correction), `Email`, `TelephoneNumber`,
`ResidentOfRepublicOfSlovenia` (`true`), `Country` (`SI`), then any number of `Interest` rows.
`Reduction` is for a non-resident who claims a treaty reduction and is not written. The form is
always filed as an original: header workflow `O` / `Original`, `DocumentWorkflowID` `O` and
`SelfReport` `false`, also for a run with `--self-report`. A draft import accepted this and
rejected the self-report encoding (`verification.md`). FURS requires electronic filing
when more than five interest payments were received in the year; each monthly credit is one
payment, and eDavki imports files with hundreds of rows. One Doh-Obr per year holds all payers and
both type codes `2` and `4`; the app writes one form.

**Writer.** `ObrXmlWriter` writes `SelfReport`, `Period`, `DocumentWorkflowID`, `Email` and
`TelephoneNumber` when known, `ResidentOfRepublicOfSlovenia` and, for a resident, `Country` `SI`,
then one `Interest` row per model row in model order. `WfTypeU`, `Notes`, `Reduction`,
the attachment and the late-submission elements are not written; `ReliefStatement` is written
only for a treaty claim (see "Treaty claim" below). The row of a coupon holds the whole coupon the
broker paid. Accrued interest has its own rule, see "Accrued interest" below.

**One `Interest` row per payment, in this order:**

| Field | Cash interest | Bond coupon | Rule |
| --- | --- | --- | --- |
| `Date` | Date the interest was received | Coupon payment date | `xs:date`, inside the filed year, required. |
| `TaxNumber` | Left out | Slovenian issuer's eight digits, otherwise left out | Required for a Slovenian payer (`xs:int`; eDavki's check before submitting). The reference row holds the eight digits, with a valid check digit (see "Slovenian tax number"); otherwise it is left out and the row warns `slovenian_payer_tax_number_missing`. Cash interest has a foreign payer. |
| `IdentificationNumber` | Payer's tax or other identification number | Issuer's foreign tax number, LEI or register number, if known | At most 30 characters. At least one of `TaxNumber` and `IdentificationNumber` must be filled; an issuer without any number gets a sequential number (FURS answer). The app writes the number of the reference row and never invents one; without a number the user enters it in eDavki. For a Slovenian payer it must stay empty (eDavki's check before submitting). |
| `Name` | Payer's name | Issuer's name | Left out for a Slovenian payer with a tax number: eDavki fills it in from the tax register and rejects a different spelling. Otherwise written. |
| `Address` | Payer's address | Issuer's address | Left out for a Slovenian payer with a tax number, as `Name`. Otherwise written. |
| `Country` | Payer's country, two letters | Issuer's country, two letters | Required; `SI` for a Slovenian payer. |
| `Type` | `4` (confirmed by FURS) | `2` | Interest-type code, required. |
| `Value` | Gross interest in EUR | Gross coupon in EUR | Two decimals, greater than zero, required. |
| `ForeignTax` | Tax paid abroad in EUR | Tax paid abroad in EUR | Two decimals; required for a foreign payer (`0.00` when none; FURS accepts `0`, `0.00` or empty, and needs no statement or evidence for a tax of 0), left out for a Slovenian payer whatever the export holds: a Slovenian withholding is not foreign tax (the warning `slovenian_coupon_tax` tells the user). |
| `Country2` | Payer's country | Payer's country | Source country, two letters, never `XS` or `EU`; left out when not known. |
| `ReliefStatement` | The treaty text of the country's cash interest with a claim, otherwise left out | The treaty text of the issuer's country with a claim, otherwise left out | Optional, at most 100 characters, never `DA` or `NE`; see "Treaty claim". |

**Slovenian tax number.** Exactly eight digits; the last is the check digit of the first seven
(weights 8 to 2, 11 minus the sum modulo 11, 10 written as 0; a sum that is a multiple of 11 has no
digit). The taxpayer's own number is checked the same way, but a wrong check digit is only a run
warning, never an error: the files are written with the number as typed. `SI` before the digits is
not a tax number. eDavki's check before submitting wants, for a
payer in `SI`, the tax number filled and the identification number empty, and then takes the name
and address from the tax register. So a Slovenian payer's Doh-Obr row has `TaxNumber` and no
`IdentificationNumber`, `Name` or `Address`. A payer whose reference row has no valid number is
written with its name and address, no number, and the warning `slovenian_payer_tax_number_missing`:
the user enters the tax number in eDavki. The same number rule applies to a broker payer and to
Doh-DHO and Doh-Div, which still write the name and address (unconfirmed by an import).

**Numbers.** `Value` and `ForeignTax` are `Decimal12_2Type`: digits only, at most 12 before the
point and at most 2 after it, so `12.5`, `0` and `999999999999.99` pass and `-1.00`, `1.234` and
`.5` fail. The schema accepts `0` for `Value`, but the instructions say the interest must be
greater than zero. A foreign amount is converted at the official ECB rate of the receipt date (the rate *Banka Slovenije* republishes)
(`calculations.md`). There is no total in the XML.

**Rows the form cannot hold.** One payment is one row. A payment that is zero or negative (for
example debit interest), or that rounds to `0.00`, is not written and is never netted against
other rows; it is listed with a warning (`interest_payment_not_positive`). FURS confirms both:
negative interest paid to the broker is not netted and is left out of Doh-Obr, and a payment
that rounds to `0.00` is left out. One row per payment is the rule, because the rate depends on
the date; FURS accepts a yearly sum in practice, but one row per payment is safer for a tool.

A value the form cannot hold is found when the row is made, before the failure question: a payer
identification number longer than 30 characters, a name or address that is empty or not valid XML
text, a `Value` or `ForeignTax` that rounds above `999999999999.99`, or a negative foreign tax
(not checked for a Slovenian payer, whose foreign tax is not written). Such a row is not made. The
error is `xml_value_out_of_range` with the Doh-Obr field, for the coupon's ISIN or for the cash
interest of its broker, so the user can leave that investment or broker out (`diagnostics.md`).
The writer repeats these checks as a guard and also stops the file for a date outside the year, a
payer tax number that is not eight digits, a country that is not two capital letters (or is `XS`
or `EU`, which are not countries and which eDavki rejects) and a treaty claim on a row without
foreign tax or with a Slovenian payer, or without a text or with a text that no claim may carry
(more than 100 characters, spaces at its ends), which is never dropped silently.

**Interest-type codes.** The instructions list 1 loans; 2 debt securities, including convertible
ones; 3 deposits at banks and savings banks not established in Slovenia or another EU state;
4 similar financial claims against debtors; 5 finance lease; 6 life insurance; 7 fund income paid
as interest; 8 fees, discounts, bonuses and premiums taxed as interest; 9 supplementary pension;
11 asset-manager compensation; 12 assigned claims (the template adds 10, assessments ex officio).
The application writes only two:

- Ordinary bond coupons: code `2`.
- Broker cash interest (Trade Republic before 6 December 2023, IBKR): code `4`. FURS confirmed it
  in writing: code `3` is only for deposits at banks outside the EU.

**Source country.** `Country2` is the payer country of a coupon or of cash interest. For a coupon it
comes from the cascade in "Payer country of an income row" (the export, the reference row, the
ISIN prefix with a warning); for cash interest it is the country of the broker company's
`broker_payers.csv` row. The ISIN prefix does not prove the payer's residence or tax treatment
(ZDoh-2 Article 10: the source is the payer's residence), so it is the last step and is warned
about. `XS`, `EU` and `XX` are not countries and eDavki rejects them, so a reference row with such
a country is an error of the reference file; the issuer's real country is used instead (for
example `LU` for the EIB). When no step has a country, the row is still made without `Country2`,
and the result warns the user to complete it in eDavki.

**Payer facts.** `Name`, `Address`, `Country` and `IdentificationNumber` are required by the
instructions for a foreign payer. They come from the verified payer resource. A missing fact is
left out of the row and the result warns the user to complete it in eDavki; the form is still
made, as for dividends. The payer of a coupon is the issuer, never the broker or the custodian
(FURS answer). The payer of broker cash interest is the broker, whose facts are known
(`broker_payers.csv`). A payer that is not found gives `interest_payer_not_found`, which names the
number to enter: the issuer's foreign tax number, LEI or register number, and a sequential number
only if it has none. A found foreign payer whose reference row has no number gives one warning
(`interest_payer_number_missing`): the row is still written without `IdentificationNumber`.

**Foreign tax.** A blank source tax means no tax was paid: the row gets `ForeignTax` `0`, without
a question and without a warning, for a dividend, a bond coupon and cash interest alike. The form
instructions require evidence for a foreign-tax deduction (amount, base, final and actually
paid); the result lists it, and XML generation does not mean it was attached. FURS accepts, in
practice, the broker's annual statement or tax report that shows the gross amount and the tax; an
officer may ask for more. When any Doh-Obr row
has a foreign tax above 0 (a Slovenian payer's tax is not written and does not count), the result
warns once that the user attaches the evidence of the payment and the tax in eDavki
(`foreign_tax_evidence_required`); eDavki lists the missing proof as a critical content error.

**Treaty claim.** The form has a column to claim an exemption under an international treaty
(*Uveljavljam oprostitev po mednarodni pogodbi (odstavek, člen)*). FURS confirmed in writing
(2026-11-17) that `ReliefStatement` holds the treaty paragraph and article (for example
`1. odstavek 11. člena`), never `DA` or `NE`, and that the element is left out when no treaty
relief is claimed. That is the usual case for a resident: the foreign tax is credited through
`ForeignTax`. The reference files can hold a text per country and kind of income
(`relief_statements.csv`, `income` `cash_interest` or `bond_coupon`), and a text can differ between
the two kinds, so each kind has its own rows. The built-in file has no interest text yet; a text is
added in a release or in a supplied file. A dividend text is never used for interest.

- A coupon or cash-interest row with a foreign tax above 0, a payer country other than `SI` and a
  payer country at all is a row that can claim. A coupon takes the one `bond_coupon` text of its
  payer country and cash interest the one `cash_interest` text (several rows with the same text
  count as one, and the first row is the claim's reference row). The claim is made without a
  question and without a warning, and `ReliefStatement` is the text. Several different texts, or a
  text that no claim may carry, are no text.
- A row without such a text has no claim and no element. The app asks nothing and warns about
  nothing: a claim without a text could not be written (the element is never `DA` or `true`).
- The model keeps the claim as the shared `TreatyClaim`; the writers reject a claim without a text.

A draft import (2026-11-10, `verification.md`) accepted a Doh-Obr file with one row whose
`ReliefStatement` is a text (`2. odstavek 11. člena`), one with `true` and one without the
element, with a `Type` `2` and a `Type` `4` row. The app writes only the text or no element.

**Accrued interest.** A bond purchase includes the interest accrued since the last coupon, and a
sale pays it to the seller (FURS answer, ZDoh-2 Article 87).

- Accrued interest paid at a purchase lowers the tax base of the first following coupon. If the
  bond is sold before that coupon, nothing is entered. The row of the coupon holds the whole
  coupon, so the value is too high, never too low. A coupon that follows a purchase of its bond
  after the previous coupon (any year, the whole history), or any purchase when there is no
  earlier coupon, gets the warning `coupon_accrued_interest_not_deducted`: the user lowers the
  value in eDavki by the accrued interest paid at that purchase. The app does not calculate the
  amount yet.
- Accrued interest received at a sale is Doh-Obr income with type code `2`, on the settlement date
  of the sale (not for a bond issued in Slovenia after 1 January 2005, where only the coupon is
  taxed). The app does not calculate it yet, so its coupons are still written and an ordinary bond
  with a sale in the year gets one warning (`bond_sale_accrued_interest_not_reported`): the user
  adds the accrued interest of the sale in eDavki. A bond whose payer rows all have country `SI`
  gets none, because the issue date is not known and a bond issued in Slovenia after 1 January 2005
  has no tax on that interest. It never blocks. A bond that only matured is
  unchanged.

**Still open.** Whether the text needs the *Uradni list MP* number as the dividend texts have it;
a real bond export for the coupon and maturity shapes, and the shape of a bond sale, which the
calculation of accrued interest needs (`verification.md`).

`tests/test_data/obr/Doh-Obr_2025_example.xml` is a synthetic file with one row of each subtype,
checked against the schema by a unit test. This is a schema check only. Row 1 is cash interest:
`Date` `2025-03-31`, `Type` `4`, `Value` `12.34`, `ForeignTax` `0`, payer and source country `DE`.
Row 2 is a bond coupon: `Date` `2025-06-15`, `Type` `2`, `Value` `25.00`, `ForeignTax` `3.75`,
payer and source country `FR`.

## Approximate tax to pay

After a run the app shows the approximate tax FURS will assess for the year, for each form with data
and in total. It is information only: it is never in the XML, never blocks and is not a diagnostic.
FURS makes the real assessment. The estimate reads only the built reports, so it is the same for a
mixed Trade Republic and Interactive Brokers run.

**Rates (per cent).** The sale year or the income year decides. A year outside the table has no
estimate.

| Year | Under 5 y | 5 to 10 y | 10 to 15 y | 15 to 20 y | Over the limit | Dividend, interest |
| --- | --- | --- | --- | --- | --- | --- |
| 2016 to 2019 | 25 | 15 | 10 | 5 | 0 after 20 y | 25 |
| 2020 to 2021 | 27.5 | 20 | 15 | 10 | 0 after 20 y | 27.5 |
| 2022 to 2025 | 25 | 20 | 15 | none | 0 after 15 y | 25 |

The holding step follows the anniversary rule of [Long-held investments](#long-held-investments): a
sale on the 5th, 10th or 15th anniversary is still in the lower step. The rows of units past the
holding period are not listed, so they are not in the estimate.

**Doh-KDVP.** The estimate follows the listed rows, not the internal FIFO. A sale row takes its
units from the purchase rows in FIFO order. For each part, FURS applies the normalized costs
(*normirani stroški*) on its own, by the year of the sale:

- **Sale from 2020.** When sale value - purchase value is positive, the costs are 1 % of the
  purchase value plus 1 % of the sale value, at most that difference: gain = difference - costs,
  never below 0. When the difference is 0 or negative, there are no costs and the loss is the
  difference itself. The costs never make a loss and never increase one. For example, bought at
  100.00: sold at 103.00, gain 3.00 - 2.03 = 0.97; sold at 101.00, gain 0 (the costs 2.01 are
  capped at 1.00); sold at 95.00, loss 5.00.
- **Sale up to 2019.** The purchase value is increased by 1 % and the sale value lowered by 1 %,
  also when the result is a loss: gain = sale value x 0.99 - purchase value x 1.01. Sold at 95.00
  after a purchase at 100.00, the loss is 6.95.

Source: the FURS page on the sale of securities ("Normirani stroški", valid until 2019 and from
2020). The page does not say whether the sale date or the tax year decides; for a sale they are
the same year. The loss of a part lowers the gains of the year in proportion: every gain gets the
same share of the total loss, and each lowered gain is taxed at the rate of its own holding step. A
loss of a sale row with `F10` false (blocked by the 30-day rule) does not count. Losses are not
carried to another year. The proportional split is the answer of the FURS chatbot and is
unconfirmed by a written source.

**Doh-Div and Doh-Obr.** Per row: Slovenian tax = rate x gross; foreign tax credit = the foreign tax
paid, at most 15 % of the gross; tax = Slovenian tax - credit. With a foreign tax of 15 % or more the
user always pays 10 % of the gross.

**Doh-DHO.** Tax = rate x (the imported qualifying interest - EUR 1,000). Interest of other banks is
not in the app, so the form's note stays.

**EUR 10.** A tax is not assessed when it does not exceed EUR 10 (ZDavP-2 Article 50, "*ne presega*").
The estimate applies it to each form, which is unconfirmed (it may be per assessment decision). A
form with a tax above 0 and up to EUR 10.00 is shown as "probably no tax to pay" and counts 0 in the
total. A form with no tax shows 0.00.

**Rounding.** Exact arithmetic for each form, rounded once to cents, half away from zero. The total
is the sum of the rounded amounts that are above EUR 10. A form that is `needs_input` or `failed` has
no amount, and the total is then a lower limit ("at least ..., without ..."), or "no estimate" when
no form has an amount. A form with no data is
left out.

Examples for 2024, all at 25 % unless said otherwise (amounts in EUR):

- One purchase of 10 at 100.00 on 2020-03-02 and a sale of 10 at 150.00 on 2024-06-03: sale 1,500.00,
  purchase 1,000.00, costs 10.00 + 15.00, gain 475.00, tax **118.75**.
- The same purchase on 2017-01-10 and the sale on 2024-02-01 (5 to 10 years, 20 %): **95.00**.
- A second ISIN with a loss of 200.00 (10 bought at 100.00, sold at 80.00): the base is 475.00 -
  200.00, tax **68.75**. If the 30-day rule blocks that loss, the tax stays **118.75**.
- Gains of 475.00 (25 %) and 475.00 (20 %) and a loss of 200.00: each gain gets 100.00 of the loss,
  375.00 x 25 % + 375.00 x 20 % = **168.75**.
- Gains of 475.00 (25 %) and 237.50 (15 %) and a loss of 142.50: the shares are 2/3 and 1/3, the
  bases are 380.00 and 190.00, tax 95.00 + 28.50 = **123.50**. A loss of 600.00 leaves **0.00**.
- A gain of 40.00: tax 10.00, not assessed, counts 0 in the total.
- Purchases of 5 at 100.00 (2014-03-03) and 5 at 120.00 (2022-03-01), a sale of 10 at 150.00 on
  2024-03-04: 237.50 at 15 % and 136.50 at 25 %, tax 35.625 + 34.125 = **69.75**.
- Dividends: gross 200.00 with foreign tax 30.00 gives 20.00; gross 100.00 with foreign tax 35.00 gives
  25.00 - 15.00 = 10.00; gross 40.00 without tax gives 10.00: **40.00**. Gross 30.00 with foreign
  tax 4.50 gives **3.00**, not assessed.
- Doh-DHO: interest 2,000.00 gives **250.00**, 1,500.00 gives **125.00**, 900.00 gives **0.00**.
- A sale in 2020 (27.5 %): gain 475.00 gives 130.625, rounded to **130.63**.

## Required processor tests

Tests based on this document must prove that:

- the same rules work for different valid selected years;
- an invalid year fails before any processing starts;
- the tax date, not the broker timestamp, controls the year;
- 1 January and 31 December are included;
- the following 1 January is excluded;
- older buys and sales create the correct opening FIFO position;
- corporate actions before and during the year are applied;
- corporate actions after the year do not change its FIFO ledger; relevant actions still enter
  the separate loss analysis and its multiple-source warning;
- a supported corporate action is applied before same-day trades for the same ISIN;
- corporate-action errors leave the affected ISIN unprocessed without blocking unrelated reports;
- an official exchange rate is requested once and reused only for the same currency and tax date;
- choosing a broker rate requires the documented warning and keeps a visible warning in the result;
- broker fees use available broker rates without a prompt, otherwise remain in their original
  currency, and never change FURS values;
- the Doh-KDVP filing rows of the three examples in [Doh-KDVP filing rows](#doh-kdvp-filing-rows)
  match their literal rows, `F8` values and gains;
- a sale that uses several purchases is one sale row, and a purchase used by several in-year sales
  is one purchase row;
- earlier-year sales and units still held at the end of the year are not listed;
- units past the holding period are left out of `F3` and `F7`, a sale with only such units has no
  row, and they stay visible beside the report: 15 years for a sale from 2022 and 20 years
  before, counted from the purchase date, with the anniversary still inside the period and
  29 February moving to 28 February;
- a loss on units past the holding period does not block, and a loss on the listed units does;
- a loss from an earlier-year sale does not block the selected year and is not listed;
- a FIFO over the filing rows, independent of the production code, gives the literal gains and
  `F8` values;
- a lot a split or reverse split changed is listed in the units after the split, with the original
  purchase date and `F4` = exact basis over those units, rounded once to 8 decimals; a purchase
  that sales use both before and after a split has one row for each run of the same state; an
  `F4` that does not fit a `UnitPrice` blocks the ISIN;
- a sale whose loss the 30-day rule blocks only in part is several sale rows (same date and `F9`),
  the loss units taking the blocked quantity first in FIFO order, and the quantities add up to the
  listed units;
- holding time does not change FIFO use;
- replacement buys exactly 30 days before or after a loss are included in the loss check, and
  31 days are not;
- the 23 FURS loss-rule examples give their FURS results;
- a sale's own purchase is no replacement, a rebuy later on the same day is one, and a sale that
  empties the holding keeps its loss
  against the purchases before it;
- a December acquisition can affect a January loss in the next reporting year;
- a later-year replacement buy can change loss eligibility without changing the earlier ledger;
- partial replacements split eligible and ineligible quantities without duplicating a disposal;
- profitable FIFO matches are not treated as losses;
- replacement quantities are allocated chronologically and are not reused by another loss;
- complete liquidation and the FURS quantitative examples produce their documented outcomes;
- split-adjusted replacement quantities use comparable units;
- every sale row serializes explicit `F10` (`true` for a profitable sale), purchase rows have no
  `F10`, and unresolved decisions generate no capital XML;
- every broker purchase row has `F2` = `B`;
- a loss the files cannot decide produces one yes/no question per ISIN, and `yes` blocks every
  open unit;
- only the same ISIN is a replacement;
- exclusions preserve reliable replacement evidence and allocations for retained losses;
- unresolved evidence from an excluded item keeps dependent losses awaiting input and updates the
  exclusion choice when the affected ISIN list changes;
- supported income categories route to their documented forms and exclusions remain visible;
- a dividend of a payer with the residence country `SI` is left out of Doh-Div and listed in
  `excludedItems` as `slovenian_tax_settled` without payment evidence, while its capital trades
  stay, and an ISIN prefix `SI` alone does not make a payer Slovenian;
- a coupon of an issuer with the residence country `SI` is a Doh-Obr row like any other;
- company/ETF catalogue matches prefill verified facts, preserve provenance and work offline;
- a catalogue revision that changes after the user picked or confirmed an entry invalidates that
  decision;
- foreign-tax claims preserve gross income and actual investor-level tax, require the relevant
  evidence, and never infer a treaty exemption from list membership;
- an unanswered treaty question makes no claim and never blocks: the gross amount and the foreign
  tax stay as received;
- exactly EUR 1,000 of qualifying interest does not require a return;
- the answer "yes" to the question about other banks makes Doh-DHO from imported interest at or below EUR 1,000, "no" gives `no_data`, an unanswered question makes Doh-DHO as for yes (with the warning), and a total above EUR 1,000 or equal to zero asks nothing;
- the total is the exact four-decimal sum: EUR 500.0000 + EUR 500.0000 asks, EUR 500.0000 + EUR 500.0001 does not;
- interest of 5 December 2023 (Trade Republic) is Doh-Obr and of 6 December 2023 is Doh-DHO;
- a payment of zero or less is no row and not in the total;
- a payer that is not found still gives an income row with empty payer facts and a warning;
- a payer with several disagreeing entries offers a pick and a skip: a pick uses that entry's
  facts; a skip or no answer gives empty facts and the warning, and the report is still made;
- a blank income tax gives a foreign tax of 0, without a warning;
- pre-licence TR interest and IBKR cash interest do not receive the deposit allowance;
- bond coupons have their own fixtures and subtype within the shared Doh-Obr result;
- bond-income errors safely isolated to ISINs offer explicit exclusion from Doh-Obr or failure of
  that form, with independent statuses, visible exclusions and no automatic partial export;
- Slovenian retail government bonds remain explicitly outside the current import scope;
- an empty year returns empty result lists without invented data;
- one multi-year file and several equivalent files give the same result; and
- a report run does not reuse stored state from an earlier run.

## Official sources

- [ZDoh-2 in the Slovenian Legal Information System](https://pisrs.si/Pis.web/pregledPredpisa?id=ZAKO4697)
- [FURS guidance for sales of securities, interests, and investment coupons](https://www.fu.gov.si/zivljenjski_dogodki_prebivalci/odsvojil_sem_vrednostne_papirje_druge_deleze_ali_investicijske_kupone)
- [eDavki Doh-KDVP filing guidance](https://edavki.durs.si/EdavkiPortal/OpenPortal/CommonPages/Opdynp/PageD.aspx?category=vrednostni_papirji_drugi_delezi_investicijski_kuponi)
- [Doh-KDVP instructions for 2025 and later, section 11](https://edavki.durs.si/OpenPortal/Dokumenti/doh_odm_kdvp_25.n.sl.pdf)
- [Doh-KDVP instructions before 2025, section 11](https://edavki.durs.si/OpenPortal/Dokumenti/doh_odm_kdvp_20.n.sl.pdf)
- [FURS DOHKAP instructions: 15 years for a sale from 2022, 20 years before, decided by the sale date](https://edavki.durs.si/OpenPortal/Dokumenti/dohkap5.n.sl.pdf)
- [FURS explanation of ZDoh-2 Article 97, third paragraph: no carry-forward of capital losses except after a capital increase from company funds](https://www.racunovodja.com/clanki.asp?clanek=3090)
- [ZDoh-2Z, *Uradni list RS* no. 39/2022, which changed ZDoh-2 Article 96 from 20 to 15 years](https://www.racunovodstvo.net/zakonodaja/predpis/13083/zakon-o-spremembah-in-dopolnitvah-zakona-o-dohodnini-zdoh-2z)
- [eDavki explanation of the 30-day loss rule](https://edavki.durs.si/EdavkiPortal/OpenPortal/Pages/Faq/Faq.aspx?qq=ZDoh)
- [FURS detailed quantitative loss-rule examples](https://www.fu.gov.si/fileadmin/Internet/Davki_in_druge_dajatve/Podrocja/Dohodnina/Dohodek_iz_kapitala/Opis/Dobicek_iz_kapitala_-_pravilo_navidezne_odsvojitve_kapitala.docx)
- [FURS capital-income guidance, including Trade Republic and IBKR](https://www.fu.gov.si/fileadmin/Internet/Davki_in_druge_dajatve/Podrocja/Dohodnina/Dohodek_iz_kapitala/Opis/Obresti_dividende_in_dobicek_iz_kapitala.doc)
- [FURS interest guidance](https://www.fu.gov.si/zivljenjski_dogodki_prebivalci/prejel_sem_obresti)
- [FURS dividend guidance and Slovenian withholding](https://www.fu.gov.si/zivljenjski_dogodki_prebivalci/prejel_sem_dividende)
- [eDavki dividend return instructions, including foreign-tax evidence and treaty claims](https://edavki.durs.si/OpenPortal/Dokumenti/doh_odm_div.n.sl.pdf)
- [FURS international taxation and treaty sources](https://www.fu.gov.si/davki_in_druge_dajatve/podrocja/mednarodno_obdavcenje)
- [eDavki other-interest return (Doh-Obr)](https://edavki.durs.si/EdavkiPortal/OpenPortal/CommonPages/Opdynp/PageD.aspx?category=odmera_dohodnine_od_drugih_obresti)
- [Doh-DHO schema, version 4](https://edavki.durs.si/Documents/Schemas/Doh_DHO_4.xsd)
- [Doh-DHO XML instructions](https://edavki.durs.si/OpenPortal/Dokumenti/doh_odm_dho_xml.n.sl.pdf)
- [Doh-DHO XML template with the code lists](https://edavki.durs.si/OpenPortal/Dokumenti/doh_odm_dho_xml.i.xlsx)
- [Doh-Obr XML instructions](https://edavki.durs.si/OpenPortal/Dokumenti/doh_odm_obr_xml.n.sl.pdf)
- [Doh-Obr XML template with the code lists](https://edavki.durs.si/OpenPortal/Dokumenti/doh_odm_obr_xml.i.xlsx)
- [Doh-Obr form instructions](https://edavki.durs.si/OpenPortal/Dokumenti/doh_odm_dr_obr20.n.sl.pdf)
- [Doh-Obr schema, version 2](https://edavki.durs.si/Documents/Schemas/Doh_Obr_2.xsd)
- [FURS private crypto-trading guidance](https://www.fu.gov.si/zivljenjski_dogodki_prebivalci/trgujem_z_virtualnimi_valutami)
