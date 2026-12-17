# j2me-pocketgo

[English](README.md) | **Русский**

Автономный эмулятор J2ME (`.jar` / `.jad`) для портативных консолей на базе **Allwinner F1C100s** под **MiyooCFW 2.0.0-beta** (32 МБ RAM, 320×240 RGB565, ARM926EJ-S, без FPU и GPU). Достаточно скопировать `.jar`/`.jad` в `/mnt/roms/J2ME/` на SD-карте и запускать прямо с консоли — включая 3D-игры на **JSR-184 (M3G)** и **Mascot Capsule v3**, без конвертации на ПК.

> Для максимального FPS в CPU-тяжёлых играх через AOT-компиляцию Java→C99 на ПК есть родственный проект **[jar2pocketgo](https://github.com/grisha20/jar2pocketgo)**.

## Поддерживаемые устройства

Любые консоли на платформе **Allwinner F1C100s / ARM926EJ-S** с прошивкой **MiyooCFW 2.0.0-beta** (или MiyooCFW 1.3.3+ / uClibc или shared-musl + SDL 1.2):
- **BittBoy PocketGo v1** (проверено на реальном железе, MiyooCFW 2.0.0-beta)
- **BittBoy v3 / v3.5**
- **PowKiddy Q90 / V90 / Q20 mini**

## Как это работает

```
  /mnt/roms/J2ME/*.jar|.jad  +  classlib.jar (CLDC 1.1 / MIDP 2.0 / M3G / Mascot / JSR-75)
                │
                ▼
  JVM Nano-Java v2.0 (direct threaded dispatch, mark-and-sweep GC, green threads)
        ├──► 2D (gfx.c)          ──► нативный RGB565, 0 float/double
        ├──► 3D (m3g_bridge.c)   ──► zero-copy ARRAY_DATA -> fixed-point C++ M3G / Mascot v3
        ├──► Звук (mixer.c)      ──► целочисленный микшер 22050 Гц (MIDI + WAV + OpenCORE AMR-NB)
        └──► Экран (present.c)   ──► прямой mmap(/dev/fb0) (1:1 или 8×8 тайловый ROT90 CCW + PLD)
```

### Технические детали
- **Вес и память:** `j2me_pocketgo.elf` занимает **322 КБ** (без `libstdc++`), полный релизный архив — **~406 КБ**. Реальный `VmRSS` на PocketGo v1: **2.25 МБ** в лаунчере, **3.4–4.8 МБ** в 2D-играх, **5.4–7.7 МБ** в 3D-играх (запас ~15–19 МБ на 32-мегабайтной консоли).
- **Оптимизация под ARM926EJ-S:** флаги `-mcpu=arm926ej_s -marm -mfloat-abi=soft -O3` (без `-flto`). В `interp.c` — direct threaded dispatch (computed gotos, +29–39% скорости VM), в `gfx.c` — целочисленный `gfx_arc` (в 25.2× быстрее soft-float `atan2`).
- **Целочисленный 3D без FPU:** zero-copy мост передаёт указатели `ARRAY_DATA` из неперемещаемой кучи JVM напрямую в C++ растеризатор и скиннинг **JSR-184 (M3G)** и **Mascot Capsule v3**.
- **Вывод и VT:** прямой `mmap(/dev/fb0)` (`1.7 мс/к` в 1:1, фолбэк через `J2ME_NO_DIRECT_FB=1`), блочный 8×8 поворот `ROT90 CCW` с `PLD` и автоповоротом крестовины, безмерцательный HUD/меню через кэшированный RAM-буфер, `miyoo_reset_vt()` перед `SDL_Init`.
- **API:** CLDC 1.1, MIDP 2.0 (`Canvas`, `GameCanvas`, `Sprite`, `TiledLayer`, `LayerManager`, `Form`/`List`, PNG, постоянный RMS на каждую игру), Nokia UI, vendor-шимы Motorola/Samsung/Siemens, стабы JSR-82 Bluetooth, песочница **JSR-75 (`FileConnection`)** внутри `<data>/fs/`.

---

## Проверенные игры (PocketGo v1 @ 696 МГц)

| Игра | API / Режим | PocketGo v1 | `present` | `VmRSS` | Примечания |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Deep 3D** | JSR-184 M3G (`320×240`) | **46.7 FPS** | 1.9 мс | 6.0 МБ | Живая 3D подводная база |
| **Rally Master Pro 3D** | JSR-184 M3G (`320×240`) | **19.3–22.1 FPS** | 1.8 мс | 7.5 МБ | 3D-облёт трассы; 50 FPS меню, Карьера проверена |
| **S.T.A.L.K.E.R. Mobile HD** | JSR-184 M3G + AMR (`320×240`) | **13.6 FPS** | 2.3 мс | 7.7 МБ | `.jar` 3.8 МБ, живой 3D уровень |
| **Galaxy on Fire 2** | JSR-184 M3G (`320×240`) | **82–87 FPS** *(меню)* | 1.7 мс | 7.6 МБ | Чистый старт и меню |
| **Devil May Cry 3D** | Mascot Capsule v3 (`ROT90`) | **24.7 FPS** *(меню)* | 4.1 мс | 5.4 МБ | Портретный 8×8 `ROT90 CCW` |
| **Aladdin 2** | MIDP 2.0 + AMR (`320×240`) | **33.3 FPS** | 1.7 мс | 3.4 МБ | Кап игры |
| **Revival 2** | MIDP 2.0 (`320×240`) | **22.5 FPS** | 1.7 мс | 3.4 МБ | 4X стратегия |
| **2 Fast 2 Furious** | MIDP 2.0 (`176×208 fit`) | **21.4 FPS** | 3.0 мс | 4.8 МБ | Авто-квирк `176×208` |
| **Gothic 3** | MIDP 2.0 (`240×320 ROT90`) | **10.2 FPS** | 4.8 мс | 3.8 МБ | Кап заставки |

> Все замеры сняты на реальном **BittBoy PocketGo v1** (`MiyooCFW 2.0.0-beta`, `696 МГц`, прямой `/dev/fb0`). Автотесты проходят **8/8** в CI на Linux и Windows. Полная таблица: [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

### Скриншоты

<table align="center">
  <tr>
    <td align="center" width="33%">
      <img src="docs/screenshots/launcher_hw.png" width="260" alt="Встроенный лаунчер" /><br />
      <b>Встроенный лаунчер</b><br />
      <sub>PocketGo v1 `/dev/fb0` · 2.25 МБ RSS</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/screenshots/deep3d_hw.png" width="260" alt="Deep 3D" /><br />
      <b>Deep 3D</b><br />
      <sub>JSR-184 M3G · 46.7 FPS · 6.0 МБ RSS</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/screenshots/stalker_hw.png" width="260" alt="S.T.A.L.K.E.R. Mobile HD" /><br />
      <b>S.T.A.L.K.E.R. Mobile HD</b><br />
      <sub>JSR-184 M3G + AMR · 13.6 FPS · 7.7 МБ RSS</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="33%">
      <img src="docs/screenshots/rally_master_pro.png" width="260" alt="Rally Master Pro 3D" /><br />
      <b>Rally Master Pro 3D</b><br />
      <sub>JSR-184 M3G · 19.3–22.1 FPS · 7.5 МБ RSS</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/screenshots/pause_menu.png" width="260" alt="Меню паузы" /><br />
      <b>Меню паузы</b><br />
      <sub>Масштаб / ROT90 / Пресеты / Ремап / `.ini`</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/screenshots/numpad.png" width="260" alt="Виртуальный нумпад" /><br />
      <b>Виртуальный нумпад</b><br />
      <sub>`SELECT + B` · Удержать `A` / Тап `X`</sub>
    </td>
  </tr>
</table>

---

## Установка (MiyooCFW)

1. Скачайте `j2me-pocketgo-miyoo-uclibc.zip` (для MiyooCFW 2.0.0-beta / 1.3.3; либо `-musl.zip` для сборок shared-musl) из **GitHub Releases**.
2. Распакуйте в корень основного раздела SD-карты (`/mnt/`):
   - `emus/j2me-pocketgo/` (`j2me_pocketgo.elf`, `classlib.jar`, `j2me-pocketgo.png`)
   - `gmenu2x/sections/emulators/j2me-pocketgo`
   - `roms/J2ME/`
3. Положите `.jar` / `.jad` игры в `/mnt/roms/J2ME/`.
4. Запускайте **J2ME PocketGo** из раздела **Emulators** в `gmenu2x`.

### Управление и горячие клавиши

| Режим / Комбинация | Действие |
| :--- | :--- |
| **Лаунчер:** `Крестовина` / `L1` `R1` | Прокрутка / постраничный переход |
| **Лаунчер:** `A` или `START` | Запуск выбранной игры |
| **Лаунчер:** `X` / `Y` / `SELECT` | Избранное / фильтр списка / выход в `gmenu2x` |
| **В игре:** `START + SELECT` или `RESET` | Меню паузы (экран, масштаб/`ROT90`, пресет, ремап, `.ini`, рестарт, выход) |
| **В игре:** `SELECT + B` | Виртуальный нумпад `0–9 * #` (`A` — удержать, `X` — короткий тап) |
| **В игре:** `SELECT + A` / `X` / `Y` | Debug HUD / смена масштаба / вкл-выкл звук |

---

## Сборка и тесты из исходников

Требуется **Python 3.8+** и **JDK 8+** (`javac`/`jar`). Сборка хост-раннера использует системный `gcc`/`clang` на Linux/macOS или Zig `0.13.0` на Windows; кросс-сборка под консоль — **Zig 0.13.0** + sysroot MiyooCFW (`uClibc` или `musl`).

```bash
# 1. Проверить найденные тулчейны
python3 build.py doctor

# 2. (Опционально) Скачать Zig 0.13.0 и/или uClibc-тулчейн MiyooCFW в .sdk/
python3 tools/sdk.py --zig
python3 tools/sdk.py --miyoo

# 3. Собрать classlib + host и прогнать все 8 автотестов
python3 build.py test

# 4. Собрать ARMv5TE ELF и релизный zip под MiyooCFW
python3 build.py release                 # -> release/j2me-pocketgo-miyoo.zip
python3 build.py release --suffix uclibc # -> release/j2me-pocketgo-miyoo-uclibc.zip
```

Переменные окружения для своих путей SDK: `J2ME_JAVA_HOME` (`JAVA_HOME`), `J2ME_ZIG`, `J2ME_MIYOO_TOOLCHAIN`, `J2ME_DYNAMIC_LINKER`.

### GitHub Actions CI и релизы
- [`.github/workflows/ci.yml`](.github/workflows/ci.yml): гоняет `8/8` хост-тестов на `ubuntu-latest` и `windows-latest`, собирает и проверяет (`file` + `readelf`) ARMv5TE ELF на обоих Docker-тулчейнах `miyoocfw/toolchain-shared-uclibc:latest` и `miyoocfw/toolchain-shared-musl:latest`.
- [`.github/workflows/release.yml`](.github/workflows/release.yml): по тегу `v*` прогоняет `8/8` тестов, собирает пакеты `uclibc` и `musl` + `SHA256SUMS.txt`, вытягивает заметки релиза из `CHANGELOG.md` и публикует GitHub Release.

---

## Структура репозитория

- [`build.py`](build.py) — кросс-платформенная сборка, прогон тестов и упаковка релиза под MiyooCFW
- [`tools/`](tools/) — [`sdk.py`](tools/sdk.py) (поиск/установка SDK), [`make_icon.py`](tools/make_icon.py), [`smoke_games.py`](tools/smoke_games.py)
- [`src/vm/`](src/vm/) — ядро JVM `Nano-Java` v2.0 (`interp.c`, `heap.c`, `thread.c`, `classfile.c`, `natives_lang.c`)
- [`src/midp/`](src/midp/) — RGB565 `gfx.c`, LCDUI/события/шрифты, RMS, песочница JSR-75 `natives_fs.c`
- [`src/m3g/`](src/m3g/) — zero-copy мост + целочисленный C++ растеризатор JSR-184 (M3G) и Mascot Capsule v3
- [`src/audio/`](src/audio/) и [`src/third_party/opencore-amr/`](src/third_party/opencore-amr/) — целочисленный микшер, MIDI-синтезатор, WAV, OpenCORE AMR-NB
- [`src/ui/`](src/ui/) — лаунчер `.jar`/`.jad`, меню паузы, ремаппер, виртуальный нумпад, `.ini` и авто-квирки
- [`src/platform/`](src/platform/) — общие `present.c` / `input_map.c` / `jad_util.c`, `miyoo/` (SDL 1.2 + `/dev/fb0`), `host/` (headless-раннер)
- [`classlib/src/`](classlib/src/) — Java-классы CLDC 1.1, MIDP 2.0, Nokia UI, M3G, Mascot Capsule v3, Vendor/BT, JSR-75
- [`tests/`](tests/) — 5 тестов CLDC/JSR-75 + 3 MIDlet-теста (`audio`, `game`, `ui`) + микробенчмарк
- [`docs/`](docs/) — [`ARCHITECTURE.md`](docs/ARCHITECTURE.md), [`COMPATIBILITY.md`](docs/COMPATIBILITY.md)

---

## Лицензия

Copyright © 2026 **Grisha Goncharenko**.  
Распространяется под лицензией **PolyForm Noncommercial License 1.0.0** — свободно для личного, исследовательского и некоммерческого использования с указанием авторства. Полный текст: [`LICENSE`](LICENSE).

Сторонние компоненты:
- **Nano-Java v2.0** (`src/vm/`, базовая `classlib/`, `synth.c`) — **CC0 1.0 Universal** (Public Domain, см. [`LICENSE.Nano-Java`](LICENSE.Nano-Java))
- **OpenCORE AMR-NB** (`src/third_party/opencore-amr/`) — **Apache License 2.0**
