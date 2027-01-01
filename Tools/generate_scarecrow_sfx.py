# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》稻草人三件音效生成器（自制程序化，无第三方素材）
================================================================
生成三件一次性 3D 音频（Catalog 槽位见 Source/LastDawn/Audio/
LDAudioManager.cpp 的 MakeSoftSound 路径，语义见同目录 README
「稻草人三件待配资产」与 PlayScarecrowTearing/TornDown/Repaired）：
  - Content/Audio/SFX/SC_ScarecrowTearing.ogg
    感染者撕扯稻草人（Scarecrow 类别：40 m 裁剪、全局节流键
    0.9 s、单座 2.5 s 连播、音高随机 0.92~1.08）：0.75 s，
    峰值 -6 dBFS（连播不刺耳），首尾干净不带长尾。
  - Content/Audio/SFX/SC_ScarecrowTornDown.ogg
    稻草人被撕烂失效（破损翻转时播，音量 0.95）：1.50 s，
    峰值 -3 dBFS。
  - Content/Audio/SFX/SC_ScarecrowRepaired.ogg
    稻草人修好恢复引怪（音量 0.8、音高不随机，确认反馈）：
    0.85 s，峰值 -6 dBFS。

方法与铃声/照明弹/投掷各批同口径：python3 标准库
math/random/wave/struct，确定性种子，44100 Hz 单声道 16-bit PCM
中间 WAV，再 ffmpeg libvorbis -q:a 5 编码 OGG。合成不用纯正弦
哔哔声：布料撕裂 = 噪声带通扫频（中心频率上扫模拟纤维逐根
断裂）+ 子撕裂包络；稻草哗啦 = 颗粒噪声（大量短衰减噪声粒，
带通 1500~6000 Hz 干草窸窣频段）；木杆闷响/敲定 = 低频正弦
下扫衰减 + 木质非谐分音 + 噪声咔哒；麻绳勒紧 = 频率游走的
粘滑摩擦吱呀（振幅高频抖动）+ 带通噪声。不借用任何录音。

用法（系统环境，需 ffmpeg）：python3 Tools/generate_scarecrow_sfx.py
只重生成某一件：python3 Tools/generate_scarecrow_sfx.py tearing|torndown|repaired
重跑覆盖同名 OGG（幂等）；改参数后重跑，再跑
Tools/EditorScripts/import_audio_assets.py（FORCE_REIMPORT）刷新资产。
授权与参数记录：Content/Audio/LICENSES/SC_ScarecrowSFX_SelfMade.txt。
"""

import math
import os
import random
import struct
import subprocess
import sys
import tempfile
import wave

SR = 44100
AUDIO_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                         "..", "Content", "Audio")
SFX_DIR = os.path.join(AUDIO_DIR, "SFX")


def lowpass(samples, cutoff_fn):
    """一阶低通，cutoff_fn(t) 给时变截止频率 Hz（同铃声批）。"""
    out = []
    y = 0.0
    for i, x in enumerate(samples):
        fc = max(20.0, cutoff_fn(i / SR))
        a = 1.0 - math.exp(-2.0 * math.pi * fc / SR)
        y += a * (x - y)
        out.append(y)
    return out


def bandpass_noise(rng, n, lo_fn, hi_fn):
    """白噪声带通：低通(hi) - 低通(lo)，上下限均可时变扫频。"""
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    hi = lowpass(noise, hi_fn)
    lo = lowpass(noise, lo_fn)
    return [hi[i] - lo[i] for i in range(n)]


def normalize(samples, peak_db):
    peak = max(abs(v) for v in samples) or 1.0
    target = 10.0 ** (peak_db / 20.0)
    return [v * target / peak for v in samples]


def fade_edges(samples, fade_in_s=0.003, fade_out_s=0.10):
    n = len(samples)
    fi = int(fade_in_s * SR)
    fo = int(fade_out_s * SR)
    for i in range(min(fi, n)):
        samples[i] *= i / float(fi)
    for i in range(min(fo, n)):
        samples[n - 1 - i] *= i / float(fo)
    return samples


def add_grains(out, rng, t_start, t_end, count, amp_lo, amp_hi,
               decay_lo=0.004, decay_hi=0.016, skew=1.0):
    """稻草颗粒层：count 个短衰减噪声粒散布在 [t_start, t_end]，
    时刻按 skew 次方分布（>1 偏向前段）；整层最后由调用方带通
    成干草窸窣频段，这里先写进独立层再叠加。"""
    n = len(out)
    for _ in range(count):
        t = t_start + (t_end - t_start) * (rng.random() ** skew)
        pos = int(t * SR)
        amp = rng.uniform(amp_lo, amp_hi)
        decay = rng.uniform(decay_lo, decay_hi)
        for k in range(int(decay * 6 * SR)):
            if pos + k < n:
                out[pos + k] += amp * math.exp(-k / (decay * SR)) \
                    * rng.uniform(-1.0, 1.0)


def straw_layer(rng, n, t_start, t_end, count, amp, skew=1.0):
    """颗粒噪声过 1500~6000 Hz 带通 = 干稻草摩擦窸窣。"""
    layer = [0.0] * n
    add_grains(layer, rng, t_start, t_end, count, amp * 0.4, amp,
               skew=skew)
    hi = lowpass(layer, lambda t: 6000.0)
    lo = lowpass(layer, lambda t: 1500.0)
    return [hi[i] - lo[i] for i in range(n)]


def add_wood_thump(out, t0, gain, f_start=130.0, f_end=58.0, tau=0.16):
    """木杆倒地闷响：正弦频率指数下扫 + 快衰，远距离靠低频传。"""
    start = int(t0 * SR)
    phase = 0.0
    for k in range(int(0.6 * SR)):
        idx = start + k
        if idx >= len(out):
            break
        t = k / SR
        freq = f_end + (f_start - f_end) * math.exp(-t / 0.04)
        phase += 2.0 * math.pi * freq / SR
        out[idx] += gain * math.sin(phase) * math.exp(-t / tau)


def add_wood_knock(out, rng, t0, gain, pitch=1.0):
    """木杆敲定一声：木质非谐分音（196/523/1047 Hz 快衰）+
    敲击噪声咔哒（低通 2400 Hz），短促实心不带金属尾。"""
    start = int(t0 * SR)
    for freq, p_amp, tau in [(196.0, 0.9, 0.09), (523.0, 0.55, 0.045),
                             (1047.0, 0.28, 0.02)]:
        length = int(tau * 6.9 * SR)
        for k in range(length):
            idx = start + k
            if idx >= len(out):
                break
            out[idx] += gain * p_amp * math.exp(-k / (tau * SR)) \
                * math.sin(2.0 * math.pi * freq * pitch * k / SR)
    burst = [rng.uniform(-1.0, 1.0) for _ in range(int(0.05 * SR))]
    burst = lowpass(burst, lambda t: 2400.0)
    for k, v in enumerate(burst):
        if start + k < len(out):
            out[start + k] += gain * 0.8 * v * math.exp(-k / (0.008 * SR))


def make_tearing():
    """0.75 s：布料撕扯三子撕（0.02/0.20/0.40 s，幅度递减，
    带通中心 900->2600 Hz 上扫、带宽随撕开变宽）+ 稻草窸窣
    颗粒层（前密后疏）+ 布料低频扑动底。连播型：峰值 -6 dBFS，
    尾巴 0.12 s 淡出收干净，音高随机 +-8% 仍自然（无固定音高
    成分主导）。"""
    rng = random.Random(20270131)
    dur = 0.75
    n = int(dur * SR)
    # 撕裂带通扫频：lo 700->2200、hi 3000->7500（纤维断裂声
    # 随裂口变大由闷转脆），扫频集中在前 0.5 s
    def sweep(t, a, b):
        return a + (b - a) * min(1.0, t / 0.5)
    rip = bandpass_noise(rng, n, lambda t: sweep(t, 700.0, 2200.0),
                         lambda t: sweep(t, 3000.0, 7500.0))
    out = [0.0] * n
    # 三子撕包络：每撕快起（8 ms）后指数衰减 tau 90 ms，
    # 模拟爪子一扯一顿；幅度 1/0.75/0.5
    for t0, gain in [(0.02, 1.0), (0.20, 0.75), (0.40, 0.5)]:
        start = int(t0 * SR)
        for k in range(n - start):
            t = k / SR
            env = min(1.0, t / 0.008) * math.exp(-t / 0.09)
            out[start + k] += rip[start + k] * gain * 2.6 * env
    # 稻草窸窣：260 粒，偏向前段（skew 1.5），随撕扯渐弱
    straw = straw_layer(rng, n, 0.0, 0.68, 260, 0.55, skew=1.5)
    for i in range(n):
        out[i] += straw[i] * 1.4
    # 布料扑动底：低通 450 Hz 噪声，包络跟三子撕走低频量感
    flap = lowpass([rng.uniform(-1.0, 1.0) for _ in range(n)],
                   lambda t: 450.0)
    for t0, gain in [(0.02, 1.0), (0.20, 0.7), (0.40, 0.45)]:
        start = int(t0 * SR)
        for k in range(n - start):
            out[start + k] += flap[start + k] * gain * 0.9 \
                * math.exp(-k / (0.11 * SR))
    return fade_edges(normalize(out, -6.0), 0.003, 0.12)


def make_torn_down():
    """1.50 s：布料大撕裂（0.02 s 起，带通 600->1800 /
    2600->6800 Hz 扫频、tau 0.22 s 长撕）+ 稻草崩塌哗啦
    （520 粒颗粒 0.05~1.35 s，中段最密）+ 木架断裂咔嚓
    （0.48 s 带通噪声爆 + 木质分音）+ 木杆倒地闷响
    （0.85 s 正弦 130->58 Hz 下扫 + 低通噪声土响，1.18 s
    小弹跳敲击收尾）。峰值 -3 dBFS，失效事件要压得住场。"""
    rng = random.Random(20270132)
    dur = 1.50
    n = int(dur * SR)
    out = [0.0] * n
    # 大撕裂：单次长撕 + 0.30 s 补撕一口（幅度 0.6）
    def sweep(t, a, b):
        return a + (b - a) * min(1.0, t / 0.55)
    rip = bandpass_noise(rng, n, lambda t: sweep(t, 600.0, 1800.0),
                         lambda t: sweep(t, 2600.0, 6800.0))
    for t0, gain, tau in [(0.02, 1.0, 0.22), (0.30, 0.6, 0.14)]:
        start = int(t0 * SR)
        for k in range(n - start):
            t = k / SR
            env = min(1.0, t / 0.010) * math.exp(-t / tau)
            out[start + k] += rip[start + k] * gain * 2.8 * env
    # 稻草崩塌哗啦：颗粒时刻用两段分布拼中段峰值
    # （0.05~0.75 s 偏后 + 0.45~1.35 s 偏前，峰在 0.5~0.8 s）
    straw_a = straw_layer(rng, n, 0.05, 0.80, 300, 0.6, skew=0.6)
    straw_b = straw_layer(rng, n, 0.45, 1.38, 260, 0.5, skew=1.8)
    for i in range(n):
        out[i] += (straw_a[i] + straw_b[i]) * 1.5
    # 木架断裂咔嚓：0.48 s 带通（900~4200 Hz）噪声爆快衰
    crack_len = int(0.16 * SR)
    crack = bandpass_noise(rng, crack_len, lambda t: 900.0,
                           lambda t: 4200.0)
    start = int(0.48 * SR)
    for k, v in enumerate(crack):
        out[start + k] += v * 2.2 * math.exp(-k / (0.025 * SR))
    add_wood_knock(out, rng, 0.48, 0.55, pitch=0.82)
    # 木杆倒地：0.85 s 闷响 + 落地土响（低通 380 Hz 噪声）
    add_wood_thump(out, 0.85, 1.15)
    dirt = lowpass([rng.uniform(-1.0, 1.0) for _ in range(n)],
                   lambda t: 380.0)
    start = int(0.85 * SR)
    for k in range(n - start):
        out[start + k] += dirt[start + k] * 1.1 \
            * math.exp(-k / (0.14 * SR))
    # 弹跳小敲 + 稻草落定细粒收尾
    add_wood_knock(out, rng, 1.18, 0.35, pitch=1.05)
    settle = straw_layer(rng, n, 1.05, 1.45, 70, 0.3, skew=1.6)
    for i in range(n):
        out[i] += settle[i]
    return fade_edges(normalize(out, -3.0), 0.003, 0.18)


def make_repaired():
    """0.85 s：稻草塞实窸窣（0.02~0.42 s 颗粒层）+ 麻绳勒紧
    吱呀（0.10~0.52 s，基频 320->520 Hz 游走 + 43 Hz 粘滑
    振幅抖动 + 带通摩擦噪声）+ 布料拍实（0.50 s 低通噪声
    闷拍）+ 木杆敲定两声（0.58/0.73 s，第二声略高略响作
    「修好了」确认落点，音高代码侧不随机）。峰值 -6 dBFS，
    不做电子提示音。"""
    rng = random.Random(20270133)
    dur = 0.85
    n = int(dur * SR)
    out = [0.0] * n
    # 稻草塞实：颗粒前密、塞到 0.42 s 收
    straw = straw_layer(rng, n, 0.02, 0.44, 200, 0.5, skew=1.3)
    for i in range(n):
        out[i] += straw[i] * 1.3
    # 麻绳勒紧吱呀：正弦基频随拉力上升并游走，振幅被 43 Hz
    # 粘滑抖动调制（绳纤维一格格滑动），叠带通摩擦噪声；
    # 包络 0.10 s 起、0.52 s 收（勒紧后松手）
    creak_start = int(0.10 * SR)
    creak_len = int(0.42 * SR)
    phase = 0.0
    friction = bandpass_noise(rng, creak_len, lambda t: 1100.0,
                              lambda t: 3800.0)
    for k in range(creak_len):
        t = k / SR
        frac = t / 0.42
        freq = 320.0 + 200.0 * frac \
            + 55.0 * math.sin(2.0 * math.pi * 3.1 * t)
        phase += 2.0 * math.pi * freq / SR
        stick_slip = 0.55 + 0.45 * math.sin(2.0 * math.pi * 43.0 * t)
        env = math.sin(math.pi * min(1.0, frac)) ** 1.5
        out[creak_start + k] += env * (
            0.30 * stick_slip * math.sin(phase)
            + 0.16 * stick_slip
            * math.sin(2.0 * phase + 0.7)
            + friction[k] * 0.55)
    # 布料拍实：0.50 s 低通 700 Hz 噪声闷拍（手掌拍平布面）
    pat = lowpass([rng.uniform(-1.0, 1.0) for _ in range(n)],
                  lambda t: 700.0)
    start = int(0.50 * SR)
    for k in range(n - start):
        t = k / SR
        env = min(1.0, t / 0.006) * math.exp(-t / 0.045)
        out[start + k] += pat[start + k] * 1.5 * env
    # 木杆敲定两声：第二声音高 x1.07、幅度更高 = 确认落点
    add_wood_knock(out, rng, 0.58, 0.85, pitch=1.0)
    add_wood_knock(out, rng, 0.73, 1.0, pitch=1.07)
    return fade_edges(normalize(out, -6.0), 0.003, 0.08)


def write_ogg(samples, name, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tmp:
        wav_path = tmp.name
    try:
        with wave.open(wav_path, "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(SR)
            frames = b"".join(
                struct.pack("<h", int(max(-1.0, min(1.0, v)) * 32767))
                for v in samples)
            w.writeframes(frames)
        ogg_path = os.path.join(out_dir, name)
        subprocess.run(
            ["ffmpeg", "-y", "-v", "error", "-i", wav_path,
             "-c:a", "libvorbis", "-q:a", "5", ogg_path],
            check=True)
        peak = max(abs(v) for v in samples) or 1.0
        rms = math.sqrt(sum(v * v for v in samples) / len(samples)) or 1.0
        print("wrote %s (%.2f s, %d bytes, peak %.1f dBFS, RMS %.1f dBFS)"
              % (name, len(samples) / SR, os.path.getsize(ogg_path),
                 20.0 * math.log10(peak), 20.0 * math.log10(rms)))
    finally:
        os.unlink(wav_path)


def main():
    only = sys.argv[1] if len(sys.argv) > 1 else None
    if only in (None, "tearing"):
        write_ogg(make_tearing(), "SC_ScarecrowTearing.ogg", SFX_DIR)
    if only in (None, "torndown"):
        write_ogg(make_torn_down(), "SC_ScarecrowTornDown.ogg", SFX_DIR)
    if only in (None, "repaired"):
        write_ogg(make_repaired(), "SC_ScarecrowRepaired.ogg", SFX_DIR)
    print("done: scarecrow sfx -> %s" % os.path.normpath(SFX_DIR))


if __name__ == "__main__":
    main()
