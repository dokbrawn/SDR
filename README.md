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
| написать отчёт по следующему занятию | [reports/TEMPLATE.md](reports/TEMPLATE.md) |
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
│   ├── TEMPLATE.md            шаблон отчёта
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
│   ├── main.c                 полнодуплексный TX/RX для двух Pluto (SoapySDR, CS16) → pluto_link
│   ├── gui_main.cpp           точка входа визуального приёмника → pluto_gui
│   ├── app.h / app.cpp        окно SDL2 / OpenGL 3.3, цикл обновления DSP и рендера
│   ├── dsp/                   C++ DSP-тракт: детектор всплесков, CFO, TimingPLL, CostasPLL, декодер
│   └── ui/                    виджеты и 6 экранов визуализации Dear ImGui + ImPlot
├── tests/
│   └── test_sync.cpp          автотесты петель синхронизации и декодера без железа (ctest)
├── scripts/
│   ├── README.md              офлайн-скрипты и архивы экспериментов
│   ├── sdr_common.py          общий Python-код TX/RX (Gray-QPSK, преамбула, CS16)
│   ├── gen_tx_name.py         генерация кадра tx_name.pcm
│   ├── rx_offline.py          офлайн-приёмник .pcm и --selftest
│   ├── plot_iq.py             просмотр I/Q и огибающей из .pcm
│   ├── lesson08/              снапшот скриптов занятия 8
│   └── lesson09_11/           скрипты и эталонный всплеск clean_real_burst.h (занятия 9–11)
├── thirdparty/                сабмодули драйверов Pluto + исходники Dear ImGui и ImPlot
└── examples/
    ├── README.md
    └── soapy_pluto_sdr_timestamp.c
```

## Быстрый старт

Полная инструкция — в [BUILD.md](BUILD.md). Коротко:

```bash
# 1. клонирование и сборка
git clone https://github.com/dokbrawn/SDR.git
cd SDR
cmake -S . -B build
cmake --build build -j"$(nproc)"

# 2. самопроверка DSP-тракта без железа (25 канальных сценариев + живой симулятор)
ctest --test-dir build --output-on-failure

# 3. запуск визуального интерфейса ImGui + ImPlot
./build/pluto_gui --sim          # автономная симуляция без плат
./build/pluto_gui                # автопоиск двух ADALM-Pluto (--swap, --rx usb:.. --tx usb:..)

# 4. запуск консольного радиомодуля напрямую (два терминала)
./build/pluto_link rx usb:3.4.5 40 40
./build/pluto_link tx usb:3.5.5 60 40
```

![Общий экран приёмника pluto_gui](reports/assets/lesson12-gui-overview.png)

## Занятия

| № | Дата | Тема | Итог | Отчёт |
|---|------|------|------|-------|
| 1 | 08.09 | FM-приёмник в GNU Radio | звук станции на 101.1 МГц | [lesson-01-02…](reports/lesson-01-02-fm-and-waterfall/README.md#занятие-1-fm-приёмник-0809) |
| 2 | 15.09 | водопад 2.4 ГГц | пакеты своей Wi-Fi сети на 2437 МГц | [lesson-01-02…](reports/lesson-01-02-fm-and-waterfall/README.md#занятие-2-водопад-24-ггц-пакеты-wi-fi-1509) |
| 3 | 22.09 | SoapySDR и libiio, инициализация Pluto | устройство открыто, MTU TX 4096 / RX 32768 | [lesson-03…](reports/lesson-03-soapy-libiio/README.md) |
| 4 | 29.09 | приём IQ-отсчётов | замеры RMS при 0 и 40 дБ, графики IQ | [lesson-04-06…](reports/lesson-04-06-iq-and-dual-pluto/README.md#занятие-4-приём-iq-отсчётов-2909) |
| 5 | 06.10 | проект на два Pluto | `pluto_tx`, `pluto_rx`, `loopback` | [lesson-04-06…](reports/lesson-04-06-iq-and-dual-pluto/README.md#занятие-5-среда-и-проект-для-двух-pluto-0610) |
| 6 | 13.10 | передача между двумя Pluto | IQ-запись 81 млн отсчётов, разбор биений | [lesson-04-06…](reports/lesson-04-06-iq-and-dual-pluto/README.md#занятие-6-приём-и-передача-между-двумя-pluto-1310) |
| 7 | 20.10 | приём-передача на 2 SDR, подготовка к цифре | переход к файловому TX | [lesson-07-08…](reports/lesson-07-08-tx-qpsk-shaping/README.md) |
| 8 | 27.10 | передатчик: биты → QPSK → upsampling → свёртка → TX | кадр передан и принят; кольцо на созвездии без синхронизации | [lesson-07-08…](reports/lesson-07-08-tx-qpsk-shaping/README.md) |
| 9–11 | 03.11 – 17.11 | приёмник: фильтрация, 10 гипотез символьной фазы, S-кривая Гарднера | устранён клиппинг АЦП ±2048, нуль Гарднера 7.32 на эфирном всплеске, SER 0.0% (`TIMUR`) | [lesson-09-11…](reports/lesson-09-11-rx-symbol-sync/README.md) |
| 12 | 24.11 | приёмник: символьная синхронизация и визуальный интерфейс ImGui | C++ `TimingPLL` (Фэрроу + ZC / Гарднер / М&М) и интерфейс `pluto_gui` (Ахпашев Р.В., Попович И.А., Московских Д., Ошлаков К.) | [lesson-12…](reports/lesson-12-imgui-symbol-sync/README.md) |
| 13 | 01.12 | приёмник: частотная синхронизация (лекция и практика) | грубый CFO ($x^4$ + БПФ), коррелятор Баркера-13, спектр и водопад (Калачиков А.А., Ахпашев Р.В., Попович И.А.) | [lesson-13…](reports/lesson-13-freq-sync/README.md) |
| 14 | 08.12 | приёмник: частотная синхронизация, петля Костаса | `CostasPLL` 2-го порядка для QPSK, EVM, голосование пакетов, `ctest` 25/25 (Ахпашев Р.В., Попович И.А.) | [lesson-14…](reports/lesson-14-costas-loop/README.md) |
| 15 | 22.12 | передача и приём end-to-end: текст, файл, изображение | заключительное занятие в году (впереди); пакетный радиотракт готов (Ахпашев Р.В., Попович И.А.) | после занятия 22.12 |

Прогресс по неделям и разбор сложностей — в [CHANGELOG.md](CHANGELOG.md).
