# Скрипты обработки

| Файл / каталог | Назначение |
|---|---|
| [`sdr_common.py`](sdr_common.py) | общая кодовая база TX и RX (занятие 9): биты↔ASCII, Gray-QPSK, преамбула, upsampling, прямоугольный импульс и согласованный фильтр, чтение/запись CS16 |
| [`gen_tx_name.py`](gen_tx_name.py) | генератор кадра `tx_name.pcm` для `pluto_link tx` |
| [`rx_offline.py`](rx_offline.py) | офлайн-приёмник записей `.pcm`: `decode`, `constellation`, `magnitude`, `--selftest` |
| [`plot_iq.py`](plot_iq.py) | I, Q и огибающая из `.pcm`: окно, произвольный offset, savefig |
| [`plot_original.py`](plot_original.py) | первый скрипт графика (занятие 4), оставлен для истории |
| [`lesson08/`](lesson08/) | снапшот скриптов занятия 8 (`SPS = 4`, без синхронизации) |
| [`lesson09_11/`](lesson09_11/) | скрипты и эталонный эфирный всплеск занятий 9–11 (`SPS = 10`, `TTI = 1920`, 10 гипотез фазы, S-кривая Гарднера, `clean_real_burst.h`) |

## Скрипты занятий 9–11 (`scripts/lesson09_11/`)

- `tx_generator.py` — формирование импульсного буфера `TTI = 1920` (`SPS = 10`, `BASE_AMP = 1500`, `SHIFT_BITS = 4`) в `tx_fixed.pcm`.
- `extract_to_h.py` — поиск чистого всплеска без клиппинга АЦП (`±2048`) в `.pcm`-записи с Pluto и экспорт в C-массив `clean_real_burst.h`.
- `sync_error_plot.py` — сравнение 10 гипотез символьной синхронизации по энергии, построение S-кривой детектора Гарднера, компенсация грубого CFO (`x⁴` + БПФ) и декодирование `TIMUR` на реальном всплеске `clean_real_burst.h`.
- `simulate_rx.py`, `plot_fast.py` — быстрая проверка приёмной цепочки и просмотр начала `.pcm`-записи с линией потолка АЦП `±2048`.

Запуск проверки на сохранённом реальном всплеске с Pluto:

```bash
cd scripts/lesson09_11
python3 sync_error_plot.py clean_real_burst.h
```

## Офлайн-приёмник `rx_offline.py`

```bash
python3 scripts/rx_offline.py --selftest
python3 scripts/rx_offline.py rx_from_800.pcm decode
```

Самотест прогоняет синтетический канал (Δf 1700 Гц, задержка 1234 отсчёта, фаза 0.7 рад, шум)
и сетку расстроек до ±9 кГц при SNR 10–25 дБ (`24/24` кадра). Начиная с занятия 12 основная
обработка реального времени перенесена на C++ в [`../src/dsp/`](../src/dsp/).
