# Importing into eDavki

This guide shows how to import the XML files that the program made into eDavki as a draft of the
return, and what you still have to check for each form. Before it, create the reports
([app usage](app_usage.md)). Slovenian version: [edavki.md](../sl/edavki.md). The eDavki screens
below are in Slovenian, as eDavki is.

An XML file is **not a filed return**. The program makes a draft; you check every value and you
file the return yourself.

## Importing a file

Import the XML file of each form separately. Log in to the eDavki portal as you usually do.

1. In the main menu of the portal open **Namizje** (the desktop), where the entry points for the
   documents are.

   ![eDavki, the desktop](../images/edavki_01_namizje.png)

2. Choose **Uvoz dokumenta** (import a document).

   ![eDavki, import a document](../images/edavki_02_uvoz_dokumenta.png)

3. Click **Izberi datoteko** (choose a file, 1), pick the XML file that the program made, then
   **Prenesi datoteko** (upload the file, 2).

   ![eDavki, choosing the file](../images/edavki_03_izbira_datoteke.png)

After the import the form opens as a draft. At the top eDavki sometimes shows warnings, for example
that the taxpayer details were matched with the tax register: read them.

## Doh-KDVP (capital gains)

After the import you see the return for the income tax on capital gains from the sale of
securities. In the table of the data, next to the type "PLVP", is the number of the listing
sheets: one sheet is one security.

![eDavki, Doh-KDVP after the import](../images/edavki_04_kdvp_uvozeno.png)

![eDavki, the listing sheets](../images/edavki_05_kdvp_popisni_listi.png)

Check:

- **The number of sheets:** compare it with the number of investments that the result of the
  program shows with a sale in the year and in the form.
- **Quantities and values** on each sheet: the date, quantity and value of every purchase and every
  sale. The program lists only the units that the sales of the year use.
- **A blocked loss** (`F10`): if the result lists units with a loss blocked by the 30-day rule,
  the loss does not count for those sales. The answer "Yes" to the 30-day question blocks the whole
  open loss of the investment: correct the part that the rule does not block.
- **Several brokers with the same ISIN:** the program merges the exports of all the brokers into one
  file and runs FIFO over all the accounts. Do not import separate files for the same ISIN: FIFO
  would be wrong.

When everything is right, click **Izračun** (calculate). Under the buttons you can add evidence
(**Dodajanje priloge**, add an attachment). **Shrani začasno** saves the draft, **Oddaj vlogo**
files the return.

![eDavki, saving and filing](../images/edavki_06_kdvp_oddaja.png)

### Self-report

For Doh-KDVP you can choose a self-report (*samoprijava*) in the program ("Type of filing"): the
XML then imports into eDavki as one. The program always writes Doh-Div, Doh-DHO and Doh-Obr as an
original, because eDavki does not import a self-report for these forms. If you file them late,
tick the **Samoprijava** box in eDavki yourself. Beside the box eDavki says: "Tick the box if you
file the return after the deadline. A self-report avoids the fine for the offence." If you file on
time, do not tick it.

## Doh-Div (dividends)

After the import, check the dividend rows.

![eDavki, Doh-Div after the import](../images/edavki_07_div_uvozeno.png)

If the reference files have no payer facts for the ISIN, the payer facts of the row are empty and
the program says so in a warning. Then complete the payer fields in eDavki: the **name**, the
**identification number**, the **address** and the **country** of the payer, and the **source
country**.

![eDavki, Doh-Div: the payer fields of the rows](../images/edavki_08_div_izplacevalec.png)

- **Tax paid abroad:** for the rows where a foreign tax was withheld, the program says that the
  evidence must be attached. Upload the official tax statement of the broker as the attachment.
- **Tax treaty:** if a row has a treaty text, eDavki claims the relief ("Uveljavljam oprostitev po
  mednarodni pogodbi"). You chose the text in the program; check it.
- **A Slovenian payer:** a dividend of a Slovenian company that withholds the tax itself is not in
  the form.

![eDavki, Doh-Div: attaching the evidence of the tax paid abroad](../images/edavki_09_div_dokazilo.png)

## Doh-DHO (deposit interest)

The form is for the interest on deposits at banks in Slovenia and in other EU member states. You
file it only if the interest at **all** banks together in the year is above **EUR 1,000**.

![eDavki, Doh-DHO after the import](../images/edavki_10_dho_uvozeno.png)

![eDavki, the interest in Doh-DHO](../images/edavki_11_dho_obresti.png)

The form holds only the interest from your files. Add the interest of other banks (for example
N26) in eDavki with **Dodaj zapis** (add a record).

## Doh-Obr (other interest)

Doh-Obr holds other interest: interest on cash at the broker and bond coupons (for Trade Republic
also the interest before 6 December 2023). Each income is one row with the payer, the country, the
amount and the foreign tax in EUR at the official ECB rate.

![eDavki, Doh-Obr after the import](../images/edavki_12_obr_uvozeno.png)

- **Payer facts:** if the program did not find them, they are empty; complete them in eDavki.
- **Foreign tax:** attach the evidence for rows with a tax paid abroad.
- The form is always an original, even if you chose a self-report in the program.

## Filing

Check each form, save the draft (**Shrani začasno**) and file. The XML is a time saver: the legal
responsibility for the correctness of the data, also of the payer facts you complete by hand,
stays with you.
