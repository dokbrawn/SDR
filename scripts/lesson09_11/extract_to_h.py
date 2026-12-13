import sys
import numpy as np

INPUT_FILE = sys.argv[1] if len(sys.argv) > 1 else "rx_gui_rec.pcm"
OUTPUT_H = sys.argv[2] if len(sys.argv) > 2 else "clean_real_burst.h"
TTI = 1920
MARGIN = 60
SMOOTH = 16
ADC_FULL_SCALE = 2048


def read_cs16(filename):
    raw = np.fromfile(filename, dtype=np.int16)
    if len(raw) % 2:
        raw = raw[:-1]
    iq = raw.reshape(-1, 2)
    return iq[:, 0].astype(np.float64) + 1j * iq[:, 1].astype(np.float64)


def fmt_c_complex(s):
    sign = "+" if s.imag >= 0 else "-"
    return f"{s.real:.1f}f {sign} {abs(s.imag):.1f}f*I"


x = read_cs16(INPUT_FILE)
print(f"Файл {INPUT_FILE}: {len(x)} отсчётов")

peak = max(np.max(np.abs(x.real)), np.max(np.abs(x.imag)))
clip_frac = np.mean((np.abs(x.real) >= ADC_FULL_SCALE - 8) | (np.abs(x.imag) >= ADC_FULL_SCALE - 8))
print(f"Пик I/Q: {peak:.0f} из {ADC_FULL_SCALE}, доля отсчётов у потолка АЦП: {100 * clip_frac:.2f}%")

env = np.convolve(np.abs(x), np.ones(SMOOTH) / SMOOTH, mode="same")
thr = 0.3 * np.percentile(env, 99.5)
act = env > thr
edges = np.flatnonzero(act[1:] & ~act[:-1]) + 1
falls = np.flatnonzero(~act[1:] & act[:-1]) + 1

bursts = []
for s in edges:
    e = falls[falls > s]
    if len(e) == 0:
        continue
    length = e[0] - s
    if 0.7 * TTI <= length <= 1.15 * TTI and s >= MARGIN and s + TTI + MARGIN <= len(x):
        bursts.append((s, e[0]))

print(f"Найдено полных всплесков: {len(bursts)}")
if not bursts:
    print("Полный всплеск длиной ~1920 не найден. Проверьте TX/RX, усиление и что TX шлёт через буфер.")
    sys.exit(1)

s, e = bursts[len(bursts) // 2]
a = s - MARGIN
b = s + TTI + MARGIN
burst = x[a:b]
print(f"Выбран всплеск: начало {s}, конец {e}, длина {e - s}. Вырезано [{a}:{b}] ({len(burst)} отсчётов)")

inner = x[s + 10:e - 10]
print(f"Средняя |x| внутри всплеска: {np.mean(np.abs(inner)):.1f}")
print(f"Клиппинг внутри всплеска: I {100 * np.mean(np.abs(inner.real) >= ADC_FULL_SCALE - 8):.1f}%, "
      f"Q {100 * np.mean(np.abs(inner.imag) >= ADC_FULL_SCALE - 8):.1f}%")
if clip_frac > 0.005:
    print("ВНИМАНИЕ: АЦП перегружен. Уменьшите gain_tx и/или gain_rx и запишите заново.")

with open(OUTPUT_H, "w") as f:
    f.write("#include <complex.h>\n\n")
    f.write(f"const int clean_burst_len = {len(burst)};\n")
    f.write(f"const int clean_burst_start = {MARGIN};\n")
    f.write("float complex clean_burst[] = {\n")
    for i, v in enumerate(burst):
        f.write("    " + fmt_c_complex(v) + ("," if i < len(burst) - 1 else "") + "\n")
    f.write("};\n")

print(f"Готово: {OUTPUT_H}")
