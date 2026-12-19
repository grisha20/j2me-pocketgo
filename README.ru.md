# j2me-pocketgo

[English](README.md) | Русский

Эмулятор J2ME, который запускает `.jar` / `.jad` игры прямо на консолях с Allwinner F1C100s и MiyooCFW (BittBoy PocketGo v1, BittBoy v3/v3.5, PowKiddy Q90/V90/Q20 mini). Кладёте игры в `/mnt/roms/JAVA/` и запускаете из gmenu2x, без конвертации на ПК.

Виртуальная машина основана на [Nano-Java](https://github.com/mostazaniikkkk/Nano-Java) v2.0. Поверх неё добавлены целочисленный рендер JSR-184 (M3G) и Mascot Capsule v3, вывод напрямую в `/dev/fb0` с тайловым поворотом ROT90 для портретных игр, OpenCORE AMR-NB, JSR-75 FileConnection, API Nokia/Motorola/Samsung/Siemens и встроенный лаунчер.

Если нужна максимальная скорость в конкретной игре, есть [jar2pocketgo](https://github.com/grisha20/jar2pocketgo), он компилирует `.jar` в нативный бинарник на ПК.

## Проверенные игры

Замеры на PocketGo v1, MiyooCFW 2.0.0-beta.

| Игра | API | FPS | RSS |
| :--- | :--- | :--- | :--- |
| Deep 3D | M3G | 46 | 6.0 МБ |
| Rally Master Pro 3D | M3G | 19-22 | 7.5 МБ |
| S.T.A.L.K.E.R. Mobile HD | M3G + AMR | 13 | 7.7 МБ |
| Galaxy on Fire 2 | M3G | 82-87 (меню) | 7.6 МБ |
| Devil May Cry 3D | Mascot Capsule v3, ROT90 | 24 (меню) | 5.4 МБ |
| Aladdin 2 | MIDP 2.0 + AMR | 33 | 3.4 МБ |
| Revival 2 | MIDP 2.0 | 22 | 3.4 МБ |
| 2 Fast 2 Furious | MIDP 2.0, 208x208 | 21 | 4.8 МБ |
| Gothic 3 | MIDP 2.0, ROT90 | 10 | 3.8 МБ |

Подробнее в [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

<table align="center">
  <tr>
    <td align="center"><img src="docs/screenshots/launcher_hw.png" width="260" alt="Лаунчер" /><br /><sub>Лаунчер</sub></td>
    <td align="center"><img src="docs/screenshots/deep3d_hw.png" width="260" alt="Deep 3D" /><br /><sub>Deep 3D</sub></td>
    <td align="center"><img src="docs/screenshots/stalker_hw.png" width="260" alt="S.T.A.L.K.E.R. Mobile HD" /><br /><sub>S.T.A.L.K.E.R. Mobile HD</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/rally_master_pro.png" width="260" alt="Rally Master Pro 3D" /><br /><sub>Rally Master Pro 3D</sub></td>
    <td align="center"><img src="docs/screenshots/pause_menu.png" width="260" alt="Меню паузы" /><br /><sub>Меню паузы</sub></td>
    <td align="center"><img src="docs/screenshots/numpad.png" width="260" alt="Виртуальная клавиатура" /><br /><sub>Виртуальная клавиатура</sub></td>
  </tr>
</table>

## Установка

Скачайте `j2me-pocketgo-miyoo-uclibc.zip` из [Releases](https://github.com/grisha20/j2me-pocketgo/releases) (архив `musl` нужен только для прошивок на shared-musl). Распакуйте в корень основного раздела SD-карты, положите игры в `/mnt/roms/JAVA/` (`/mnt/roms/J2ME/` тоже подхватывается, если `/mnt/roms/JAVA/` нет) и запустите J2ME PocketGo из раздела Emulators.

Если копируете файлы вручную, а не распаковываете архив прямо на консоли, верните права на запуск (при копировании они часто сбрасываются в 644):

```bash
chmod +x /mnt/emus/j2me-pocketgo/j2me_pocketgo.elf
```

## Управление

| Где | Кнопка | Действие |
| :--- | :--- | :--- |
| Лаунчер | Крестовина, L1/R1 | Прокрутка, по страницам |
| Лаунчер | A или START | Запуск игры |
| Лаунчер | X / Y / SELECT | Избранное / фильтр / выход |
| Игра | START + SELECT или RESET | Меню паузы (масштаб, ROT90, пресеты клавиш, ремап, рестарт, выход) |
| Игра | SELECT + B | Виртуальная клавиатура 0-9 * # |
| Игра | SELECT + A / X / Y | Debug HUD / режим масштаба / звук |

Настройки сохраняются для каждой игры в `.ini`, сохранения RMS лежат отдельно для каждой игры рядом с эмулятором.

## Сборка

Нужны Python 3.8+ и JDK 8+. Хост-раннер для тестов собирается gcc/clang на Linux и macOS или Zig 0.13.0 на Windows. Бинарник для консоли собирается Zig 0.13.0 с sysroot MiyooCFW (uClibc или musl).

```bash
python3 build.py doctor          # показать найденные тулчейны
python3 tools/sdk.py --zig       # по желанию, скачать Zig в .sdk/
python3 tools/sdk.py --miyoo     # по желанию, скачать uClibc-тулчейн MiyooCFW в .sdk/
python3 build.py test            # собрать classlib и хост-раннер, прогнать тесты
python3 build.py release         # собрать ARM-бинарник и zip для SD-карты в release/
```

Пути к тулчейнам можно задать через `J2ME_JAVA_HOME` (или `JAVA_HOME`), `J2ME_ZIG`, `J2ME_MIYOO_TOOLCHAIN` и `J2ME_DYNAMIC_LINKER`.

CI гоняет тесты на Linux и Windows и собирает бинарник для консоли в образах `miyoocfw/toolchain-shared-uclibc` и `miyoocfw/toolchain-shared-musl`. Тег `v*` публикует оба архива в Releases.

## Структура

```
build.py          сборка, тесты, упаковка релиза
tools/            поиск SDK, генератор иконки, прогон игр
src/vm/           VM Nano-Java
src/midp/         LCDUI, 2D-графика, RMS, JSR-75
src/m3g/          рендер M3G и Mascot Capsule v3
src/audio/        микшер, MIDI, WAV, AMR-NB (third_party/opencore-amr)
src/ui/           лаунчер, меню паузы, ремап, клавиатура, настройки игр
src/platform/     miyoo (SDL 1.2 + /dev/fb0), host (headless-раннер для тестов)
classlib/src/     CLDC 1.1, MIDP 2.0, Nokia, M3G, Mascot, вендорные API, JSR-75
tests/            тесты Java и MIDlet
docs/             архитектура и совместимость
```

## Лицензия

Copyright (c) 2026 Grisha Goncharenko. PolyForm Noncommercial License 1.0.0, см. [LICENSE](LICENSE).

Nano-Java распространяется под CC0 1.0 ([LICENSE.Nano-Java](LICENSE.Nano-Java)). OpenCORE AMR-NB под Apache License 2.0.
