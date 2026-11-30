# Uvoz v eDavke

Ta vodnik pokaže, kako datoteke XML, ki jih je pripravil program, uvozite v eDavke kot osnutek
napovedi in kaj morate nato še preveriti pri vsakem obrazcu. Pred tem morate ustvariti poročila
([uporaba aplikacije](uporaba_aplikacije.md)). Angleška različica: [edavki.md](../en/edavki.md).

Datoteka XML **ni oddana napoved**. Program pripravi osnutek; vsako vrednost preverite in
napoved oddate sami. Če ste zamudili rok za oddajo, uporabite samoprijavo (glejte spodaj).

## Uvoz datoteke

Datoteko XML vsakega obrazca uvozite posebej. V portalu eDavki se prijavite z računom, ki ga
običajno uporabljate.

1. V glavnem meniju portala odprite **Namizje**, kjer so vstopne točke za dokumente.

   ![eDavki, namizje](../images/edavki_01_namizje.png)

2. Med možnostmi izberite **Uvoz dokumenta**.

   ![eDavki, uvoz dokumenta](../images/edavki_02_uvoz_dokumenta.png)

3. Kliknite **Izberi datoteko** (1), izberite datoteko XML, ki jo je pripravil program, nato
   **Prenesi datoteko** (2).

   ![eDavki, izbira datoteke](../images/edavki_03_izbira_datoteke.png)

Po uvozu se obrazec odpre kot osnutek. Zgoraj eDavki včasih pokaže opozorila, na primer da so se
podatki o zavezancu uskladili s podatki iz davčnega registra: preberite jih.

## Doh-KDVP (dobiček iz kapitala)

Po uvozu vidite napoved za odmero dohodnine od dobička iz odsvojitve vrednostnih papirjev. V
tabeli s podatki za odmero je pri vrsti »PLVP« število popisnih listov: en popisni list je en
vrednostni papir.

![eDavki, Doh-KDVP po uvozu](../images/edavki_04_kdvp_uvozeno.png)

![eDavki, popisni listi](../images/edavki_05_kdvp_popisni_listi.png)

Preverite:

- **Število popisnih listov:** primerjajte ga s številom naložb, ki imajo v rezultatu programa
  prodajo v letu in so v obrazcu.
- **Količine in vrednosti** po popisnih listih: datum, količino in vrednost vsakega nakupa in
  vsake prodaje. Program navede samo enote, ki jih prodaje v letu uporabijo.
- **Blokirano izgubo** (`F10`): če rezultat navede enote z blokirano izgubo po pravilu 30 dni, ob
  teh prodajah izguba ne velja. Odgovor »Da« v vprašanju o pravilu 30 dni blokira celotno
  odprto izgubo naložbe: popravite del, ki ga pravilo ne blokira.
- **Več posrednikov z istim ISIN:** program združi izvoze vseh posrednikov v eno datoteko in
  FIFO izračuna prek vseh računov. Ne uvažajte ločenih datotek za isti ISIN: FIFO bi bil napačen.

Ko je vse pravilno, kliknite **Izračun**. Pod gumbi lahko vložite dokazila (**Dodajanje priloge**).
**Shrani začasno** shrani osnutek, **Oddaj vlogo** napoved odda.

![eDavki, shranjevanje in oddaja](../images/edavki_06_kdvp_oddaja.png)

### Samoprijava

Pri Doh-KDVP lahko samoprijavo izberete v programu (»Vrsta vloge«): XML se tak uvozi v eDavke.
Obrazce Doh-Div, Doh-DHO in Doh-Obr program vedno napiše kot izvirnik, ker eDavki za te obrazce ne
uvozi samoprijave. Če jih oddajate po roku, v eDavkih sami označite polje **Samoprijava**. Ob
polju piše: »Polje označite, če vlagate napoved po roku. S samoprijavo se izognete kazni za
prekršek.« Če napoved oddate pravočasno, polja ne označite.

## Doh-Div (dividende)

Po uvozu preverite vrstice dividend.

![eDavki, Doh-Div po uvozu](../images/edavki_07_div_uvozeno.png)

Če za ISIN v referenčnih datotekah ni podatkov o izplačevalcu, so podatki o njem v vrstici prazni
in program to navede v opozorilu. Takrat v eDavkih dopolnite polja izplačevalca: **naziv**,
**identifikacijsko številko**, **naslov** in **državo** izplačevalca ter **državo vira**.

![eDavki, Doh-Div: polja izplačevalca v vrsticah](../images/edavki_08_div_izplacevalec.png)

- **Davek, plačan v tujini:** za vrstice, pri katerih je bil tuji davek odtegnjen, program navede,
  da je treba priložiti dokazilo. Kot prilogo naložite uradni davčni izpisek posrednika.
- **Pogodba o izogibanju dvojnemu obdavčevanju:** če je v vrstici besedilo pogodbe, eDavki
  uveljavlja oprostitev (»Uveljavljam oprostitev po mednarodni pogodbi«). Besedilo izberete v programu;
  preverite ga.
- **Slovenski izplačevalec:** dividenda slovenske družbe, ki sama odtegne davek, ni v obrazcu.

![eDavki, Doh-Div: priloga dokazila o plačanem tujem davku](../images/edavki_09_div_dokazilo.png)

## Doh-DHO (obresti od depozitov)

Obrazec velja za obresti od depozitov pri bankah v Sloveniji in drugih državah članicah EU. Oddati
ga morate samo, če obresti pri **vseh** bankah skupaj v letu presegajo **1.000 EUR**.

![eDavki, Doh-DHO po uvozu](../images/edavki_10_dho_uvozeno.png)

![eDavki, obresti v Doh-DHO](../images/edavki_11_dho_obresti.png)

Obrazec vsebuje samo obresti iz vaših datotek. Obresti drugih bank (na primer N26) dodate v
eDavkih s **Dodaj zapis**.

## Doh-Obr (druge obresti)

Doh-Obr vsebuje druge obresti: obresti na gotovini pri posredniku in kupone obveznic (pri Trade
Republic tudi obresti pred 6. decembrom 2023). Za vsak prihodek je ena vrstica z izplačevalcem,
državo, zneskom in tujim davkom v EUR po uradnem tečaju ECB.

![eDavki, Doh-Obr po uvozu](../images/edavki_12_obr_uvozeno.png)

- **Podatki o izplačevalcu:** če jih program ni našel, so prazni in jih dopolnite v eDavkih.
- **Tuji davek:** za vrstice z davkom, plačanim v tujini, priložite dokazilo.
- Obrazec je vedno izvirnik, tudi če ste v programu izbrali samoprijavo.

## Oddaja

Preglejte vsak obrazec, shranite osnutek (**Shrani začasno**) in oddajte vlogo. XML je pripomoček
za prihranek časa: pravna odgovornost za točnost podatkov, tudi za ročno dopolnjene podatke o
izplačevalcih, ostane pri vas.
