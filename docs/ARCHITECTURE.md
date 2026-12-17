# j2me-pocketgo — Архитектура и карта модулей

Standalone-эмулятор J2ME (`.jar` / `.jad`) для **BittBoy PocketGo v1** (`Allwinner F1C100s`, `ARM926EJ-S / ARMv5TE`, 32 МБ RAM / ~23 МБ свободно, без FPU, 320×240 RGB565, MiyooCFW uClibc + SDL 1.2).
Ядро JVM — **`mostazaniikkkk/Nano-Java` v2.0** (`CC0-1.0`), адаптированное под нативный RGB565 и платформенный слой PocketGo v1.

---

## 1. Сборка и тестирование

Все команды запускаются из корня репозитория:

| Команда | Результат |
|---|---|
| `python3 build.py doctor` | Проверка найденных JDK, хост-компилятора, Zig и Miyoo SDK (`uClibc` / `musl`) |
| `python3 build.py classlib` | `build/classlib.jar` (~569 КБ, 257 Java-файлов: CLDC + MIDP + Nokia + M3G + Mascot v3 + Vendor/BT + JSR-75, `ZIP_STORED`) |
| `python3 build.py host` | `build/host/j2me_host[.exe]` (хост-раннер + `libamrnb.a`) |
| `python3 build.py miyoo` | `build/miyoo/j2me_pocketgo.elf` (~322 КБ, ARMv5TE `-marm -mfloat-abi=soft -O3` + `libamrnb.a`, без `-flto` и `libstdc++`) |
| `python3 build.py all` | Все 3 цели (`classlib`, `host`, `miyoo`) |
| `python3 build.py test` | Прогон 8 встроенных тестов (`TestBasics/Collections/FileConn/Strings/Threads`, `midlet audio/game/ui`) |
| `python3 build.py release [--suffix TAG]` | Упаковка SD-пакета `release/j2me-pocketgo-miyoo[-TAG].zip` (~408 КБ, `gmenu2x` ярлык и 32×32 PNG-иконка) |
| `J2ME_GAMES_DIR=/path/to/jars python3 tools/smoke_games.py` | Прогон локальной коллекции `.jar` + конвертация `.ppm` → `build/previews/*.png` |

---

## 2. Карта модулей

### Ядро JVM (`src/vm/` — upstream Nano-Java v2.0, CC0-1.0)
| Файл | Назначение | Ключевые точки входа |
|---|---|---|
| `vm.h`, `vm.c` | Состояние VM, загрузка `classlib.jar` и `.jar` приложения, запуск `main()` / MIDlet | `vm_init`, `vm_add_jar`, `vm_run_main`, `vm_shutdown` |
| `interp.c` | Цикл байткодов (direct threaded dispatch / GCC computed gotos с `switch`-fallback, разделённые горячие опкоды, инлайновый `push_frame`) | `interp_run` |
| `heap.c` | Неперемещающий mark-and-sweep GC, 8-байт выровненный `ARRAY_DATA()` | `heap_alloc`, `heap_gc`, `heap_stats` |
| `thread.c` | Green threads (`TIME_SLICE=2000`), мониторы, `wait`/`notify`, вызов `vm_poll_hook()` | `thread_step`, `thread_sleep`, `vm_poll_hook` |
| `classfile.c`, `class.c` | Парсер `.class` (major 45..52 / Java 8), линковщик полей/методов/CP | `class_load`, `class_resolve` |
| `native.c`, `natives_lang.c` | Реестр нативов и CLDC 1.1 (`Object`, `System`, `String`, `Math`, `Thread`) | `native_register`, `natives_lang_init` |
| `resource.c`, `string.c`, `sym.c`, `util.c` | Чтение ресурсов из JAR, interning, UTF-8/UTF-16 | `vm_open_resource`, `string_new` |

### MIDP 2.0 / 2D / RMS / Утилиты (`src/midp/`, `src/util/`)
| Файл | Назначение | Ключевые точки входа |
|---|---|---|
| `midp.h`, `midp.c` | Инициализация MIDP, регистрация всех нативов `lcdui`/`storage`/`audio`/`events` | `midp_init` |
| `gfx.h`, `gfx.c` | Нативный **RGB565** 2D-растеризатор (0 `float`/`double`: fixed-point `gfx_arc`, 32-бит `fill_span16`, Q16.16 `gfx_fill_triangle`, быстрые пути `gfx_blit` для `TRANS_NONE`/`TRANS_MIRROR`) | `gfx_pack`, `gfx_blend`, `gfx_blit`, `gfx_arc` |
| `natives_lcdui.c`, `events.c`, `font.c`, `font_data.c` | `Canvas`/`GameCanvas`/`DirectGraphics`, очередь событий, растровый шрифт | `font_draw`, `midp_push_key` |
| `natives_storage.c` | `RecordStore` (RMS) поверх `pal_storage_*` | — |
| `natives_fs.c` | Безопасная песочница JSR-75 `FileConnection` (`<pal_data_dir()>/fs/`, блокировка `..` traversal) | `midp_fs_init` |
| `natives_audio.c` | Нативный мост JSR-135 (`PlayerImpl`) и Nokia `Sound` к `src/audio/media.c` | — |
| `util/inflate.c`, `zip.c`, `png.c` | Дефлятор, ZIP-ридер, декодер PNG → RGB565 + 1-битная/8-битная альфа | `zip_open`, `png_decode` |

### Аудио (`src/audio/`, `src/third_party/opencore-amr/`)
| Файл | Назначение | Ключевые точки входа |
|---|---|---|
| `media.c` | Менеджер плееров: WAV (PCM/ADPCM/u-law/A-law), MIDI, Nokia tone, **AMR-NB (`#!AMR\n`)** | `media_decode`, `media_free` |
| `synth.c`, `waves.h` | Лёгкий General MIDI синтезатор (15 КБ) | `synth_render` |
| `mixer.h`, `mixer.c` | Целочисленный 16-канальный микшер (0 float, 0 делений в цикле; 22050 Гц mono на Miyoo / 32768 Гц stereo на Host) | `mixer_init`, `mixer_render_mono`, `mixer_set_paused` |
| `third_party/opencore-amr/` | OpenCORE AMR-NB декодер (`Apache-2.0`), собирается в кэшируемый `libamrnb.a` с ARMv5TE DSP | `amrnb_dec_init/decode/exit` |

### Нативный fixed-point 3D (`src/m3g/`)
| Файл | Назначение | Ключевые точки входа |
|---|---|---|
| `m3g_bridge.h`, `m3g_bridge.c` | Zero-copy мост `Nano-Java` ↔ C++ M3G/Mascot (прямые указатели `ARRAY_DATA` из неперемещаемого хипа, слоты `Image`, `cZlibInflate` поверх `inflate.c`) | `m3g_bridge_init`, `m3g_bridge_shutdown` |
| `m3g_compat.h` | Тонкий адаптер (`MidpImage`, `MidpTexMip`, `midp_argb_to_565`, `midp_fill_span_565`) | — |
| `midp_m3g_{context,pipeline,raster,chunks,skinning}.cpp` | Fixed-point 3D-рендерер из `jar2pocketgo` (перспективно-корректный растеризатор, мипмапы, скиннинг M3G и Mascot Capsule v3, 0 FPU) | `midp_3d_*` |

### Общий платформенный слой (`src/platform/common/`)
| Файл | Назначение | Ключевые точки входа |
|---|---|---|
| `present.h`, `present.c` | Вывод на 320×240 RGB565: `FIT`, `STRETCH`, `CENTER`, 8×8-тайловый `ROT90` CCW с `PLD`, безмерцательный Debug HUD, PPM-дамп | `present_init`, `present_frame`, `present_write_ppm` |
| `input_map.h`, `input_map.c` | Маппинг кнопок PocketGo v1 (профили `NOKIA`/`SE`/`ACTION`), синхронный поворот D-Pad в `ROT90` CCW, аккорд `SELECT+START` | `input_map_init`, `input_map_translate` |
| `jad_util.h`, `jad_util.c` | Загрузка `.jad`, поиск `.jar`, эвристика разрешения экрана по имени/манифесту | `jad_load`, `jad_guess_screen` |

### Платформы (`src/platform/miyoo/`, `src/platform/host/`, `src/pal/pal.h`)
| Файл | Назначение | Ключевые точки входа |
|---|---|---|
| `pal/pal.h` | Контракт PAL (экран, время, ввод, аудио, RMS) | `pal_*` |
| `miyoo/pal_miyoo.c`, `main_miyoo.c` | PocketGo v1: цикл Лаунчер ↔ Игра ↔ Рестарт, `miyoo_reset_vt()`, прямой `mmap(/dev/fb0)`, заморозка `pal_time_ms()` в паузе, SDL 1.2 аудио, `SDL_INIT_NOPARACHUTE` | `main`, `pal_present`, `pal_poll_event` |
| `host/pal_host.c`, `main_host.c` | Headless-раннер под Windows/POSIX: `--run-ms`, `--keys`, `--screenshot`, `--present-shot`, `--ui-preview-dir`, `--audio-out` | `main` |

### Консольный UX (`src/ui/`)
| Файл | Назначение | Ключевые точки входа |
|---|---|---|
| `ui_draw.h`, `ui_draw.c` | Общие RGB565 примитивы UI (панели, затемнение 50%/75%, текст с `ellipsis`, PNG-иконки с альфой, тосты) | `ui_panel`, `ui_text_ellipsis`, `ui_draw_toast` |
| `game_config.h`, `game_config.c` | `j2me.ini` (папка ROM, последняя игра, избранное), `configs/<slug>.ini`, авто-квирки по имени/`MIDlet-Name`, постоянный RMS `<base>/rms/<slug>/` | `game_config_init`, `game_config_load/save`, `global_config_load/save` |
| `overlay.h`, `overlay.c` | Безмерцательное Меню паузы (11 пунктов), Ремап кнопок, Виртуальный нумпад `0–9 * #` (удержание `A` / быстрый тап `X`), `SELECT`-хоткеи | `overlay_handle_button`, `overlay_draw` |
| `launcher.h`, `launcher.c` | Встроенный браузер `.jar`/`.jad` (скрывает `classlib.jar`, объединяет `.jad`+`.jar`), ленивые `MANIFEST.MF` + 22×22 PNG-иконки, избранное, фильтры | `launcher_init`, `launcher_handle_button`, `launcher_draw` |

### Стандартная библиотека Java (`classlib/src/`)
- CLDC 1.1 + MIDP 2.0 + Nokia UI + `java/lang/StringBuilder.java` (добавлен для совместимости с `javac --release 8`).
- Компилируется в `build/classlib.jar` без сжатия (`ZIP_STORED`) для мгновенного чтения на консоли.

---

## 3. Поток кадра и бюджет памяти (PocketGo v1)

```
Java Canvas.paint(g) ──▶ gfx.c (RGB565 virtual fb, W×H)
        │
        ▼ pal_present()
present_frame() ──▶ [320×240 1:1? → memcpy прямо в /dev/fb0 (или 12 строк HUD через RAM)]
                ──▶ [240×320 ROT90? → 8×8-тайловый поворот с PLD в g_hw_fb[320*240]
                     + draw_debug_hud(g_hw_fb) + один линейный memcpy → /dev/fb0]
                ──▶ [FIT/STRETCH/CENTER → LUT-масштаб в g_hw_fb + HUD + memcpy → /dev/fb0]
```

**Целевой бюджет RAM (из ~23 МБ свободной ОЗУ на MiyooCFW):**
- Код бинарника `j2me_pocketgo.elf` + BSS (`g_hw_fb` 150 КБ, микшер/аудио ~64 КБ): **~0.5 МБ**
- Виртуальный экран + `classlib.jar` в памяти + структуры классов/ZIP: **~1.5–2.5 МБ**
- Java-хип (`--heap`, по умолчанию **8 МБ**, до 12 МБ для тяжёлых 3D-игр): **8–12 МБ**
- Итоговый целевой `VmRSS`: **≤ 12–15 МБ** (запас ≥ 8 МБ до OOM-killer).
