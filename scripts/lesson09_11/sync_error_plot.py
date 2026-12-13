import re
import sys
import numpy as np
import matplotlib.pyplot as plt

INPUT_H = sys.argv[1] if len(sys.argv) > 1 else "clean_real_burst.h"
SPS = 10
NAME = "TIMUR"
FS = 1e6
ADC_FULL_SCALE = 2048
ACT_FACTOR = 0.3
NOISE_FACTOR = 0.15


def parse_complex_h(filename):
    text = open(filename, "r").read()
    pat = r"(-?\d+(?:\.\d+)?)f\s*([+-])\s*(-?\d+(?:\.\d+)?)f\*I"
    m = re.findall(pat, text)
    data = np.array(
        [float(a) + 1j * float(c) * (1.0 if s == "+" else -1.0) for a, s, c in m],
        dtype=np.complex128,
    )
    decl = re.search(r"clean_burst_len\s*=\s*(\d+)", text)
    if decl and int(decl.group(1)) != len(data):
        raise ValueError(f"В заголовке {decl.group(1)} отсчётов, распознано {len(data)}: парсер потерял строки")
    return data


def name_to_bits(name):
    bits = []
    for ch in name:
        v = ord(ch)
        for i in range(7, -1, -1):
            bits.append((v >> i) & 1)
    return np.array(bits, dtype=np.uint8)


def expected_symbols(name):
    pairs = name_to_bits(name).reshape(-1, 2)
    return np.where(pairs[:, 0] == 0, 1, -1) + 1j * np.where(pairs[:, 1] == 0, 1, -1)


def matched(x):
    return np.convolve(x, np.ones(SPS) / SPS, mode="same")


def symbol_idx(i0, i1, off):
    idx = np.arange(i0, i1)
    return idx[idx % SPS == off]


def energy_scores(y, i0, i1):
    return np.array([np.mean(np.abs(y[symbol_idx(i0, i1, o)]) ** 2) for o in range(SPS)])


def gardner_s_curve(y, i0, i1):
    h = SPS // 2
    pw = np.mean(np.abs(y[i0:i1]) ** 2) + 1e-12
    s = []
    for tau in range(SPS):
        n = symbol_idx(i0 + SPS, i1, tau)
        err = np.real(np.conj(y[n - h]) * (y[n] - y[n - SPS]))
        s.append(np.mean(err) / pw)
    return np.array(s)


def lock_point(s):
    for t in range(SPS):
        a, b = s[t], s[(t + 1) % SPS]
        if a < 0 <= b:
            return (t + (-a) / (b - a)) % SPS
    return None


def estimate_cfo(xa):
    z = xa ** 4
    n = 1 << 17
    sp = np.abs(np.fft.fft(z, n))
    k = int(np.argmax(sp))
    f = np.fft.fftfreq(n, 1.0 / FS)[k]
    return f / 4.0


def decode(d):
    exp = expected_symbols(NAME)
    n = len(exp)
    best = (-1.0, 0, 0)
    for r in range(4):
        dr = np.round(d * (1j) ** r)
        for sh in range(n):
            e = exp[(np.arange(len(dr)) + sh) % n]
            m = np.mean(dr == e)
            if m > best[0]:
                best = (m, r, sh)
    m, r, sh = best
    dr = np.round(d * (1j) ** r)
    pos = (np.arange(len(dr)) + sh) % n
    b0 = np.zeros(n, dtype=np.uint8)
    b1 = np.zeros(n, dtype=np.uint8)
    for p in range(n):
        sel = dr[pos == p]
        if len(sel):
            b0[p] = np.mean(sel.real < 0) > 0.5
            b1[p] = np.mean(sel.imag < 0) > 0.5
    bits = np.empty(2 * n, dtype=np.uint8)
    bits[0::2] = b0
    bits[1::2] = b1
    chars = []
    for i in range(0, len(bits) - 7, 8):
        v = int("".join(str(int(b)) for b in bits[i:i + 8]), 2)
        chars.append(chr(v) if 32 <= v < 127 else "?")
    return m, r, sh, "".join(chars)


print(f"Загрузка {INPUT_H}...")
x = parse_complex_h(INPUT_H)
print(f"Загружено {len(x)} отсчётов (все строки распознаны, включая отрицательную Q).")

peak = max(np.max(np.abs(x.real)), np.max(np.abs(x.imag)))
clip = np.mean((np.abs(x.real) >= ADC_FULL_SCALE - 8) | (np.abs(x.imag) >= ADC_FULL_SCALE - 8))
print(f"Пик I/Q: {peak:.0f} из {ADC_FULL_SCALE}, у потолка АЦП: {100 * clip:.2f}% отсчётов")
if clip > 0.005:
    print("ВНИМАНИЕ: АЦП перегружен, созвездие будет искажено. Уменьшите gain_tx/gain_rx и перезапишите.")

env = np.convolve(np.abs(x), np.ones(20) / 20, mode="same")
emax = np.max(env)
act = np.flatnonzero(env > ACT_FACTOR * emax)
if len(act) < 20 * SPS:
    print("Активный участок слишком короткий: сигнал не найден.")
    sys.exit(1)
i0 = int(act[0]) + 2 * SPS
i1 = int(act[-1]) - 2 * SPS
print(f"Активный участок: [{i0}:{i1}] ({i1 - i0} отсчётов, {(i1 - i0) // SPS} символов)")

noise = x[env < NOISE_FACTOR * emax]
if len(noise) >= 50:
    dc = np.mean(noise)
else:
    dc = 0j
    print("Нет участка тишины для оценки DC, DC не вычитается.")
xd = x - dc
print(f"DC offset: {dc.real:.1f} {'+' if dc.imag >= 0 else '-'} j{abs(dc.imag):.1f}")

y = matched(xd)
scores = energy_scores(y, i0, i1)
best = int(np.argmax(scores))
ref = np.sqrt(scores[best])

fig1, axs = plt.subplots(2, 5, figsize=(20, 8))
axs = axs.flatten()
best_pts = y[symbol_idx(i0, i1, best)] / ref
lim = max(1.3, 1.2 * np.percentile(np.abs(best_pts), 99))
th = np.linspace(0, 2 * np.pi, 200)
for off in range(SPS):
    pts = y[symbol_idx(i0, i1, off)] / ref
    ax = axs[off]
    ax.plot(np.cos(th), np.sin(th), "k:", alpha=0.3)
    ax.scatter(pts.real, pts.imag, c="tab:green" if off == best else "tab:blue", alpha=0.6, s=14, edgecolors="none")
    ax.axhline(0, color="k", ls="--", alpha=0.3)
    ax.axvline(0, color="k", ls="--", alpha=0.3)
    ax.set_title(f"Смещение {off} (энергия {scores[off] / scores[best]:.2f})", fontsize=11)
    ax.set_aspect("equal", adjustable="box")
    ax.set_xlim(-lim, lim)
    ax.set_ylim(-lim, lim)
    ax.grid(True, alpha=0.3)
plt.suptitle(f"10 гипотез символьной синхронизации (DC удалён, CFO не скомпенсирован). Лучшее смещение: {best}", fontsize=15)
plt.tight_layout(rect=[0, 0, 1, 0.95])
plt.savefig("sync_1_constellations.png", dpi=120)
print("Окно 1: созвездия по фазам. Закройте его, чтобы увидеть график Гарднера...")
plt.show()

s_curve = gardner_s_curve(y, i0, i1)
lp = lock_point(s_curve)
h = SPS // 2
n_b = symbol_idx(i0 + SPS, i1, best)
pw = np.mean(np.abs(y[i0:i1]) ** 2) + 1e-12
err_t = np.real(np.conj(y[n_b - h]) * (y[n_b] - y[n_b - SPS])) / pw

fig2, (a1, a2) = plt.subplots(1, 2, figsize=(15, 5))
a1.plot(range(SPS), s_curve, "o-", color="red", lw=1.5, label="Ошибка Гарднера (среднее по символам)")
a1.axhline(0, color="k", ls="--", alpha=0.5)
a1.axvline(best, color="green", ls="-", alpha=0.6, label=f"Максимум энергии: смещение {best}")
if lp is not None:
    a1.axvline(lp, color="purple", ls="--", alpha=0.8, label=f"Нуль Гарднера (наклон +): {lp:.2f}")
a1.set_xlabel("Смещение внутри символа, отсчётов")
a1.set_ylabel("Re{ conj(y[n-T/2]) (y[n] - y[n-T]) } / P")
a1.set_title("S-кривая Гарднера")
a1.set_xticks(range(SPS))
a1.grid(True, alpha=0.3)
a1.legend()
a2.plot(err_t, color="red", lw=1, marker=".", ms=4)
a2.axhline(0, color="k", ls="--", alpha=0.5)
a2.axhline(np.mean(err_t), color="green", ls=":", label=f"среднее {np.mean(err_t):.3f}")
a2.set_xlabel("Номер символа")
a2.set_ylabel("Ошибка Гарднера")
a2.set_title(f"Ошибка по символам при смещении {best}")
a2.grid(True, alpha=0.3)
a2.legend()
plt.tight_layout()
plt.savefig("sync_2_gardner.png", dpi=120)
print(f"Смещение по энергии: {best}; нуль Гарднера: {'нет' if lp is None else f'{lp:.2f}'}")
print("Окно 2: ошибка Гарднера. Закройте его для итогового результата...")
plt.show()

f_cfo = estimate_cfo(xd[i0:i1] * 1.0)
n_abs = np.arange(len(xd))
xc = xd * np.exp(-2j * np.pi * f_cfo * n_abs / FS)
yc = matched(xc)
sc = energy_scores(yc, i0, i1)
best_c = int(np.argmax(sc))
s = yc[symbol_idx(i0, i1, best_c)]
phi = (np.angle(np.mean(s ** 4)) - np.pi) / 4.0
s = s * np.exp(-1j * phi)
s_n = s / np.sqrt(np.mean(np.abs(s) ** 2))
d = np.sign(s.real) + 1j * np.sign(s.imag)
d[d.real == 0] += 1
d[d.imag == 0] += 1j
m, rot, sh, text = decode(d)
ser = 1.0 - m

print(f"Оценка CFO: {f_cfo:.0f} Гц ({f_cfo / (FS / SPS):.4f} цикл/символ)")
print(f"Фаза: {np.degrees(phi):.1f} град, смещение символа после CFO: {best_c}")
print(f"Совпадение символов с эталоном '{NAME}': {100 * m:.1f}% (SER {100 * ser:.1f}%), поворот {90 * rot} град, сдвиг {sh}")
print(f"Декодированный текст (мажоритарно по повторам): {text}")

fig3, ax = plt.subplots(figsize=(6.5, 6.5))
ideal = np.array([1 + 1j, -1 + 1j, -1 - 1j, 1 - 1j]) / np.sqrt(2)
ax.scatter(s_n.real, s_n.imag, s=16, alpha=0.6, edgecolors="none", label="принятые")
ax.scatter(ideal.real, ideal.imag, c="red", marker="x", s=100, label="идеальные")
ax.axhline(0, color="k", ls="--", alpha=0.3)
ax.axvline(0, color="k", ls="--", alpha=0.3)
lim3 = max(1.3, 1.2 * np.percentile(np.abs(s_n), 99))
ax.set_xlim(-lim3, lim3)
ax.set_ylim(-lim3, lim3)
ax.set_aspect("equal", adjustable="box")
ax.grid(True, alpha=0.3)
ax.legend(loc="upper right")
ax.set_title(f"После DC, CFO ({f_cfo:.0f} Гц) и фазы. SER {100 * ser:.1f}%, текст: {text}")
plt.tight_layout()
plt.savefig("sync_3_final.png", dpi=120)
plt.show()
