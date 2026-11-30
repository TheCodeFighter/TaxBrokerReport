# Exporting from the broker

The program reads Trade Republic (CSV) and Interactive Brokers (Flex Query, XML) exports. This
guide shows how to get them. For using the program see [app usage](app_usage.md). Slovenian
version: [izvoz_iz_borze.md](../sl/izvoz_iz_borze.md).

## Why you need the whole history

For each sale the program finds which purchases were sold, by FIFO (first in, first out). The
30-day loss rule also looks at purchases in the 30 days before and after a sale. So **one year of
export is not enough**: add all the exports from the opening of the account to today. If a purchase
is missing, the program writes no Doh-KDVP for the sold investment, because it must not invent a
cost.

Exports may overlap: the program merges the duplicates. If you have accounts at several brokers,
add the exports of all of them: for the same ISIN, FIFO runs over all the accounts together.

Never change an export. Do not open and save the file in Excel, Numbers or LibreOffice: they
change the separator and the decimal point, and the program then rejects the file.

## Trade Republic

1. Log in to the Trade Republic **web app** and click your **avatar** (top right).

   ![Trade Republic, the avatar](../images/tr_01_avatar.png)

2. Click **Statements**.

   ![Trade Republic, Statements](../images/tr_02_izpiski.png)

3. Click **Transaction export**.

   ![Trade Republic, Transaction export](../images/tr_03_izvoz_transakcij.png)

4. Set **Start of period** and **End of period** and click **Create**. We advise **one export for
   each year** (1 January to 31 December) for better readability: repeat steps 3 and 4 for every
   year since you opened the account, and for the current year up to today. Save each CSV file.
   (One export from the day you opened the account to today also works.)

   ![Trade Republic, the period and Create](../images/tr_04_obdobje.png)

5. Do **not** open and save it in Excel or a similar program.
6. Several exports may overlap; the program removes the duplicates. Check that the first line
   starts with `datetime,date,account_type,category,type,…`.

## Interactive Brokers

The program reads an **Activity Flex Query in XML format**. A CSV file and the **Activity
Statement** report are not supported.

Create the query once:

1. Log in to the **IBKR Portal** (web) → **Performance & Reports** → **Flex Queries**.
   When asked for the accounts, select **all**, also closed and migrated ones: IBKR moved Slovenian
   clients between its companies, and each move gave a new account number.

   ![IBKR Portal, Performance & Reports](../images/ibkr_01_porocila_meni.png)

   ![IBKR Portal, Flex Queries](../images/ibkr_02_flex_queries.png)

2. Next to **Activity Flex Query** click **+** (create). Name: `TBR` (any name works).

   ![IBKR Portal, the + next to Activity Flex Query](../images/ibkr_03_nova_poizvedba.png)

3. **Sections:** tick **only** these four and leave all the other sections unticked. For each one,
   set the options and the fields as below.

   | Section | Options to tick | Fields |
   | --- | --- | --- |
   | **Account Information** | none | Tick only **Account ID** and **IB Entity**. No name, address or alias. |
   | **Trades** | **Execution**. Closed Lots may be on or off (the program ignores them). | **Select All**, then untick **Account Alias**. |
   | **Cash Transactions** | **Detail** (not Summary), and these types: **Dividends**, **Payment in Lieu of Dividends**, **Withholding Tax**, **Broker Interest Received**, **Bond Interest Received**, **Bond Interest Paid**. Leave the other types off. | **Select All**, then untick **Account Alias**. |
   | **Corporate Actions** | **Detail** (not Summary). | **Select All**, then untick **Account Alias**. |

   The program ignores the extra fields that Select All adds. The Account Alias can be your name,
   so keep it out of the file.
4. **Delivery Configuration:** Format **XML**; Period: any (you choose the period at each run).
5. **General Configuration:**

   | Setting | Value |
   | --- | --- |
   | Date Format | `yyyyMMdd` |
   | Time Format | `HHmmss` |
   | Date/Time Separator | `; (semi-colon)` |
   | Profit and Loss | Default |
   | Include Offsetting Trade/Cancel Pairs? | **Yes** |
   | Include Currency Rates? | **No** |
   | Include Audit Trail Fields? | **No** |
   | Display Account Alias in Place of Account ID? | **No** |
   | Breakout by Day? | **No** |

   With **Yes**, a trade that IBKR cancelled or corrected is in the file, and the program reports
   it as an error with its row; it never nets it silently. Then look at that trade in the
   portal.
6. **Continue** → **Create**.

Run it for each year:

7. In **Flex Queries**, click the run arrow (→) next to your query.

   ![IBKR Portal, the run arrow next to the query](../images/ibkr_04_zagon.png)

8. Format **XML**, Period **Custom Date Range**, from 1 January to 31 December of one year, then
   **Run** and save the file from the browser. (IBKR may not let you pick a date before the day you
   opened the account; use the first date it allows.)

   ![IBKR Portal, the run dialog](../images/ibkr_05_obdobje.png)

9. We advise **one file for each year**, for better readability: repeat steps 7 and 8 for every
   year since the account was opened and add all the files. Overlapping files are fine. Also run
   the current year up to today: IBKR sometimes books a withholding tax correction or a dividend
   reversal for last year early in the new year.
10. Instead of yearly files you can try one run with the **Custom Date Range** from the day the
    account was opened to today. If IBKR does not accept such a long range, use yearly files.

## The files in the app

On the **Report** page, add the Trade Republic files under Trade Republic and the XML files under
Interactive Brokers, then continue as in the [app usage guide](app_usage.md).
