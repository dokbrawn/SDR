# Установка и сборка

Проверено на: Fedora Bazzite (host) + контейнер distrobox `sdr-build`,
2 × ADALM-Pluto по USB. Ниже — весь путь от пустой машины до запуска `pluto_link` и `pluto_gui`.

> Всё, что ставится через `sudo make install`, ставится **внутри контейнера**,
> чтобы не засорять host-систему (Bazzite — immutable, `/usr` read-only).

---

## 0. Клонирование репозитория

```bash
git clone https://github.com/dokbrawn/SDR.git
cd SDR
```

Исходники Dear ImGui и ImPlot уже лежат в `thirdparty/imgui` и `thirdparty/implot` (без лишних
примеров и внешних загрузок), поэтому графический интерфейс собирается полностью офлайн.

---

## 1. Системные пакеты

Для Ubuntu/Debian внутри контейнера:

```bash
sudo apt-get install -y cmake g++ gcc pkg-config git \
    libsdl2-dev libgl1-mesa-dev \
    python3-pip python3-setuptools python3-dev python3-numpy python3-matplotlib swig \
    libusb-1.0-0-dev libaio-dev libxml2 libxml2-dev bison flex libcdk5-dev \
    libavahi-common-dev libavahi-client-dev
```

Для Fedora внутри контейнера `sdr-build`:

```bash
sudo dnf install -y cmake gcc gcc-c++ pkgconf-pkg-config git \
    SDL2-devel mesa-libGL-devel \
    python3-numpy python3-matplotlib swig \
    libusb1-devel libaio-devel libxml2-devel bison flex avahi-devel
```

## 2. Библиотеки для Pluto (сборка из исходников)

Порядок важен: SoapySDR → libiio → libad9361-iio → SoapyPlutoSDR.

```bash
mkdir -p ~/build && cd ~/build

git clone --branch soapy-sdr-0.8.1 https://github.com/TelecomDep/SoapySDR.git
cmake -S SoapySDR -B SoapySDR/build && cmake --build SoapySDR/build -j"$(nproc)"
sudo cmake --install SoapySDR/build && sudo ldconfig

git clone --branch v0.24 https://github.com/TelecomDep/libiio.git
cmake -S libiio -B libiio/build && cmake --build libiio/build -j"$(nproc)"
sudo cmake --install libiio/build && sudo ldconfig

git clone --branch v0.3 https://github.com/TelecomDep/libad9361-iio.git
cmake -S libad9361-iio -B libad9361-iio/build && cmake --build libad9361-iio/build -j"$(nproc)"
sudo cmake --install libad9361-iio/build && sudo ldconfig

git clone --branch sdr_gadget_timestamping https://github.com/TelecomDep/SoapyPlutoSDR.git
cmake -S SoapyPlutoSDR -B SoapyPlutoSDR/build && cmake --build SoapyPlutoSDR/build -j"$(nproc)"
sudo cmake --install SoapyPlutoSDR/build && sudo ldconfig
```

Проверка драйвера:

```bash
SoapySDRUtil --info          # должен быть модуль plutosdr
SoapySDRUtil --find          # должен перечислить Pluto с uri=usb:...
```

## 3. Сборка проекта и автотесты

```bash
cd SDR
cmake -S . -B build
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure
```

Цели сборки в `build/`:
- `build/pluto_gui` — визуальный приёмник QPSK на Dear ImGui + ImPlot (собирается при наличии SDL2 и OpenGL);
- `build/pluto_link` — консольный приёмопередатчик SoapySDR (собирается при наличии SoapySDR);
- `build/test_sync` — набор автотестов DSP-тракта (собирается всегда, железо не требует).

Каталог `build/` и `.pcm`-записи перечислены в `.gitignore` и в git не коммитятся.

## 4. Запуск

### Вариант А — визуальный интерфейс `pluto_gui` (занятия 12–14)

```bash
./build/pluto_gui --sim                         # автономная симуляция (+3155 Гц CFO, DC, шум)
./build/pluto_gui                               # автопоиск двух плат Pluto через SoapySDRUtil
./build/pluto_gui --swap                        # поменять местами RX и TX платы
./build/pluto_gui --rx usb:3.4.5 --tx usb:3.5.5 # явно указать URI
```

`pluto_gui` ищет `pluto_link` в одном каталоге с собой (или по пути в `PLUTO_MAIN`).
Горячие клавиши: `0..5` — переключение экранов, `Space` — пауза, `S` — панель `config`.

### Вариант Б — консольный запуск `pluto_link` (два терминала)

```bash
./build/pluto_link rx usb:3.4.5 40 40   # слушает 800 МГц → rx_from_800.pcm
./build/pluto_link tx usb:3.5.5 60 40   # передаёт tx_name.pcm на 800 МГц → rx_from_840.pcm
```

## 5. Типовые ошибки

| Симптом | Причина | Что делать |
|---|---|---|
| `Unable to claim interface ... Device or resource busy` | прошлый процесс не отпустил USB | `pkill -9 -f pluto_link`, подождать 2–3 с, снова `--find` |
| `no device context found` | URI изменился после переподключения | взять актуальный URI из `SoapySDRUtil --find` |
| Сигнал пропадает от руки между платами, плохо декодируется при дефолтном `tx_gain = 30 дБ` | `30 дБ` на шкале Pluto `0..89` — это `-59 дБ` ослабления (~`-52 dBm`); плюс расстройка антенн на 800 МГц | поднять `gain TX` в панели `config` (`S`) до `55–65 дБ`, держать пик `АЦП` в пределах `400–1200 / 2048`, поставить антенны параллельно и скрутить неиспользуемые вторые антенны |
| Созвездие превращается в квадрат, синхронизация срывается | перегрузка 12-битного АЦП (`≥ 2040 / 2048`) | снизить `gain TX` или `gain RX`, чтобы индикатор `клип` погас |
| CMake не собирает `pluto_gui` | в системе/контейнере нет заголовков `SDL2` или `OpenGL` | поставить `libsdl2-dev libgl1-mesa-dev` (или `SDL2-devel mesa-libGL-devel`) и переконфигурировать `cmake -S . -B build` |
