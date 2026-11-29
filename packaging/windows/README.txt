TaxBrokerReport @VERSION@ (Windows)
===================================

SLOVENŠČINA
-----------

TaxBrokerReport pretvori izvoze borznih posrednikov (Trade Republic, Interactive Brokers) v
slovenske obrazce FURS (XML za eDavke): Doh-KDVP, Doh-Div, Doh-DHO in Doh-Obr. Vse ostane na
vašem računalniku, nič se ne pošlje po spletu.

Zahteve
  Windows 10 (različica 1903 ali novejša) ali Windows 11, 64-bitni. Namestitev ni potrebna.

Zagon
  1. Mapo iz ZIP-a razpakirajte kamor koli (npr. v Prenosi). Odpiranje programa neposredno iz
     ZIP-a ne deluje.
  2. Dvakrat kliknite taxbroker_server.exe. Odpre se črno okno s povezavo, nato brskalnik.
     Če se brskalnik ne odpre, povezavo iz črnega okna kopirajte vanj. Povezava deluje enkrat in
     2 minuti.
  3. Programa izdaje sta običajno podpisana (SignPath Foundation; desni klik na .exe, Lastnosti,
     Digitalni podpisi; opombe izdaje povedo, če izdaja ni podpisana). Ob prvem zagonu Windows lahko vseeno pokaže modro okno »Windows je zaščitil vaš
     računalnik« (SmartScreen), če novo različico še malo ljudi zaganja. Kliknite »Več
     informacij« in nato »Vseeno zaženi«. Datoteka iz artefaktov CI ni podpisana in ga pokaže
     vedno. Pred tem preverite, da ste datoteko prenesli z uradne strani projekta in
     da se njen SHA256 ujema z datoteko SHA256SUMS (ukaz: certutil -hashfile ime.zip SHA256).
     Da je datoteko res zgradil ta projekt, preveri: gh attestation verify ime.zip
     --repo TheCodeFighter/TaxBrokerReport

Izklop
  Gumb »Izklopi program« v strani ali zaprtje črnega okna. Program se izklopi tudi sam: 10 sekund
  po zaprtju zadnjega zavihka (osvežitev strani ga ne izklopi), če se nihče ne prijavi v
  3 minutah ali če ga 60 minut ne uporabljate.

Ukazna vrstica (v mapi programa, v oknu PowerShell ali ukaznem pozivu; program je
taxbroker_console.exe, ne zaženite ga z dvoklikom, saj se okno takoj zapre)
  .\taxbroker_console.exe report --help
  .\taxbroker_console.exe --version

Podatki in dnevnik (program jih ustvari sam)
  %LOCALAPPDATA%\TaxBrokerReport\     dnevnik taxbroker.log (brez zneskov, imen in poti) in
                                      shranjeni podatki davčnega zavezanca (samo če to izberete)
  Ob odstranitvi programa izbrišite mapo programa in to mapo, če je ne potrebujete več.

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
  Windows 10 (version 1903 or newer) or Windows 11, 64-bit. No installation is needed.

Start
  1. Unpack the folder of the ZIP anywhere (for example into Downloads). Starting the program
     from inside the ZIP does not work.
  2. Double click taxbroker_server.exe. A black window with a link opens, then your browser.
     If the browser does not open, copy the link from the black window into it. A link works
     once and for 2 minutes.
  3. The programs of a release are normally signed (SignPath Foundation; right click the .exe,
     Properties, Digital Signatures; the release notes say if a release is not signed). At the first start Windows can still show a blue window "Windows
     protected your PC" (SmartScreen) for a new version that few people have started yet. Click
     "More info" and then "Run anyway". A file from the CI artifacts of a commit is not signed and
     always shows it. Before that, check that you downloaded the file from the project's own
     page and that its SHA256 equals the one in SHA256SUMS (command:
     certutil -hashfile name.zip SHA256). To check that this project built the file, run:
     gh attestation verify name.zip --repo TheCodeFighter/TaxBrokerReport

Stop
  The "Quit the program" button in the page, or closing the black window. The program also stops
  by itself: 10 seconds after you close its last browser tab (a reload does not stop it), when
  nobody logs in within 3 minutes, or when it is not used for 60 minutes.

Command line (in the program folder, in a PowerShell window or the command prompt; the program is
taxbroker_console.exe, do not double click it: its window closes at once)
  .\taxbroker_console.exe report --help
  .\taxbroker_console.exe --version

Data and log (the program makes these itself)
  %LOCALAPPDATA%\TaxBrokerReport\     the log taxbroker.log (no amounts, names or paths) and the
                                      saved taxpayer details (only if you choose that)
  To remove the program, delete its folder and this folder if you no longer need it.

Disclaimer
  This is an unofficial community tool. It is not tax advice and is not affiliated with FURS or
  any broker. You are responsible for checking every value in the generated files and for filing
  in eDavki. The software is provided "as is" under the MIT licence, without warranty of any
  kind. The developer accepts no liability for tax errors, penalties or omissions.

Licence: LICENSE.txt (MIT). Third-party licences: THIRD_PARTY_NOTICES.txt.
Questions and bugs: tax.brokerage.report@gmail.com, https://github.com/TheCodeFighter/TaxBrokerReport
