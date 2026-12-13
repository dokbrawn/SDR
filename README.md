# SDR-практика: ADALM-Pluto, GNU Radio, SoapySDR, Dear ImGui

Приём и передача сигналов на ADALM-Pluto: от FM-приёмника в GNU Radio и обмена IQ-потоками на C
до приёмника QPSK реального времени на C++17 (символьная синхронизация Гарднера/Фэрроу, грубая
оценка CFO, коррелятор Баркера-13, петля Костаса) с визуальным интерфейсом Dear ImGui + ImPlot.

**Студент:** Анисимов Тимур Юрьевич, группа ИКС-431
**Оборудование:** 2 × ADALM-Pluto, антенны, USB-хаб
**Софт:** GNU Radio Companion, SoapySDR 0.8.1, libiio 0.24, libad9361-iio 0.3,
SoapyPlutoSDR (ветка `sdr_gadget_timestamping`), C11 / C++17, SDL2 + OpenGL 3.3,
Dear ImGui + ImPlot, CMake, Python 3 (numpy, matplotlib)
**Стенд:** Fedora Bazzite, сборка в контейнере distrobox `sdr-build`

---

## С чего начать

| Хочу… | Идти сюда |
|---|---|
| понять, что сделано по неделям и в каком порядке | [CHANGELOG.md](CHANGELOG.md) |
| прочитать отчёты по занятиям | [reports/](reports/) |
| поставить зависимости, собрать и запустить проект | [BUILD.md](BUILD.md) |
| посмотреть устройство C/C++ кода и горячие клавиши GUI | [src/README.md](src/README.md), [scripts/README.md](scripts/README.md) |
| посмотреть минимальный пример работы с SoapySDR | [examples/README.md](examples/README.md) |

## Структура репозитория

```
.
├── README.md                  этот файл
├── BUILD.md                   установка зависимостей, сборка, запуск, типовые ошибки
├── CHANGELOG.md               прогресс по неделям: получилось / не получилось / дальше
├── CMakeLists.txt             сборка pluto_link, pluto_gui и автотеста test_sync
├── reports/                   отчёты по занятиям
│   ├── README.md              оглавление отчётов
│   ├── assets/                скриншоты интерфейса и графики измерений
│   ├── lesson-01-02-fm-and-waterfall/README.md
│   ├── lesson-03-soapy-libiio/README.md
│   ├── lesson-04-06-iq-and-dual-pluto/README.md
│   ├── lesson-07-08-tx-qpsk-shaping/README.md
│   ├── lesson-09-11-rx-symbol-sync/README.md
│   ├── lesson-12-imgui-symbol-sync/README.md
│   ├── lesson-13-freq-sync/README.md
│   └── lesson-14-costas-loop/README.md
├── src/
│   ├── README.md              архитектура pluto_gui и pluto_link, режимы и клавиши
│   ├── main.cpp               точка входа визуального приёмника → pluto_gui
│   ├── app.h / app.cpp        окно SDL2 / OpenGL 3.3, цикл обновления DSP и рендера
│   ├── sdr/main.c             полнодуплексный TX/RX для двух Pluto (SoapySDR, CS16) → pluto_link
│   ├── dsp/                   C++ DSP-тракт: детектор всплесков, CFO, TimingPLL, CostasPLL, декодер
│   └── ui/                    виджеты и 6 экранов визуализации Dear ImGui + ImPlot
├── tests/
│   └── test_sync.cpp          автотесты петель синхронизации и декодера без железа (ctest)
├── scripts/
│   ├── README.md              описание скриптов по этапам курса
│   ├── lesson04_06/           просмотр I, Q и огибающей из .pcm (plot_iq.py)
│   ├── lesson08/              скрипты занятия 8 (Gray-QPSK, SPS = 4)
│   └── lesson09_11/           скрипты занятий 9–11 (SPS = 10, S-кривая Гарднера, clean_real_burst.h)
├── thirdparty/                сабмодули драйверов Pluto + исходники Dear ImGui и ImPlot
└── examples/
    ├── README.md
    └── soapy_pluto_sdr_timestamp.c
```

## Быстрый старт

Полная инструкция — в [BUILD.md](BUILD.md). Сборка, автотесты и запуск:

```bash
git clone https://github.com/dokbrawn/SDR.git
cd SDR
cmake -S . -B build
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure

./build/pluto_gui --sim
./build/pluto_gui

./build/pluto_link rx usb:3.4.5 40 40
./build/pluto_link tx usb:3.5.5 60 40
```

![Общий экран приёмника pluto_gui](reports/assets/lesson12-gui-overview.png)

## Занятия

| № | Тема | Итог | Отчёт |
|---|------|------|-------|
| 1 | FM-приёмник в GNU Radio | звук станции на 101.1 МГц | [lesson-01-02…](reports/lesson-01-02-fm-and-waterfall/README.md#занятие-1-fm-приёмник) |
| 2 | водопад 2.4 ГГц | пакеты своей Wi-Fi сети на 2437 МГц | [lesson-01-02…](reports/lesson-01-02-fm-and-waterfall/README.md#занятие-2-водопад-24-ггц-пакеты-wi-fi) |
| 3 | SoapySDR и libiio, инициализация Pluto | устройство открыто, MTU TX 4096 / RX 32768 | [lesson-03…](reports/lesson-03-soapy-libiio/README.md) |
| 4 | приём IQ-отсчётов | замеры RMS при 0 и 40 дБ, графики IQ | [lesson-04-06…](reports/lesson-04-06-iq-and-dual-pluto/README.md#занятие-4-приём-iq-отсчётов) |
| 5 | проект на два Pluto | `pluto_tx`, `pluto_rx`, `loopback` | [lesson-04-06…](reports/lesson-04-06-iq-and-dual-pluto/README.md#занятие-5-среда-и-проект-для-двух-pluto) |
| 6 | передача между двумя Pluto | IQ-запись 81 млн отсчётов, разбор биений | [lesson-04-06…](reports/lesson-04-06-iq-and-dual-pluto/README.md#занятие-6-приём-и-передача-между-двумя-pluto) |
| 7 | приём-передача на 2 SDR, подготовка к цифре | переход к файловому TX | [lesson-07-08…](reports/lesson-07-08-tx-qpsk-shaping/README.md) |
| 8 | передатчик: биты → QPSK → upsampling → свёртка → TX | кадр передан и принят; кольцо на созвездии без синхронизации | [lesson-07-08…](reports/lesson-07-08-tx-qpsk-shaping/README.md) |
| 9–11 | приёмник: фильтрация, 10 гипотез символьной фазы, S-кривая Гарднера | убран клиппинг АЦП ±2048, нуль Гарднера 7.32 на эфирном всплеске, SER 0.0% (`TIMUR`) | [lesson-09-11…](reports/lesson-09-11-rx-symbol-sync/README.md) |
| 12 | приёмник: символьная синхронизация и визуальный интерфейс ImGui | C++ `TimingPLL` (Фэрроу + ZC / Гарднер / М&М) и интерфейс `pluto_gui` | [lesson-12…](reports/lesson-12-imgui-symbol-sync/README.md) |
| 13 | приёмник: частотная синхронизация | грубый CFO ($x^4$ + БПФ), коррелятор Баркера-13, спектр и водопад | [lesson-13…](reports/lesson-13-freq-sync/README.md) |
| 14 | приёмник: частотная синхронизация, петля Костаса | `CostasPLL` 2-го порядка для QPSK, EVM, голосование пакетов, `ctest` 25/25 | [lesson-14…](reports/lesson-14-costas-loop/README.md) |
| 15 | передача и приём end-to-end: текст, файл, изображение | следующее занятие; пакетный радиотракт готов | в работе |

Прогресс по неделям — в [CHANGELOG.md](CHANGELOG.md).
