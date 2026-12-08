# Launcher GUI – teljes tervezési specifikáció

> **Állapot:** tervezési dokumentum (nem implementáció). A fájl a launcher
> felületének végleges, kódolásra kész leírása.
> **Utolsó frissítés:** 2026-12-08
> **Branch:** `feat/launcher-gui-motion-and-confirmations`

### Implementációs állapot (2026-12-08, skin-póz, mozgás és hibajelentés)

A harmadik GUI-kör a mozgásra, a hírekre és a hibajelentés biztonságára
fókuszált:

- **Skin:** a karakter alapból 15°-kal jobbra fordul (`kRestYawDegrees =
  -15.0f`), a vetítés közepe 0.44/0.60, így a színpad balra-lejjebb került. A
  név-plate már nem dől a fejjel: screen-aligned billboard, 90°-os yaw-nál is
  olvasható (a korábbi squeeze/tilt megszűnt).
- **Átmenetek:** auth ↔ hub és a téma-váltás pillanatkép-alapú crossfade
  (200/220 ms), overlay nyitás/zárás 140/120 ms, generáció-tokennel. A
  beállítások, hírek és skin editor alatt a címsáv gombjai is működnek.
- **Hírek:** widget-alapú lista 1 px-es, 80%-os elválasztóval; kisebb dátum,
  mai hírnál csak az idő; a kártya magassága a tartalomból számol.
- **Világos hub:** a scrim 25%-ra csökkent, hogy a nappali pixel-art látsszon;
  az overlay-ek megtartják az 58%-os fátylat.
- **Jelszó:** minimum 8 karakter + nagybetű + szám; a mérő 4 szegmenses, három
  fix kritériummal (8 karakter, nagybetű, speciális karakter) és egy 12
  karakteres sávval.
- **Hibajelentés:** üres jelentés tiltva, napló nélkül nincs fájlválasztó,
  küldés előtt kliensoldali napló-scan (`LogSafetyScanner`).
- **Visszajelzés:** a beállítások gombjai nyomott állapotban sötétednek és
  1 px-et mozdulnak; a frissítés-ellenőrzés állapotsort és 30 s cooldown-t kap.

### Implementációs állapot (2026-12-08, globális méret és skin-javítás)

Ugyanezen az ágon egy második GUI-kör is lezárult:

- **Globális méret:** a Megjelenés kártyán „Felület mérete” csúszka (100–200%,
  alap 150%), minden képernyőre és a karakterre is hat; a `uiScale` dampelt
  értéke a 150%-hoz viszonyít (`percent / 150.0`), a `SettingsStore`-ban
  `ui_scale_percent` néven perzisztálva, 0.55–2.1 közé vágva.
- **3D skin:** a perspektíva-osztás mélység-előjele megfordult (a közeledő
  oldal nagyobbodik), a kamera 96 egységre került, a második réteg arányos
  1.125× méretet kap az additív felfújás helyett, a fej alapból 9°-kal felfelé
  néz. A név-plate a karakterrel együtt fordul/dől, a kerete pixelpixeles.
- **Auth:** a jelszómező belsejébe került a szem ikon (nem szöveges Mutat/Elrejt
  kapcsoló), a jelszómező a felhasználónévvel azonos szélességű. A belépő és
  regisztráló lap bal alsó sarkában, illetve a hub jobb felső sarkában azonos
  36×36-os, monokróm nap/hold doboz váltja a témát; mellette tömör fogaskerék.
- **Erősségmérő:** hat szegmens; a kötelező minimum 10 karakter + nagybetű +
  szám, utána jelennek meg az extrák (12 karakter, speciális karakter,
  16 karakter). Hiba csak `editingFinished`/beküldés után; egy hiányzó mezőre
  finom utalás; a kész űrlap gombja pipát és világosabb kitöltést kap.
- **Hub:** kisebb bal margó, 240×400-as skin stage, a „JÁTÉK INDÍTÁSA” oszlop a
  teljes rácson középre igazítva, az alsó státuszsáv megszűnt (a visszajelzés a
  launch oszlopba kerül). A „Hírek” appon belüli overlayt nyit, a jobb oldali
  kártya csak az első hír rövid teaserét mutatja.
- **Világos téma:** saját nappali pixel-art háttér (ég, felhők, dombok, fű), a
  scrim világosodott, az overlay fátyol 58% maradt, hogy a háttér látszódjon.
  (A legutóbbi körben a hub scrim 25%-ra csökkent — lásd 6.3.)
- **Fullscreen:** a maximalizált ablak kliense a monitor munkaterületére esik,
  nincs pár pixeles szél-eltolás (`WM_NCCALCSIZE` + `IsZoomed`).

### Implementációs állapot (2026-12-08, `feat/launcher-gui-motion-and-confirmations`)

A 6.7 csökkentett mozgás és a 7.3.4 veszélyes műveletek megvalósultak. A
"Csökkentett mozgás" kapcsoló a Megjelenés kártyán van; amíg nincs konkrét
választás, a launcher a Windows "Animációk" kapcsolóját követi, és ezt minden
indításkor újraolvassa (DECISION-016). A megerősítő egy a settings overlay-en
belüli, témázott `ConfirmDialog`: pontos begépelés, 3 s arm késleltetés élő
visszaszámlálóval, Esc / kártyán kívüli kattintás megszakít, Tab-csapda. A
"Profil törlése" csak helyi adatot töröl (a backendnek nincs önkiszolgáló
fióktörlése), a "Launcher törlése" két lépéses. A belépő képernyő jobb alsó
sarkában is van Beállítások fogaskerék.

### Implementációs állapot (2026-12-08, `feat/launcher-gui-foundation`)

A munka megkezdődött. A nyitott kérdések közül a Q1-Q5 eldőlt (DECISION-014):
Qt 6 marad, a backend megkapta az e-mail/display name mezőket, a
szerverkonfiguráció a `GET /api/v1/launcher/config` végpontról jön, a launcher a
3-16 karakteres felhasználónevet kényszeríti, a Beállítások gomb pedig a jobb
alsó sarokba kerül.

Elkészült és tesztelt építőelemek (`launcher/gui/`):

- `Theme` - a 6.2/6.3 tokenek pontos értékei, kontraszt-számítás és a tokenekből
  generált stylesheet. A régi `#3F8F6E` akcentus nem szerepel benne.
- `WindowGeometry` - az 5.4/5.5 szabályai tiszta függvényként: 1024x576-os 16:9
  első megnyitás, 90%-os zsugorítás, 480x300 minimum, és a mentett geometria
  visszavágása 160x48 látható sávval, a legközelebbi monitorra.
- `AuthView` - a 7.1 belépő kártya: egyszerre csak egy űrlap, szem ikon, lokális
  jelszóerősség, mezőnkénti hibák, e-mail és eldobható-cím szűrés.
- `ServerConfig` - a 10.2 adatmodell kliensoldali újraellenőrzése (https-only,
  ismeretlen mezők eldobása, verzió-kapu).

Kész: a hub (7.2), a beállítás-overlay (7.3), a token-stylesheet, a régi
oldalak törlése, a natív keret nélküli címsáv (5.2) és a 3D skin (7.2.4,
`gui/SkinView`: QPainter-rel vetített, sétáló, forgatható karakter).

**Frissítés (Package A + B, ugyanaznap):** a hub már a szerverkonfigurációból
épül (banner, háttér blur/scrim/vignette, témaszín, linksor, szerverváltó,
`min_launcher_version` kapu), a karakter pedig valódi per-face textúrázást kap
(64x64 és örökölt 64x32, vanilla UV-táblával), 3 s tétlenség után 1,2 s alatt
tér vissza, kattintásra skin-szerkesztőt nyit (7.2.5, öt helyi foglalat). A
8.4 fázisgép kész: `JÁTÉK INDÍTÁSA` / `Ellenőrzés…` / `JÁTÉK FUT` /
`ÚJRAPRÓBÁLÁS`, 2 lp meghatározatlan sávval és 8 s utáni türelmi szöveggel.
A crash-jelentés a 7.3.4 szerint küldés előtt felsorolja, mi megy el, és a
napló kikapcsolható.

> **Forrás:** a felhasználó és az előző tervező asszisztens közötti beszélgetés,
> időrendben feldolgozva. Minden későbbi felhasználói mondat felülírja a
> korábbit; ahol ez megtörtént, a dokumentum külön jelzi.

---

## 0. Hogyan kell ezt a dokumentumot olvasni

A beszélgetés nem lineáris specifikáció volt, hanem egy iteratív tervezés:
a felhasználó menet közben pontosított és visszavont korábbi elképzeléseket.
Ezért a dokumentum két részből áll:

1. **1–3. fejezet:** a döntések időrendben, jelölve, mi lett felülírva és miért.
   Ez a "miért" forrása; implementációnál nem ez a mérvadó, hanem a 4–12. fejezet.
2. **4–12. fejezet:** a végleges, konszolidált leírás. Ez az, amit kódolni kell.

Ha a két rész ellentmond, **a 4–12. fejezet nyer**, mert az a beszélgetés
utolsó állapotát rögzíti.

### Vizuális előnézet

A dokumentumhoz tartozik egy böngészőben megnyitható mockup:
[`docs/mockups/launcher-gui-mockup.html`](mockups/launcher-gui-mockup.html).

- **Nem termékkód.** A launcher natív (C++/Qt 6); a mockup csak a layoutot,
  a tokeneket és a gomb-állapotgépet mutatja meg.
- A jobb oldali sávban váltható a hub / belépő / regisztráció nézet, a
  világos-sötét téma, a compact tier és az indítás folyamatjelzés.
- Közvetlen linkek: `?view=auth`, `?view=register`, `?theme=light`,
  `?compact=1`, `?state=loading`.
- A regisztrációs űrlap a 16:9 ablakban magasabb, mint a kártya, ezért a
  kártyán belül görgethető (ez a 7.1 szerinti viselkedés).

### Jelölések

| Jel | Jelentés |
|---|---|
| **VÉGLEGES** | A felhasználó kimondta, ezt kell megvalósítani. |
| **FELÜLÍRVA** | Korábbi döntés, amelyet egy későbbi mondat érvénytelenített. |
| **NYITOTT** | Nincs döntés; a 12. fejezet kérdései közül való. |
| **ELTÉRÉS** | A beszélgetés és a repó tényleges állapota eltér; lásd 2. fejezet. |

---

## 1. Kiindulás: mi volt a probléma

A felhasználónak van egy saját launcher projektje saját auth rendszerrel és
saját skin rendszerrel. A jelenlegi felület ("borzalmas állapot", a beszélgetés
elején csatolt képek) funkcionálisan működik, de:

- minden funkció egyetlen oszlopban verseng a helyért (fiók űrlapok, memória
  csúszka, indítás gomb egymás alatt),
- semmi nem olvasódik fő műveletként,
- a technikai részletek (log, Java állapot, backend cím) a játékos elé kerülnek.

A cél nem egy általános modpack launcher, hanem egy **szerverközpontú,
leegyszerűsített, gyors és biztonságos kliens**, ahol a játékosnak semmi
technikaival nem kell bajlódnia.

### A termék lényege (a felhasználó megfogalmazásában)

- Vannak emberek, akik nem modolnak minden nap. Amikor egy szerverre hívják
  őket, ami modolást igényel (pl. voice chat), elakadnak, segítség kell nekik,
  és elveszik a motiváció.
- Erre a launcher: a **szervertulajdonos** állítja össze a modpacket
  (MRpack-szerű formátumban), ellenőrzött forrásból. A játékos csak kiválasztja
  a szervert és megnyomja az indítást.
- A saját auth rendszer egyben **anti-cheat/integritás háttere** is: a
  tulajdonos szabályozhatja, mi kerülhet be, és nehezebb cheateket betenni.
- Kezdetben csak a saját szerver(ek); később ismerős tulajdonosok szerverei is
  (pl. pár hetes alkalmi szerver), ugyanazzal a fiókkal.
- A launcher **open source**, és a felhasználók véleményt mondhatnak róla.

### Ami nem cél

- Nem általános, teljes értékű launcher (nem "TLauncher").
- Nem backendezünk: a modpack források ellenőrzöttek, a backend kérdései
  (szerver API, anti-cheat implementáció) nem részei ennek a tasknak.
- **Ez a dokumentum kizárólag a GUI-t tervezi.** A működési logika (letöltés,
  indítás, auth) csak annyiban szerepel, amennyiben a felületnek állapotot kell
  mutatnia.

---

## 2. ELTÉRÉS: a beszélgetés és a repó állapota

Ez a fejezet azért van, mert a beszélgetés több ponton olyan technológiát vagy
backend képességet feltételez, ami a repóban **ma nem így van**. Ezeket nem
szabad csendben átírni; a döntés a felhasználóé (lásd 12. fejezet Q1–Q3).

| Téma | A beszélgetésben | A repóban ma (mérve) |
|---|---|---|
| Launcher nyelv | "Go 6.6.3 talán", nincs beágyazott böngésző | **C++ / Qt 6.6.3** (`launcher/`, CMake + MSVC 2022). A Go csak a backend (`server/`, go 1.26.5). |
| GUI keretrendszer | nem eldöntött, a kódoló AI-ra bízva | Qt Widgets, `QSS` a `launcher/resources/launcher.qss`-ben (522 sor), `qrc`-be fordítva |
| Regisztrációs mezők | Teljes név, felhasználónév, e-mail, jelszó, jelszó újra | Backend `registerRequest`: `username`, `password`, `device_id`, `device_name`, `website` (honeypot), `turnstile_token`. **Nincs `email`, nincs `display_name`.** Az `accounts` tábla: `id, username, password_hash, created_at, minecraft_banned, approved`. |
| Jelszó szabály | min. 8 karakter + nagybetű + szám | Backend: `len(p) >= 8` (`router.go:445`); kliens: `CredentialRules` ugyanez. A webes UI 5 kritériumot mutat (8, szám, nagybetű, 10, speciális) — ez csak kliensoldali visszajelzés. |
| Session hossz | kb. 1 hónap | `defaultRefreshTTL = 30 * 24h`, `maxRefreshTTL` = 30 nap (`server/config/config.go`). Access token 15 perc. **Egyezik.** |
| Felhasználónév = Minecraft név | igen, ugyanaz | Igen: a launch `--username` a fiók neve; külön játéknév nincs. **Egyezik.** |
| Téma (világos/sötét) | szerverenként kötelező mindkettő | Ma egyetlen fix sötét téma van, nincs témaváltó, nincs szerver-konfiguráció |
| Több szerver / szerverválasztó | van, szerverenként témával | Nincs szerver-fogalom a launcherben; az `instances/` mappa a helyi példányoké |
| 3D skin előnézet | forgatható, sétáló póz | `launcher/ui/SkinPreviewWidget` csak 64×64-es avatar képet mutat |
| Frissítés újraindítás nélkül | kisebb változások hot-reload | `docs/UPDATE_SPEC.md` szerinti updater; QSS/asset csere ma újraindítást igényel |

**Következmény a tervezésre:** a GUI-specifikáció a kért terméket írja le
( szerverközpontú, témázható, e-mailes regisztráció ), és jelzi, mely pontok
igényelnek backend vagy architektúra változtatást. A kódoló feladata nem az,
hogy ezeket a maga kedvére eldöntse, hanem hogy a 12. fejezet kérdéseire kapott
válasz után dolgozzon.

---

## 3. Döntésnapló időrendben

Minden sor a felhasználó egy megnyilatkozásából származó döntés. A "felülírja"
oszlop azt mondja meg, melyik korábbi pontot érvényteleníti.

### 3.1 Első kör: a stílus iránya

| # | Döntés | Státusz | Megjegyzés |
|---|---|---|---|
| D1 | A jelenlegi felület rossz, újratervezés kell | VÉGLEGES | kiindulás |
| D2 | "Gamer" stílus (neon, glow, sötét kártyák) mint első javaslat | FELÜLÍRVA | D6 váltja le |
| D3 | Sötét háttér, lekerekített kártyák, hangsúlyos indítás gomb | részben VÉGLEGES | a kártyásság és a hangsúlyos indítás marad, a neon nem |

### 3.2 Második kör: a termék és a felület alapja

| # | Döntés | Státusz | Megjegyzés |
|---|---|---|---|
| D4 | Nem gamer stílus, hanem **elmosott Minecraft háttér** | VÉGLEGES | D2-t felülírja |
| D5 | Indításkor **nem** a főképernyő, hanem üdvözlő/bejelentkező képernyő | VÉGLEGES | |
| D6 | Bejelentkezés és regisztráció **külön nézet**, nem egymás mellett | VÉGLEGES | korábbi hiba volt az egymás melletti elrendezés |
| D7 | Regisztrációnál: név, felhasználónév, e-mail, jelszó (+ megerősítés) | VÉGLEGES | backend e-mailt ma nem tárol (2. fejezet) |
| D8 | A felhasználónév egyben a Minecraft név; kis magyarázó felirat mellette | VÉGLEGES | |
| D9 | Sikeres belépés után session mentés, kb. 1 hónapos lejárat | VÉGLEGES | backend 30 napot tud |
| D10 | Főképernyő: középen alul indítás gomb | VÉGLEGES | |
| D11 | Bal felül a szerver logója/bannerje, alatta a szerverválasztó | VÉGLEGES | |
| D12 | A szerverválasztó csak akkor látszik, ha 1-nél több publikus szerver van | VÉGLEGES | egy szervernél csak a logó |
| D13 | A szerver által megadott háttérkép, blur/sötétítés állítható | VÉGLEGES | |
| D14 | Szerverváltáskor a dizájn (háttér, indítás gomb, extra gombok) változik | VÉGLEGES | |
| D15 | Bal alul 3D skin, jobbra/közép felé nézve, sétáló pózban, nametaggel | VÉGLEGES | |
| D16 | A skin forgatható egérrel | VÉGLEGES | |
| D17 | Beállítások: fogaskerék ikon, kártyás/blokkos elrendezés | VÉGLEGES | |
| D18 | Memória csúszka, a gép szabad memóriájához igazodva | VÉGLEGES | |
| D19 | Világos és sötét téma, szerverenként kötelező mindkettő | VÉGLEGES | |
| D20 | Role-alapú admin elemek (ban, HWID ban), sima felhasználónak rejtve | VÉGLEGES | |
| D21 | Minden gombra teljes interakciós állapotsor | VÉGLEGES | részletezve 8. fejezet |
| D22 | A launcher frissíthető legyen, kis változás ne igényeljen teljes újratelepítést | VÉGLEGES | |

### 3.3 Harmadik kör: technológia és ablak

| # | Döntés | Státusz | Megjegyzés |
|---|---|---|---|
| D23 | **Nem** HTML/beágyazott böngésző; gyors, natív launcher kell | VÉGLEGES | a repóban Qt6 C++ (2. fejezet) |
| D24 | A programozó nyelvet a kódoló AI választja meg | VÉGLEGES | a GUI-specifikáció nyelvfüggetlen, a 2. fejezet szerint Qt6 a cél |
| D25 | Alapból **16:9-es, kisebb** ablak | VÉGLEGES | |
| D26 | Az ablak **méretezhető és reaktív**; kis (480p) és nagy kijelzőn is jó | VÉGLEGES | |
| D27 | "Modern" szót tilos a kódoló promptban használni; helyette konkrét leírás | VÉGLEGES | ez a dokumentum így is tesz |
| D28 | Többmonitoros kezelés: a jó kijelzőn nyíljon, ne lógjon ki | VÉGLEGES | |
| D29 | A legutóbbi pozíció/méret megjegyzése, de legalább pár pixel maradjon látható | VÉGLEGES | |
| D30 | Windows 10/11 a fő cél; a natív ablakkezelést kell használni | VÉGLEGES | |

### 3.4 Negyedik kör: véglegesítés

| # | Döntés | Státusz | Megjegyzés |
|---|---|---|---|
| D31 | **Egyedi, keret nélküli ablak**, amely hasonlít a Windows-hoz, de nem másolja | VÉGLEGES | D31 pontosítja D30-at |
| D32 | A minimalizálás/maximalizálás/bezárás gombok kicsit kisebbek, de könnyen használhatók | VÉGLEGES | |
| D33 | Az adaptív méretezés csak **első megnyitáskor** érvényesüljön, ne írja felül a felhasználót | VÉGLEGES | |
| D34 | Regisztrációnál a "név" = teljes név, kell | VÉGLEGES | backend mező hiányzik |
| D35 | A felhasználónév nem feltétlenül Minecraft név, de utalni kell rá, hogy az | VÉGLEGES | D8-at pontosítja: a mező sima felhasználónév, kicsi magyarázattal |
| D36 | E-mail kötelező, érvényesség-ellenőrzéssel, temp-mail szűréssel | VÉGLEGES | backend mező hiányzik |
| D37 | Jelszó: min. 8 karakter + nagybetű + szám; a speciális/12+ erősebb szint | VÉGLEGES | a korábbi "max erősség kötelező" hiba megszűnik |
| D38 | Jelszóerősség **lokálisan** számolódik, csak regisztrációkor megy a szerverre | VÉGLEGES | |
| D39 | Bejelentkezés: felhasználónév **vagy** e-mail is elfogadott | VÉGLEGES | backend csak username-et ismer ma |
| D40 | Jelszó megerősítés (jelszó újra) kötelező | VÉGLEGES | |
| D41 | Az elrendezés bővíthető legyen; szerverenként eltérő is lehessen | VÉGLEGES | |
| D42 | Az indítás gomb később animált textúrát kaphat, külön kóddal | VÉGLEGES | a gomb legyen cserélhető komponens |
| D43 | Az első dizájn viszonylag egyszerű, de szép és használható | VÉGLEGES | |
| D44 | Az "ötállapotos" gomb-modell: ha szakmailag így hívják, használjuk, de kutatva | VÉGLEGES | 8. fejezet |

---

## 4. Alapelvek és nem-célok (végleges)

1. **Egy fő művelet:** a felületen egyetlen hangsúlyos akció van, az indítás.
   Minden más másodlagos.
2. **A játékos nem lát technikát.** Log, Java út, backend cím, memória GB csak
   lenyitható/beállításokban jelenik meg.
3. **Szerver-központúság:** a felület identitását a kiválasztott szerver adja
   (logó, háttér, téma, indítás gomb, extra gombok). A launcher saját arca
   semleges keret, amely ezt hordozza.
4. **Kiszámítható viselkedés:** minden interaktív elem ugyanazt az állapotgépet
   követi (8. fejezet). Nincs "meglepetés" hover.
5. **Gyors indulás:** az első festés előtt nincs hálózati várakozás; a
   bejelentkező képernyő azonnal látszik, a session-ellenőrzés a háttérben fut.
6. **Méretezhetőség:** a layout 480p-től 4K-ig, 100–200% DPI-n olvasható.
7. **Adatvezérelt téma:** a szerver témája konfiguráció, nem kód. Új szerver
   ne igényeljen újrafordítást.

**Nem cél:** általános launcher, modpack böngésző, szerverlista, chat, bolt a
launcherben (a bolt link lehet, de a felület nem az).

---

## 5. Ablak: keret, méret, monitorok, DPI

Ez a fejezet a D23–D33 döntéseket bontja ki. A cél: olyan ablak, amely
**natívan viselkedik** (snap, átméretezés, animációk), de a felület saját,
kompakt címsávot rajzol.

### 5.1 Ablakstílus

- **Egyedi, keret nélküli ablak.** Nincs natív címsor, nincs natív szegély
  rajzolva, de a natív ablakstílus-jelzők megmaradnak, hogy a Windows
  ablakkezelője (DWM) továbbra is sajátjaként kezelje az ablakot.
- **Két megvalósítási út létezik; a B út a javasolt:**

  | | A út | B út (javasolt) |
  |---|---|---|
  | Stílus | `Qt::FramelessWindowHint` | natív `WS_THICKFRAME | WS_CAPTION` megtartva |
  | Nem-kliens terület | nincs | `WM_NCCALCSIZE`-sel 0-ra vágva |
  | Átméretezés | saját hit-test + `startSystemResize()` | natív, DWM kezeli |
  | Maximalizálás animáció | elmaradhat | natív |
  | Snap (Aero Snap) | részben | natív |
  | Kockázat | eltérő viselkedés verziók között | bonyolultabb, de kiszámíthatóbb |

  A B út az, amit a Microsoft "custom frame" néven ír le: az ablak megtartja a
  `WS_THICKFRAME`/`WS_CAPTION` stílust, a `WM_NCCALCSIZE` üzenetben pedig a
  nem-kliens területet nullára állítjuk, így a kliens terület az egész ablak.
  Ettől a DWM továbbra is biztosítja a natív átméretezést, a snap-et és a
  maximalizálási animációt.

- **Windows 11 sarokkerekítés:** a DWM attribútummal kérhető
  (`DWMWA_WINDOW_CORNER_PREFERENCE` = `DWMWCP_ROUND`). A felület saját
  lekerekítése (lásd 6.6) ehhez igazodjon, hogy ne legyen "dupla sarok".
- **Világos/sötét rendszerjelzés:** nem követjük automatikusan a rendszert; a
  launcher témáját a szerver + a felhasználó választása adja (D19). A
  rendszerszintű sötét mód csak a natív felületeket (pl. fájlválasztó) érinti.

### 5.2 Címsáv (saját rajzolt)

- Magasság: **32 logikai pixel** 100%-os skálán (a Windows 32 px-es címsávjánál
  "picikét kisebb" érzet: vizuálisan alacsonyabb, mert nincs ikon és cím
  balra, csak a márkanév/üres terület és a három gomb jobbra).
- A teljes címsáv húzható, **kivéve** a gombokat és minden interaktív elemet,
  valamint a gombok körüli 8 lp-es biztonsági sávot.
- Dupla kattintás a címsávon: maximalizál / visszaállít (natív viselkedés).
- Jobb klikk a címsávon: a rendszer ablakmenüje (mozgatás, méret, bezárás) –
  ezt a `WM_NCRBUTTONUP` + `TrackPopupMenu` adja; ha ez nem megy, a menü
  elhagyható, de akkor dokumentálni kell.

**Vezérlőgombok (jobbról balra):** bezárás, maximalizál/visszaállít,
minimalizál.

| Tulajdonság | Érték |
|---|---|
| Vizuális méret | 44 × 32 lp |
| Kattintható terület | a teljes 44 × 32 (nem kisebb) |
| Ikon méret | 10 × 10 lp (vonalvastagság 1 lp) |
| Ikon pozíció | vízszintesen és függőlegesen középen |
| Bezárás hover | `#C42B1C` háttér, fehér ikon (a Windows konvenció szerint) |
| Többi hover | surface-3 háttér, text-primary ikon |
| Nyomva tartva | a hover háttér 12%-kal sötétebb |

> A bezárás gomb piros hoverje **szándékos kivétel** az egyszínű akcentus
> alól: ez a Windows-on megszokott, egyértelmű "ez bezár" jelzés, és nem
> versenyezik a fő akcióval, mert csak hover alatt látszik.

### 5.3 Átméretezés és minimális méret

- Átméretezési sáv: **6 lp** az ablak szélén, **10 lp** a sarkokon (a látható
  keret 1 lp, a maradék láthatatlan hit-terület).
- Abszolút minimum: **480 × 300 lp**. Ez alatt a felület nem használható, ezért
  a `WM_GETMINMAXINFO`-ban és a Qt oldalon is érvényesíteni kell.
- A minimum azért ilyen alacsony, mert a Windows 11 snap layout a Microsoft
  ajánlása szerint akkor működik jól minden képernyőn, ha az ablak minimum
  szélessége legfeljebb 500 effective pixel; 330 alatt még jobb. A kompakt
  tier (6.4) kezeli a szűk méretet.

> **Fontos:** ha a minimum 720 lp lenne, a 1080p képernyő negyed-snap zónája
> (960 × 520) még beleférne, de a 768p-es gépeken a negyed zóna (~683 × 384)
> már nem. Ezért a minimum 480 × 300.

### 5.4 Első megnyitás (csak egyszer)

- Ha nincs mentett geometria: **16:9**, alapméret **1024 × 576 lp**.
- A célmonitor a kurzor alatti monitor (`QGuiApplication::screenAt(QCursor::pos())`),
  ha az értelmezhetetlen, akkor az elsődleges monitor.
- A méret a monitor **használható** területéhez igazodik
  (`QScreen::availableGeometry()` – tálca és dokkolt sávok nélkül):
  - ha az 1024 × 576 nem fér el, a méret a használható terület 90%-ára csökken,
    a 16:9 arány megtartásával;
  - ha így a szélesség 480 alá vagy a magasság 300 alá esne, akkor a
    használható terület 100%-a, de legfeljebb a minimum;
  - soha nem nagyobb, mint a használható terület.
- Középre igazítás a használható területen belül.
- **Ez az adaptivitás csak az első megnyitáskor fut le.** Utána a mentett
  geometria érvényes (5.5).

### 5.5 Mentett geometria és a "ne lógjon ki" szabály

- Mentés: `QWidget::saveGeometry()` bájttömbje a `launcher.json`-ba
  (a meglévő `SettingsStore` mintájára), plusz a monitor azonosítója
  (a `QScreen::name()` és a geometriája), hogy a többmonitoros visszaállítás
  kiszámítható legyen.
- Betöltés: `restoreGeometry()` – a Qt dokumentáció szerint a képernyőn kívüli
  geometriát magától a használható területre igazítja. **Ez nem elég**, mert a
  Qt csak a "teljesen kívül" esetet kezeli; ezért saját ellenőrzés is kell.

**Saját ellenőrzés betöltés után (kötelező):**

1. Vedd a mentett téglalapot.
2. Ha a mentett monitor már nem létezik, válaszd a legközelebbit
   (`QGuiApplication::screenAt()` a középpontra; ha nincs, az elsődleges).
3. A téglalapot vágd a monitor `availableGeometry()`-jéhez úgy, hogy
   **legalább 160 × 48 lp** látható maradjon a címsávból (ez a "fogantyú",
   amivel vissza lehet húzni). Ez a gyakorlatban azt jelenti: a felső él ne
   legyen a munkaterület felső éle felett, és a bal él ne legyen 160 lp-nél
   jobban kint.
4. Ha a vágás után a méret a minimum alá esne, állítsd a minimumra.
5. Ha a mentett állapot maximalizált volt, maximalizáltan nyíljon, de csak az
   aktuális monitoron.

> A 160 × 48 lp érték nem esztétikai, hanem használhatósági: ekkora látható
> felületből a címsáv megfogható, és az ablak visszahúzható. A 2. fejezet
> "legalább pár pixel" kérése ennél szigorúbb, mert pár pixel nem elég a
> visszahúzáshoz.

Több monitor esetén a vágás **mindig arra a monitorra** történik, amelyik a
mentett téglalap legnagyobb részét tartalmazza, nem arra, ahol a kurzor van.

### 5.6 DPI és skálázás

- Cél: **Per-Monitor DPI Awareness V2** (`DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2`),
  hogy két különböző skálázású monitor között áthúzva se legyen elmosott vagy
  túl nagy a felület.
- A Qt 6 a nagy DPI-t alapból kezeli; a `WM_DPICHANGED` üzenetben a javasolt
  téglalapot kell alkalmazni (a Windows adja a `lParam`-ban), nem sajátot
  számolni.
- **Minden méret logikai pixelben (lp)** értendő. A specifikációban szereplő
  számok 100%-os skálán értendők, és a DPI-skálázás automatikus.
- **Ellenőrizni kell** (nem feltételezni), hogy a QSS-ben megadott `px`
  értékek a DPI-skálázással együtt nőnek-e. Ha nem, akkor indításkor egy
  `devicePixelRatio`-ból számolt skálafaktort kell a stylesheet elé injektálni
  (pl. `font-size: {12*scale}px`), nem szabad a kódban szétszórni a
  szorzásokat.
- 200%-on a 32 lp címsáv 64 device pixel lesz; ez helyes, nem kell "kisebbre"
  venni.
- A betűméreteket a 6.5 szerinti skála adja; a QSS-ben **nincs** fix
  `font-family` a teljes fára, csak a tokenekben definiált stack.

### 5.7 Snap layout és a natív nem-kliens üzenetek

A Windows 11 akkor mutatja a snap layout menüt a maximalizálás gomb felett, ha
az ablak `WM_NCHITTEST`-re `HTMAXBUTTON`-t ad vissza a gomb területén. Ez a
launcher natív (`QWidget` + `nativeEvent`) ablakánál működik, mert nincs
beágyazott webview gyerekablak, amely elkapná az üzenetet.

Kötelező üzenetkezelés (`nativeEvent`, `"windows_generic_MSG"`):

| Üzenet | Válasz |
|---|---|
| `WM_NCHITTEST` | gombok területén `HTMINBUTTON` / `HTMAXBUTTON` / `HTCLOSE`; szegélyen `HTLEFT`/`HTRIGHT`/`HTTOP`/`HTBOTTOM` + sarkok; címsávon `HTCAPTION`; egyébként `HTCLIENT` |
| `WM_NCCALCSIZE` | a nem-kliens terület 0 (B út) |
| `WM_GETMINMAXINFO` | `ptMinTrackSize` = 480 × 300 lp device pixelben; maximalizált méret a monitor munkaterülete |
| `WM_DPICHANGED` | a `lParam`-ban adott `RECT` alkalmazása |
| `WM_NCLBUTTONDBLCLK` | `HTCAPTION`-on maximalizál/visszaállít |

> **Tesztelendő, nem feltételezendő:** hogy a `HTMAXBUTTON` visszaadása a
> Qt 6.6 `QWidget` ablakán ténylegesen megjeleníti-e a snap menüt. Ha nem,
> a tartalék a `QWindow::startSystemResize()`/`startSystemMove()` (Qt 5.15+
> API) a saját hit-testtel, és akkor a snap menü elhagyható, de ezt a
> felhasználónak jelezni kell.

---

## 6. Vizuális alapok (design tokenek)

A tokenek nevesítettek, és a QSS-ben (vagy theme JSON-ban) **csak ezekből** a
tokenekből szabad értéket venni. Új szín nincs. Ez azért fontos, mert a
szerverenkénti téma így adatvezérelt marad, és a világos/sötét váltás nem
igényel újrarajzolást.

### 6.1 Hangulat, amit a tokenek kódolnak

- **Alap:** elmosott, sötétített/világosított Minecraft háttér, amelyen
  félig átlátszó, enyhén emelt felületek ülnek.
- **Nem:** neon, glow, színátmenetes szöveg, szikra ikonok, pulzáló pöttyök,
  lebegő gradiens foltok, badge-ek a cím mellett.
- **Forma:** visszafogott lekerekítés (6–10 lp), 1 lp hajszálvonal, a mélységet
  a háttér elmosása és a felületek finom fényességi lépcsője adja – nem
  árnyék.
- **Akcentus:** egyetlen telített szín (zöld), kizárólag a fő akcióra,
  fókuszra és kiválasztásra. Hiba = vörös, figyelmeztetés = borostyán, csak
  állapotjelzésre.

### 6.2 Sötét téma (alapértelmezett)

| Token | Érték | Használat | Kontraszt (mérve) |
|---|---|---|---|
| `bg-base` | `#12151A` | ablak alap, legalsó réteg | – |
| `surface-1` | `#191D24` | kártya, panel | – |
| `surface-2` | `#232830` | bemenet, lista, lenyitható fej | – |
| `surface-3` | `#2A3038` | hover háttér, kiemelt sor | – |
| `border-hairline` | `#2F3540` | elválasztó, kártya keret | 1.4:1 (dekoratív) |
| `border-control` | `#6E7888` | bemenet kerete (nem dekoratív) | 3.8:1 a surface-1-en |
| `text-primary` | `#E8ECF2` | fő szöveg | 15.4:1 a bg-base-en |
| `text-secondary` | `#A7B0BD` | másodlagos szöveg | 8.4:1 a bg-base-en |
| `text-muted` | `#8A94A2` | súgó, helyőrző | 5.5:1 a surface-1-en |
| `text-disabled` | `#5B6472` | letiltott | 3.1:1 (nem kell AA) |
| `accent` | `#63BD92` | akcentus **szövegként**, fókuszgyűrű, aktív jelzés | 8.0:1 a bg-base-en |
| `accent-fill` | `#276B4C` | akcentus **háttérként** (gomb) | fehér szöveggel 6.4:1 |
| `accent-fill-hover` | `#2E7B58` | gomb hover | fehér szöveggel 5.1:1 |
| `accent-fill-pressed` | `#245C43` | gomb nyomva | fehér szöveggel 7.8:1 |
| `on-accent` | `#FFFFFF` | szöveg az akcentus háttéren | 6.4:1 |
| `danger` | `#D9736A` | hiba szöveg/ikon | 5.8:1 a bg-base-en |
| `danger-fill` | `#A83A32` | destruktív gomb | fehérrel 6.3:1 |
| `warning` | `#D8B24A` | figyelmeztetés | 9.1:1 a bg-base-en |
| `success` | `#63BD92` | siker = accent (nincs külön zöld) | 8.0:1 |
| `scrim` | `rgba(18,21,26,0.72)` | tartalom a háttérkép felett | fehér szöveggel 10.6:1 |

> **Miért nem `#3F8F6E` a gomb színe?** Mert azon a fehér szöveg csak 3.9:1,
> ami a WCAG AA 4.5:1 küszöb alatt van. A jelenlegi `launcher.qss` akcentusa
> `#3F8F6E`; a specifikáció ezt gombra `#276B4C`-re váltja (fehér szöveggel
> 6.4:1), szövegként pedig `#63BD92`-re (8.0:1). A váltás oka kizárólag az
> olvashatóság, nem esztétika.

### 6.3 Világos téma

| Token | Érték | Használat | Kontraszt |
|---|---|---|---|
| `bg-base` | `#F4F6F8` | ablak alap | – |
| `surface-1` | `#FFFFFF` | kártya, panel | – |
| `surface-2` | `#EDF0F4` | bemenet, lista | – |
| `surface-3` | `#E4E9EF` | hover háttér | – |
| `border-hairline` | `#DDE2E8` | elválasztó | 1.3:1 (dekoratív) |
| `border-control` | `#6E7A88` | bemenet kerete | 3.8:1 a surface-2-n |
| `text-primary` | `#16191F` | fő szöveg | 16.3:1 a bg-base-en |
| `text-secondary` | `#4A5460` | másodlagos | 7.1:1 a bg-base-en |
| `text-muted` | `#5F6B78` | súgó, helyőrző | 4.8:1 a surface-2-n |
| `text-disabled` | `#9AA4B0` | letiltott | 2.5:1 |
| `accent` | `#1F5F43` | akcentus szövegként, fókusz | 7.6:1 a surface-1-en |
| `accent-fill` | `#276B4C` | akcentus háttérként | fehérrel 6.4:1 |
| `accent-fill-hover` | `#225B40` | hover | fehérrel 8.0:1 |
| `accent-fill-pressed` | `#1B4B34` | nyomva | fehérrel 9.6:1 |
| `on-accent` | `#FFFFFF` | akcentuson | 6.4:1 |
| `danger` | `#9C332C` | hiba | 7.2:1 |
| `danger-fill` | `#A83A32` | destruktív gomb | fehérrel 6.3:1 |
| `warning` | `#6B4E08` | figyelmeztetés | 7.7:1 |
| `scrim` | `rgba(244,246,248,0.25)` | tartalom a háttérkép felett | `text-primary`-val 16:1 |
| `overlay-veil` | `rgba(244,246,248,0.58)` | overlay alatti fátyol | – |
| `glass-panel` | `rgba(255,255,255,0.87)` | overlay kártya | `text-primary`-val 14:1 |

> A világos téma **nem** a sötét "inverze". A háttérkép ugyanaz az elmosott
> Minecraft kép, csak világos scrimmel; a felületek fehérek, a szöveg sötét.
> Ezért a szervernek a világos témában is ugyanazt a háttérképet kell adnia,
> csak a scrim és a felületek színe változik. Ha a szerver nem ad képet, a
> világos téma saját nappali pixel-art tájképet rajzol (ég, felhők, dombok,
> fű), hogy a háttér ne tűnjön el a fehér scrim alatt; a sötét téma esti
> tájképet használ.
>
> A hub `scrim`-je világos módban szándékosan nagyon halvány (25%), hogy a
> nappali pixel-art látsszon; a beállítások/hírek overlay saját, erősebb
> `overlay-veil`-t (58%) kap, hogy a kártya alatt legyen olvasható padló. A
> `HubBackdrop` világos vignettje is halvány (alpha 36), a sötét marad 110.

### 6.4 Layout háló és tier-ek

Ablak belső margó (a címsáv alatt): **24 lp** minden oldalon, kivéve a
háttérkép réteget, amely teljes felületű.

**Rögzített sarkok (mindhárom tier-ben ugyanaz a logika):**

| Sarok | Elem | Igazítás |
|---|---|---|
| bal felső | szerver logó/banner | balra, fentre, 24 lp margó |
| bal felső, alatta | szerverválasztó (ha >1 szerver) | balra, a logó alatt 12 lp-vel |
| bal alsó | 3D skin + nametag | balra, alulra, 24 lp margó |
| közép alsó | indítás gomb | vízszintesen középre, alulra 24 lp |
| jobb felső | beállítások + extra gombok | jobbra, fentre, 24 lp margó |

**Tier-ek (a szélesség dönt, nem az eszköz):**

| Tier | Szélesség | Viselkedés |
|---|---|---|
| **Compact** | < 720 lp | A skin kisebb (96 lp), a nametag a skin alatt; a szerverválasztó a logó alatt teljes szélességben; az extra gombok ikonná válnak, tooltippel; az indítás gomb legalább 200 lp széles, de maximum a szélesség 60%-a |
| **Regular** | 720–1199 lp | Alap elrendezés: skin 140 lp, indítás gomb 280 lp, a jobb felső gombok ikon + felirat |
| **Wide** | ≥ 1200 lp | A skin 180 lp, az indítás gomb 320 lp; a jobb felső sávban a gombok felirattal; a háttérkép nagyobb felületet kap, de a tartalom nem nyúlik szét (max. 1600 lp tartalmi szélesség, középre igazítva) |

> **Miért fix sarkok?** Mert a felhasználó így írta le a felületet ("bal felső",
> "bal alsó", "közép alul", "jobb felső"), és mert ez a játékos számára
> kiszámítható: a skin mindig ott van, ahol volt. A tier-ek csak a méreteket és
> a feliratok láthatóságát változtatják, a pozíciókat nem.

### 6.5 Tipográfia

- **Betűstack:** `Segoe UI Variable`, `Segoe UI`, `Inter`, `system-ui`,
  `sans-serif`. (Windows 11-en a Segoe UI Variable az alap; Windows 10-en a
  Segoe UI. A felhasználó kérése: "viszonylag szép, de egyszerű fehér" – ez a
  stack ezt adja, és nincs külön letöltendő betű.)
- **Nincs display/brand betű.** A szerver logója kép, nem betű.
- Skála (100%-os skálán):

| Token | Méret / súly | Használat |
|---|---|---|
| `type-display` | 28 / 600 | üdvözlő cím a belépő képernyőn |
| `type-h1` | 22 / 600 | oldalcím (beállítások) |
| `type-h2` | 15 / 600 | kártyacím |
| `type-body` | 13 / 400 | általános szöveg, bemenet |
| `type-small` | 12 / 400 | súgó, másodlagos |
| `type-caption` | 11 / 400 | magyarázó felirat, nametag alatt |
| `type-button` | 14 / 600 | gomb felirat |

- Sortáv: 1.45 a body-nál, 1.3 a címeknél.
- Betűszín: mindig a fenti tokenek közül; a gomb felirata `on-accent`.
- **Nagyítás:** a QSS-ben a méretek `px`-ben, de a DPI-skálázás miatt (5.6)
  ellenőrizni kell, hogy a Qt a logikai pixelt használja. Ha nem, a skálafaktor
  injektálásával kell megoldani, nem külön betűméret-táblával.

### 6.6 Forma, térköz, mozgás

| Token | Érték | Használat |
|---|---|---|
| `radius-sm` | 6 lp | bemenet, kis gomb, chip |
| `radius-md` | 10 lp | kártya, panel, legördülő |
| `radius-lg` | 14 lp | modális ablak |
| `radius-pill` | 999 lp | csak a nametag és a státusz chip |
| `space-1` | 4 lp | ikon–szöveg |
| `space-2` | 8 lp | szoros csoport |
| `space-3` | 12 lp | mezők között |
| `space-4` | 16 lp | kártyán belül |
| `space-5` | 24 lp | ablak margó, kártyák között |
| `space-6` | 32 lp | szekciók között |
| `stroke` | 1 lp | hajszálvonal |
| `focus-ring` | 2 lp | fókuszgyűrű, 2 lp offset |
| `dur-fast` | 90 ms | hover, színváltás |
| `dur-base` | 160 ms | lenyitás, oldalváltás |
| `dur-slow` | 240 ms | modális megjelenés |
| `ease-standard` | `cubic-bezier(0.2, 0, 0, 1)` | minden alap animáció |
| `ease-out` | `cubic-bezier(0, 0, 0.2, 1)` | megjelenés |

- **Árnyék nincs.** A mélységet a felület fényessége, a hajszálvonal és a
  háttér elmosása adja. Egyetlen kivétel: a modális ablak alatt egy
  `scrim` réteg (nem árnyék).
- **Gradiens nincs** szövegen vagy gombon. A háttérkép maga lehet színes.
- **Animáció:** csak állapotváltásra (hover, nyomás, nyitás/zárás). Nincs
  "belépő" animáció a főképernyőn, nincs parallax, nincs folyamatos mozgás.
  A 3D skin az egyetlen folyamatos animáció, és az is a játék karakteré.
- **Megvalósított átmenetek:** minden menüváltás (auth ↔ hub) és téma-váltás
  pillanatkép-alapú crossfade (200 ms, illetve 220 ms); az overlay nyitás
  140 ms `OutCubic`, zárás 120 ms `InCubic`. A záró fade után az overlay
  tényleg eltűnik, de egy generáció-számláló (`m_overlayFadeToken`) megvédi
  a közben újranyitott panelt. Csökkentett mozgásnál minden átmenet azonnali.
- **Globális méret:** a `uiScale` a teljes felületre hat (betűk, vezérlők,
  kártyák, skin stage). A Megjelenés kártyán állítható 100–200% között, alap
  150%; a tényleges tényező `percent / 150.0`, a widgetek 150%-on az eredeti
  méretüket tartják. Az érték `launcher.json`-ba kerül (`ui_scale_percent`),
  és a csúszka húzása közben is mentődik. A dampelt átmenet a 6.7-es
  csökkentett mozgás kapcsolóval kikapcsolható.

### 6.7 Hozzáférés (a tokenek mellékterméke)

- Minden szöveg kontrasztja ≥ 4.5:1 a saját hátterén, kivéve a letiltott
  állapotot (3:1) és a dekoratív hajszálvonalat.
- A fókusz **mindig látható**: 2 lp `accent` gyűrű, 2 lp offset, a komponens
  körül. Fókusz nem tűnhet el hover alatt sem.
- A szín nem hordoz egyedüli jelentést: a hiba mellett ikon és szöveg is van,
  a kiválasztott szerver mellett pipa ikon.
- A mozgás kikapcsolható. A `dur-*` értékek 0-ra esnek, a 3D skin előnézet
  pedig megáll: nincs séta-fázis, nincs elengedés utáni tehetetlenség és nincs
  késleltetett visszatérés. A kézi húzás továbbra is működik, mert az közvetlen
  manipuláció, nem önműködő animáció.
- A kapcsoló a Beállítások → Megjelenés kártyán van ("Csökkentett mozgás").
  Amíg a játékos nem nyúl hozzá, a launcher a **rendszer** beállítását követi
  (`SPI_GETCLIENTAREAANIMATION`; a `QStyleHints::showIsFullScreen` nem erre
  való), és ezt minden indításkor újraolvassa. Egy kattintás után a döntés
  `launcher.json`-ba kerül (`reduced_motion`) és a következő indításkor is
  érvényes. A kulcs csak akkor íródik ki, ha már van konkrét választás.
- A `SkinEditOverlay` előnézete ugyanezt a beállítást kapja, hogy a szerkesztő
  mögött se sétáljon a karakter.

---

## 7. Képernyők

A felületnek **három** képernyőcsaládja van: belépő (auth), főképernyő
(hub), beállítások (overlay). A hub-on belül nincs több oldal – ez a legfontosabb
eltérés a mai repótól, ahol sidebar-os többoldalas shell van. A beállítások
nem oldal, hanem a hub fölötti overlay, mert a játékos ne veszítse el a
kontextust (a szervert és az indítást).

> **FELÜLÍRVA:** a mai `MainWindow` sidebar + 4 oldal (Játék, Fiók,
> Beállítások, Eszközök) felépítése. Az új elrendezés szándékosan nem oldalakra
> bontja a hub-ot: a főképernyő egyetlen kompozíció, a beállítások pedig
> fölötte nyílnak.

### 7.1 Belépő képernyő (auth)

#### Cél
Az első indítás élménye: üdvözlés, majd bejelentkezés vagy regisztráció.
Nem szabad a hub-ra dobni a felhasználót, mert ott nincs mit tennie.

#### Elrendezés

```
┌──────────────────────────────────────────────────────────────┐
│  (saját címsáv: 32 lp, jobb oldalon 3 vezérlőgomb)           │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│   [elmosott Minecraft háttér + scrim, teljes felület]        │
│                                                              │
│                    ┌────────────────────────┐                │
│                    │  Üdvözöllek            │  ← type-display│
│                    │  <szerver neve vagy    │  ← text-secondary
│                    │   launcher név>        │                │
│                    │                        │                │
│                    │  [ Felhasználónév vagy │                │
│                    │    e-mail            ] │                │
│                    │  [ Jelszó      Mutat ] │                │
│                    │                        │                │
│                    │  [   Bejelentkezés   ] │ ← accent-fill  │
│                    │                        │                │
│                    │  Még nincs fiókod?     │                │
│                    │  Regisztrálj           │ ← link         │
│                    └────────────────────────┘                │
│                       480 lp széles kártya                   │
│                                                              │
│  bal alsó: verzió       jobb alsó: ⚙ Beállítások           │
└──────────────────────────────────────────────────────────────┘
```

- A lábléc jobb alsó sarkában **két azonos 36 × 36 lp-es doboz** van: a
  nap/hold téma-váltó és a **fogaskerék**. Mindkettő `surface-1` 88%, 1 lp
  border, `radius-md`, monokróm QPainter-ikon (nincs emoji), így mindkét
  témában kontrasztos. Első indításkor és offline módban a fogaskerék az
  egyetlen út a backend URL-hez és az offline kapcsolóhoz, ezért a belépő
  képernyőn is kötelező; a téma-váltó ugyanazt a gombot használja, mint a hub
  jobb felső sarka.

- A kártya **480 lp** széles, középen, függőlegesen is középen (a címsáv
  alatti területen). A `uiScale` (6.6) a kártyát is skálázza: 1600×950-nél
  ~593 lp, a belső margók arányosan nőnek.
- Compact tierben (< 720 lp): a kártya a szélesség - 48 lp, minimum 320 lp.
- A kártya magassága a **látható űrlap** magasságát követi, nem a magasabb
  regisztrációs oldalét; a felesleges hely a kártyán kívülre kerül, nem
  nyújtja szét a mezőket. A regisztrációs űrlap a kártyán belül görgethető
  (nincs vízszintes görgetés, a függőleges csak akkor jelenik meg, ha kell).
- A háttér ugyanaz a réteg, mint a hub-on: elmosott Minecraft kép + scrim.
  Ha van mentett szerver, annak a témája érvényes már itt is.
- **Nincs** külön "login oldal" és "register oldal" URL-szerű váltás: a kártya
  tartalma cserélődik, a kártya helye nem.

#### Bejelentkezés nézet

| Elem | Viselkedés |
|---|---|
| Cím | "Üdvözöllek" (type-display) |
| Alcím | a launcher/szerver neve (type-body, text-secondary) |
| Azonosító mező | címke: "Felhasználónév vagy e-mail"; autofocus az első megjelenéskor |
| Jelszó mező | címke: "Jelszó"; jobb szélén Mutat/Elrejt kapcsoló (lásd 7.1.1) |
| Elsődleges gomb | "Bejelentkezés", teljes szélesség, 44 lp magas |
| Váltó link | "Még nincs fiókod? **Regisztrálj**" – a "Regisztrálj" akcentus színű, aláhúzás csak hoverre |
| Hibasáv | a gomb **fölött**, a kártyán belül: ikon + szöveg, `danger` szín, `surface-2` háttér, 1 lp `danger` bal szegély |

**Validáció (kliensoldal, a kérés előtt):**

- üres azonosító → "Add meg a felhasználóneved vagy az e-mail címed."
- üres jelszó → "Add meg a jelszavad."
- nem üres, de a backend elutasítja → a backend üzenete magyarul, egyszerűen
  (a meglévő `FriendlyError` mintára).

**Fontos:** a bejelentkezés nem árulja el, hogy létezik-e a fiók. A hibaüzenet
egységes: "Hibás felhasználónév/e-mail vagy jelszó." Ez a backend
viselkedésével egyezik (a login időzítés is konstans a nem létező fióknál).

#### Regisztráció nézet

| # | Elem | Kötelező | Megjegyzés |
|---|---|---|---|
| 1 | Teljes név | igen | címke: "Név"; ez a felhasználó neve, nem publikus |
| 2 | Felhasználónév | igen | címke: "Felhasználónév"; alatta súgó: "Ez lesz a Minecraft neved is." |
| 3 | E-mail | igen | címke: "E-mail"; formai ellenőrzés + eldobható cím szűrés |
| 4 | Jelszó | igen | erősségmérő (7.1.2) |
| 5 | Jelszó újra | igen | egyezés-ellenőrzés, hiba a mező alatt |
| 6 | Alpha feltétel | nyitott | lásd Q6 (a webes regisztráción van ilyen checkbox) |

- A "Regisztráció" gomb a lista alatt, teljes szélesség.
- Alatta: "Már van fiókod? **Bejelentkezés**".
- A mezők sorrendje rögzített (1–5); a sorrend nem változik szerverenként.
- Mezőnkénti hibaüzenet a mező **alatt**, 12 lp távolsággal, `danger`
  színnel, és a mező kerete 1 lp `danger`-re vált. Az első hibás mező kap
  fókuszt beküldéskor.
- Beküldés közben a gomb loading állapotba kerül (8.3), a mezők letiltottak,
  de az értékük olvasható marad.

**Helyi ellenőrzések (küldés előtt):**

| Mező | Szabály | Hibaüzenet |
|---|---|---|
| Név | 2–64 karakter, nem csak szóköz | "Add meg a neved." |
| Felhasználónév | 3–16 karakter, `[A-Za-z0-9_]` | "3–16 karakter, csak betű, szám és aláhúzás." |
| E-mail | `név@domain.tld` alak, max 254 karakter | "Érvényes e-mail címet adj meg." |
| E-mail | eldobható szolgáltató | "Használj állandó e-mail címet." |
| Jelszó | ≥ 10 karakter, nagybetű, szám | "Legalább 10 karakter, egy nagybetű és egy szám." |
| Jelszó újra | egyezik | "A két jelszó nem egyezik." |

> **A felhasználónév 3–16 karakter**: ez a webes regisztráció szabálya
> (`register.js`). A backend `validUsername` 3–32-t enged és a `-` jelet is.
> A kliens a szigorúbbat használja, hogy a launcher és a web ugyanazt ígérje.
> Ezt a 12. fejezet Q4 kérdése eldönti.

#### 7.1.1 Jelszó megjelenítése (Mutat / Elrejt)

- A jelszó mező **jobb oldalán, a mezőn belül** egy néma ikon-gomb van: nyitott
  szem = látszik a jelszó, áthúzott szem = rejtett. Nem szöveg és nem emoji,
  mert a színes emoji nem követte a témát; a `Theme::eyeIcon()` monokróm
  QPainter-rajzot ad, 2× DPR-rel.
- A gomb 18 lp-es ikonja a mező belső margójában ül; a szöveg bal margója 30 lp,
  hogy ne fusson az ikon alá. A jelszómező szélessége megegyezik a
  felhasználónév mezőével, mind a belépő, mind a regisztráló űrlapon.
- Állapotok: alap (`text-secondary`), hover (`text-primary`), be/ki kapcsolt
  (`accent` szín). A `class="eye"` QSS szabály adja a formázást.
- Kattintásra a mező `password` ↔ `normal` módot vált, a kurzor helye
  megmarad, a fókusz a mezőn marad.
- A kapcsoló **nem** primary gomb, de a hover/pressed/checked állapotokat
  megkapja. Témaváltáskor a `AuthView::refreshChromeIcons()` újraszínezi.
- Billentyűzetről elérhető (Tab), és a képernyőolvasó számára
  "Jelszó megjelenítése" / "Jelszó elrejtése" címkét ad.

#### 7.1.2 Jelszóerősség (lokális)

A mérő a jelszó mező **alatt**, 8 lp távolsággal:

```
[■■■■■■□□]  Erősség: Megfelelő
✓ Legalább 10 karakter
✓ Tartalmaz nagybetűt
✓ Tartalmaz számot
✗ Legalább 12 karakter      ← csak a minimum teljesülése után jelenik meg
✗ Tartalmaz speciális karaktert
✗ Legalább 16 karakter
```

- **Hat szegmens.** A minimum három követelménye (10 karakter, nagybetű, szám)
  a kötelező; amíg ezek nem teljesülnek, a mérő csak ezeket mutatja. Amikor
  mind teljesül, jelennek meg az extra lépcsők: 12 karakter, speciális
  karakter, 16 karakter. Így a lista eleinte rövid, és nem ijeszti el a
  játékost.
- A szegmensek száma a teljesült követelmények száma (0–6). A 10 karakter
  teljesítése **+1 szegmenst** ad a korábbi ötös felosztáshoz képest.
- Címkék: 0–1 = "Túl rövid", 2 = "Gyenge", 3 = "Közepes", 4 = "Jó",
  5 = "Erős", 6 = "Kiváló".
- **A regisztrációhoz nem kell a maximális szint.** Az elfogadás feltétele a
  három minimum (10 karakter + nagybetű + szám). A mérő ettől függetlenül
  mutatja a többit; a 12/16 karakter és a speciális karakter opcionális.
- A kritériumlista élőben frissül gépelés közben, de **nincs hálózati kérés**
  (D38). A szerver csak a beküldött jelszót látja.
- A mérő színe: 0–2 pont `danger`, 3–4 pont `warning`, 5–6 pont `accent`.
  A szín mellett a szöveg is ott van, tehát nem csak szín hordozza az
  információt.
- **Pop animáció:** amikor egy követelmény teljesül, a "Erősség: …" felirat
  rövid, 120 ms-os méretnöveléssel jelzi (a `strengthLabel[pop="true"]` QSS
  szabály). Csökkentett mozgásnál ez elmarad.
- **Hibajelzés:** a mező csak `editingFinished`-kor vagy beküldéskor kap
  piros keretet/hibaüzenetet, gépelés közben nem. Ha egyetlen kötelező mező
  hiányzik, a finom `authNudge` sor utal rá; ha több, a nudge nem jelenik meg.
- Ha a mező üres, a mérő és a lista halvány (text-disabled), nem tűnik el,
  hogy ne "ugráljon" a layout.
- **Kész űrlap:** ha minden mező kitöltött és érvényes, a "Fiók létrehozása"
  gomb pipát kap és világosabb kitöltést (`registerButton[ready="true"]`), így
  látszik, hogy a beküldés végre fog menni.

#### Belépő képernyő állapotai

| Állapot | Mit lát a felhasználó |
|---|---|
| Alap | bejelentkezés nézet, üres mezők (kivéve az utolsó felhasználónév, ha mentett) |
| Session ellenőrzés | a kártya látszik, a gombok aktívak; a háttérben fut a token ellenőrzés; 400 ms után egy vékony, 2 lp-es megszakított sáv a kártya tetején |
| Bejelentkezés folyamatban | gomb loading, mezők letiltva, nincs dupla küldés |
| Sikeres | a kártya 160 ms alatt elhalványul, a hub beúszik (lásd 7.2) |
| Hiba | hibasáv a gomb fölött, a mezők aktívak, a jelszó mező kiürül, a fókusz a jelszó mezőn |
| Lejárt session | a hub helyett a belépő képernyő, egy semleges üzenettel: "A munkameneted lejárt. Jelentkezz be újra." |

> **Miért törlődik a jelszó hibánál?** Mert a jelszó mezőben maradt, esetleg
> elgépelt érték újrapróbálkozásnál félrevezető. A felhasználónév/e-mail marad.

### 7.2 Főképernyő (hub)

Ez a termék arca. Egyetlen kompozíció, öt rögzített sarokkal.

```
┌────────────────────────────────────────────────────────────────────┐
│ (címsáv 32 lp)                                        [_] [□] [X]  │
├────────────────────────────────────────────────────────────────────┤
│                                                                    │
│  ┌──────────────┐                              ┌────┐ ┌────┐       │
│  │ szerver      │                              │ ⚙  │ │ 🛒 │       │
│  │ banner/logó  │                              └────┘ └────┘       │
│  └──────────────┘                                                 │
│  ┌──────────────────┐                                             │
│  │ Szerver neve   ▾ │  ← csak ha >1 publikus szerver              │
│  └──────────────────┘                                             │
│                                                                    │
│                                                                    │
│              [elmosott háttérkép, scrim]                           │
│                                                                    │
│                                                                    │
│   ┌────────┐                                                       │
│   │  skin  │                                          (opcionális │
│   │  3D    │                                           extra      │
│   └────────┘                                           tartalom)  │
│     név                                                             │
│                                                                    │
│                        ┌──────────────────┐                        │
│                        │   JÁTÉK INDÍTÁSA │                        │
│                        └──────────────────┘                        │
└────────────────────────────────────────────────────────────────────┘
```

#### 7.2.1 Háttér réteg

- Sorrend alulról: (1) szerver háttérkép, kitöltve (cover), (2) elmosás
  (blur) a szerver konfigurációja szerint, (3) scrim a téma szerint,
  (4) opcionális vignette a szerver konfigurációja szerint.
- **Blur:** a szerver adhat 0–24 lp közötti értéket (alap: 16). A blur a kép
  rétegére megy, nem az egész ablakra, így a szöveg éles marad.
- **Scrim:** a téma adja (6.2/6.3). A szerver felülbírálhatja a scrim
  erősségét 0–100% között, de a szöveg kontrasztja nem eshet 4.5:1 alá; ha a
  konfiguráció ezt kérné, a launcher a minimumot kényszeríti, és a szerver
  konfigurációja figyelmeztetést kap a készítői felületen (későbbi task).
- **Kép nélküli szerver:** az alapértelmezett téma képe (világosban nappali
  tájkép, sötétben Deep Dark ihletésű), ugyanazzal a blur/scrim kezeléssel.
- **Betöltés:** a kép betöltése aszinkron; amíg nincs meg, a téma
  `bg-base` színe látszik, nincs villogás, nincs "üres fehér" pillanat.
- **Kép hiba:** ha a kép nem tölthető be, a tartalék háttér marad, és a
  beállításokban egy sor jelzi: "A szerver háttere nem tölthető be." (nem
  modális hiba).

#### 7.2.2 Bal felső: szerver banner + választó

- **Banner:** a szerver által megadott PNG (átlátszó háttérrel ajánlott).
  - Magasság: 48 lp (Regular), 40 lp (Compact), 56 lp (Wide).
  - A szélesség a kép aránya, maximum 320 lp; ha szélesebb, a kép a
    magassághoz igazodik és a jobb széle levágódik (nem nyúlik).
  - Ha nincs banner: a szerver neve `type-h2`-ként, text-primary színnel.
  - **Nem** kattintható (nem visz sehova); ez arculati elem.
- **Szerverválasztó:** közvetlenül a banner alatt, 12 lp távolsággal.
  - **Csak akkor jelenik meg, ha 1-nél több publikus szerver van** (D12).
    Egy szervernél a banner alatt nincs semmi, hogy ne legyen felesleges
    interaktív elem.
  - Megjelenés: `surface-1` háttér 88% átlátszatlansággal, 1 lp
    `border-hairline`, `radius-md`, 36 lp magas, bal oldalon a szerver
    ikonja/avatarja (20 lp), a név, jobb oldalon chevron.
  - Legnagyobb szélesség: 320 lp; a név túlcsordulásnál `…`-tal rövidül, a
    teljes név tooltipben.
  - A lista: `surface-2`, `radius-md`, 1 lp border, max. 6 sor, utána
    görgetés; minden sor 36 lp magas, bal oldalon a szerver ikonja, jobb
    oldalon pipa a kiválasztottnál.
  - Billentyűzet: Felfele/Le, Enter kiválaszt, Esc bezár. A lista a választó
    alatt nyílik, és nem lóg ki az ablakból (ha nem fér el, felfele nyílik).

#### 7.2.3 Jobb felső: téma-váltó, beállítások és extra gombok

- **Téma-váltó:** 36 × 36 lp, `surface-1` 88%, 1 lp border, `radius-md`,
  monokróm nap/hold ikon (20 lp). A nap a sötét, a hold a világos téma felé
  vált; tooltip "Világos mód" / "Sötét mód". Ugyanaz a doboz és ikon van a
  belépő/regisztráló lap jobb alsó sarkában is.
- **Beállítások gomb:** 36 × 36 lp, `surface-1` 88%, 1 lp border,
  `radius-md`, tömör fogaskerék ikon 20 lp. Tooltip: "Beállítások". A
  téma-váltó és a fogaskerék azonos méretű/stílusú, egymás mellett, 8 lp
  térközzel; a fogaskerék a sor jobb szélén van.
- **Extra gombok** (szerver-konfigurációból, pl. bolt, Discord, szabályzat,
  hírek):
  - Ugyanaz a 36 × 36 lp doboz, ikon + felirat (Regular/Wide) vagy csak ikon
    és tooltip (Compact).
  - Maximum **4** extra gomb fér el egy sorban a beállítások mellett; ha több
    van, az 5. egy "…" gomb mögé kerül, amely legördülő listát nyit.
    (Ez a korlát a vizuális rend miatt van, nem technikai.)
  - A sorrendet a szerver konfigurációja adja, a beállítások gomb mindig a
    legjobb oldali (utolsó) elem.
  - Csak `https://` címek nyithatók, és a megnyitás a rendszer böngészőjében
    történik; a launcherben nincs beágyazott böngésző (D23).
- **Értesítés jelzés:** ha egy extra gombhoz "új" jelzés tartozik (pl. hír),
  a gomb jobb felső sarkán 6 lp átmérőjű `accent` pötty. Ez **statikus**,
  nem pulzál.

#### 7.2.4 Bal alsó: 3D skin

- **Pozíció:** bal alsó sarok, a hub rácsmargója 12 lp, a skin "talpa" a margó
  vonalán. A `SkinView` stage 240 × 400 lp (a `uiScale`-lel skálázva), a
  karakter a stage aljára ül.
- **Nincs keret, nincs doboz, nincs háttér** – a karakter a háttér előtt
  lebeg (D15). Ez alól kivétel a hover: lásd alább.
- **Póz:** vanilla Java karakter, **sétáló (walking) animációs fázis**,
  a test a néző felé fordulva, a fej enyhén jobbra (a képernyő közepe felé)
  és **9°-kal felfelé** néz. A lábak a vanilla járás ívében, nem térdre
  hajlítva.
- **Animáció:** a vanilla járás ciklus lassított tempóban (kb. 1.6 s/ciklus),
  hogy nyugodt legyen; a karok a járással ellentétesen lengnek.
- **Vetítés:** a kamera 96 egységre van, hosszú fókusszal (`focal = height *
  2.4`). A mélység-előjel `kCameraDistance - z`, azaz a közelebbi oldal
  nagyobbodik; ez a korábbi fordított előjelű, deformáló vetítés javítása.
- **Második réteg:** a vanilla 1.8 outer layer arányosan 1.125× méretet kap
  (4 → 4.5, 8 → 9), nem additív felfújást; így a vékony karok/lábak nem
  híznak el, és a sapka/kabát a testen marad forgatás közben. A külső réteg
  saját mélységi bias-t kap, hogy ne villogjon a belsővel.
- **Nametag:** a fej tetejére horgonyozva, a karakterrel **együtt fordul és
  dől** (yaw szerinti összenyomás + max ±16° döntés, pitch szerinti
  rövidülés), így nem úszik el a fejtől. A háttér négyzetes, pixelpixeles
  keret; a szöveg kicsi, éles Consolas 2× nearest-neighbour felnagyítással.
  Minecraft font nem használható (licenc), ezért a pixel-hatást a méretezés
  adja. A plate mérete a felnagyított szöveghez igazodik, így a betűk nem
  lógnak ki a keretből.
- **Forgatás:** az egérrel a karakter körbeforgatható vízszintesen
  (bal-jobb), a függőleges tengely körül, maximum ±180°-ig (teljes kör).
  - A húzás a skinnen belül indul.
  - A forgatás sebessége: 0.35°/lp.
  - **Elengedés után a karakter nem pattan vissza**, ott marad, ahol
    elengedték (ez a felhasználó kérése: "lehessen körül forgatni").
  - Ha 3 másodpercig nincs interakció, lassan (1.2 s) visszaáll az alap
    szögbe. Ez alól kivétel, ha a felhasználó éppen fogja.
- **Hover:** a skin körül egy 1 lp `border-hairline` körvonal jelenik meg
  10 lp `radius-md`-vel, halványan, jelezve, hogy interaktív. Ez nem doboz,
  csak egy vékony körvonal.
- **Kurzor:** `grab` a skin fölött, `grabbing` húzás közben.
- **Kattintás (nem húzás):** megnyitja a fiók/skin panelt (7.2.5) – ez
  opcionális, lásd Q7.
- **Betöltés:** amíg a skin töltődik, egy semleges sziluett látszik (ugyanaz
  a póz, `surface-3` színnel), nem üres hely.
- **Hiba:** ha a skin nem tölthető be, a sziluett marad, és a fiókpanelen
  jelenik meg a hiba, nem a főképernyőn.

#### 7.2.5 Fiók/skin panel (opcionális, Q7)

A bal alsó skinre kattintva egy kis kártya nyílik a skin fölött:

- felhasználónév, "Fiók" cím,
- "Skin cseréje" gomb (a webes skinfeltöltőt nyitja a rendszer böngészőjében),
- "Kijelentkezés" gomb (megerősítéssel, ha van futó játék – lásd 7.3.4).

Ez a panel a beállítások "Fiók" kártyájának egy részhalmaza; a duplikáció
szándékos, mert a játékos a skinjétől várja ezt a műveletet.

**Megvalósított szerkesztő (2026-12-08):** a panel a 7.3-as overlay-minta
szerint nyílik (scrim, egy kártya, X, Esc). A kártya szélessége
`760 lp × uiScale`, a magassága a tartalomhoz igazodik (3× előnézet + gombsor +
állapotsor + mentett foglalatok + magyarázat), a rendelkezésre álló magassághoz
vágva. Az előnézet csak a maradék helyet kapja, ezért normál ablakméretben
nincs görgetősáv; rövid ablakban a kártya görget, az előnézet nem lóg ki.
A kártyát nem szabad a `QScrollArea` sizeHintjére bízni: az a saját
gyorsítótárazott értékére zsugorítja a kártyát, és az előnézet kilóg.

#### 7.2.6 Közép alsó: indítás gomb

- **Pozíció:** vízszintesen középre, alulra 24 lp margó.
- **Méret:** 280 × 56 lp (Regular), 200 × 48 lp (Compact), 320 × 60 lp (Wide).
- **Alap megjelenés:** `accent-fill` háttér, `on-accent` szöveg,
  `radius-md`, `type-button`, felirat: "JÁTÉK INDÍTÁSA".
- **Szerverenként testreszabható:** a szerver konfigurációja adhat
  - háttérszínt (a tokenek közül választva, vagy saját színt, amelyet a
    launcher kontraszt-ellenőriz),
  - szövegszínt,
  - feliratot,
  - opcionális textúrát/hátteret (később animált változat, D42).
- **A gomb egy komponens**, amelynek a "tartalma" cserélhető: szöveg, kép,
  animált textúra. A méret, a forma, az állapotgép és a viselkedés közös
  (8. fejezet); ez teszi lehetővé a későbbi külön animált változatot anélkül,
  hogy a felület többi része változna.
- **Állapotok:** a 8. fejezet teljes állapotgépe + a 8.4 szerinti
  folyamatjelzés (ellenőrzés → letöltés → indítás).

#### 7.2.7 Extra tartalom a főképernyőn (moduláris)

A felhasználó kérte, hogy a fő kijelzőre lehessen plusz tartalmat tenni, és
ezt később módosítani lehessen. A hely **a jobb oldal**, a beállítások sor
alatt, egy keskeny oszlopban (max. 320 lp széles):

- **Kártyák** (`surface-1` 88%, `radius-md`, 1 lp border, 16 lp belső margó):
  - "Szerver státusz": online játékosok száma (ha a backend adja),
  - "Hírek": a legutóbbi **első** hír cím + rövid, szóhatáron elvágott
    teaser szövege. A teljes lista a "Hírek megnyitása" gombra appon belüli
    overlayben nyílik meg (lásd 7.2.8), nem rendszeres üzenetdobozban.
  - "Esemény": opcionális, szerver-konfigurációból.
- Legfeljebb **3** kártya fér el; ha több van, görgethető az oszlop.
- A kártyák **nem** tolják el a középső indítás gombot és a bal alsó skint;
  a jobb oldali oszlop a beállítások sor alatt kezdődik.
- Compact tierben a jobb oldali oszlop **eltűnik** (a kártyák a beállítások
  overlay "Áttekintés" kártyájába kerülnek), hogy a szűk felület ne
  zsúfolódjon.
- Ha egy kártya adatforrása nem elérhető, a kártya egy semleges
  "Nem érhető el" állapotot mutat, nem tűnik el (a layout ne ugorjon).

> **Miért jobb oldal?** Mert a bal oldal a szerver identitásáé (banner,
> választó), a bal alsó a játékosé (skin), a középső alsó a fő akcióé. A jobb
> oldal az egyetlen szabad felület, és így az extra tartalom nem versenyez
> egyik kötelező elemmel sem.

#### 7.2.8 Hírek overlay

A rail „Hírek megnyitása” gombja nem rendszeres üzenetdobozt nyit, hanem a
beállításokkal azonos mintájú overlayt:

- A hub fölé `scrim` kerül (`#newsOverlay`), középen egy `#newsCard` kártya.
  A kártya szélessége 680 lp × `uiScale`, a hub szélességéhez vágva; a
  **magassága a tartalomból számol** (`#newsList` `sizeHint` + 96 lp keret),
  `qBound(minHeight, wanted, maxHeight)` közt, így rövid hírfolyam nem hagy
  üres kártyát, hosszú esetén megjelenik a görgetősáv.
- Fejléc: „Hírek” (`type-h1`) + bezárás X. Esc is zár; a kártya nem
  méretezhető át, és a háttér a hub marad.
- A törzs **valódi widget-lista**, nem rich text: `QScrollArea` (`#newsScroll`)
  + `QWidget#newsList` + `QVBoxLayout`. Minden bejegyzés egy `QLabel`
  cím (`#newsEntryTitle`), egy kisebb dátum (`#newsEntryDate`) és egy törő
  szöveg (`#newsEntryBody`). A címek és a törzs sima szövegként jelennek meg.
- A bejegyzések között **1 px magas, 80% széles, középre igazított**
  elválasztó (`QFrame#newsSeparator`, `setFixedHeight(1)`), két egyenlő
  `addStretch(1)` közrefogva, `addWidget(line, 8)` aránnyal. A rich text
  `<hr>`/táblázat nem ad megbízható 1 px-es vonalat, ezért lett widget.
- A dátum a `published_at` ISO mezőből jön; hiányzó/hibás dátum esetén a
  dátum-sor kimarad. Ha a hír **ma** jelent meg, csak az idő látszik
  (`HH:mm`), egyébként a rövid dátum (`QLocale`, pl. `2026. 12. 05.`).
- A lap bezárása után a rail teaser megmarad; a teljes lista csak itt látszik.
- Átméretezéskor az overlay újra a hub teljes területére igazodik.

### 7.3 Beállítások (overlay)

#### 7.3.1 Megnyitás és forma

- A fogaskerék gombra kattintva **overlay** nyílik a hub fölött:
  - a hub elsötétül (`scrim`), az overlay 140 ms alatt beúszik (záráskor
    120 ms alatt elhalványul),
  - az overlay kártya 720 lp széles, max. a szélesség - 48 lp, max. magasság
    a hub magassága - 48 lp, saját görgetéssel,
  - `radius-lg`, `surface-1`, 1 lp border.
- Az overlay a `centralWidget()` gyermeke (nem a `QStackedWidget`-é), mert a
  stacked widget csak az aktuális lapot teszi elérhetővé az accessibility
  fának. Nyitáskor a címsáv `raise()`-elődik az overlay fölé, így a
  minimalizálás / teljes képernyő / bezárás gombok a nyitott kártya alatt is
  működnek, a sötétítés pedig marad.
- A kártya magassága a tartalomhoz igazodik, nem a `QScrollArea` sizeHintjéhez
  (az a saját gyorsítótárazott értékére zsugorítaná, és a tartalom kilógna).
  A görgetősáv csak akkor jelenik meg, ha a tartalom a rendelkezésre álló
  magasságnál is nagyobb.
- Fejléc: "Beállítások" (`type-h1`) + bezárás X gomb jobbra. Esc is zár.
- **Nem** oldalváltás: a hub a háttérben látszik (elmosva), így a kontextus
  megmarad.
- A fókusz csapdába kerül az overlay-ben (Tab ciklus), és záráskor visszaáll
  a fogaskerék gombra.

#### 7.3.2 Felépítés: kártyák

Az overlay egy oszlop, kártyákkal, sorrenddel:

| # | Kártya | Tartalom |
|---|---|---|
| 1 | **Megjelenés** | téma váltó (világos/sötét), „Felület mérete” csúszka (100–200%, alap 150%), háttér blur csúszka (ha a szerver engedi), "csökkentett mozgás" kapcsoló |
| 2 | **Teljesítmény** | memória csúszka (7.3.3), aktuális érték és a gép memóriája, "Automatikus" visszaállítás |
| 3 | **Fiók** | felhasználónév, session állapot ("Bejelentkezve: 12 nap múlva lejár"), "Kijelentkezés", "Profil törlése", "Jelszó módosítása" (a webes felületre visz) |
| 4 | **Launcher** | verzió, "Frissítés keresése", "Launcher törlése", "Hibajelentés", "Napló megnyitása" |
| 5 | **Szerver** | az aktív szerver neve, "Szerver weboldala", "Szabályzat", "Bolt" (ha van), a szerver által adott extra linkek |
| 6 | **Fejlesztői** (csak ha engedélyezett) | backend URL, képességek (capabilities), "Napló szintje" – lásd 7.3.5 |
| 7 | **Admin** (csak role alapján) | lásd 7.3.6 |

- A kártyák sorrendje fix; a szerver a saját kártyáit az 5. alá teheti, de
  a 1–4 sorrendjét nem írhatja felül.
- Minden kártya címe `type-h2`, a törzs `type-body`, a sorok között 12 lp.
- A kártyák között 16 lp.

#### 7.3.3 Memória csúszka

- Címke: "Memória" + aktuális érték ("4 GB") jobbra igazítva.
- Csúszka: 4 lp magas sáv (`surface-3`), kitöltött rész `accent`, 16 lp
  átmérőjű fogantyú (`surface-1`, 2 lp `accent` szegély).
- Alatta: "A gépben 16 GB van. A játékhoz 8 GB ajánlott." (`type-small`,
  text-muted).
- **Automatikus alapérték:** a launcher a gép teljes memóriájából számol
  (pl. teljes - 4 GB a rendszernek, felfele kerekítve 512 MB-ra), és ezt
  állítja be első indításkor. A felhasználó felülírhatja; a "Automatikus"
  gomb visszaállítja.
- **Tartomány:** 1 GB – a gép memóriája - 2 GB, 512 MB lépésekben. A fogantyú
  húzása közben a címke élőben frissül; a tényleges mentés a húzás
  befejezésekor történik (nem minden pixelnél).
- **Billentyűzet:** fókusz + balra/jobbra 512 MB, Home/End a tartomány
  végére.
- A csúszka **nem** indít semmit; a beállítás a következő indításkor
  érvényes.

#### 7.3.4 Veszélyes műveletek

| Művelet | Megerősítés |
|---|---|
| Kijelentkezés | nincs, de ha fut a játék: "A játék fut. A kijelentkezés nem állítja le. Folytatod?" |
| Profil törlése | modális: a felhasználónév begépelése + "Törlés" gomb, amely 3 s-ig letiltott |
| Launcher törlése | modális: két lépés (első: figyelmeztetés, második: megerősítés begépeléssel) |
| Jelszó módosítása | a rendszer böngészőjében nyílik, nem a launcherben |
| Hibajelentés | nincs megerősítés, de a beküldés előtt látszik, mi kerül elküldésre |

- **Hibajelentés kliensoldali őrei:** a dialógus a jelentés szövegét és a
  launcher saját naplóját mutatja, fájlválasztót nem nyit. „Napló
  megtekintése” napló nélkül csak egy súgósort mutat („Még nincs napló ezen a
  gépen.”). Teljesen üres jelentést (nincs üzenet és nincs napló) nem lehet
  elküldeni: a Küldés gomb letiltva marad, illetve hibaüzenet jelenik meg.
- **Napló-ellenőrzés:** küldés előtt a `core/LogSafetyScanner` végigfut a
  naplón, és a egyértelmű támadó mintákat (Windows `cmd /c` /
  `powershell -enc`, `rm -rf /`, `mkfs`, `dd if=/dev/zero`, `/bin/sh -c`,
  `curl … | sh`, OSC 52 / `\x1b[2J` terminál-injekció, `<script` /
  `javascript:`, `../../../` könyvtár-bejárás) visszautasítja. Ilyenkor a
  jelentés napló nélkül küldhető tovább, a napló-csatolás automatikusan
  kikapcsol. A scanner csak egyértelmű mintákat fog meg: egy normál
  stack trace sosem lesz „támadás”.
- **Szerveroldali ellenőrzés (kész, 2026-12-09):** a
  `/api/v1/crash-reports` végpont ugyanezt a hét szabálycsoportot futtatja a
  beérkező naplón (`server/api/crash_report.go`), a mezőket fix struktúrába
  dekódolja (ismeretlen kulcs nem kerül a naplóba), a méreteket a kliensével
  azonosan korlátozza (4000, illetve 256k rune, 2 MiB body). Üres jelentés
  `400`, túl nagy `413`, mintára illeszkedő napló `422`; az elutasított sor
  soha nem kerül a szerver naplójába. Tárolás/admin nézet még nincs; ha
  készül, a naplót `html/template`-tel vagy `html.EscapeString`-gel kell
  megjeleníteni (lásd `docs/BACKLOG.md` A10, DECISION-020).

- A modális ablak: 480 lp széles (a `uiScale`-lel skálázva), `radius-lg`,
  `surface-1`, fejléc + törzs + lábléc (Mégse / Megerősítés).
- A destruktív gomb `danger-fill`, nem `accent-fill`.
- A modális alatt a hub + overlay kétszeresen sötétedik (scrim a scrimen).
  Ezért a megerősítő nem `QDialog`, hanem a settings overlay gyermekeként élő
  `ConfirmDialog`: így a téma és a `uiScale` érvényesül rajta, és a háttér
  olvasható marad.
- **Őrök (mindkét típusnál):**
  - a "Törlés" / megerősítő gomb csak a begépelt szöveg **pontos, trim-elt**
    egyezése után engedélyezett (kis/nagybetű számít);
  - a gomb a megnyitás után késleltetve armol (3 s), közben élő
    visszaszámláló látszik; a késleltetés végén a súgó sor megmarad, hogy a
    kártya ne ugráljon a kurzor alatt ("A késleltetés letelt; írd be a kért
    szöveget.", begépelés után "A megerősítés engedélyezett.");
  - Esc és a kártyán kívüli kattintás megszakít (a biztonságos irány);
  - a Tab/Shift+Tab a modálon belül marad (mező → Mégse → Megerősítés), a
    fókusz nem szökik a scrim mögé; az Enter a mezőben csak akkor fogad el,
    ha az őrök már engedik.
- **Profil törlése** a helyi adatokat törli: mentett token, megjegyzett
  felhasználónév, gyorsítótárazott skinek, státuszüzenet. A fiók a szerveren
  megmarad, mert a backendnek nincs önkiszolgáló fióktörlő végpontja
  (DECISION-016); ezt a törzs szövege is kimondja, és a webes felületre /
  adminra irányít.
- **Launcher törlése** két lépés: figyelmeztetés, majd `TÖRLÉS` begépelése
  3 s arm késleltetéssel. Utána törli a `launcher.json`-t, a `launcher.log`-ot,
  a `tokens/` és `skins/` mappát, majd kilép. A program mappáját nem törli.

#### 7.3.5 Fejlesztői kártya

- Csak akkor látszik, ha a felhasználó be van jelentkezve és a backend
  `capabilities` válasza vagy egy helyi kapcsoló engedi (pl. alpha build).
- Tartalom: backend URL mező (a meglévő viselkedés: csak origin lehet,
  remote csak HTTPS, localhost kivétel), "Kapcsolat tesztelése" gomb,
  a backend verziója és feature flag-jei.
- **Nem** tartalmazhat tokent, jelszót vagy belső URL-t.
- A kártya a sima felhasználó számára **nem látszik**; alpha buildben is
  csak akkor, ha a felhasználó be van jelentkezve.

#### 7.3.6 Admin kártya (role-alapú)

- Csak akkor jelenik meg, ha a bejelentkezett fióknak van `admin.access`
  joga (a backend RBAC szerint; a kliens csak a megjelenítést dönti el, a
  jogosultságot nem).
- Tartalom: "Admin felület" gomb (a webes adminra visz), és opcionálisan
  gyorslinkek (pl. "HWID banok").
- **A sima felhasználónak semmi nyoma nincs** – nem letiltott gomb, nem
  szürke sor, hanem a kártya nem létezik a DOM-ban/UI fában.
- Alpha buildben a kártya megjelenhet tesztelésre, de csak akkor, ha a
  felhasználó ténylegesen rendelkezik a joggal; a "csak alpha miatt
  látszik" nem elfogadható.
- A kliens **soha** nem dönt jogosultságról: minden admin művelet a
  backenden ellenőrzött (a meglévő DECISION-012 szerint).

---

## 8. Interakciós állapotgép

Ez a fejezet a D21/D44 döntést bontja ki. Az állapotgép **minden** interaktív
elemre érvényes: gomb, kártya, sor, legördülő, kapcsoló, csúszka, link, ikon.

### 8.1 Az állapotok

A szakirodalomban a gombokra jellemzően ezeket az állapotokat különböztetik
meg (a nevek angolul is a szövegben, mert a kódoló AI ezeket keresi):

| # | Állapot | Angol | Mikor | Mit lát a felhasználó |
|---|---|---|---|---|
| 1 | Alap | `enabled` / `normal` | nincs interakció | alap háttér, alap szöveg |
| 2 | Rámutatás | `hover` | kurzor az elemen | háttér 1 lépéssel világosabb/sötétebb, 90 ms |
| 3 | Lenyomva | `pressed` / `active` | bal gomb lenyomva, kurzor az elemen | háttér 1 lépéssel a hover alatt, tartalom 1 lp-rel lejjebb, 0 ms |
| 4 | Lenyomva, elhúzva | `pressed + outside` | bal gomb lenyomva, kurzor **leviszi** az elemről | visszaáll az alap háttérre, de **nincs** kattintás; a "benyomott" érzet megszűnik |
| 5 | Felengedés az elemen | `released` → `clicked` | bal gomb felengedve az elemen | 120 ms visszajelzés (a hover háttér felvillan), majd a művelet |
| 6 | Fókuszált | `focus` | Tab/egér fókusz | 2 lp `accent` gyűrű, 2 lp offset |
| 7 | Letiltott | `disabled` | nincs jog / nincs feltétel | 40% átlátszóság, `text-disabled`, nincs hover, nincs fókusz |
| 8 | Töltő | `loading` | művelet folyamatban | a felirat helyén 16 lp forgó ív + a gomb letiltva; a méret **nem** változik |

> **A 4. állapot a lényeg.** A felhasználó külön kérte: ha lenyomva leviszi
> az egeret a gombról, akkor ne történjen kattintás, és látszódjon, hogy a
> gomb "elengedte" a lenyomást. Ez a natív viselkedés is (a
> `QAbstractButton` a `clicked()` jelet csak akkor adja, ha a felengedés a
> gombon belül történik), de a **vizuális** visszajelzést külön meg kell
> valósítani, mert a QSS `:pressed` szelektora a Qt-ben a lenyomott állapotot
> akkor is mutathatja, amikor a kurzor már kint van.

### 8.2 Átmeneti táblázat (gomb)

| Honnan | Esemény | Hova | Megjegyzés |
|---|---|---|---|
| Alap | egér be | Hover | 90 ms |
| Hover | egér ki | Alap | 90 ms |
| Hover | bal lenyom | Lenyomva | azonnal |
| Lenyomva | egér ki (lenyomva tartva) | Lenyomva, elhúzva | azonnal |
| Lenyomva, elhúzva | egér vissza (még lenyomva) | Lenyomva | azonnal |
| Lenyomva | bal felenged | Felengedés | `clicked` |
| Lenyomva, elhúzva | bal felenged | Alap (vagy Hover) | **nincs** `clicked` |
| Bármely | letiltás | Letiltott | a folyamatban lévő hover eltűnik |
| Letiltott | engedélyezés | Alap | |
| Hover/Lenyomva | fókusz | Fókusz + a hover állapot megmarad | a gyűrű a háttér fölött van |
| Fókusz | Tab | Fókusz eltűnik | |
| Bármely | Enter/Space lenyomva | Lenyomva | billentyűzetes aktiválás |
| Lenyomva (billentyűzet) | Enter/Space felengedve | `clicked` | |

**Kivételek:**

- **Link:** nincs lenyomva állapot (csak hover + fókusz); a kattintás azonnali.
- **Kapcsoló (checkbox/switch):** a "lenyomva" állapot helyett a be/ki
  állapot a vizuális jel; a hover és a fókusz ugyanúgy működik.
- **Csúszka:** nincs hover az egész sávon; a fogantyún van hover és
  lenyomva; a sáv kattintásra ugrik.
- **Legördülő:** a nyitott állapot (`:open`) külön; a nyitott fej hoverje
  nem változtat, a lista sorai a fenti állapotgépet követik.
- **Kártya, amely nem kattintható:** nincs hover, nincs fókusz, nincs
  lenyomva. A hover hiánya jelzi, hogy nem interaktív.

### 8.3 Töltő állapot részletei

- A gomb **mérete nem változik** (a szöveg helyén a spinner, a szöveg
  láthatatlan, de a hely foglalt).
- A spinner: 16 lp átmérő, 2 lp vonal, `on-accent` szín, 800 ms/ciklus.
- A gomb `disabled` lesz, de a hover **nem** tűnik el teljesen: a kurzor
  `wait`, és a gomb 70% átlátszóságú (nem 40%, mert a folyamat látszódjék).
- Dupla kattintás nem indít két műveletet: a második kattintás a töltő
  állapotban figyelmen kívül marad.
- Ha a művelet 8 s-nál tovább tart, a gomb alatt egy `type-small`
  szöveg jelenik meg: "Ez tovább tart a szokásosnál…" – nem hibaként.
- Hiba esetén a gomb visszaáll alapba, a hiba a megfelelő helyen jelenik meg
  (űrlapon a hibasáv, hubon a státuszsor).

### 8.4 Folyamatjelzés az indítás gombon

Az indítás több lépésből áll (ellenőrzés, letöltés, JVM indítás). A gomb
**nem** alakul át folyamatjelző sávvá, mert akkor elveszne a "gomb"
affordancia; helyette:

| Fázis | Gomb | Alatta |
|---|---|---|
| Kész | "JÁTÉK INDÍTÁSA" | – |
| Ellenőrzés | spinner + "Ellenőrzés…" | vékony 2 lp sáv, meghatározatlan animáció |
| Letöltés | spinner + "Letöltés… 42%" | 2 lp sáv, 0–100% |
| Indítás | spinner + "Indítás…" | sáv eltűnik, szöveg: "A játék elindul…" |
| Fut | a gomb "JÁTÉK FUT" + fékezett stílus | "A játék fut. Bezárhatod a launchert." |
| Hiba | "ÚJRAPRÓBÁLÁS" (accent-fill) | a hiba szövege, ikonnal |

- A sáv az indítás gomb **alatt**, 8 lp távolsággal, a gomb szélességében.
- A százalék csak akkor jelenik meg, ha a letöltés ténylegesen mérhető;
  egyébként "Letöltés…" százalék nélkül.
- A fázisok közötti váltás 160 ms alatt animált (a sáv szélessége), nem
  ugrik.

### 8.5 Hover a háttérképen

A főképernyőn a háttérkép **nem** interaktív; nincs parallax, nincs
egérkövetés. Ez tudatos: a felhasználó a letisztultságot kérte, és a
háttérmozgás elvonná a figyelmet az indítás gombról.

### 8.6 Billentyűzet és fókusz sorrend

| Képernyő | Tab sorrend |
|---|---|
| Belépő | azonosító → jelszó → szem ikon → bejelentkezés → regisztráció link |
| Regisztráció | név → felhasználónév → e-mail → jelszó → szem → jelszó újra → feltétel → létrehozás → bejelentkezés link |
| Hub | szerverválasztó (ha van) → extra gombok → beállítások → skin (ha fókuszálható) → indítás |
| Beállítások | bezárás → kártyák elemei sorban → bezárás (ciklus) |

- A fókusz **látható** mindig (6.7).
- A Tab nem visz olyan elemre, ami letiltott.
- Esc: bezárja a legfelső réteget (lista → overlay → modális), nem lép ki
  az alkalmazásból.
- A hubon az Enter az indítást aktiválja, ha a fókusz nem szövegmezőn van.
  Ez a játékosok szokása miatt hasznos, de csak akkor, ha nincs más
  fókuszálható elem aktív. (Lásd Q8.)

---

## 9. Komponensleltár

A felület **újrahasznosítható komponensekből** épül. Ez azért fontos, mert
a szerverenkénti eltérés és a későbbi bővítés (D41) csak így kezelhető
anélkül, hogy minden képernyőt újra kellene írni.

| Komponens | Hol használt | Kötelező viselkedés |
|---|---|---|
| `PrimaryButton` | belépés, regisztráció, indítás, megerősítés | teljes 8.1 állapotgép; tartalom cserélhető (szöveg/kép/animáció) |
| `SecondaryButton` | Mégse, vissza, extra gombok | ugyanaz, semleges színekkel |
| `DangerButton` | törlés, tiltás | ugyanaz, `danger-fill` |
| `IconButton` | szem, bezárás, minimalizál, maximalizál, extra ikonok | 8.1 + kötelező tooltip + aria-label |
| `TextField` | auth mezők, backend URL | alap/hover/fókusz/hiba/letiltott; jobb oldali akcióhely (szem ikon) |
| `Checkbox` / `Switch` | alpha feltétel, csökkentett mozgás | be/ki + fókusz + letiltott |
| `Slider` | memória, blur | hover a fogantyún, húzás, billentyűzet |
| `Select` | szerverválasztó | nyitott állapot, lista, billentyűzet |
| `Card` | beállítások kártyái, hub extra kártyák | statikus keret; opcionálisan kattintható |
| `Modal` | megerősítések | fókuszcsapda, Esc, scrim |
| `Toast` | mentés visszajelzés | 3 s, alul középen, nem blokkol |
| `StatusLine` | hub alsó státusz | ikon + szöveg, `success`/`warning`/`danger` |
| `ProgressBar` | indítás alatt | meghatározott és meghatározatlan |
| `Skeleton` | betöltés alatt | semleges tömb, nincs villogás |
| `SkinViewer` | bal alsó | 3D, forgatható, sétáló animáció |

### 9.1 A komponensek közös szerződése

Minden komponens:

1. **méretét a szülő layout adja**, nem saját fix pixel;
2. a **tokenekből** vesz színt, térközt, sugarat, időtartamot;
3. a **8.1 állapotgépet** valósítja meg, akkor is, ha vizuálisan egyszerűbb;
4. **soha nem tartalmaz üzleti logikát** (pl. nem dönt arról, hogy a játék
   indítható-e);
5. **soha nem tartalmaz szöveget** beégetve, csak a fordítási kulcsot;
6. **soha nem tartalmaz URL-t** beégetve.

### 9.2 Az indítás gomb mint cserélhető komponens

A D42 külön kérése: később animált Minecraft-textúrát kaphasson. Ezért a
gombnak **két rétege** van:

- **héj:** méret, forma, állapotgép, fókusz, kattintás, töltő állapot;
- **tartalom:** szöveg, statikus kép, vagy animált textúra.

A tartalom réteg cserélhető anélkül, hogy a héj viselkedése változna. Az
animált textúra esetén a követelmény:

- a szöveg kontrasztja továbbra is ≥ 4.5:1 (ha a textúra mögött van szöveg),
- a hover/pressed állapot a textúrán is látszik (pl. overlay sötétedés),
- a fókuszgyűrű a textúra fölött is látszik,
- a töltő állapotban a textúra animációja **megáll** (ne versenyezzen a
  spinnerrel),
- a textúra mérete a gomb méretéhez igazodik, nem nyúlik torzulva.

---

## 10. Reszponzivitás és adatmodell

### 10.1 Reszponzivitás szabályai

A felület **nem** skálázza arányosan az egészet (az 480p-n olvashatatlan
lenne). A szabály: **a pozíciók fixek, a méretek tier-függők, a tartalom
prioritás szerint tűnik el.**

| Elem | Compact (<720) | Regular (720–1199) | Wide (≥1200) |
|---|---|---|---|
| Banner magasság | 40 lp | 48 lp | 56 lp |
| Szerverválasztó | teljes szélesség a banner alatt | max 320 lp | max 320 lp |
| Extra gombok | csak ikon + tooltip | ikon + felirat | ikon + felirat |
| Jobb oldali kártyák | elrejtve (a beállításokban) | max 3, 260 lp | max 3, 320 lp |
| Skin | 96 lp | 140 lp | 180 lp |
| Nametag | a skin alatt | a fej fölött | a fej fölött |
| Indítás gomb | 200 × 48, max 60% szélesség | 280 × 56 | 320 × 60 |
| Ablak margó | 16 lp | 24 lp | 24 lp |
| Auth kártya | szélesség - 32 lp, min 320 | 480 lp | 480 lp |
| Beállítások kártya | szélesség - 32 lp | 720 lp | 720 lp |

**Magasság szerinti viselkedés:** ha a magasság < 420 lp, akkor a skin
elenyészik (a nametag marad a bal alsó sarokban a névvel), mert a játékindítás
és a szerver azonosítás fontosabb. Ez a 480 × 300 minimum mellett is
használható felületet ad.

**Szövegtörés:** minden hosszú, szóköz nélküli szöveg (útvonal, URL, szerver
név) törhető helyet kap a separatorok után (a repóban már van erre
`PathDisplay::withSoftBreaks`), és a teljes érték tooltipben is megjelenik.
Ez a meglévő hiba ne ismétlődjön.

**Túlcsordulás:** sehol nincs fix szélességű szöveg, amely levágódna. A
szerver neve, a felhasználónév, az e-mail mind `…`-tal rövidül, ha nem fér
el, és a teljes érték tooltipben van.

### 10.2 Adatmodell: mit kap a felület

A felület **adatvezérelt** (D41). A szerver konfigurációja (a későbbi
készítői felületről) legalább ezt adja:

```json
{
  "id": "sajat-szerver",
  "display_name": "Saját Szerver",
  "banner_url": "https://…/banner.png",
  "background": {
    "light": "https://…/bg-light.png",
    "dark": "https://…/bg-dark.png",
    "blur": 16,
    "scrim": 0.72
  },
  "theme": {
    "accent_fill": "#276B4C",
    "on_accent": "#FFFFFF"
  },
  "play_button": {
    "label": "JÁTÉK INDÍTÁSA",
    "texture": null,
    "animated_texture": null
  },
  "links": [
    { "id": "shop", "label": "Bolt", "icon": "cart", "url": "https://…" },
    { "id": "discord", "label": "Discord", "icon": "chat", "url": "https://…" }
  ],
  "cards": [
    { "id": "status", "type": "server_status" },
    { "id": "news", "type": "news", "limit": 2 }
  ],
  "min_launcher_version": "1.4.0"
}
```

**Szabályok:**

- Minden URL `https://` (kivéve localhost fejlesztésnél).
- A `theme.accent_fill` beengedett, de a launcher **ellenőrzi a
  kontrasztot** a `on_accent` színnel; ha < 4.5:1, a token alapértéket
  használja, és a szerver konfigurációja figyelmeztetést kap.
- Ismeretlen `type` a kártyáknál: a kártya nem jelenik meg (nem hiba).
- Ismeretlen mezők: figyelmen kívül maradnak (forward compatibility).
- A konfiguráció **sosem** tartalmaz tokent, jelszót, belső URL-t.
- Ha a `min_launcher_version` nagyobb, mint a futó verzió: a hub helyett egy
  "Frissítés szükséges" képernyő, egyetlen "Frissítés" gombbal. Ez nem
  hiba, hanem normál állapot.

### 10.3 A téma mint réteg

A téma **nem** kód, hanem a tokenek felülírása:

1. **Alap téma** (6.2/6.3): a launcher sajátja, mindig létezik.
2. **Szerver téma**: a fenti JSON `theme` mezője, csak a tokenek egy
   részhalmazát írhatja felül.
3. **Felhasználói választás**: világos/sötét (D19), ez a két alap téma
   közötti választás, nem szabad színválasztás.

A világos és sötét **külön** konfiguráció: a szervernek mindkettőt meg kell
adnia (D19), különben a launcher az alapértelmezettet használja az adott
módhoz, és a beállításokban jelzi, hogy a szerver nem adott témát.

### 10.4 Frissítés újraindítás nélkül (D22)

- A téma, a szerver konfiguráció, a banner, a háttérkép, az extra linkek és
  a kártyák **futásidőben** újratölthetők.
- Mechanizmus: a launcher a konfigurációt és az asseteket egy cache-ből
  olvassa; a frissítés egy új verzió letöltése + ellenőrzése (hash) után
  atomikusan cseréli a cache tartalmát, majd a felület újratölti a réteget.
- A felület **nem** indítja újra magát; a hub a réteg cseréje után
  újrarajzolódik (nincs villogás: az új háttér addig nem látszik, amíg be
  nem töltött).
- Ha a frissítés hibás (hash eltérés, letöltési hiba): a régi verzió marad,
  és a beállításokban egy sor jelzi. A felület nem törik el.
- **Amihez újraindítás kell:** maga a bináris, a natív ablakkezelés, és
  minden, ami a folyamat indításához tartozik. Ezt a felület nem próbálja
  megkerülni.

---

## 11. Implementációs jegyzetek a jelenlegi repóhoz

Ez a fejezet nem ír elő új architektúrát, csak megmondja, **mihez kell
nyúlni**, ha a meglévő Qt6 launcherre épül a felület.

### 11.1 Mi marad

- `launcher/gui/MainWindow` mint a hub és a beállítások gazdája (a shell
  belső felépítése változik, de az osztály marad).
- `launcher/resources/launcher.qss` mint az egyetlen stílusforrás; a tokenek
  a fájl fejlécében dokumentálva, ahogy ma is.
- `SettingsStore` a mentett geometria, a backend URL, a memória és a
  felhasználónév számára; **a jelszó és a token nem kerül ide** (ez ma is így
  van).
- `TokenStorage` (DPAPI) a tokenekhez.
- `FriendlyError` a hibaüzenetekhez.
- A meglévő CTest szerkezet: a felület viselkedését továbbra is offscreen
  tesztekkel kell mérni, nem kézi kattintással.

### 11.2 Mi változik

| Terület | Változás | Kockázat |
|---|---|---|
| Navigáció | sidebar + 4 oldal → hub + overlay | közepes: a meglévő tesztek oldalakra épülnek |
| Auth | inline az Account oldalon → külön belépő képernyő | közepes: az `updateAuthUi` logika átkerül |
| Téma | egy fix sötét QSS → két téma + tokenek | közepes: a QSS kétszer akkora lesz |
| Szerver | nincs → van (konfiguráció + választó) | nagy: új adatmodell, de a felület csak fogyasztja |
| Skin | 64×64 avatar → 3D viewer | nagy: új komponens, de elkülöníthető |
| Ablak | natív keret → saját címsáv | nagy: Win32 üzenetek, csak Windows |

### 11.3 Tesztelhetőség (követelmény, nem javaslat)

A felület akkor tekinthető késznek, ha ezek **teszttel** bizonyíthatók
(offscreen, determinisztikus):

1. Minden komponens mind a 8 állapotban előállítható és a vizuális
   tulajdonság (szín, geometria) lekérdezhető.
2. A "lenyomva elhúzva" eset nem ad kattintást – eseményszimulációval.
3. A tier-váltás (720/1200 lp) átrendezi a felületet, és nincs
   túlcsordulás egyik elemen sem.
4. A mentett geometria visszaállítása a monitoron belülre vág, és a
   160 × 48 lp láthatóság teljesül.
5. A regisztrációs validáció minden szabálya külön esettel szerepel, és a
   jelszóerősség pontszáma a 6 címkéhez rendelhető.
6. Az admin kártya **nem** létezik a felületi fában, ha nincs jog.
7. A szerver konfiguráció ismeretlen mezői nem törnek el semmit.
8. A világos és sötét téma minden token-párja eléri a 4.5:1-et (automatikus
   kontraszt-teszt a tokenekből).

### 11.4 Amit ez a task NEM tartalmaz

- A szerver konfiguráció **készítői felülete** (a felhasználó későbbre
  tervezi).
- A 3D skin renderelés **implementációja** (csak a viselkedés van leírva).
- A backend e-mail/display_name mezői (2. fejezet; külön task).
- Az anti-cheat / integritás ellenőrzés.
- Az updater belső működése (csak a felületi követelmény: ne kelljen
  újraindulni a téma/konfig váltáshoz).

---

## 12. Nyitott kérdések

Ezekre a felhasználó válasza kell, mert a beszélgetésben nem dőlt el, vagy
két helyen ellentmondásos. Addig a specifikáció a jelzett alapértéket
használja (az implementáció nem indul el, amíg nincs válasz).

### Q1. Technológia: Go vagy Qt6?
A beszélgetésben "Go 6.6.3" szerepelt, de a repóban a launcher **C++/Qt6**,
és a "Go 6.6.3" valójában a **Qt 6.6.3** verzió. A Go a backend nyelve.

- **A) A meglévő Qt6 launcherre épülünk** (ez a dokumentum alapértéke).
  Előny: 36/36 CTest, kész auth, updater, DPAPI, minden meglévő.
  Hátrány: a bináris nagyobb, mint egy Go-s lenne.
- **B) Új Go GUI** (pl. natív Win32 kötés). Előny: kisebb, gyorsabb indulás.
  Hátrány: a meglévő launcher kód nagy része újraírandó, a Qt tesztek
  elvesznek.
- **C) Hibrid:** a meglévő Qt6 marad, a Go csak a backend.

**Kérdés:** melyik? A dokumentum addig A-t feltételez.

### Q2. E-mail és teljes név a backendben
A regisztráció a kérés szerint kötelezően kér e-mailt és nevet, de a backend
`registerRequest` és az `accounts` tábla **nem** tárolja őket (2. fejezet).

- **A) Backend bővítés** e-mail + display_name mezővel (séma-migráció,
  egyediség, e-mail-verifikáció, temp-mail szűrés szerveroldalon).
- **B) A kliens bekéri, de nem küldi el** (rossz: a felhasználó azt hiszi,
  van e-mail a fiókján).
- **C) A kliens nem kéri** (ellentmond a kérésnek).

**Kérdés:** A-t tervezzük, vagy a mezők egyelőre csak a felületen
szerepelnek, amíg a backend nem tudja fogadni? Az implementáció nem
küldhet olyan mezőt, amit a backend nem ismer (a `decodeBody` elutasítja
az ismeretlen mezőt? – ezt ellenőrizni kell).

### Q3. Honnan jön a szerver konfiguráció?
A hub szerverenként változik, de az nincs eldöntve, hogy a launcher honnan
tudja meg, mely szerverek léteznek és mi a témájuk.

- **A) A backend adja** egy végponton (pl. `/api/v1/servers`), a launcher
  ezt kérdezi le bejelentkezés után.
- **B) A modpack/instance tartalmazza** (a szerver konfigurációja a
  letöltött csomagban van).
- **C) Mindkettő:** a backend adja a listát, a részletes témát a csomag.

**Kérdés:** melyik? A válasz nélkül a szerverválasztó és a téma csak
mock adattal tesztelhető.

### Q4. Felhasználónév szabály: 3–16 vagy 3–32?
- A webes regisztráció: 3–16, csak `[A-Za-z0-9_]`.
- A backend: 3–32, `[A-Za-z0-9_-]` (a kötőjel is).
- A launcher jelenleg a backend szabályát használja.

**Kérdés:** egységesítsük melyikre? A dokumentum a szigorúbbat (3–16,
aláhúzás) használja, mert a felhasználó a webes felületet tekinti
referenciának.

### Q5. A beállítások gomb helye: jobb felső vagy jobb alsó?
A beszélgetésben a felhasználó ezt mondta: "jobb oldalt felül lenne
szerintem … vagy jobb oldalt alul esetleg, azt még nem biztos".

- **A) Jobb felső** (a dokumentum alapértéke): a Windows-alkalmazások
  megszokott helye, és a jobb alsó sarok így szabad marad az extra
  kártyáknak.
- **B) Jobb alsó:** szimmetria a bal alsó skinnel, de a jobb oldali
  kártyaoszlop és a gomb ütközne.

**Kérdés:** A vagy B? Ha B, a jobb oldali kártyák helyét újra kell gondolni.

### Q6. Alpha feltétel a regisztrációnál?
A webes regisztráción van egy checkbox: "Tudomásul veszem, hogy alpha
tesztkörnyezetben vagyok…". A launcherben nem szerepelt a beszélgetésben.

- **A) Legyen** (a webessel egyezően, kötelező).
- **B) Ne legyen** (a launcher csak belépésre való).

**Kérdés:** A vagy B?

### Q7. A skinre kattintás nyisson fiókpanelt?
A beszélgetésben a skin csak forgatható volt; a kattintás nem szerepelt.

- **A) Kattintás = fiók/skin panel** (7.2.5), a forgatás húzással megy.
- **B) Kattintás = semmi**, a fiók csak a beállításokban érhető el.

**Kérdés:** A vagy B? (A kettő nem zárja ki egymást, de a kattintás és a
húzás megkülönböztetése plusz munkát jelent.)

### Q8. Enter indítja a játékot a hubon?
Kényelmi kérdés: ha a fókusz nem szövegmezőn van, az Enter indítson-e.

- **A) Igen** (gyors, játékosbarát).
- **B) Nem** (csak a gombra kattintás; kevesebb véletlen indítás).

**Kérdés:** A vagy B?

### Q9. Hírek és crash jelentés: hol legyen?
A felhasználó a beállításokba tette őket, de a beszélgetés elején külön
"Eszközök" oldal volt (news, crash report, modpack import).

- **A) Beállítások → Launcher kártya** (a dokumentum alapértéke).
- **B) Külön kis menü** a jobb felső "…" gomb mögött.

**Kérdés:** A vagy B? A modpack import a launcherben nem szerepelt a
végleges leírásban – kell egyáltalán?

### Q10. Egy szerver vagy példány?
A beszélgetésben a "szerver" és a "példány" (instance) néha ugyanazt
jelentette. A repóban az `instances/` a helyi játékpéldányok mappája.

- **A) A szerver = példány:** egy szerverhez egy helyi példány tartozik, a
  választó a példányt választja.
- **B) A szerver ≠ példány:** egy szerverhez több példány is tartozhat
  (pl. vanilla és modolt), és a hubon belül van példányválasztó is.

**Kérdés:** A vagy B? A dokumentum A-t feltételez (egyszerűbb, és a
felhasználó "egyszerű launchert" kért).

---

## 13. Elfogadási ellenőrzőlista

A felület akkor kész, ha minden pont igaz. Ezek nem javaslatok, hanem a
specifikáció részei.

**Ablak**
- [ ] Indításkor 16:9, 1024 × 576 lp, a kurzor monitorán, a munkaterületen belül.
- [ ] A méret soha nem nagyobb a monitor használható területénél.
- [ ] A mentett pozíció visszaáll, és legalább 160 × 48 lp látható.
- [ ] A monitor leválasztása után az ablak nem tűnik el.
- [ ] 480 × 300 lp alatt nem lehet kicsinyíteni.
- [ ] A három vezérlőgomb 44 × 32 lp, és a bezárás hoverje piros.
- [ ] 100% és 200% DPI-n a felület olvasható, nincs elmosott szöveg.

**Belépő**
- [ ] Indításkor a belépő képernyő jön, nem a hub.
- [ ] Egyszerre csak a bejelentkezés **vagy** a regisztráció látszik.
- [ ] A regisztráció 5 kötelező mezőt kér, mezőnkénti hibával.
- [ ] A jelszóerősség lokálisan számolódik, 5 szegmenssel és 6 címkével.
- [ ] A minimum (8 + nagybetű + szám) elég a regisztrációhoz.
- [ ] A szem ikon működik, és a fókusz a mezőn marad.
- [ ] Hibás belépésnél a hibaüzenet nem árulja el, létezik-e a fiók.
- [ ] A lejárt session a belépőt mutatja, magyarázattal.

**Hub**
- [ ] A banner bal felül, a választó csak >1 szervernél.
- [ ] A skin bal alul, sétáló pózban, forgatható, nametaggel.
- [ ] Az indítás gomb középen alul, szerverenként testreszabható.
- [ ] A beállítások gomb jobb felül, a többi extra gomb tőle balra.
- [ ] A háttér elmosott, a szöveg kontrasztja ≥ 4.5:1.
- [ ] Compact tierben semmi nem csúszik egymásra.

**Beállítások**
- [ ] Overlay, nem oldal; Esc és X zár, fókuszcsapda.
- [ ] Kártyák: Megjelenés, Teljesítmény, Fiók, Launcher, Szerver, Fejlesztői, Admin.
- [ ] A memória csúszka automatikus alapértékkel indul.
- [ ] A destruktív műveletek megerősítést kérnek.
- [ ] Az admin kártya nem létezik, ha nincs jog.

**Állapotgép**
- [ ] Minden gomb mind a 8 állapotban helyesen néz ki.
- [ ] A lenyomva elhúzott gomb nem kattint.
- [ ] A fókusz mindig látható.
- [ ] A töltő gomb mérete nem változik.
- [ ] A hover 90 ms, a nyomás azonnali.

**Adat**
- [ ] A szerver konfiguráció ismeretlen mezői nem törnek el semmit.
- [ ] A rossz kontrasztú szerver akcentus nem kerül be.
- [ ] A téma/konfig frissítés újraindítás nélkül látszik.
- [ ] A hibás frissítés a régi állapotot hagyja meg.

---

## 14. Hivatkozások

A dokumentumban használt, ellenőrzött technikai tények forrásai:

- Qt 6, *List of Pseudo-States* – a `:hover`, `:pressed`, `:focus`,
  `:disabled`, `:checked` szelektorok; **fontos:** a `:active` a QSS-ben
  nem "lenyomott"-at jelent, hanem azt, hogy az ablak aktív.
  <https://doc.qt.io/qt-6/stylesheet-reference.html>
- Qt 6, *QAbstractButton* – a `clicked()` csak akkor jön, ha a lenyomás és
  a felengedés is a gombon belül történik.
  <https://doc.qt.io/qt-6/qabstractbutton.html>
- Qt 6, *QWidget::restoreGeometry* – a képernyőn kívüli geometriát a
  használható területre igazítja (de a "részben kilógó" esetet nem kezeli).
  <https://doc.qt.io/qt-6/qwidget.html>
- Qt 6, *QWindow::startSystemMove / startSystemResize* – Qt 5.15 óta; natív
  mozgatás/átméretezés, ha a saját hit-test kell.
  <https://doc.qt.io/qt-6/qwindow.html>
- Microsoft Learn, *Support snap layouts for desktop apps on Windows 11* –
  `HTMAXBUTTON` a `WM_NCHITTEST`-ben; a minimum szélesség ajánlás
  (≤ 500 epx, lehetőleg ≤ 330).
  <https://learn.microsoft.com/en-us/windows/apps/desktop/modernize/ui/apply-snap-layout-menu>
- Repó: `docs/AUTH.md` (30 napos session, token kezelés),
  `server/api/router.go` (`validUsername`, `validPassword`),
  `server/config/config.go` (TTL-ek), `launcher/resources/launcher.qss`
  (jelenlegi téma), `launcher/core/CredentialRules` (kliens szabályok).
