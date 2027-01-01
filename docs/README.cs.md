# RECVX Native · Čeština

[简体中文](README.zh-CN.md) · [繁體中文](README.zh-TW.md) · [English](README.en.md) · [日本語](README.ja.md) · [한국어](README.ko.md) · [العربية](README.ar.md) · **Čeština** · [Deutsch](README.de.md) · [Español (España)](README.es.md) · [Español (Latinoamérica)](README.es-419.md) · [Français](README.fr.md) · [Italiano](README.it.md) · [Polski](README.pl.md) · [Português (Brasil)](README.pt-BR.md) · [Português (Portugal)](README.pt-PT.md) · [Русский](README.ru.md) · [Türkçe](README.tr.md) · [Українська](README.uk.md)

**Resident Evil CODE: Veronica X** · v1.0.99 · Windows x64

Vraťte se na ostrov Rockfort ve verzi pro Windows. Prozkoumejte ho s klasickými pevnými kamerami nebo přepněte na pohled přes rameno a miřte podle sebe.

**Přehrát úvodní video** · [YouTube (anglicky)](https://www.youtube.com/watch?v=9jsOD5zvxcE) · [Bilibili (čínsky)](https://www.bilibili.com/video/BV1AESJziEuV/)

[Stáhnout pro Windows](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [Volitelné balíčky](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · [Herní příručka ↗](https://recvx.com/?lang=cs#features)

> 187 MB · Vyžaduje obraz ISO vlastního disku americké verze pro PS2 (`SLUS-20184`)

**[Poznámky k vydání · v1.0.99](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99)**　Opraveny pády při úpravě Glocku 17 po otevření skříňky a při zásahu zombie ve vodě. Načtení ve skladu obnoví zvuky nepřátel. Přebíjení využívá obě přidaná místa.

Po běžném zásahu stačí dál držet míření a střelbu. Vylepšili jsme C4, světlo skeneru, výbuchy za sklem, hudbu při přeskočení dveří a ovládání nastavení. Zálohujte uložené pozice a vlastní složky. Starší snímky fungují dál. Snímky se zvuky nepřátel z jiné místnosti používají formát 3 a vyžadují v1.0.99 nebo novější.

[Obnova osmi rodinných portrétů](https://recvx.com/?lang=cs#portraits) · [Moderní ukládání a historie](https://recvx.com/?lang=cs#history)

## Od americké verze pro PS2 k nativní verzi pro Windows

Pevná kamera, nebo míření přes rameno? Psací stroj, nebo uložení při vstupu do místnosti? Projděte si možnosti verze v1.0.99. Zkratky odpovídají výchozímu nastavení. Po změně se řiďte pokyny ve hře. Některé části prozrazují podrobnosti o nepřátelích a ději.

## Obraz a zvuk

### Rozlišení a poměr stran

Velikost okna a rozlišení vykreslování nastavíte zvlášť. K dispozici je celá obrazovka bez okrajů, předvolby od 480p po 4K i vlastní rozměry. Ponechte 4:3 nebo pro 16:9 nainstalujte `ui` a `textures`. Některé pevné záběry mají nové rámování. Bez potřebných dat se hra vrátí k 4:3. Snímkovou frekvenci nechte bez omezení nebo nastavte limit 30–240 FPS. Herní logika běží ve 30 krocích za sekundu.

### Světla, mlha a stíny

Zeslabení mlhy se řídí polohou pevné kamery, při pohledu přes rameno průměrem v místnosti. Vypnutím obnovíte původní hustotu. Vylepšené osvětlení počítá podle nastavení až se 3, 4, 6 nebo 8 místními zdroji světla současně. Zvolte měkké stíny podle siluety postavy nebo původní stíny. Svítilnu ovládáte zvlášť.

### Kvalita obrazu a barvy

Výchozí je Direct3D 11. Hra podporuje filtrování textur včetně anizotropního, MSAA, FXAA, TAA a FSR 1. DLSS, DLAA a XeSS vyžadují kompatibilní hardware, ovladače a knihovny. Pro časové vyhlazování vypněte MSAA. Upravte expozici, tmavé oblasti, kontrast, sytost, ostrost a jas rozhraní nebo obnovte původní barvy.

### HD videa a nabídky

Balíček `movies` nabízí videa v 1080p při zhruba 59,94 snímku za sekundu se zachováním poměru stran a synchronizace s původním zvukem. Chybí-li HD soubor, přehraje se video z disku. Balíček `ui` vylepšuje nabídky, obrázky předmětů a rozhraní. Balíček `audio` přidává japonské namluvení názvu hry. Vyberte stereo nebo mono.

### Přehrávač hudby

V přehrávači si uložte oblíbené skladby, přetáhněte posuvník nebo se šipkami vlevo a vpravo přesuňte o 10 sekund. Seznam lze opakovat a přehrávat na pozadí, některé skladby mají synchronizovaný text.

## Kamera a ovládání

### Klasické a moderní ovládání

V příběhu přepnete pohled klávesou `F10`. V klasickém režimu se levou páčkou a klávesami 8, 5, 4 a 6 na numerické klávesnici pohybujete podle obrazu. Směrový kříž a WASD zachovávají původní ovládání podle natočení postavy. V moderním režimu se pohybujte pomocí `WASD` nebo levé páčky. Kameru otáčejte myší nebo pravou páčkou. Držte pravé tlačítko myši pro míření a levým střílejte. Na ovladači použijte `LT/RT` nebo `L2/R2`. Při míření můžete změnit rameno, abyste viděli za roh. Puškohled `MR-7` umožňuje přiblížení.

### Rychlá volba zbraní a průzkum

V moderním režimu krátce stiskněte 1–4 nebo směr na směrovém kříži pro změnu zbraně. Přidržením upravíte přiřazení, prázdná pozice zbraň schová. R přebíjí, T přepíná svítilnu. U terminálů pište písmena a číslice přímo. Backspace maže, Enter potvrzuje a Esc ukončí práci.

### Ovladače a vlastní přiřazení

Oba režimy mají vlastní nastavení klávesnice, myši a ovladače. Každé akci přiřadíte až tři vstupy. Upravte citlivost myši, mrtvé zóny páček, práh spouští a běh podržením nebo stiskem. Hra podporuje vibrace a ikony tlačítek. Pokud Windows rozpozná DualSense pro PS5, odpor spouští se v moderním režimu při míření a střelbě mění podle zbraně. Adaptivní spouště lze vypnout nezávisle na vibracích.

### Jazyk a titulky

Instalátor, spouštěč i hra podporují 18 jazyků a mohou převzít jazyk systému Windows. Jazyk hry nastavíte také samostatně. Pro překlady a titulky nainstalujte `text`. V automatickém režimu se dostupné titulky zobrazí ve všech jazycích kromě angličtiny. Můžete je i ručně zapnout nebo vypnout.

### Přizpůsobte si ovládání

V nastavení ovládání vyberte režim a zařízení. Zvolte akci a jedno ze tří polí. Potvrďte volbu a stiskněte nové tlačítko. Opětovným zadáním téhož tlačítka pole vymažete. Uložením změny použijete.

| Přizpůsobte si ovládání | Klasické ovládání | Moderní ovládání |
| --- | --- | --- |
| Mířit | `X / RMB` | `RMB / Q` |
| Mířit + útok | `C / J / LMB` | `LMB / E` |
| Přebít | `R` | `R` |
| Prozkoumat | `J / Space / C` | `F / Space` |
| Běh | `V` | `Shift` |
| Mířit + rameno | — | `Shift` |
| Mířit + režim palby | `B` | `B` |
| Mířit + optika | — | `MMB / V` |
| Mířit + změnit cíl | `Shift` | `Mouse 4 / C` |
| Svítilna | — | `T` |
| Inventář | `Z / O` | `Tab / O` |
| Mapa | `Tab / I` | `M` |
| Možnosti / pauza | `LCtrl / Esc / Pause` | `Esc / LCtrl / Pause` |
| Přeskočit scénu | `LCtrl / Z` | `Esc / Space` |
| Přeskočit dveře | `Space / C / J` | `Space / F / Esc` |

## Ukládání a průběh hry

### Psací stroje a ukládání při vstupu

Psací stroje stále spotřebovávají barvicí pásky. V příběhu můžete navíc zapnout moderní ukládání bez pásek. Načtení obnoví stav při vstupu do místnosti. I když uložíte až po souboji, budete v místnosti muset bojovat a sbírat předměty znovu.

### Ruční a automatické pozice

Pravý Alt + 1–7 v horní řadě ukládá, pravý Ctrl + 0–9 načítá. Pozici měňte klávesami minus a plus. `F7` do ní ukládá, `F8` ji načítá. Automatické ukládání postupně obsadí pozice 8, 9 a 0. Po zaplnění obsahuje 0 vždy nejnovější záznam. Ve výchozím nastavení je nelze ručně přepsat.

### Dveře, schody a příběhové scény

Klávesou `F4` zvolte přehrávání celých animací dveří a schodů, výchozí ruční přeskakování nebo automatické přeskočení. Můžete přeskočit i úvod a automaticky přeskakovat příběhové scény. Scény bez možnosti přeskočení se zrychlí až do dalšího zásahu hráče.

## Moderní ukládání a historie

V příběhu zapni v nabídce Nastavení → Moderní ukládání tuto funkci a nastavení ulož. Po instalaci je vypnutá. Po zapnutí se hra automaticky ukládá při vstupu do místnosti. I ruční uložení po souboji tě při načtení vrátí k okamžiku vstupu. Inkoustové pásky se nespotřebují.

Při ovládání postavy stiskni F2 nebo v pauze vyber Správa hry → Načíst moderní pozici. Hledej podle názvu či čísla místnosti nebo poznámky. Porovnej náhledy, herní čas a místní čas uložení. Můžeš omezit výběr na stejnou relaci či verzi. Chceš-li znovu projít dveřmi, přidej do oblíbených místnost, ze které jsi vyšel.

Pozici vyber pomocí − a +, ulož klávesou F7 a načti klávesou F8. Pravý Alt s čísly 1–7 v horní řadě ukládá přímo, pravý Ctrl s 0–9 načítá. Automatické pozice se plní v pořadí 8, 9, 0. Pak je nejnovější vždy v 0 a starší přecházejí do historie. Limit je 3, 10 (výchozí), 30, 100 nebo bez omezení. Ruční a oblíbené pozice se nepočítají.

Vyčištění archivu smaže jen vyfiltrované automatické pozice v archivu mimo oblíbené. Samotná poznámka je neochrání. Sdílej exportovaný soubor .rqz bez soukromých poznámek. Importovanou pozici načti z oblíbených. Pro zálohu ukonči hru a zkopíruj celou složku saves/states/ včetně history/ a exports/.

## Výzvy a boj

### Zdraví nepřátel a poškození

V nastavení přístupnosti můžete zobrazit zdraví nepřátel stále nebo asi na tři sekundy po zásahu. Zdraví i čísla poškození jsou ve výchozím stavu vypnutá, zapnutím zdraví se zobrazí obojí a dál je lze nastavit zvlášť.

### Těžká obtížnost

Při spuštění nové hry zvolte těžkou obtížnost. Oproti normální mají zombie na začátku přibližně 1,7násobek zdraví a některé kontaktní útoky působí asi o 20 % větší poškození. Úpravy se liší podle nepřítele a bosse. Otrava, úmrtí daná scénářem a zvláštní podmínky pro poslední zásah si zachovávají vlastní pravidla.

### Bojový režim a Žoldáci

V bojovém režimu zlikvidujte nepřátele z pohledu první osoby nebo ze třetí osoby s klasickou či moderní kamerou. Každá varianta má samostatnou časomíru. Ve verzi 1.0.99 po výběru režimu Žoldáci pouze zazní zvuk a režim se nespustí.

### Náhodné zásahy do hlavy

U zombií a nakažených psů se počítá každá střela, která zasáhne cíl. Při vypnutém posílení pistolí má pistole Claire šanci 5 %, po úpravě 10 %. U Chrise je to 7 % a 15 %, u `M-100P` 8 %. Posílení má přednost před náhodou. `F5` přepíná hlavní volbu, nastavení lze měnit i podle nepřátel. Někteří bossové vyžadují více zásahů.

### Zásahy a ztráta končetin

Po zásahu hlavy může zůstat viditelná rána na krku. Smrtící zásahy kyselinou mají vlastní efekty na hlavě a nohách. Oddělené nohy zůstávají na zemi a plazící se zombie mohou zanechat stopy. `F6` přepíná efekty bez vlivu na poškození. Stětí při smrtícím útoku Huntera vypnete samostatně.

## Speedrun a trénink

### Vestavěná časomíra LiveSplit

Díky livesplit-core uvidíte herní, skutečný a tréninkový čas i automatické mezičasy. Použijte stručný nebo úplný panel, samostatné okno pro záznam nebo obojí. Skrytím panelu časomíru nezastavíte. Rozdělte trasu podle kapitol, bossů či místností. K dispozici jsou i trasy s nožem, raketometem a pro hodnocení S. Vlastní trasa z `personal/route.txt` platí od příští hry.

### Nezranitelnost, ochrana zdraví a nekonečná munice

Nezranitelnost má přednost. Ochrana zdraví zachovává reakce na zásahy. Plné zdraví brání otravě. Při hranici 30 HP nebo 1 HP se můžete otrávit i léčit, běžné poškození však nesníží zdraví pod zvolenou mez. Všechny tři možnosti chrání před okamžitou smrtí. Nekonečnou munici zapnete zvlášť.

### Úpravy inventáře

Když ovládáte postavu, vyhledejte zbraně, munici, léčiva nebo klíčové předměty podle kategorie. Vyměňte předměty, upravte množství a potvrďte změny. Opuštěním nabídky nepotvrzené změny zahodíte. Velké předměty vyžadují dvě volná místa. Přidání klíčového předmětu nespustí událost ani nezvětší inventář.

### Přesun mezi místnostmi

Vyberte oblast, místnost, variantu a původní vstup. Můžete si prohlédnout sousední místnosti. Postava i postup příběhem zůstávají zachovány, přechod mezi kapitolami však může ovlivnit události. Po přesunu nebo potvrzené úpravě inventáře se hra počítá jako trénink bez výsledků a odměn. Automatické ukládání funguje podle nastavení. Nejdříve si hru uložte do jiné pozice.

## Postavy a bonusy z jiných vydání

### Změna vzhledu

Vzhled hráčské postavy a dalších postav změňte nezávisle. Claire, Claire v závodní kombinéze, Chris, Steve a Wesker mohou používat vlastní pohyby a hlasy. Ostatní hráčské modely přebírají pohyby a hlas příběhové postavy. Inventář i děj zůstávají beze změny. U některých postav můžete přepnout bundu.

### Devět variant z Wii

Importujte americký obraz RVZ hry The Darkside Chronicles, `SBDE08 Rev 0`. Claire, Chris a Steve mají každý dva obleky. Dále získáte Alfreda, Alexii v šatech a její první formu. Výběr ve spouštěči platí pro jediné spuštění. Pro trvalé nastavení jej uložte ve hře.

### První americké vydání pro Dreamcast

Disk 1 přidává původní účes a portréty Steva i Weskerovy fotografie z bojového režimu a obrazovky výsledků. Balíček `dc-hd` nabízí fotografie v HD. Disk 2 obnovuje původní střet Weskera s Alexií a přechod do boje. Soubor CUE a tři stopy BIN každého disku ponechte ve stejné složce. Chybějící data hra nahradí verzí pro PS2.

## Instalace

Doporučujeme Windows 10 nebo 11 x64, Direct3D 11 s úrovní funkcí 11_0 a Visual C++ v14 x64. Vyhraďte si 20 GB volného místa a další dočasný prostor pro převod.

[GitHub](https://github.com/alexpad308/recvx-native/releases/tag/v1.0.99) · [Google Drive · EXE](https://drive.google.com/drive/folders/1WqJlzeAfcKqOY3t4hMqwEkNX3fAx7c-V) · [SHA256SUMS.txt](https://github.com/alexpad308/recvx-native/releases/download/v1.0.99/SHA256SUMS.txt) · [Verify-SHA256.cmd](https://github.com/alexpad308/recvx-native/releases/download/v1.0.99/Verify-SHA256.cmd) · [Visual C++ x64](https://aka.ms/vc14/vc_redist.x64.exe)

1. Uložte soubor EXE a oba níže uvedené ověřovací soubory do stejné složky. Spusťte `Verify-SHA256.cmd` a zkontrolujte, zda se zobrazí „SHA-256 OK“.
2. Spusťte instalátor. Vyberte složku s právem zápisu a obraz ISO, který jste v souladu se zákonem vytvořili z vlastního disku americké verze pro PS2. Ostatní disky jsou volitelné.
3. Vyberte si balíčky. Otevřete spouštěč pomocí zástupce na ploše nebo souboru `NativeLauncher.exe`, nastavte jazyk a rozlišení a spusťte hru.

[Gitee · v1.0.99](https://gitee.com/Alexpad/recvx-native/releases/tag/v1.0.99) · .7z.001 + .7z.002 · Obě části a oba ověřovací soubory z Gitee uložte do stejné složky. Spusťte Verify-SHA256.cmd. Po zobrazení SHA-256 OK rozbalte soubor .001 pomocí 7-Zipu.

## Volitelné balíčky

[Otevřít Disk Google](https://drive.google.com/drive/folders/15ipI5XmG99OacAFIHbRZ9r5zNeRwQW2D?usp=sharing) · Zaškrtněte požadované funkce a stáhněte uvedené archivy ZIP z Disku Google. Zachovejte původní názvy a soubory nerozbalujte. Balíčky můžete přidat i později ve spouštěči.

- **Překlady a titulky**  `recvx-text-v1.0.89.zip`
- **Širokoúhlý obraz 16:9 a nabídky v HD**  `recvx-ui-v1.0.0.zip` + `recvx-textures-v1.0.0.zip`
- **Filmové scény v HD**  `recvx-movies-v1.0.0.zip`
- **Japonské namluvení názvu hry**  `recvx-audio-v1.0.0.zip`
- **Fotografie v HD z verze pro Dreamcast**  `recvx-dc-hd-v1.0.0.zip`
- **Prostředí a postavy v HD**  `recvx-hd-textures-v1.2.0.zip` · 5.53 GiB

Balíček je nezávislý na HD rozhraní a širokoúhlých pozadích. Vyhraďte dalších alespoň 6 GiB a klávesou F11 dočasně přepínejte mezi původními a HD texturami.

Část detailů v balíčku HD pochází od JuanchoTexHD / JuanchoTex HD · RE-ENHANCE

Pro fotografie v HD nejdřív importujte první disk původního vydání pro Dreamcast.

## Časté dotazy

### Potřebuji emulátor?

Ne. Hra běží přímo ve Windows. Instalátor načte herní data z obrazu vašeho disku americké verze pro PS2.

### Jak přidám obsah z jiných vydání?

Ve spouštěči importujte soubory CUE z prvního amerického vydání pro Dreamcast a tři stopy BIN ke každému disku. Získáte podrobnější zpracování postav a alternativní scénu střetu. Obraz RVZ amerického vydání The Darkside Chronicles pro Wii (`SBDE08 Rev 0`) přidá devět variant vzhledu postav.

### Jak zachovám uložené pozice a nastavení?

Ukončete hru i spouštěč. Zálohujte složku saves a soubory `config.ini` a `launcher.lang`. Při instalaci vyberte složku se stávající veřejnou verzí.

## Sestavení ze zdrojového kódu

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

[default.ini](../native/config/default.ini) · [SDK](../deps/manifests/runtime-packages.json) · [GitHub](https://github.com/alexpad308/recvx-native) · [Gitee](https://gitee.com/Alexpad/recvx-native) · [Hlášení chyb a zpětná vazba ↗](https://github.com/alexpad308/recvx-native/issues)

Neoficiální fanouškovský projekt bez vazby na společnost CAPCOM a bez jejího oficiálního schválení. Práva k herním materiálům a ochranným známkám náleží příslušným vlastníkům.

[GPL-3.0-or-later](../LICENSE) · [NOTICE](../NOTICE.md) · [Prosba ohledně používání Claude](../CLAUDE.md)
