# Uporaba aplikacije Tax Broker Report

Ta vodnik pokriva namestitev, zagon in pripravo poročil. Pred tem morate izvoziti zgodovino iz
borznega posrednika ([izvoz iz borze](izvoz_iz_borze.md)); po tem pripravljene datoteke uvozite v
eDavke ([uvoz v eDavke](edavki.md)). Angleška različica: [app_usage.md](../en/app_usage.md).

**Različica 2.0.0 je beta.** Preizkusite jo, pred oddajo preverite vsako vrednost v eDavkih in
sporočite, kar ne deluje (glejte »Omejitve in podpora«). Kaj program podpira in njegove znane
omejitve so v [dnevniku sprememb](../../../CHANGELOG.sl.md).

## Kaj program naredi

**Tax Broker Report** je brezplačno odprtokodno orodje za slovenske vlagatelje. Iz izvozov
posrednika pripravi datoteke XML, ki jih uvozite v eDavke kot osnutek napovedi:

- **Doh-KDVP**: dobiček iz odsvojitve vrednostnih papirjev (delnice, ETF-ji);
- **Doh-Div**: dividende;
- **Doh-DHO**: obresti od depozitov (bančne obresti, ki presegajo 1.000 EUR);
- **Doh-Obr**: druge obresti (obresti na gotovini pri posredniku, kuponi obveznic).

Podprta sta **Trade Republic** (datoteka CSV) in **Interactive Brokers** (poizvedba Flex Query,
datoteka XML). Program je neuradno orodje skupnosti. Ni davčni nasvet in ni povezan s FURS ali s
katerim koli posrednikom. Vsako vrednost preverite sami in napoved oddate sami v eDavkih: datoteka
XML ni oddana napoved.

## Namestitev in zagon

Program deluje brez povezave z internetom in ne potrebuje namestitve drugih programov. Paketi so
na voljo za Linux (x86-64 in arm64), Windows (64-bit, Windows 10 različica 1903 ali novejša, in
Windows 11) in macOS (11 ali novejši, Apple silicon in Intel). Naložite paket in datoteko
`SHA256SUMS` s strani izdaj projekta na GitHubu. Beta je **predizdaja** (*pre-release*): stran je
ne označi z **Latest**, zato odprite izdajo neposredno.

Ob zagonu program odpre brskalnik na enkratni povezavi (deluje enkrat in 2 minuti). Če se
brskalnik ne odpre, prekopirajte povezavo, ki jo program izpiše, v brskalnik. Program izklopite z
gumbom »Izklopi program« na strani. Izklopi se tudi sam, ko zaprete zadnji zavihek brskalnika
(po 10 sekundah, da osvežitev strani ne ustavi programa), če se nihče ne prijavi v 3 minutah in
po 60 minutah brez uporabe.

### Linux

Za vsak procesor so tri datoteke iste izdaje. Programi so statični in ne potrebujejo knjižnic.
Najprej preverite datoteke: `sha256sum -c SHA256SUMS`.
Vrsto procesorja izpiše `uname -m`: `x86_64` (Intel in AMD, običajni računalnik) ali `aarch64`
(ARM, na primer Raspberry Pi 4 ali novejši). Vzemite datoteke s to besedo v imenu. Primeri
uporabljajo `x86_64`.

- **tar.gz:** `tar -xzf TaxBrokerReport-2.0.0-linux-x86_64.tar.gz`, nato v novi mapi
  `./taxbroker_server`.
- **deb (Debian, Ubuntu):** `sudo apt install ./TaxBrokerReport-2.0.0-linux-x86_64.deb`
  (`-linux-aarch64.deb` na ARM). Doda TaxBrokerReport v meni aplikacij in ukaza `taxbroker` in
  `taxbroker_server`.
- **AppImage:** `chmod +x TaxBrokerReport-2.0.0-linux-x86_64.AppImage`, nato dvojni klik ali zagon.
  Z argumenti zažene ukazno vrstico. Na nekaterih sistemih potrebuje FUSE 2 (paket `libfuse2`);
  `APPIMAGE_EXTRACT_AND_RUN=1` ga zažene brez FUSE.

Zaženite ga iz menija aplikacij (deb), z dvojnim klikom (AppImage) ali z `taxbroker_server` v
terminalu; v terminalu ga ustavi tudi Ctrl+C. Ukazna vrstica je `taxbroker report --help`,
`taxbroker --version` izpiše različico.

Odstranitev: izbrišite razpakirano mapo (tar.gz), zaženite `sudo apt remove taxbroker` (deb) ali
izbrišite datoteko (AppImage). Program ima svoji mapi, ki ju po potrebi izbrišete sami:
`~/.local/share/taxbroker/` (shranjeni podatki zavezanca, samo če ste to izbrali) in
`~/.local/state/taxbroker/` (dnevnik brez zneskov, imen in poti).

### Windows

Paket je ena datoteka zip, `TaxBrokerReport-2.0.0-windows-x86_64.zip`, ter `SHA256SUMS`.

1. Preverite datoteko. V PowerShellu `certutil -hashfile TaxBrokerReport-2.0.0-windows-x86_64.zip SHA256`
   izpiše število, ki mora biti enako vrstici te datoteke v `SHA256SUMS`.
2. Razpakirajte zip (desni klik, »Extract All«) v poljubno mapo. Programa ne zaganjajte iz zipa.
3. Dvakrat kliknite `taxbroker_server.exe`. Črno okno pokaže povezavo, brskalnik se odpre
   nanjo (če se ne, povezavo prekopirajte v brskalnik).
4. Programa nista podpisana z razvijalskim certifikatom (projekt je brezplačen in plačljivega
   certifikata še nima). Windows zato ob prvem zagonu pokaže modro okno »Windows protected your
   PC« (SmartScreen) z »Unknown publisher«: kliknite »More info« in »Run anyway«. Pojavi se le
   ob prvem zagonu. Prej preverite, da ste datoteko prenesli z uradne strani projekta in da je
   njen SHA256 enak vrstici v `SHA256SUMS`, z ukazom
   `gh attestation verify <datoteka> --repo TheCodeFighter/TaxBrokerReport` pa preverite, da jo
   je zgradil ta repozitorij.

Program izklopite z gumbom »Izklopi program« ali z zaprtjem črnega okna. Ukazna vrstica je
`.\taxbroker_console.exe report --help` v mapi. Odstranitev: izbrišite mapo in po potrebi
`%LOCALAPPDATA%\TaxBrokerReport\` (dnevnik in shranjeni podatki zavezanca; veljajo za ta računalnik
in se ne kopirajo na druge računalnike podjetniškega omrežja).

Imena datotek s črkami, kot so `č`, `š` in `ž`, delujejo od Windows 10 1903. Pot, daljša od 260
znakov, deluje samo, če je vklopljena nastavitev Windows `LongPathsEnabled`. Datoteko v oblaku
(na primer OneDrive »Files On-Demand«) program prenese, ko jo prebere.

### macOS

Paketa sta dve sliki diska: `TaxBrokerReport-2.0.0-macos-arm64.dmg` za Mac z Apple silicon (M1 ali
novejši) in `TaxBrokerReport-2.0.0-macos-x86_64.dmg` za Mac z Intelom (meni Apple, »About This
Mac« pokaže čip). Datoteka za Apple silicon na Intelu ne deluje; datoteka za Intel deluje tudi na
Apple silicon prek Rosette (počasneje), a tam vzemite datoteko za Apple silicon.

1. Preverite datoteko: `shasum -a 256 TaxBrokerReport-2.0.0-macos-arm64.dmg` izpiše število, ki
   mora biti enako vrstici te datoteke v `SHA256SUMS`.
2. Odprite `.dmg` in povlecite TaxBrokerReport v Applications.
3. Odprite TaxBrokerReport iz Applications. Brskalnik se odpre na enkratni povezavi. Če se ne,
   v Terminalu zaženite `/Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker_server` in
   prekopirajte povezavo, ki jo izpiše. Program nima ikone v Docku.
4. Aplikacija še ni podpisana s strani razvijalca in je Apple še ni overil, zato macOS prvi zagon
   zavrne. Na macOS 15 in novejšem: kliknite »Done«, odprite System Settings, Privacy & Security,
   se pomaknite do »Security«, kliknite »Open Anyway« in vpišite geslo. Na macOS 11 do 14: desni
   klik na aplikacijo, »Open« in še enkrat »Open«. Pojavi se le ob prvem zagonu.

Ukazna vrstica je `/Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker report --help`.
Odstranitev: povlecite TaxBrokerReport v koš in po potrebi izbrišite
`~/Library/Application Support/TaxBrokerReport/` (dnevnik in shranjeni podatki zavezanca).

### Od kod je datoteka

Vsaka datoteka izdaje (paketi in datoteke `.sbom.cdx.json`) je potrjena (*attested*) s strani GitHub
Actions tega repozitorija: zgrajena je iz označene različice kode, ne na osebnem računalniku. S
programom [GitHub CLI](https://cli.github.com):

```sh
gh attestation verify TaxBrokerReport-2.0.0-windows-x86_64.zip --repo TheCodeFighter/TaxBrokerReport
```

Uspešno preverjanje izpiše `Verification succeeded!` in potek dela, ki je datoteko zgradil.
Potrdilo imajo samo datoteke objavljene izdaje; datoteka iz izdelkov CI ga nima. Ob paketih je za
vsako platformo seznam knjižnic v programu (SBOM,
`TaxBrokerReport-<različica>-<platforma>.sbom.cdx.json`, CycloneDX). Tudi ta je potrjen: preverite ga z
`gh attestation verify <datoteka> --repo TheCodeFighter/TaxBrokerReport --predicate-type https://cyclonedx.org/bom`.

## Poročilo korak za korakom

Odprite stran **Poročilo**.

![Stran Poročilo z izpolnjenim obrazcem](../images/app_01_porocilo_obrazec.png)

1. **Datoteke.** Pri vsakem posredniku dodajte **vse** izvoze od odprtja računa, ne samo
   obdavčenega leta. Program zgradi nakupe po načelu FIFO prek vseh datotek, zato morajo biti
   vsi starejši nakupi v njih. Datoteke se lahko prekrivajo: dvojniki se združijo. Vrstni red
   določa številko datoteke v sporočilih.
2. **Leto poročanja.** Izberite davčno leto.
3. **Vrsta vloge.** Izvirna vloga ali samoprijava. Samoprijava velja samo za Doh-KDVP; obrazci
   za dohodke so vedno izvirniki.
4. **Davčni zavezanec.** Vnesite davčno številko (osem števk), ime, naslov in druge podatke.
   Podprti so samo slovenski davčni rezidenti. Z »Zapomni si moje podatke« jih program shrani v
   zasebno datoteko na tem računalniku (in jih lahko tam izbrišete); brez tega se ne shranijo.
5. **Druge datoteke (neobvezno).** Tečaji ECB so za leta 2016 do 2025 že v programu. Za posel
   v tuji valuti iz leta zunaj tega obdobja dodajte datoteko ECB za to leto (kako jo dobite, piše
   v razdelku »Datoteka s tečaji ECB« spodaj). Referenčne datoteke so za podatke o
   izplačevalcih in pogodbah o izogibanju dvojnemu obdavčevanju; privzete so že v programu.
6. Kliknite **Ustvari poročila**. Program prebere datoteke, združi dvojnike, preveri zgodovino,
   izračuna FIFO in davek ter napiše datoteke XML.

Če se podatki spremenijo po izračunu, program označi rezultat kot zastarel: poročila ustvarite
znova. Če program ne more nadaljevati brez vašega odgovora, zastavi vprašanje.

## Datoteka s tečaji ECB

Tečaji ECB za leta 2016 do 2025 so že v programu. Datoteko ECB potrebujete samo za posel v tuji
valuti iz leta zunaj tega obdobja (na primer 2026). Brez nje programa za ta posel ne more izračunati
(glejte »Ko je poročilo blokirano«).

1. Odprite v brskalniku ta naslov: `https://data-api.ecb.europa.eu/service/data/EXR/D..EUR.SP00.A?startPeriod=2025-01-01&endPeriod=2025-12-31&format=csvdata`
2. Zamenjajte obe letnici (`2025`) z letom, ki ga potrebujete. Brskalnik shrani datoteko CSV.
3. Datoteke ne spreminjajte in je ne odpirajte v Excelu. Za vsako leto je ena datoteka.
4. Na strani **Poročilo** jo dodajte pod »Druge datoteke«, »Datoteke s tečaji ECB«.

Datoteka mora biti nespremenjen izvoz podatkovnega portala ECB (`csvdata`, niz podatkov `EXR`) za
eno koledarsko leto. Širša datoteka `eurofxref-hist.csv` in prenos z `detail=dataonly` nista
sprejeta.

## Vprašanja

Program ne ugiba. Kadar datoteke same ne povedo, kaj je pravilno, vas vpraša. Vprašanja so
našteta na strani z rezultatom (»Odgovorite na vprašanja«); vsako odprete, odgovorite in ustvarite
poročila znova. Odgovori ostanejo samo v pomnilniku programa, dokler teče (nikoli se ne zapišejo
na disk), in veljajo tudi, ko poročila ustvarite znova. Pri vprašanju o naložbi z »Prekini
vprašanje« ostane vprašanje brez odgovora: naložba je potem v obrazcu blokirana, rezultat pa
pokaže napako zanjo.
Med »Vašimi odgovori« lahko odgovor ali prekinitev izbrišete, da vas program vpraša znova.

![Vprašanje o izgubi in pravilu 30 dni](../images/app_02_vprasanje.png)

### Izguba in pravilo 30 dni

Če ste prodali z izgubo in isto naložbo kupili v 30 dneh pred prodajo ali po njej, izguba ne
velja (pravilo navidezne odsvojitve). Program vidi nakupe v vaših datotekah, ne pa pri drugih
posrednikih ali računih. Vpraša, ali ste to naložbo v teh oknih kupovali ali prodajali drugje.

- **Ne:** izguba velja v delu, ki ga nakupi v datotekah ne blokirajo.
- **Da:** celotna odprta izguba te naložbe ne bo priznana (`F10` false). To je varnejša izbira:
  plačate več davka, nikoli manj. V eDavkih popravite del izgube, ki ga pravilo ne blokira.

### Delitev delnic (razmerje)

Posrednik zabeleži, da se je število enot spremenilo, ne pove pa razmerja. Vnesite razmerje in
datum začetka veljavnosti iz objave podjetja (nove delnice za stare):

- 2 novi za 1 staro: vnesite 2 in 1 (10 enot postane 20);
- 1 nova za 10 starih (združitev delnic): vnesite 1 in 10 (100 enot postane 10);
- »devet dodatnih delnic za vsako delnico«: vsaka stara postane 10, vnesite 10 in 1, ne 9 in 1.

Potrdite, da ste preverili objavo. Ne nadaljujte, če objava omenja denar, drugo naložbo ali nov
ISIN: program podpira samo delitve in združitve delnic z istim ISIN.

### Korporacijska dejanja

- **Katere vrstice so eno dejanje:** vrstice, ki so lahko eno korporacijsko dejanje ali več
  dejanj blizu skupaj. Vsaki vrstici dajte številko dejanja; vrstice z isto številko so eno
  dejanje.
- **Sprememba ISIN:** ali se je samo spremenil ISIN (isti izdajatelj, ista vrsta delnice, brez
  denarja)? Da: enote se nadaljujejo pod novim ISIN z istimi datumi nakupa in vrednostmi (to ni
  prodaja). Ne: gre za združitev dveh družb.
- **Združitev dveh družb:** praviloma je to prodaja starih delnic po tržni vrednosti novih in
  nakup novih po tej vrednosti na isti dan. Če je FURS odobril odlog, to ni prodaja in nove
  delnice ohranijo datume in vrednosti starih. Odgovorite po svojem davčnem položaju.
- **Količina prodaje:** prodana količina je za manj kot 0,000001 enote večja od enot, ki so
  ostale po vaših nakupih, datoteke pa ne kažejo, da gre za zaokroževanje. Vnesite količino, ki
  naj se uporabi (največ ostanek).

### Neuspešne naložbe

Ko ima naložba napako, ki bi blokirala obrazec (na primer manjkajo starejši nakupi), program
vpraša: **izpusti vse našteto in obrazec naredi iz ostalega**, ali **za ta obrazec ne naredi
datoteke XML**. Nič ni izbrano namesto vas. Izpuščenih naložb ne boste dobili v obrazcu: napovejte
jih v eDavkih ročno.

### Vrsta naložbe in dohodka

- **Vrsta naložbe:** izvoz ne pove, ali je naložba delnica ali podoben vrednostni papir za
  Doh-KDVP. Izberite kapitalski dobiček ali izpustitev iz podprtih poročil.
- **Vrsta dohodka:** plačilo, ki ga izvoz ne razvrsti: dividenda, obresti od depozitov,
  obresti na gotovini pri posredniku ali kupon obveznice.
- **Obveznica:** za obveznico, prodano ali zapadlo v letu: navadna obveznica (redni kuponi) ali
  diskontna oziroma brezkuponska obveznica (izdana pod nominalno vrednostjo). Obresti diskontnih
  obveznic program še ne izračuna.
- **Obresti od depozitov:** Doh-DHO je potreben samo, če obresti vseh vaših slovenskih in EU bank
  skupaj presegajo 1.000 EUR. Program šteje samo obresti iz vaših datotek, zato vpraša, ali je meja
  skupaj presežena. Brez odgovora je obrazec narejen kot pri odgovoru da (iz obresti v vaših
  datotekah), vprašanje pa ostane na seznamu.

### Izplačevalec, država in pogodba

- **Izplačevalec:** referenčne datoteke navajajo več izplačevalcev za isti ISIN. Izberite
  pravega ali preskočite: brez izbire ostanejo podatki izplačevalca prazni, poročilo se kljub
  temu naredi in jih dopolnite v eDavkih.
- **Država izplačevalca:** viri se ne ujemajo. Izberite državo, vpišite drugo (dve črki, na
  primer SI) ali preskočite.
- **Davčna pogodba:** za obdavčene dividende države lahko uveljavljate oprostitev po pogodbi o
  izogibanju dvojnemu obdavčevanju. Vnesite besedilo pogodbe, ki gre v Doh-Div (do 100 znakov),
  ali izberite, da oprostitve ne uveljavljate.

## Ko je poročilo blokirano

Program raje blokira obrazec, kot da bi ugibal. Ne napiše datoteke za obrazec, v katerega spada
naložba (Doh-KDVP za prodajo v letu, Doh-Obr za obveznico), če naložba:

- **nima vseh starejših nakupov**: dodajte starejše izvoze posrednika, od odprtja računa;
- ima **posel, ki ni v EUR**, brez uradnega tečaja ECB: dodajte datoteko ECB za to leto;
- ima **vprašanje brez odgovora**: odgovorite ali izpustite naložbo;
- je **instrument, ki ga program ne pozna** (na primer zasebni sklad): vpraša po njegovi vrsti;
  odgovorite ali naložbo izpustite;
- je **obveznica z diskontom ali brez kupona**, prodana ali zapadla: njene obresti se še ne
  izračunajo; napovejte jo ročno v eDavkih.

Nekatere naložbe niso blokirane, ampak namenoma izpuščene. Rezultat jih našteje, v Doh-KDVP pa jih
ne vpisujete:

- **Kriptosredstva** niso nikoli v Doh-KDVP. Preverite, ali morate zanje oddati ločeno napoved.
- **Navadna obveznica** (redni kuponi): njena prodaja ali zapadlost ni v Doh-KDVP; kuponi so v
  Doh-Obr.
- **Izvedeni finančni instrumenti in vzvod** (opcije, terminske pogodbe, CFD, nakupni boni, produkti
  z vzvodom) niso podprti in niso v nobenem obrazcu. Program opozori; napoved zanje (Doh-IFI) oddate
  sami.

Napake niso skrite: rezultat jih našteje z naložbo, datoteko in vrstico, da jih lahko poiščete.
Kjer je vsaka taka napaka vezana na eno naložbo, program vpraša, ali jo izpustite, da lahko
naredite obrazec iz ostalega.

## Rezultat

Stran Rezultat pokaže stanje vsakega obrazca (pripravljeno, ni podatkov, čaka na odgovor, ni
uspelo), število napak in opozoril ter sporočila, združena po obrazcih.

![Rezultat: stanje obrazcev in sporočila](../images/app_03_rezultat.png)

- **Doh-KDVP:** tabela naložb s prodajo v letu: koliko enot je v obrazcu, koliko enot ima blokirano
  izgubo (`F10`) in datumi prodaj. Enote, ki ste jih imeli dlje od obdobja zadrževanja, so davka
  proste in niso v obrazcu; navedene so posebej.
- **Doh-Div, Doh-DHO in Doh-Obr:** vrstice dohodkov z izplačevalcem, bruto zneskom in tujim
  davkom v EUR po uradnem tečaju ECB na dan prejema. Vrstica, za katero v eDavkih priložite
  dokazilo o plačanem tujem davku, je označena.
- **Stroški in ugodnosti:** samo za vašo informacijo; noben obrazec jih ne vsebuje.
- **Približni davek za plačilo:** samo informativno. Pravo odmero opravi FURS.

Vsak obrazec shranite z gumbom »Shrani datoteko«. Datoteka še ni oddana: uvozite jo v eDavke,
preverite vrednosti in napoved oddajte tam. Če se podatki spremenijo, program označi rezultat kot
zastarel.

## Zasebnost

Program teče na vašem računalniku in ničesar ne pošilja na internet. Datoteke s posli in davčni
podatki ostanejo tu. Program shrani samo podatke zavezanca, in to samo če označite »Zapomni si
moje podatke«, v zasebno datoteko, ki jo lahko izbrišete. Odgovori na vprašanja so samo v pomnilniku programa in se ob izklopu pozabijo.
Dnevnik in poročilo za podporo ne vsebujeta zneskov, imen, davčnih številk ali imen datotek.
Program izklopite z gumbom »Izklopi program«; neshranjeni rezultati se izgubijo.

## Omejitve in podpora

- **Podprti posredniki:** Trade Republic (CSV) in Interactive Brokers (Flex Query, XML). Revolut
  in eToro še nista podprta. Marža ni podprta.
- **Samo slovenski davčni rezidenti.** Izvedeni finančni instrumenti niso podprti.
- **Podpora:** stran **Podpora** shrani poročilo za podporo (različica programa, stanje obrazcev,
  kode sporočil, ISIN-i in datumi težav; brez zneskov, imen, davčnih številk in imen datotek).
  Preberite ga, preden ga pošljete. V razdelku »Napredno« lahko nastavite raven dnevnika in
  shranite dnevnik. Vprašanja in predlogi: [tax.brokerage.report@gmail.com](mailto:tax.brokerage.report@gmail.com).
- **Prijava napake:** odprite zadevo (*issue*) z
  [obrazcem za prijavo napake](https://github.com/TheCodeFighter/TaxBrokerReport/issues/new?template=bug_report.yml)
  (obrazec je v angleščini, pišete lahko tudi slovensko). Vanjo nikoli ne vpisujte osebnih podatkov:
  brez zneskov, davčnih številk, imen in izvoznih datotek. Navedite različico programa (noga
  strani), sistem, posrednika, obrazec, besedilo sporočila, ki ga pokaže aplikacija (brez zneskov in
  imen), in korake, po možnosti pa še nekaj izmišljenih vrstic, ki težavo pokažejo. Poročilo za
  podporo (vsebuje kode sporočil) pošljite samo po e-pošti, nikoli v zadevi. Varnostne težave nikoli
  ne sporočajte javno (glejte [SECURITY.md](../../../SECURITY.md)).
- **Tečaji ECB** za leta 2016 do 2025 so vgrajeni; drugo leto potrebuje svojo datoteko ECB (glejte
  »Datoteka s tečaji ECB«). Doh-Div za vsako izplačilo zapiše vrsto `1` (dividenda): ali izplačilo
  tujega sklada ali ETF-ja potrebuje vrsto `4`, FURS ni potrdil. Nekatere vrstice obveznic Trade
  Republic (na primer odkup) so ugibanje, zato poročilo z obveznicami še posebej previdno preverite.
  Paketa za Windows in macOS nista podpisana.

## Prejšnja različica

Različice 1.x so bile namizna aplikacija Qt, ki je brala PDF davčnega poročila Trade Republic in
pripravila Doh-KDVP, Doh-Div in Doh-DHO. Ni vzdrževana in ne dobiva popravkov. Njena zadnja
izdaja je
[v1.0.0-rc.1](https://github.com/TheCodeFighter/TaxBrokerReport/releases/tag/v1.0.0-rc.1), koda in
dokumentacija pa sta na
[veji main-legacy](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy). Ta program
jo nadomešča: bere izvoz CSV iz Trade Republic, zato PDF ni več potreben.
