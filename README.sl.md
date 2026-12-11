<div align="center">

<img src="docs/assets/icon_round.svg" alt="TaxBrokerReport" width="160"/>

# TaxBrokerReport

**Od izvoza iz borze do osnutka v eDavkih, zasebno, na vašem računalniku.**

Brezplačno odprtokodno orodje za slovenske vlagatelje. Iz izvozov Trade Republic in Interactive
Brokers pripravi datoteke XML za FURS: Doh-KDVP, Doh-Div, Doh-DHO in Doh-Obr.

[English version](README.md) · [Prenos](#prenos) · [Navodila](#navodila-za-uporabo) · [Dokumentacija za razvijalce](#dokumentacija-za-razvijalce) · [Donacija Karitas](https://www.karitas.si/daruj/donacija/)

</div>

---

> **Beta.** Različica 2.0.0 je beta: preizkusite jo, pred oddajo preverite vsako vrednost v eDavkih
> in [sporočite, kar ne deluje](https://github.com/TheCodeFighter/TaxBrokerReport/issues/new?template=bug_report.yml).
> Kaj podpira in njene znane omejitve so v [dnevniku sprememb](CHANGELOG.sl.md).

## Kaj naredi

Za eno davčno leto program prebere izvoze posrednikov in napiše obrazce, ki jih uvozite v eDavke
kot osnutke.

| Obrazec | Vsebina |
| --- | --- |
| **Doh-KDVP** | Dobiček iz kapitala od delnic in ETF-jev: FIFO prek vseh datotek in posrednikov, enote po obdobju zadrževanja izpuščene, pravilo 30 dni za izgubo (*pravilo navidezne odsvojitve*) |
| **Doh-Div** | Dividende, s podatki o izplačevalcu, tujim davkom in oprostitvijo po pogodbi |
| **Doh-DHO** | Obresti od depozitov, z mejo 1.000 EUR |
| **Doh-Obr** | Druge obresti: obresti na gotovini pri posredniku, kuponi obveznic |

**Podprti posredniki:** Trade Republic (CSV) in Interactive Brokers (Flex Query, XML).

<p align="center"><img src="docs/user/images/app_demo_sl.webp" alt="Kratek prikaz: naloži izvoze, odgovori na vprašanja, prenesi XML" width="520"/></p>

Program ne ugiba. Kadar datoteke same ne zadoščajo, vpraša vas; kadar ne more pripraviti varnega
rezultata, poročilo blokira in pove, zakaj. Preverjanja datotek XML v eDavkih so zapisana v
[verification.md](docs/developer/finance/verification.md) (angleško).

## Zakaj TaxBrokerReport

- **Zasebno.** Deluje brez povezave. Izvozi in davčni podatki ne zapustijo računalnika.
  Brskalniška aplikacija shrani samo podatke zavezanca, in to samo če označite »Zapomni si moje
  podatke«, v zasebno datoteko na tem računalniku, ki jo lahko tam izbrišete.
- **Vsa zgodovina.** FIFO teče prek vseh izvozov, tudi prekrivajočih, pri vseh posrednikih, zato
  štejejo tudi starejši nakupi.
- **Brezplačno in odprtokodno.** Licenca MIT; vsako vrstico je mogoče preveriti.
- **Slovensko in angleško.** Aplikacija in vodniki so v obeh jezikih.

## Prenos

Datoteke so na [strani izdaj](https://github.com/TheCodeFighter/TaxBrokerReport/releases).
Različica 2.0.0 je **predizdaja** (*pre-release*, beta), zato je stran ne označi z **Latest**.
Vsaka izdaja ima svoje opombe, [CHANGELOG.sl.md](CHANGELOG.sl.md) ([CHANGELOG.md](CHANGELOG.md) v
angleščini) pa našteje, kaj program podpira in kakšne so znane omejitve. V imenih datotek je
`<različica>` številka različice, na primer `2.0.0`.

**Katero datoteko vzamem?**

| Vaš računalnik | Kako ugotovite | Datoteka za prenos |
| --- | --- | --- |
| **Windows** 10 (1903 ali novejši) ali 11, 64-bitni | Vsak novejši računalnik | `TaxBrokerReport-<različica>-windows-x86_64.zip` |
| **Mac z Apple silicon** | Meni Apple → »O tem Macu« pokaže »Čip: Apple M1« (ali M2, M3, M4) | `TaxBrokerReport-<različica>-macos-arm64.dmg` |
| **Mac z Intelovim čipom** | »O tem Macu« pokaže »Procesor: Intel« | `TaxBrokerReport-<različica>-macos-x86_64.dmg` |
| **Linux, Debian ali Ubuntu**, Intel ali AMD | `uname -m` izpiše `x86_64` | `TaxBrokerReport-<različica>-linux-x86_64.deb` |
| **Linux, Debian ali Ubuntu**, ARM (na primer Raspberry Pi 4 ali novejši) | `uname -m` izpiše `aarch64` | `TaxBrokerReport-<različica>-linux-aarch64.deb` |
| **Drug Linux**, Intel ali AMD | `uname -m` izpiše `x86_64` | `TaxBrokerReport-<različica>-linux-x86_64.AppImage` ali `TaxBrokerReport-<različica>-linux-x86_64.tar.gz` |
| **Drug Linux**, ARM | `uname -m` izpiše `aarch64` | `TaxBrokerReport-<različica>-linux-aarch64.AppImage` ali `TaxBrokerReport-<različica>-linux-aarch64.tar.gz` |

Za preverjanje datoteke prenesite tudi `SHA256SUMS`. Datoteke `.sbom.cdx.json` so seznami knjižnic
v programih; ne potrebujete jih.

Noben paket še ni podpisan, zato lahko Windows in macOS ob zagonu aplikacije prikažeta opozorilo
(glejte [code_signing.md](docs/developer/development/code_signing.md), angleško). Koraki za vsak
sistem, opozorila in preverjanje izvora datoteke so v
[navodilih za uporabo](docs/user/sl/uporaba_aplikacije.md#namestitev-in-zagon).

## Navodila za uporabo

Slovenščina je glavni jezik; vsak vodnik obstaja tudi v angleščini. Bistvo je tudi na strani
**Navodila** v aplikaciji.

| Del | Slovensko | Angleško |
| --- | --- | --- |
| Namestitev, zagon, priprava poročila, vprašanja, rezultat | [uporaba_aplikacije.md](docs/user/sl/uporaba_aplikacije.md) | [app_usage.md](docs/user/en/app_usage.md) |
| Izvoz iz Trade Republic in Interactive Brokers | [izvoz_iz_borze.md](docs/user/sl/izvoz_iz_borze.md) | [broker_export.md](docs/user/en/broker_export.md) |
| Uvoz v eDavke in preverjanje vsakega obrazca | [edavki.md](docs/user/sl/edavki.md) | [edavki.md](docs/user/en/edavki.md) |

## Dokumentacija za razvijalce

Samo v angleščini. Začnite s [CONTRIBUTING.md](CONTRIBUTING.md): davčna pravila, FIFO, arhitektura,
gradnja in preizkusi so v [docs/developer/](docs/developer/development/development.md).

## Prejšnja različica

Različice 1.x so bile namizna aplikacija Qt, ki je brala PDF davčnega poročila Trade Republic in
pripravila Doh-KDVP, Doh-Div in Doh-DHO. Ni vzdrževana in ne dobiva popravkov. Njena zadnja
izdaja je
[v1.0.0-rc.1](https://github.com/TheCodeFighter/TaxBrokerReport/releases/tag/v1.0.0-rc.1), koda in
dokumentacija pa sta na
[veji main-legacy](https://github.com/TheCodeFighter/TaxBrokerReport/tree/main-legacy). Nova
aplikacija jo nadomešča: bere izvoz CSV iz Trade Republic, zato PDF ni več potreben.

## Podprite projekt

Če vam orodje prihrani čas ali denar, razmislite o donaciji
[Karitas Slovenija](https://www.karitas.si/daruj/donacija/) v pomoč družinam v stiski.

## Opozorilo

To je neuradno orodje skupnosti. Ni davčni nasvet in ni povezano s FURS ali s katerim koli
posrednikom. Sami ste odgovorni za preverjanje vseh vrednosti v ustvarjenih datotekah in za oddajo
napovedi v eDavkih.

Program je na voljo »tak, kot je«, pod [licenco MIT](LICENSE), brez kakršnega koli jamstva.
Razvijalec ne odgovarja za davčne napake, globe ali opustitve.

## Prispevanje in stik

Prispevki so dobrodošli. Najprej preberite [CONTRIBUTING.md](CONTRIBUTING.md) in
[Kodeks ravnanja](CODE_OF_CONDUCT.md). Varnostne ranljivosti prijavite zasebno po navodilih v
[SECURITY.md](SECURITY.md). Vprašanja ali predlogi:
[tax.brokerage.report@gmail.com](mailto:tax.brokerage.report@gmail.com).

TaxBrokerReport je na voljo pod [licenco MIT](LICENSE).
