import numpy as np

NAME = "TIMUR"
SPS = 10
BASE_AMP = 1500.0
SHIFT_BITS = 4
TTI = 1920
OUTPUT_FILE = "tx_fixed.pcm"


def name_to_bits(name):
    bits = []
    for ch in name:
        v = ord(ch)
        for i in range(7, -1, -1):
            bits.append((v >> i) & 1)
    return np.array(bits, dtype=np.uint8)


def modulate_qpsk(bits):
    if len(bits) % 2:
        bits = bits[:-1]
    pairs = bits.reshape(-1, 2)
    k = 1.0 / np.sqrt(2.0)
    re = np.where(pairs[:, 0] == 0, k, -k)
    im = np.where(pairs[:, 1] == 0, k, -k)
    return (re + 1j * im).astype(np.complex64)


def upsample(symbols, sps):
    out = np.zeros(len(symbols) * sps, dtype=np.complex64)
    out[::sps] = symbols
    return out


def pulse_shape_rect(x, sps):
    return np.convolve(x, np.ones(sps, dtype=np.complex64), mode="full")


def save_cs16(filename, x, amp, shift):
    re = np.round(x.real * amp).astype(np.int32) << shift
    im = np.round(x.imag * amp).astype(np.int32) << shift
    re = np.clip(re, -32768, 32767).astype(np.int16)
    im = np.clip(im, -32768, 32767).astype(np.int16)
    inter = np.empty(2 * len(x), dtype=np.int16)
    inter[0::2] = re
    inter[1::2] = im
    inter.tofile(filename)


if __name__ == "__main__":
    bits = name_to_bits(NAME)
    symbols = modulate_qpsk(bits)
    n_sym = len(symbols)
    full = pulse_shape_rect(upsample(symbols, SPS), SPS)
    packet = full[: n_sym * SPS]
    assert np.allclose(full[n_sym * SPS:], 0), "хвост свёртки должен быть нулевым"
    assert len(packet) % SPS == 0

    repeats = TTI // len(packet)
    buf = np.zeros(TTI, dtype=np.complex64)
    buf[: repeats * len(packet)] = np.tile(packet, repeats)

    save_cs16(OUTPUT_FILE, buf, BASE_AMP, SHIFT_BITS)

    peak = int(np.max(np.abs(np.round(buf.real * BASE_AMP)))) << SHIFT_BITS
    print(f"Имя: {NAME}, бит: {len(bits)}, символов: {n_sym}, SPS: {SPS}")
    print(f"Пакет: {len(packet)} отсчётов (кратно SPS), повторов в буфере: {repeats}")
    print(f"Буфер TTI: {TTI} отсчётов, из них активных {repeats * len(packet)}, тишина {TTI - repeats * len(packet)}")
    print(f"Пик компоненты I/Q в файле: {peak} (из 32768)")
    print(f"Сохранено: {OUTPUT_FILE} ({TTI * 4} байт)")
