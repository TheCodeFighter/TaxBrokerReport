TaxBrokerReport @VERSION@ (macOS, @ARCH_TEXT@)
==============================================

SLOVENŠČINA
-----------

TaxBrokerReport pretvori izvoze borznih posrednikov (Trade Republic, Interactive Brokers) v
slovenske obrazce FURS (XML za eDavke): Doh-KDVP, Doh-Div, Doh-DHO in Doh-Obr. Vse ostane na
vašem računalniku, nič se ne pošlje po spletu.

Zahteve
  macOS 11 ali novejši, @ARCH_TEXT_SL@. Datoteka za Apple Silicon ne deluje na Macu z Intelom.
  Datoteka za Intel deluje tudi na Apple Silicon prek Rosette (počasneje), a tam vzemite tisto za
  Apple Silicon. Procesor vidite v meniju Apple → O tem Macu.

Namestitev in zagon
  1. Odprite .dmg in povlecite TaxBrokerReport v mapo Applications.
  2. Dvakrat kliknite TaxBrokerReport v mapi Applications. Odpre se brskalnik. Če se ne odpre,
     v terminalu zaženite /Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker_server in
     izpisano povezavo kopirajte v brskalnik. Povezava deluje enkrat in 2 minuti.
  3. Program še nima podpisa razvijalca in ni overjen pri Applu, zato macOS ob prvem zagonu
     javi, da programa ni mogoče odpreti. V macOS 15 in novejšem: v oknu kliknite »Done«, odprite
     Nastavitve → Zasebnost in varnost, pomaknite se na »Varnost« in kliknite »Vseeno odpri«
     (»Open Anyway«), potem vnesite geslo. V macOS 11 do 14: z desnim klikom na program izberite
     »Odpri« in znova »Odpri«. Pred tem preverite, da ste datoteko prenesli z uradne strani
     projekta in da se njen SHA256 ujema z datoteko SHA256SUMS (ukaz: shasum -a 256 ime.dmg).
     Da je datoteko res zgradil ta projekt, preveri: gh attestation verify ime.dmg
     --repo TheCodeFighter/TaxBrokerReport

Izklop
  Gumb »Izklopi program« v strani. Program se izklopi tudi sam: 10 sekund po zaprtju zadnjega
  zavihka (osvežitev strani ga ne izklopi), če se nihče ne prijavi v 3 minutah ali če ga
  60 minut ne uporabljate. Program nima ikone v Docku.

Ukazna vrstica
  /Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker report --help
  /Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker --version

Podatki in dnevnik (program jih ustvari sam)
  ~/Library/Application Support/TaxBrokerReport/   dnevnik taxbroker.log (brez zneskov, imen in
                                                   poti) in shranjeni podatki davčnega zavezanca
                                                   (samo če to izberete)
  Ob odstranitvi programa povlecite TaxBrokerReport v koš in izbrišite to mapo, če je ne
  potrebujete več.

Zavrnitev odgovornosti
  To je neuradno orodje skupnosti. Ni davčni nasvet in ni povezano s FURS ali s katerim koli
  posrednikom. Sami ste odgovorni za preverjanje vseh vrednosti v ustvarjenih datotekah in za
  oddajo napovedi v eDavkih. Program je na voljo »tak, kot je«, pod licenco MIT, brez
  kakršnega koli jamstva. Razvijalec ne odgovarja za davčne napake, globe ali opustitve.

Licenca: LICENSE.txt (MIT). Licence kode drugih avtorjev: THIRD_PARTY_NOTICES.txt.
Vprašanja in napake: tax.brokerage.report@gmail.com, https://github.com/TheCodeFighter/TaxBrokerReport


ENGLISH
-------

TaxBrokerReport turns broker exports (Trade Republic, Interactive Brokers) into Slovenian FURS
tax forms (XML for eDavki): Doh-KDVP, Doh-Div, Doh-DHO and Doh-Obr. Everything stays on your
computer; nothing is sent over the internet.

Requirements
  macOS 11 or newer, @ARCH_TEXT@. The Apple Silicon file does not run on an Intel Mac. The Intel
  file also runs on Apple Silicon through Rosetta (slower), but take the Apple Silicon one there.
  Your processor is shown in the menu Apple → About This Mac.

Install and start
  1. Open the .dmg and drag TaxBrokerReport into the Applications folder.
  2. Double click TaxBrokerReport in Applications. Your browser opens. If it does not, run
     /Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker_server in a terminal and copy the
     printed link into the browser. A link works once and for 2 minutes.
  3. The program has no developer signature yet and is not notarized by Apple, so macOS says at
     the first start that it cannot open it. On macOS 15 and newer: click "Done" in the window,
     open System Settings → Privacy & Security, scroll to "Security" and click "Open Anyway",
     then enter your password. On macOS 11 to 14: right-click the program, choose "Open" and
     "Open" again. Before that, check that you downloaded the file from the project's own page
     and that its SHA256 equals the one in SHA256SUMS (command: shasum -a 256 name.dmg). To check
     that this project built the file, run:
     gh attestation verify name.dmg --repo TheCodeFighter/TaxBrokerReport

Stop
  The "Quit the program" button in the page. The program also stops by itself: 10 seconds after
  you close its last browser tab (a reload does not stop it), when nobody logs in within
  3 minutes, or when it is not used for 60 minutes. The program has no icon in the Dock.

Command line
  /Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker report --help
  /Applications/TaxBrokerReport.app/Contents/MacOS/taxbroker --version

Data and log (the program makes these itself)
  ~/Library/Application Support/TaxBrokerReport/   the log taxbroker.log (no amounts, names or
                                                   paths) and the saved taxpayer details (only
                                                   if you choose that)
  To remove the program, drag TaxBrokerReport to the Trash and delete this folder if you no
  longer need it.

Disclaimer
  This is an unofficial community tool. It is not tax advice and is not affiliated with FURS or
  any broker. You are responsible for checking every value in the generated files and for filing
  in eDavki. The software is provided "as is" under the MIT licence, without warranty of any
  kind. The developer accepts no liability for tax errors, penalties or omissions.

Licence: LICENSE.txt (MIT). Third-party licences: THIRD_PARTY_NOTICES.txt.
Questions and problems: tax.brokerage.report@gmail.com, https://github.com/TheCodeFighter/TaxBrokerReport
