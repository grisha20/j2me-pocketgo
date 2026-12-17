# j2me-pocketgo - Таблица совместимости и бенчмарков

> Замеры сняты на BittBoy PocketGo v1 (F1C100s, 696 МГц, MiyooCFW 2.0.0-beta, вывод в `/dev/fb0`, с включённым Debug HUD).

---

## 1. Встроенный тест-сьют (`python3 build.py test`)

| Тест | Host (`j2me_host.exe`) | Примечание |
|---|---|---|
| `TestBasics` | PASS | Арифметика, переходы, исключения, массивы, `jsr`/`ret` |
| `TestCollections` | PASS | `Vector`, `Hashtable`, `Stack`, GC |
| `TestFileConn` | PASS | JSR-75 `FileConnection` (create/read/write/list/rename/delete + блокировка `..` traversal) |
| `TestStrings` | PASS | `String`, `StringBuffer`, `StringBuilder` (JDK 8), UTF-8 |
| `TestThreads` | PASS | Green threads, `synchronized`, `wait`/`notify`, приоритеты |
| `midlet audio` | PASS | MIDI синтезатор, WAV (PCM/ADPCM/u-law/A-law), Nokia tone |
| `midlet game` | PASS (170/170) | `GameCanvas`, `Sprite` (8 трансф.), `TiledLayer`, `LayerManager`, `DirectGraphics`, RMS, JSR-135 |
| `midlet ui` | PASS | `Form`, `TextField`, `ChoiceGroup`, `Command`, софткеи |

---

## 2. Детерминированный A/B микробенч (`tests/bench/Bench.java` на PocketGo v1 @ 696 МГц)

Контрольная сумма `chk=1748101662` идентична ДО и ПОСЛЕ.

| Подтест | Базовый (switch / float) | Оптимизированный (threaded / Q16.16) | Прирост |
|---|---:|---:|---|
| `int` (600k цикл байткодов) | 415 мс | 303 мс | -27.0% (+37.0% быстрее) |
| `call` (150k `getfield`/`putfield`/`invokevirtual`) | 336 мс | 242 мс | -28.0% (+38.8% быстрее) |
| `arr` (800×256 циклы массивов) | 191 мс | 145 мс | -24.1% (+31.7% быстрее) |
| `arc` (16× `fillArc` + `drawArc`) | 1361 мс | 54 мс | -96% |
| `blit` (200× `fillRect 240×240` + `drawImage 64×64`) | 48 мс | 49 мс | паритет (без регрессии) |

---

## 3. 2D-игры на PocketGo v1

| Игра (`.jar`) | Экран / Режим | FPS (до → после оптимизации) | `present` | Java Heap | `VmRSS` | Статус / Заметки |
|---|---|---|---|---|---|---|
| `aladdin_2_the_new_adventure_320x240.jar` | 320×240 `fit` (1:1) | 31.0–33.3 → 31.6–33.3 | 1.7 мс | 467 КБ | 3.4 МБ (`3496K`) | Упёрлось в кап игры (~33 FPS), живой `/dev/fb0` проверен |
| `gothic3rus.jar` | 240×320 `rot90` CCW | 8.4–10.1 → 8.7–10.2 | 4.8–5.1 мс | 606 КБ | 3.8 МБ (`3904K`) | Кап заставки (~10 FPS), 8×8 `ROT90` CCW проверен на `/dev/fb0` |
| `2-Fast-2-Furious_J2ME_EN_v052.jar` | 208×208 `fit` | 10.9–21.2 → 13.9–21.4 *(замер в 176×208; в 208×208 на железе не перемерялось)* | 3.0–3.2 мс | 2039 КБ | 4.8 МБ (`4944K`) | Просадка на загрузке +27.5% (10.9 → 13.9 FPS); авто-квирк `208×208` проверен на Host без обрезки правого края |
| `Revival_2_320x240_S60v3-389502-mobiles24.jar` | 320×240 `fit` (1:1) | 21.0–21.5 → 21.7–22.5 | 1.7 мс | 382 КБ | 3.4 МБ (`3512K`) | Стабильно, минимальный RSS |

> Эмулятор вместе с `classlib.jar`, SDL и игрой занимает 3.4-4.8 МБ `VmRSS`.

---

## 4. Тяжёлые 3D-игры (JSR-184 M3G + Mascot Capsule v3 + OpenCORE AMR-NB @ 696 МГц)

| Игра (`.jar`) | 3D API / Режим | Host (`j2me_host.exe`) | PocketGo v1 FPS | `present` | Java Heap | `VmRSS` | Статус / Заметки |
|---|---|---|---|---:|---:|---:|---|
| `deep3dnokiarus.jar` | JSR-184 M3G (320×240 `1:1`) | OK (3D подводная база) | 46.7 FPS *(3D сцена)* | 1.9 мс | 1010 КБ | 6.0 МБ (`6112K`) | Живой 3D `/dev/fb0` проверен (`hw3d_deep3d.png`) |
| `file3867_Stalker_HD.jar` | JSR-184 M3G + AMR (320×240 `1:1`) | OK (3D уровень + пистолет) | 13.3–13.6 FPS *(3D уровень)* | 2.3 мс | 2753 КБ | 7.7 МБ (`7904K`) | 3.8 МБ `.jar`, живой 3D `/dev/fb0` проверен (`hw3d_stalker.png`) |
| `gof2_nokia_s40_by_inter_6233.jar` | JSR-184 M3G (320×240 `1:1`) | OK (`rc=0`) | 82–87 FPS *(меню)* | 1.7 мс | 3502 КБ | 7.6 МБ (`7828K`) | Чистый старт и выход (`RC=0`) |
| `devil_may_cry_3d_240x320.jar` | Mascot Capsule v3 (240×320 `ROT90`) | OK (`SELECT LANGUAGE`) | 23.9–24.7 FPS *(меню)* | 4.1 мс | 929 КБ | 5.4 МБ (`5568K`) | Чистый старт и выход (`RC=0`) |
| `RacingTime2_m3g.jar` | JSR-184 M3G (240×320, `--heap 12`) | OK (3D меню `Race now`) | *проверено на Host* | - | - | - | Лог: `RT2: 3D rendered with M3G` |
| `1071_tomb_raider_und.jar` | JSR-184 M3G (360×400 `fit`) | OK (`Eidos Mobile`, `rc=0`) | *проверено на Host* | - | - | - | Авто-квирк `360x400 fit` в `game_config.c` |
| `fifa_2011_320x240_nokia_e71_s60v3.jar` | JSR-184 / Vendor / BT (320×240) | OK (`EA SPORTS`, `rc=0`) | *проверено на Host* | - | 3866 КБ | - | Работают стабы `javax.bluetooth.*` |
| `fishlabs_rmp_ru_n95_v1_0_1.jar` (*Rally Master Pro 3D*) | JSR-184 M3G (320×240 `fit`) | OK (3D-ландшафт + меню RU) | 19.3–22.1 FPS *(3D трасса)* / 50 FPS *(меню)* | 1.8 мс | 998 КБ | 7.5 МБ (`7692K`) | Живой 3D `/dev/fb0` проверен (`rally_master_pro.png`), залит в `/mnt/roms/J2ME/` |

> Для игр, где важна максимальная скорость, есть AOT-вариант [jar2pocketgo](https://github.com/grisha20/jar2pocketgo).
