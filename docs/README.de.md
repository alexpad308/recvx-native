# RECVX Native · Deutsch

[简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [English](README.en.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [العربية](README.ar.md) · [Čeština](README.cs.md) · **Deutsch** · [Español (España)](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Français](README.fr.md) · [Italiano](README.it.md) · [Polski](README.pl.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [Українська](README.uk.md)

**Resident Evil CODE: Veronica X** · v1.0.99 · Windows x64

Kehre unter Windows nach Rockfort Island zurück. Erkunde die Insel mit den klassischen festen Kameras oder ziele frei aus der Schulterperspektive.

**Zum Vorstellungsvideo** · [YouTube (Englisch)](https://www.youtube.com/watch?v=9jsOD5zvxcE) · [Bilibili (Chinesisch)](https://www.bilibili.com/video/BV1AESJziEuV/)

[Für Windows herunterladen](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [Zusatzpakete](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [Spielanleitung ↗](https://recvx.com/?lang=de#features)

> 187 MB · Du brauchst ein ISO-Abbild deiner US-Disc für PS2 (`SLUS-20184`)

**[Versionshinweise · v1.0.99](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99)**　Abstürze beim Aufrüsten der Glock 17 nach dem Öffnen des Spinds und bei Treffern auf Zombies im Wasser wurden behoben. Beim Laden im Lager werden Gegnergeräusche wiederhergestellt. Nachladen nutzt beide Zusatzplätze.

Nach normalen Treffern zum Weiterfeuern Zielen und Feuern gedrückt halten. Verbessert wurden C4, Scannerlicht, Explosionen hinter Glas, Musik beim Überspringen von Türen und die Bedienung der Einstellungen. Vor dem Update Spielstände und eigene Snapshot-Ordner sichern. Alte Snapshots bleiben lesbar. Snapshots mit Gegnergeräuschen aus einem anderen Raum verwenden Format 3 und erfordern v1.0.99 oder neuer.

[Acht Familienporträts restauriert](https://recvx.com/?lang=de#portraits) · [Moderne Spielstände und Speicherverlauf](https://recvx.com/?lang=de#history)

## Von der US-Fassung für PS2 zur nativen Windows-Version

Feste Kamera oder Schulterperspektive, Schreibmaschine oder Speicherstand beim Betreten eines Raums? Hier erfährst du, was sich mit v1.0.99 ändert. Alle Tastenangaben beziehen sich auf die Standardbelegung. Hast du sie geändert, gelten die Hinweise im Spiel. Einige Abschnitte verraten Details zu Gegnern und Handlung.

## Bild und Ton

### Auflösung und Bildformat

Stelle Fenstergröße und interne Auflösung unabhängig voneinander ein. Neben randlosem Vollbild gibt es Vorgaben von 480p bis 4K und freie Maße. Spiele in 4:3 oder installiere `ui` und `textures` für 16:9. Einige Kamerabilder wurden fürs Breitbild neu eingerahmt. Fehlen die Pakete, bleibt es bei 4:3. Lass die Bildrate frei oder begrenze sie auf 30–240 FPS. Die Spiellogik läuft mit 30 Schritten pro Sekunde.

### Licht, Nebel und Schatten

Die Nebelreduktion richtet sich nach der festen Kameraposition, in der Schulterperspektive nach dem Raumdurchschnitt. Schalte sie für die ursprüngliche Nebeldichte aus. Die verbesserte Beleuchtung berücksichtigt je nach Stufe bis zu 3, 4, 6 oder 8 Lichtquellen in der Nähe. Wähle weiche Schatten entlang der Figurenkonturen oder die Originalschatten. Die Taschenlampe ist unabhängig davon.

### Grafik und Farben

Standard ist Direct3D 11. Verfügbar sind Texturfilter einschließlich anisotroper Filterung, MSAA, FXAA, TAA und FSR 1. DLSS, DLAA und XeSS benötigen passende Hardware, Treiber und Laufzeitbibliotheken. Deaktiviere MSAA für zeitliche Kantenglättung. Passe Belichtung, dunkle Bildbereiche, Kontrast, Sättigung, Schärfe und Menühelligkeit an oder stelle die Originalfarben wieder her.

### HD-Videos und Menüs

Das Paket `movies` enthält Videos in 1080p mit rund 59,94 Bildern pro Sekunde, im richtigen Seitenverhältnis und synchron zum Originalton. Fehlt eine HD-Datei, läuft das Video von der Disc. `ui` verbessert Menüs, Objektbilder und Oberflächen. Mit `audio` hörst du die japanische Titelansage. Die Ausgabe ist in Stereo oder Mono möglich.

### Musikplayer

Markiere Favoriten im Musikplayer, ziehe die Zeitleiste oder springe mit Links und Rechts um zehn Sekunden. Die Wiedergabeliste lässt sich wiederholen und im Hintergrund abspielen, einige Titel haben synchronisierte Liedtexte.

## Kamera und Steuerung

### Klassisch oder modern

Mit `F10` wechselst du im Storymodus die Perspektive. Im klassischen Modus bewegst du dich mit dem linken Stick oder den Tasten 8, 5, 4 und 6 des Ziffernblocks in Bildschirmrichtung. Steuerkreuz und WASD richten sich weiter nach der Blickrichtung der Figur. Modern bewegst du dich mit `WASD` oder dem linken Stick und schaust dich per Maus oder rechtem Stick um. Halte die rechte Maustaste zum Zielen und drücke die linke zum Schießen. Am Controller nutzt du `LT/RT` oder `L2/R2`. Wechsle beim Zielen die Schulter, um an Ecken vorbeizusehen. Das Zielfernrohr des `MR-7` hat einen Zoom.

### Schnellwahl und Erkundung

Drücke bei moderner Steuerung 1–4 oder das Steuerkreuz kurz zum Waffenwechsel und halte die Taste zum Belegen gedrückt. Ein leerer Platz legt die Waffe ab. R lädt nach, T schaltet die Taschenlampe. Tippe Buchstaben und Zahlen an Terminals direkt ein. Rücktaste löscht, Eingabe bestätigt, Esc beendet die Eingabe.

### Controller und Tastenbelegung

Beide Modi speichern eigene Belegungen für Maus, Tastatur und Controller. Pro Aktion sind drei Eingaben möglich. Passe Mausempfindlichkeit, Stick-Totzonen, Triggerschwellen und Rennen per Halten oder Umschalten an. Vibration und Tastensymbole werden unterstützt. Erkennt Windows den PS5-DualSense, variiert bei moderner Steuerung der Widerstand beim Zielen und Schießen je nach Waffe. Die adaptiven Trigger lassen sich unabhängig von der Vibration abschalten.

### Sprache und Untertitel

Installationsprogramm, Launcher und Spiel können die Windows-Anzeigesprache übernehmen und unterstützen 18 Sprachen. Die Spielsprache ist separat wählbar. Installiere `text` für Übersetzungen und Untertitel. Die Automatik blendet verfügbare Untertitel außer bei englischer Sprache ein. Du kannst sie auch manuell ein- oder ausschalten.

### Steuerung anpassen

Wähle unter Steuerung einen Stil und ein Gerät, dann eine Aktion und einen ihrer drei Plätze. Bestätige und drücke die neue Taste. Dieselbe Eingabe löscht die Belegung wieder. Speichere, um die Änderung zu übernehmen.

| Steuerung anpassen | Klassische Steuerung | Moderne Steuerung |
| --- | --- | --- |
| Zielen | `X / RMB` | `RMB / Q` |
| Zielen + Angriff | `C / J / LMB` | `LMB / E` |
| Nachladen | `R` | `R` |
| Untersuchen | `J / Space / C` | `F / Space` |
| Rennen | `V` | `Shift` |
| Zielen + Schulterwechsel | — | `Shift` |
| Zielen + Feuermodus | `B` | `B` |
| Zielen + Zielfernrohr | — | `MMB / V` |
| Zielen + Zielwechsel | `Shift` | `Mouse 4 / C` |
| Taschenlampe | — | `T` |
| Inventar | `Z / O` | `Tab / O` |
| Karte | `Tab / I` | `M` |
| Optionen / Pause | `LCtrl / Esc / Pause` | `Esc / LCtrl / Pause` |
| Szene überspringen | `LCtrl / Z` | `Esc / Space` |
| Tür überspringen | `Space / C / J` | `Space / F / Esc` |

## Speichern und Spielablauf

### Schreibmaschine und Raumspeicherstände

Die Schreibmaschine verbraucht weiterhin Farbbänder. Optional speicherst du im Storymodus ohne Farbband den Zustand beim Betreten eines Raums. Selbst wenn du erst nach einem Kampf speicherst, musst du nach dem Laden erneut kämpfen und alle Gegenstände im Raum wieder einsammeln.

### Manuelle und automatische Plätze

Rechte Alt-Taste + 1–7 in der Zahlenreihe speichert, rechte Strg-Taste + 0–9 lädt. Mit Minus und Plus wechselst du den Platz. `F7` speichert dort, `F8` lädt. Die Automatik belegt nacheinander 8, 9 und 0. Sind sie voll, enthält 0 immer den neuesten Stand. Diese Plätze sind standardmäßig vor manuellem Überschreiben geschützt.

### Türen, Treppen und Zwischensequenzen

Mit `F4` wählst du, ob Tür- und Treppenanimationen ganz abgespielt, per Tastendruck oder automatisch übersprungen werden. Standard ist die manuelle Variante. Intro und Zwischensequenzen lassen sich separat überspringen. Bei Szenen ohne Sprungfunktion läuft das Spiel bis zur nächsten Eingabe im Schnellvorlauf.

## Moderne Spielstände und Speicherverlauf

Öffne im Storymodus Optionen → Moderne Spielstände, aktiviere die Funktion und speichere die Einstellungen. Bei einer Neuinstallation ist sie aus. Nach dem Einschalten speicherst du automatisch beim Betreten eines Raums. Auch wenn du erst nach einem Kampf manuell speicherst, kehrst du beim Laden zum Eingang zurück. Du verbrauchst keine Farbbänder.

Drücke F2, während du die Figur steuerst, oder wähle im Pausenmenü Sitzung → Modernen Spielstand laden. Suche nach Raumname, Nummer oder Notiz. Vergleiche Vorschaubilder, Spielzeit und lokale Speicherzeit oder filtere nach Sitzung und Version. Willst du erneut durch eine Tür gehen, markiere den Ausgangsraum als Favoriten.

Wechsle mit − und + den Platz. F7 speichert, F8 lädt. Mit der rechten Alt-Taste und der oberen Zahlenreihe 1–7 speicherst du direkt, mit der rechten Strg-Taste und 0–9 lädst du. Automatische Spielstände belegen zuerst 8, 9 und 0. Danach liegt der neueste auf 0, ältere wandern ins Archiv. Zur Wahl stehen 3, 10 (Standard), 30, 100 oder unbegrenzt viele. Favoriten und manuelle Spielstände zählen extra.

Beim Aufräumen werden nur gefilterte automatische Spielstände im Archiv gelöscht, die keine Favoriten sind. Eine Notiz allein schützt sie nicht. Gib die exportierte .rqz-Datei weiter, damit deine Notizen privat bleiben. Importe lädst du aus den Favoriten. Beende das Spiel für ein Backup und kopiere den gesamten Ordner saves/states/ samt history/ und exports/.

## Herausforderungen und Kampf

### Gegner-LP und Schaden

Unter Barrierefreiheit lässt sich die Lebensenergie der Gegner dauerhaft oder für etwa drei Sekunden nach einem Treffer anzeigen. Lebensenergie und Schadenszahlen sind zunächst aus. Mit der Lebensenergie werden beide aktiviert und lassen sich danach getrennt einstellen.

### Schwierigkeitsgrad Schwer

Wähle Schwer beim Spielstart. Gegenüber Normal haben Zombies anfangs etwa das 1,7-Fache an Lebenspunkten. Bestimmte Kontaktangriffe verursachen rund 20 % mehr Schaden. Gegner und Bosse sind einzeln angepasst. Vergiftungen, vorgegebene Todesfälle und besondere Bedingungen für den letzten Treffer behalten ihre Regeln.

### Kampfmodus und The Mercenaries

Räume im Kampfmodus die Zimmer aus der Ego-, der klassischen oder der Schulterperspektive. Die Zeiten werden getrennt erfasst. In v1.0.99 ertönt bei Auswahl von The Mercenaries lediglich ein Hinweiston, der Modus lässt sich nicht starten.

### Zufällige Kopftreffer

Bei Zombies und Zombiehunden zählt jeder Treffer einzeln. Ohne Pistolenverstärkung liegt die Chance mit Claires Pistole bei 5 %, nach dem Umbau bei 10 %. Bei Chris sind es 7 % und 15 %, bei der `M-100P` 8 %. Die Verstärkung hat Vorrang. `F5` schaltet sie global um, zusätzlich gibt es Einstellungen je Gegnerart. Manche Bosse brauchen mehrere Treffer.

### Treffereffekte und abgetrennte Gliedmaßen

Kopftreffer können eine offene Halswunde hinterlassen. Tödliche Säuretreffer haben eigene Kopf- und Beineffekte. Abgetrennte Beine bleiben liegen, kriechende Zombies können Schleifspuren hinterlassen. `F6` schaltet diese Effekte ohne Änderung des Schadens um. Die Enthauptung durch einen tödlichen Hunter-Angriff lässt sich separat abschalten.

## Speedruns und Training

### Integrierter LiveSplit-Timer

Mit livesplit-core siehst du Spielzeit, Echtzeit, Trainingszeit und automatische Zwischenzeiten. Wähle die kompakte oder vollständige Anzeige, ein separat aufnehmbares Fenster oder beides. Der Timer läuft auch ausgeblendet weiter. Setze Splits nach Kapiteln, Bossen oder Räumen. Es gibt auch Routen für Messer, Raketenwerfer oder S-Rang. Eigene Routen aus `personal/route.txt` gelten ab dem nächsten Lauf.

### Unverwundbarkeit, Lebensschutz und unbegrenzte Munition

Unverwundbarkeit hat Vorrang. Beim Lebensschutz reagiert die Figur weiterhin auf Treffer. Volle Gesundheit verhindert Vergiftungen. Bei 30 HP oder 1 HP bleiben Heilung und Gift aktiv, gewöhnlicher Schaden unterschreitet die gewählte Grenze nicht. Alle drei Stufen schützen vor sofortigem Tod. Unbegrenzte Munition ist separat zuschaltbar.

### Inventar bearbeiten

Sobald du die Figur steuern kannst, wähle Waffen, Munition, Heilmittel oder Schlüsselobjekte nach Kategorie. Ersetze Gegenstände, ändere Mengen und bestätige die Übernahme. Beim Verlassen verfallen unbestätigte Änderungen. Große Gegenstände brauchen zwei freie Plätze. Schlüsselobjekte lösen beim Hinzufügen keine Ereignisse aus und erweitern das Inventar nicht.

### Direkter Raumwechsel

Wähle Gebiet, Raum, Variante und ursprünglichen Eingang. Eine Vorschau zeigt benachbarte Räume. Figur und Spielfortschritt bleiben erhalten, doch Kapitelsprünge können Ereignisse verändern. Nach einem Sprung oder einer übernommenen Inventaränderung gilt der Lauf als Training ohne Wertung oder Belohnungen. Automatisches Speichern bleibt wie eingestellt. Lege vorher einen eigenen Spielstand an.

## Figuren und Extras anderer Fassungen

### Aussehen ändern

Passe Spielfigur und Nebenfiguren getrennt an. Claire, Claire im Rennanzug, Chris, Steve und Wesker können ihre eigenen Bewegungen und Stimmen nutzen. Andere Spielermodelle übernehmen beides von der aktuellen Storyfigur. Inventar und Handlung bleiben erhalten. Bei manchen Figuren kannst du die Jacke wechseln.

### Neun Varianten aus der Wii-Fassung

Importiere das US-Abbild von The Darkside Chronicles als RVZ, `SBDE08 Rev 0`. Claire, Chris und Steve haben je zwei Outfits. Dazu kommen Alfred, Alexia im Kleid und ihre erste Verwandlungsform. Die Launcherauswahl gilt nur für diesen Start. Speichere deine Auswahl im Spiel, um sie beizubehalten.

### US-Erstauflage für Dreamcast

Disc 1 liefert Steves ursprüngliche Frisur und Porträts sowie Weskers Bilder im Kampfmodus und auf dem Ergebnisbildschirm. `dc-hd` ergänzt HD-Fotos. Disc 2 stellt das ursprüngliche Duell zwischen Wesker und Alexia mit dem Übergang zum Kampf wieder her. Lege pro Disc die CUE-Datei und die drei BIN-Spuren im selben Ordner ab. Fehlende Inhalte ersetzt das Spiel durch die PS2-Fassung.

## Installation

Wir empfehlen Windows 10 oder 11 x64, Direct3D 11 mit Featurelevel 11_0 und Visual C++ v14 x64. Plane 20 GB freien Speicherplatz und zusätzlichen Platz für die Konvertierung ein.

[GitHub](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [SHA256SUMS.txt](https://github.com/alexpad308/recvx-native/releases/download/v1.0.99/SHA256SUMS.txt) · [Verify-SHA256.cmd](https://github.com/alexpad308/recvx-native/releases/download/v1.0.99/Verify-SHA256.cmd) · [Visual C++ x64](https://aka.ms/vc14/vc_redist.x64.exe)

1. Speichere die EXE-Datei und die beiden unten verlinkten Prüfdateien im selben Ordner. Starte `Verify-SHA256.cmd` und achte auf die Meldung „SHA-256 OK“.
2. Starte das Installationsprogramm. Wähle einen Ordner mit Schreibzugriff und ein rechtmäßig erstelltes ISO-Abbild deiner US-Disc für PS2. Weitere Discs sind optional.
3. Wähle die gewünschten Pakete aus. Öffne den Launcher über die Desktopverknüpfung oder `NativeLauncher.exe`, stelle Sprache und Auflösung ein und starte das Spiel.

[Gitee · v1.0.99](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.99) · .7z.001 + .7z.002 · Speichere beide Teile und beide Prüfdateien von Gitee im selben Ordner. Starte Verify-SHA256.cmd. Wenn SHA-256 OK angezeigt wird, entpacke .001 mit 7-Zip.

## Zusatzpakete

[Google Drive öffnen](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · Wähle die gewünschten Funktionen und lade die aufgeführten ZIP-Dateien von Google Drive herunter. Behalte die Dateinamen bei und lass die Archive gepackt. Im Launcher kannst du Pakete auch später hinzufügen.

- **Übersetzungen und Untertitel**  `recvx-text-v1.0.89.zip`
- **16:9-Breitbild und HD-Menüs**  `recvx-ui-v1.0.0.zip` + `recvx-textures-v1.0.0.zip`
- **HD-Zwischensequenzen**  `recvx-movies-v1.0.0.zip`
- **Japanische Titelansage**  `recvx-audio-v1.0.0.zip`
- **HD-Fotos der Dreamcast-Version**  `recvx-dc-hd-v1.0.0.zip`
- **HD-Umgebungen und Figuren**  `recvx-hd-textures-v1.2.0.zip` · 5.53 GiB

Unabhängig von HD-Oberfläche und Breitbildhintergründen. Halte mindestens 6 GiB zusätzlich frei und wechsle mit F11 vorübergehend zwischen Original- und HD-Texturen.

Einzelne Details im HD-Paket stammen von JuanchoTexHD / JuanchoTex HD · RE-ENHANCE

Für HD-Fotos musst du zuerst Disc 1 der Dreamcast-Erstauflage importieren.

## Häufige Fragen

### Brauche ich einen Emulator?

Nein. Das Spiel läuft nativ unter Windows. Das Installationsprogramm importiert die Spieldaten aus dem Abbild deiner US-Disc für PS2.

### Wie füge ich Inhalte aus anderen Fassungen hinzu?

Importiere im Launcher die CUE-Dateien der US-Erstauflage für Dreamcast mit jeweils drei BIN-Spuren. So erhältst du zusätzliche Charakterdetails und eine alternative Konfrontationsszene. Das RVZ-Abbild der US-Fassung von The Darkside Chronicles für Wii (`SBDE08 Rev 0`) enthält neun weitere Charaktervarianten.

### Wie behalte ich Spielstände und Einstellungen?

Schließe Spiel und Launcher. Sichere den Ordner saves sowie die Dateien `config.ini` und `launcher.lang`. Wähle bei der Installation den bisherigen Ordner der öffentlichen Version aus.

## Aus dem Quellcode bauen

Python 3.11+ · Visual Studio 2026 / MSVC x64 · Windows SDK · CMake 4.2+

~~~powershell
python tools/build/restore_source_inputs.py --fetch
python tools/build/restore_source_inputs.py --check
python tools/build/fetch_movie_ffmpeg.py
python tools/build/prepare_livesplit.py --download
cmake --preset native_x64
cmake --build --preset native_debug
.\source\build\stage\x64\Debug\bin\recvx_native-public.exe "D:\Games\SLUS-20184.iso"
~~~

[default.ini](../native/config/default.ini) · [SDK](../deps/manifests/runtime-packages.json) · [GitHub](https://github.com/alexpad308/recvx-native) · [Gitee](https://gitee.com/Alexpad/recvx-native) · [Fehler melden und Feedback geben ↗](https://github.com/alexpad308/recvx-native/issues)

Inoffizielles Fanprojekt. Es besteht keine Verbindung zu CAPCOM und keine offizielle Unterstützung durch das Unternehmen. Spielinhalte und Marken gehören den jeweiligen Rechteinhabern.

[GPL-3.0-or-later](../LICENSE) · [NOTICE](../NOTICE.md) · [Bitte zur Nutzung von Claude](../CLAUDE.md)
