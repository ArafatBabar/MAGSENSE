"""NumPy / SciPy spectral analysis with transparent window, scaling & ENBW metadata."""

import numpy as np
from scipy.signal import windows

_WINDOW_META = {
    "hann": ("Hann", 1.500),
    "hamming": ("Hamming", 1.363),
    "blackman": ("Blackman", 1.727),
    "rect": ("Rectangular", 1.000),
}


def compute_fft_spectrum(
    time_s: np.ndarray,
    signal: np.ndarray,
    window_type: str = "hann",
    scaling: str = "peak",
) -> dict:
    """
    Compute single-sided windowed FFT spectrum and in-band SNR with honest scaling metadata.

    Parameters
    ----------
    time_s : 1D timestamps (s)
    signal : 1D samples (uT)
    window_type : 'hann' | 'hamming' | 'blackman' | 'rect'
    scaling : 'peak' (0-to-peak uT) | 'rms' (uT_rms) | 'asd' (uT/sqrt(Hz))
    """
    n = len(signal)
    w_key = window_type.lower() if window_type.lower() in _WINDOW_META else "hann"
    w_name, enbw_factor = _WINDOW_META[w_key]
    sc_key = scaling.lower() if scaling.lower() in ("peak", "rms", "asd") else "peak"

    if n < 32 or len(time_s) != n:
        return {
            "freqs_hz": np.empty(0, dtype=np.float64),
            "amplitudes_ut": np.empty(0, dtype=np.float64),
            "peak_freq_hz": 0.0,
            "peak_amp_ut": 0.0,
            "snr_db": 0.0,
            "sample_rate_hz": 0.0,
            "nyquist_hz": 0.0,
            "freq_res_hz": 0.0,
            "enbw_hz": 0.0,
            "window_name": w_name,
            "scaling": sc_key,
            "n_fft": int(n),
        }

    diffs = np.diff(time_s)
    valid = diffs[diffs > 1e-6]
    dt = float(np.median(valid)) if len(valid) > 0 else 0.01
    fs = 1.0 / dt
    nyquist = 0.5 * fs
    df = fs / float(n)
    enbw_hz = enbw_factor * df

    detrended = signal.astype(np.float64) - np.mean(signal)
    if w_key == "blackman":
        win = windows.blackman(n, sym=False)
    elif w_key == "hamming":
        win = windows.hamming(n, sym=False)
    elif w_key == "rect":
        win = np.ones(n, dtype=np.float64)
    else:
        win = windows.hann(n, sym=False)

    coherent_gain = float(np.mean(win))
    win_power_sum = float(np.sum(win ** 2))

    fft_vals = np.fft.rfft(detrended * win)
    freqs = np.fft.rfftfreq(n, d=dt)

    # Single-sided peak amplitude (corrects coherent gain so sine A*sin(2*pi*f*t) -> exactly A)
    peak_amps = (2.0 / (n * max(coherent_gain, 1e-9))) * np.abs(fft_vals)
    if len(peak_amps) > 0:
        peak_amps[0] = 0.0  # DC suppressed by detrend
        if n % 2 == 0 and len(peak_amps) > 1:
            peak_amps[-1] *= 0.5  # Unmirrored Nyquist bin

    if sc_key == "rms":
        amps = peak_amps / np.sqrt(2.0)
    elif sc_key == "asd":
        # Amplitude Spectral Density: uT / sqrt(Hz)
        psd = (2.0 / max(fs * win_power_sum, 1e-12)) * (np.abs(fft_vals) ** 2)
        if len(psd) > 0:
            psd[0] = 0.0
            if n % 2 == 0 and len(psd) > 1:
                psd[-1] *= 0.5
        amps = np.sqrt(psd)
    else:
        amps = peak_amps

    if len(amps) > 4:
        peak_idx = int(np.argmax(amps[1:]) + 1)
        peak_freq = float(freqs[peak_idx])
        peak_amp = float(amps[peak_idx])

        # Compute in-band SNR using peak power spectrum (window main lobe span)
        lobe_half = 3 if w_key == "blackman" else (1 if w_key == "rect" else 2)
        power = peak_amps ** 2
        lo = max(1, peak_idx - lobe_half)
        hi = min(len(power), peak_idx + lobe_half + 1)
        sig_power = float(np.sum(power[lo:hi]))

        noise_mask = np.ones(len(power), dtype=bool)
        noise_mask[0] = False
        noise_mask[lo:hi] = False
        noise_power = float(np.sum(power[noise_mask]))
        if noise_power > 1e-18:
            snr_db = float(np.clip(10.0 * np.log10(max(sig_power, 1e-18) / noise_power), -40.0, 120.0))
        else:
            snr_db = 120.0
    else:
        peak_freq, peak_amp, snr_db = 0.0, 0.0, 0.0

    return {
        "freqs_hz": freqs,
        "amplitudes_ut": amps,
        "peak_freq_hz": peak_freq,
        "peak_amp_ut": peak_amp,
        "snr_db": snr_db,
        "sample_rate_hz": float(fs),
        "nyquist_hz": float(nyquist),
        "freq_res_hz": float(df),
        "enbw_hz": float(enbw_hz),
        "window_name": w_name,
        "scaling": sc_key,
        "n_fft": int(n),
    }
