# Helyi fejlesztői backend (dev-only)

Ez a könyvtár egy **helyi fejlesztői mock szervert** tartalmaz. Nem termékkód, nem
éles szolgáltatás, és nem része a kiadott launchernek. Azért van, hogy a launcher
GUI-ja egy Go toolchain és futó valódi backend nélkül is végigkattintható legyen.

## Miért van rá szükség?

A launcher kizárólag HTTP loopback (`localhost` / `127.0.0.1`) vagy HTTPS backend
ellen hajlandó dolgozni. A repóban van valódi Go backend (`server/`), de ezen a
gépen nincs Go toolchain, ezért a valódi szerver nem indítható el. Ez a mock a
launcher által használt végpontokat utánozza, a valódi válaszformákkal.

**A launcherben nincs és nem is lesz bejelentkezést megkerülő kód.** A belépést ez
a szerver engedélyezi, pontosan úgy, ahogy az éles backend tenné.

## Indítás

```powershell
node tools/dev-backend/server.mjs
```

Alapértelmezés: `http://127.0.0.1:8787`.

Környezeti változók:

| Változó | Alapértelmezés | Leírás |
| --- | --- | --- |
| `DEV_BACKEND_PORT` | `8787` | Figyelt port a loopback interfészen |
| `DEV_BACKEND_SEED_USER` | `teszt` | Indításkor létrehozott fiók neve |
| `DEV_BACKEND_SEED_PASSWORD` | `Teszt1234` | A seed fiók jelszava |
| `DEV_BACKEND_SEED_DISPLAY_NAME` | `Teszt Jatekos` | A seed fiók megjelenített neve |
| `DEV_BACKEND_INSTANCE_SIGNING_KEY` | indulásonként véletlen | Az instance descriptor HMAC kulcsa; állítsd be, ha rögzített kulcsot akarsz |

A launcher beállításaiban (`launcher.json`) a `backend_url` értéke:

```json
"backend_url": "http://127.0.0.1:8787"
```

## Fejlesztői fiók

| Felhasználónév | Jelszó |
| --- | --- |
| `teszt` | `Teszt1234` |

Ez a jelszó nyilvános és kizárólag a helyi fejlesztéshez való. Ne használd
semmilyen valódi szolgáltatásban.

## Megvalósított végpontok

| Metódus | Útvonal | Megjegyzés |
| --- | --- | --- |
| `POST` | `/api/v1/auth/register` | fiók létrehozása, azonnali token |
| `POST` | `/api/v1/auth/login` | név vagy e-mail + jelszó |
| `POST` | `/api/v1/auth/refresh` | refresh token rotáció |
| `POST` | `/api/v1/auth/logout` | refresh token visszavonása |
| `POST` | `/api/v1/auth/logout-all` | az összes munkamenet visszavonása |
| `GET` | `/api/v1/account/me` | Bearer token kell |
| `GET` | `/api/v1/launcher/config` | egy `local-dev` szerver, témával és kártyákkal |
| `GET` | `/api/v1/launcher/servers/{id}/instance` | aláírt instance descriptor (fejlesztői kulccsal) |
| `POST` | `/api/v1/integrity/report` | Bearer token kell; 30 s / 40-per-10-perc keret, memóriában |
| `GET` | `/api/v1/news` | két helyi fejlesztői hír |
| `GET` | `/api/v1/capabilities` | statikus képességlista |
| `GET` | `/api/v1/updates/manifest` | `{"update": null}` |
| `POST` | `/api/v1/crash-reports` | Bearer token kell, memóriában tárol |
| `POST` | `/api/v1/skin-files` | multipart PNG feltöltés (64×64 vagy 64×32, ≤100 KB) |
| `GET` | `/api/v1/skin-files/{id}` | a feltöltött PNG |
| `GET` | `/api/v1/skin-files/{id}/avatar` | a mock a feltöltött képet adja vissza |
| `POST` | `/api/v1/skin-files/{id}/active` | aktív skin beállítása |
| `DELETE` | `/api/v1/skin-files/{id}` | skin törlése |
| `GET` | `/healthz` | állapotellenőrzés |

## Korlátok

- **Memória-only:** minden fiók, token és skin elvész újraindításkor. Nincs
  adatbázis és nincs perzisztencia.
- **Nincs e-mail-ellenőrzés, CAPTCHA, invite gate vagy approval workflow.**
- **Nincs admin felület.** Az `admin` mező mindig `false`.
- **Nincs avatar-vágás:** a mock PNG-dekóder nélkül a feltöltött képet adja vissza
  avatar helyett.
- **A tokenek átlátszatlan véletlen stringek**, nincsenek aláírva. Ez helyi
  fejlesztéshez elég, éles használatra nem.
- **Csak loopback:** a szerver `127.0.0.1`-re köt, nem érhető el a hálózatról.

## Biztonsági szabályok

- Soha ne indítsd `0.0.0.0`-n vagy nyilvános porton.
- Soha ne használd éles hitelesítésre vagy valódi felhasználói adatokkal.
- A jelszavakat a mock scrypt-tel hasítja, de ez nem teszi éles rendszerré.
- A napló nem tartalmaz jelszót és tokent.
