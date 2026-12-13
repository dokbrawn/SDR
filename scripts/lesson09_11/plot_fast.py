import sys
import matplotlib
matplotlib.use("Agg")
import numpy as np
import matplotlib.pyplot as plt

NAME = sys.argv[1] if len(sys.argv) > 1 else "rx_gui_rec.pcm"
WIN = 50000
ADC_FULL_SCALE = 2048

try:
    raw = np.fromfile(NAME, dtype=np.int16)
    if len(raw) % 2:
        raw = raw[:-1]
    iq = raw.reshape(-1, 2)
    real = iq[:, 0].astype(np.float32)
    imag = iq[:, 1].astype(np.float32)
    mag = np.abs(real + 1j * imag)
    n = len(real)
    print(f"Загружено {n} сэмплов")

    clip = np.mean((np.abs(real) >= ADC_FULL_SCALE - 8) | (np.abs(imag) >= ADC_FULL_SCALE - 8))
    print(f"Пик I/Q: {max(np.max(np.abs(real)), np.max(np.abs(imag))):.0f} из {ADC_FULL_SCALE}, у потолка АЦП: {100 * clip:.2f}%")
    if clip > 0.005:
        print("ВНИМАНИЕ: АЦП перегружен. Уменьшите gain_tx/gain_rx.")

    w = min(WIN, n)
    c = np.arange(w)
    plt.figure(figsize=(14, 6))
    plt.plot(c, imag[:w], color="red", lw=0.5, label="Q")
    plt.plot(c, real[:w], color="blue", lw=0.5, label="I")
    plt.plot(c, mag[:w], color="black", lw=1.5, label="Модуль")
    plt.axhline(ADC_FULL_SCALE, color="gray", ls="--", lw=0.8)
    plt.axhline(-ADC_FULL_SCALE, color="gray", ls="--", lw=0.8)
    plt.title("Данные RX (начало файла), пунктир: потолок АЦП ±2048")
    plt.xlabel("Номер отсчета")
    plt.ylabel("Амплитуда (int16)")
    plt.legend()
    plt.grid(True)
    plt.savefig("rx_quick_view.png", dpi=150)
    print("График сохранен в rx_quick_view.png")
except FileNotFoundError:
    print(f"Файл '{NAME}' не найден")
except Exception as e:
    print(f"Ошибка: {e}")
