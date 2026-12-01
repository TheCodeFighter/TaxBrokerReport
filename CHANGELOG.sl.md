# Dnevnik sprememb

Vsaka izdaja ima svoj razdelek, tukaj v slovenščini, v angleščini pa v
[CHANGELOG.md](CHANGELOG.md). Razdelek različice je tudi besedilo njene izdaje na GitHubu, zato so
povezave v njem polni naslovi.

## 2.0.0 (beta)

**To je različica beta.** Preizkusite jo, pred oddajo preverite vsako vrednost v eDavkih in
sporočite, kar ne deluje (glej »Ste našli napako?«). Stabilna izdaja sledi po preizkušanju različice
beta.

TaxBrokerReport iz izvozov vaših posrednikov pripravi datoteke XML, ki jih uvozite v eDavke kot
osnutek napovedi. Je nova aplikacija: deluje na vašem računalniku, brez povezave z internetom, in
ničesar ne pošilja v splet.

### Glavne lastnosti

- **Štirje obrazci:** Doh-KDVP (kapitalski dobički), Doh-Div (dividende), Doh-DHO (obresti od
  depozitov) in Doh-Obr (druge obresti: gotovina pri posredniku, kuponi obveznic). Vsak obrazec
  nastane ali se blokira z razlogom neodvisno od drugih.
- **Dva posrednika:** Trade Republic (CSV) in Interactive Brokers (Flex Query, XML). V enem zagonu
  lahko naložite več datotek in oba posrednika.
- **FIFO po vsej zgodovini**, prek vseh datotek in posrednikov, s pravilom o 30 dneh za
  izgube (*pravilo navidezne odsvojitve*) in dobo lastništva (15 let; 20 let za odsvojitev pred
  letom 2022).
- **Sprašuje, ne ugiba.** Odprte točke (izguba, razmerje razdelitve, vrsta naložbe, izplačevalec) so
  vprašanja v aplikaciji; če ne more pripraviti varnega rezultata, poročilo blokira in pove
  razlog.
- **Slovensko in angleško**, v aplikaciji in v vodnikih.
- **Paketi za Linux, Windows in macOS**, z datoteko kontrolnih vsot in potrdilom o izvoru
  (*attestation*) za vsako datoteko.

### Podprta davčna leta in obrazci

| Obrazec | Shema XML | Osnutek uvožen v eDavke za davčna leta |
| --- | --- | --- |
| Doh-KDVP | `Doh_KDVP_9` | 2023, 2024, 2025 |
| Doh-Div | `Doh_Div_3` | 2024, 2025 |
| Doh-DHO | `Doh_DHO_4` | 2024, 2025 |
| Doh-Obr | `Doh_Obr_2` | 2022, 2024, 2025 |

- Poročilo lahko pripravite za katero koli davčno leto, z enakimi shemami. Tečaji ECB za leta 2016
  do 2025 so vgrajeni; posel v tuji valuti v drugem letu (2026) potrebuje datoteko ECB tega leta
  (vodnik pokaže, kako jo dobite).
- Vsak preizkus je zapisan v
  [verification.md](https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/docs/developer/finance/verification.md)
  (v angleščini). Uvoz osnutka pokaže, da eDavki datoteko sprejmejo; ne pokaže davka, ki ga bodo
  izračunali.

### Znane omejitve

- **Posredniki:** samo Trade Republic in Interactive Brokers. Revolut in eToro še nista podprta.
  Izvedeni finančni instrumenti (Doh-IFI) niso podprti; njihove vrstice se izpustijo z opozorilom.
  Trgovanje z maržo ni podprto.
- **Samo slovenski davčni rezidenti.**
- **Vrsta dohodka v Doh-Div:** aplikacija za vsako izplačilo zapiše vrsto `1` (dividenda). Ali
  izplačilo tujega sklada ali ETF-ja potrebuje vrsto `4`, FURS ni potrdil.
- **Obveznice Trade Republic:** nakup, kupon in dospelost obveznice sledijo oblikam enega pravega
  izvoza; nekatere druge vrstice obveznic (na primer odkup) so samo ugibanje. Poročilo z
  obveznicami še posebej previdno preverite.
- **Nepodpisani programi:** paketa za Windows in macOS nista podpisana, zato prvi zagon pokaže
  opozorilo. Vodnik ima korake in pokaže, kako preverite izvor datoteke.
- **Vrstice, ki jih dopolnite:** dividenda ali kupon, katerega izplačevalca ni v vgrajenih
  referenčnih datotekah, se zapiše s praznimi podatki o izplačevalcu in z opozorilom; podatke
  dopolnite v eDavkih.

Podrobnosti so v razdelku »Omejitve in podpora« v
[vodniku](https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/docs/user/sl/uporaba_aplikacije.md#omejitve-in-podpora).

### Ste našli napako?

Odprite zadevo (*issue*) z
[obrazcem za prijavo napake](https://github.com/TheCodeFighter/TaxBrokerReport/issues/new?template=bug_report.yml)
(obrazec je v angleščini, pišete lahko tudi slovensko). Vanjo nikoli ne vpisujte osebnih podatkov:
brez zneskov, davčnih številk, imen in izvoznih datotek. Navedite besedilo sporočila, ki ga
pokaže aplikacija (brez zneskov in imen), in po možnosti nekaj izmišljenih vrstic, ki težavo
pokažejo. Poročilo za podporo (stran **Podpora**, vsebuje tudi kode sporočil) pošljite samo po
e-pošti:
[tax.brokerage.report@gmail.com](mailto:tax.brokerage.report@gmail.com). Varnostne težave nikoli ne
sporočajte javno (glej
[SECURITY.md](https://github.com/TheCodeFighter/TaxBrokerReport/blob/main/SECURITY.md)).

### Prejšnja aplikacija Qt

Različice 1.x so bile namizna aplikacija Qt, ki je brala PDF davčnega poročila Trade Republic. Ni
vzdrževana in ne dobiva popravkov. Njena zadnja izdaja je
[v1.0.0-rc.1](https://github.com/TheCodeFighter/TaxBrokerReport/releases/tag/v1.0.0-rc.1), koda in
dokumentacija pa sta na
[veji main-legacy](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy). Nova
aplikacija jo nadomešča in bere CSV Trade Republic, zato PDF ni več potreben.

### Zavrnitev odgovornosti

To je neuradno orodje skupnosti. Ni davčni nasvet in ni povezano s FURS ali s katerim koli
posrednikom. Za preverjanje vsake vrednosti v ustvarjenih datotekah in za oddajo napovedi v eDavkih
ste odgovorni sami. Programska oprema je na voljo »takšna, kot je«, z licenco MIT, brez kakršnega
koli jamstva.
