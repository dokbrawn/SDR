# Отчёты по занятиям

Здесь лежат отчёты по практическим занятиям.

## Как устроено

```
reports/
├── README.md                              этот файл
├── assets/                                скриншоты интерфейса и графики измерений
├── lesson-01-02-fm-and-waterfall/         занятия 1–2: GNU Radio, FM-приёмник и водопад Wi-Fi
├── lesson-03-soapy-libiio/                занятие 3: SoapySDR и libiio
├── lesson-04-06-iq-and-dual-pluto/        занятия 4–6: IQ-отсчёты и обмен между двумя Pluto
├── lesson-07-08-tx-qpsk-shaping/          занятия 7–8: передатчик QPSK и формирование импульсов
├── lesson-09-11-rx-symbol-sync/           занятия 9–11: выбор символьной фазы и S-кривая Гарднера
├── lesson-12-imgui-symbol-sync/           занятие 12: TimingPLL в C++ и интерфейс ImGui
├── lesson-13-freq-sync/                   занятие 13: грубый CFO, маркер Баркера-13 и водопад
└── lesson-14-costas-loop/                 занятие 14: петля Костаса QPSK, EVM и автотесты
```

Внутри каждого каталога лежит `README.md`, чтобы GitHub открывал отчёт сразу при переходе в папку.
Все графики и скриншоты хранятся в `reports/assets/`, сырые `.pcm`-записи добавлены в `.gitignore`.
