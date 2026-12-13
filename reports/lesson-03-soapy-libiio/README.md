# Неделя 3: SoapySDR и libiio

**Содержание**
* [Занятие 3. Инициализация Pluto через SoapySDR](#занятие-3-инициализация-pluto-через-soapysdr)

---

## Занятие 3. Инициализация Pluto через SoapySDR

**Задача:** перейти от GNU Radio к работе с Pluto из кода на C: открыть устройство, настроить потоки, получить IQ-отсчёты из буфера, установить библиотеки и собрать проект через `CMakeLists.txt`.

**Что сделал:** собрал в контейнере `sdr-build` связку `SoapySDR → libiio → libad9361-iio → SoapyPlutoSDR` и разобрал пример `soapy_pluto_sdr_timestamp.c` (лежит в [`examples/`](../../examples/)). Порядок работы с устройством:
1. `SoapySDRDevice_make` с аргументами `driver=plutosdr`, `uri`, `direct`, `timestamp_every`.
2. `setSampleRate`, `setFrequency`, `setGain` отдельно для RX и TX.
3. `setupStream` для RX и TX в формате CS16.
4. `getStreamMTU`: размеры буферов.
5. `activateStream`, цикл `readStream` / `writeStream`, в конце `deactivateStream`, `closeStream`, `unmake`.

**Результат:** устройство открывается, потоки создаются, MTU: TX 4096 отсчётов, RX 32768 отсчётов.

**Файлы:** [`examples/soapy_pluto_sdr_timestamp.c`](../../examples/soapy_pluto_sdr_timestamp.c).

<details>
<summary>Схема вызовов и формулы</summary>

```mermaid
flowchart TD
    A["SoapySDRDevice_make<br/>driver=plutosdr, uri"] --> B["setSampleRate / setFrequency / setGain<br/>RX и TX"]
    B --> C["setupStream RX и TX<br/>формат CS16"]
    C --> D["getStreamMTU<br/>TX 4096, RX 32768"]
    D --> E["activateStream"]
    E --> F{"цикл"}
    F --> G["readStream"]
    F --> H["writeStream"]
    G --> F
    H --> F
    F -->|"Ctrl+C"| I["deactivateStream, closeStream, unmake"]
```

Отсчёт хранится как комплексное число из двух 16-битных целых (от -32768 до 32767), длительность буфера определяется его размером и частотой дискретизации:

$$x[n] = I[n] + jQ[n], \qquad T_{buf} = \frac{N}{F_s}$$

При $F_s = 1$ МГц буфер RX из 32768 отсчётов длится около 32.8 мс, буфер TX из 4096 отсчётов около 4.1 мс.

</details>
