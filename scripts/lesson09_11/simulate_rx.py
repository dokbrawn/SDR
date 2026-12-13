import sys
import numpy as np

TX_FILE = "tx_fixed.pcm"
OUT_FILE = "rx_from_800.pcm"
FS = 1e6
TTI = 1920
N_TTI = 60


def main(cfo_hz=2500.0, amp=1200.0, noise=20.0, phase=0.7, clip=2047):
    raw = np.fromfile(TX_FILE, dtype=np.int16).astype(np.float64)
    tx = (raw[0::2] + 1j * raw[1::2]) / 16.0
    tx = tx / np.max(np.abs(tx.real)) * amp
    rng = np.random.default_rng(0)

    n = N_TTI * TTI
    sig = np.zeros(n, dtype=np.complex128)
    for k in range(0, N_TTI, 2):
        sig[k * TTI:(k + 1) * TTI] = tx
    delay = 700
    sig = np.roll(sig, delay)
    t = np.arange(n) / FS
    sig = sig * np.exp(1j * (2 * np.pi * cfo_hz * t + phase))
    sig = sig + (22 + 17j)
    sig = sig + noise * (rng.standard_normal(n) + 1j * rng.standard_normal(n))
    re = np.clip(np.round(sig.real), -2048, clip)
    im = np.clip(np.round(sig.imag), -2048, clip)
    out = np.empty(2 * n, dtype=np.int16)
    out[0::2] = re
    out[1::2] = im
    out.tofile(OUT_FILE)
    print(f"{OUT_FILE}: {n} отсчётов, CFO={cfo_hz} Гц, амплитуда={amp}, шум={noise}, клиппинг на {clip}")


if __name__ == "__main__":
    a = [float(v) for v in sys.argv[1:]]
    main(*a)
