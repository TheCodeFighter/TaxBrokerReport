# Izvoz iz borznega posrednika

Program bere izvoze Trade Republic (CSV) in Interactive Brokers (Flex Query, XML). Ta vodnik
pokaže, kako jih dobite. Za uporabo programa glejte [uporaba aplikacije](uporaba_aplikacije.md).
Angleška različica: [broker_export.md](../en/broker_export.md).

## Zakaj potrebujete vso zgodovino

Pri vsaki prodaji program poišče, katere nakupe je prodal, po načelu FIFO (prvi noter, prvi ven).
Pravilo 30 dni za izgubo pogleda tudi nakupe v 30 dneh pred prodajo in po njej. Zato **ne zadošča
izvoz enega leta**: dodajte vse izvoze od odprtja računa do danes. Če nakup manjka, program za
prodano naložbo ne napiše obrazca Doh-KDVP, ker ne sme izmisliti nabavne vrednosti.

Izvoza se lahko prekrivata: program združi dvojnike. Če imate račune pri več posrednikih, dodajte
izvoze vseh: za isti ISIN se FIFO izračuna prek vseh računov skupaj.

Nikoli ne spreminjajte izvoza. Datoteke ne odpirajte in ne shranjujte v Excelu, Numbers ali
LibreOffice: ti spremenijo ločilo in decimalno vejico, program pa datoteko zavrne.

## Trade Republic

1. Prijavite se v **spletno aplikacijo** Trade Republic in kliknite svoj **avatar** (zgoraj
   desno).

   ![Trade Republic, avatar](../images/tr_01_avatar.png)

2. Kliknite **Statements** (izpiski).

   ![Trade Republic, Statements](../images/tr_02_izpiski.png)

3. Kliknite **Transaction export** (izvoz transakcij).

   ![Trade Republic, Transaction export](../images/tr_03_izvoz_transakcij.png)

4. Nastavite **Start of period** (začetek obdobja) in **End of period** (konec obdobja) ter
   kliknite **Create** (ustvari). Priporočamo **en izvoz za vsako leto** (od 1. januarja do 31.
   decembra), ker je tako bolj pregledno: ponovite koraka 3 in 4 za vsako leto od odprtja računa in
   za tekoče leto do danes. Vsako datoteko CSV shranite. (Deluje tudi en izvoz od dneva odprtja
   računa do danes.)

   ![Trade Republic, obdobje in Create](../images/tr_04_obdobje.png)

5. Datoteke **ne odpirajte in ne shranjujte** v Excelu ali podobnem programu.
6. Izvozov je lahko več in se prekrivajo; program odstrani dvojnike. Preverite, da se prva
   vrstica začne z `datetime,date,account_type,category,type,…`.

## Interactive Brokers

Program bere **Activity Flex Query v obliki XML**. Datoteka CSV in izpisek **Activity Statement**
nista podprta.

Poizvedbo naredite enkrat:

1. Prijavite se v **IBKR Portal** (splet) → **Performance & Reports** → **Flex Queries**.
   Ko vas vpraša za račune, izberite **vse**, tudi zaprte in prenesene: IBKR je slovenske
   stranke preselil med svojimi družbami in vsaka selitev je prinesla novo številko računa.

   ![IBKR Portal, Performance & Reports](../images/ibkr_01_porocila_meni.png)

   ![IBKR Portal, Flex Queries](../images/ibkr_02_flex_queries.png)

2. Poleg **Activity Flex Query** kliknite **+** (ustvari). Ime: `TBR` (poljubno ime).

   ![IBKR Portal, znak + poleg Activity Flex Query](../images/ibkr_03_nova_poizvedba.png)

3. **Sections:** označite **samo** te štiri in pustite vse druge razdelke neoznačene. Pri vsakem
   nastavite možnosti in polja, kot piše spodaj.

   | Razdelek | Možnosti za označiti | Polja |
   | --- | --- | --- |
   | **Account Information** | nobena | Označite samo **Account ID** in **IB Entity**. Brez imena, naslova ali vzdevka. |
   | **Trades** | **Execution**. Closed Lots so lahko vklopljeni ali ne (program jih prezre). | **Select All**, nato odznačite **Account Alias**. |
   | **Cash Transactions** | **Detail** (ne Summary) in te vrste: **Dividends**, **Payment in Lieu of Dividends**, **Withholding Tax**, **Broker Interest Received**, **Bond Interest Received**, **Bond Interest Paid**. Druge vrste pustite izklopljene. | **Select All**, nato odznačite **Account Alias**. |
   | **Corporate Actions** | **Detail** (ne Summary). | **Select All**, nato odznačite **Account Alias**. |

   Program prezre dodatna polja, ki jih doda Select All. Account Alias je lahko vaše ime, zato ga
   v datoteki ne želite.
4. **Delivery Configuration:** Format **XML**; Period: poljubno (obdobje izberete pri vsakem
   zagonu).
5. **General Configuration:**

   | Nastavitev | Vrednost |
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

   Pri **Yes** je v datoteki tudi posel, ki ga je IBKR storniral ali popravil, program pa ga
   javi kot napako z vrstico; nikoli ga tiho ne pobota. Takrat posel poiščite v portalu.
6. **Continue** → **Create**.

Poizvedbo zaženete za vsako leto:

7. V **Flex Queries** kliknite puščico za zagon (→) poleg svoje poizvedbe.

   ![IBKR Portal, puščica za zagon poleg poizvedbe](../images/ibkr_04_zagon.png)

8. Format **XML**, Period **Custom Date Range**, od 1. januarja do 31. decembra enega leta, nato
   **Run** in datoteko shranite iz brskalnika. (IBKR morda ne dovoli datuma pred dnevom odprtja
   računa; izberite prvi datum, ki ga dovoli.)

   ![IBKR Portal, pogovorno okno za zagon](../images/ibkr_05_obdobje.png)

9. Priporočamo **eno datoteko za vsako leto**, ker je tako bolj pregledno: ponovite koraka 7 in 8
   za vsako leto od odprtja računa in dodajte vse datoteke. Prekrivanje ni težava. Zaženite tudi
   tekoče leto do danes: IBKR včasih zgodaj v novem letu knjiži popravek davka na dividendo ali
   storno dividende za lansko leto.
10. Namesto letnih datotek lahko poskusite en zagon s **Custom Date Range** od dneva odprtja računa
    do danes. Če IBKR tako dolgega obdobja ne sprejme, uporabite letne datoteke.

## Datoteke v aplikaciji

Na strani **Poročilo** dodajte datoteke Trade Republic pod posrednika Trade Republic in datoteke
XML pod Interactive Brokers, nato nadaljujte po [navodilih za uporabo](uporaba_aplikacije.md).
