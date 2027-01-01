# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》锈铃罐 + 瞭望塔警钟音效生成器（自制程序化，无第三方素材）
================================================================
生成三件音频（Catalog 槽位见 Source/LastDawn/Audio/LDAudioManager.h）：
  - Content/Audio/Ambient/SC_NoiseDecoyRingLoop.ogg
    锈铃罐落地持续铃声 3.00 s 无缝循环（循环类放 Ambient/，导入默认
    开 Looping，同 MolotovBurnLoop 口径）。ALDNoiseDecoy 自带
    UAudioComponent 播放（最近 2 罐/距离衰减/发条渐弱在 10Hz 拍内
    算，见 Docs/NoiseDecoy.md §5.5）；选循环而非每 1.5 s 脉冲触发
    一次性声：单声道持续解码比反复 Spawn 声道+解码起播更省电，
    且发条渐弱/距离变化靠音量平滑连续跟随。
  - Content/Audio/SFX/SC_NoiseDecoyClatter.ogg
    锈铃罐落地哐啷一次性声（PlayNoiseDecoyClatter，落地首拍）。
  - Content/Audio/SFX/SC_WatchtowerAlarmBell.ogg
    瞭望塔警钟三声（PlayWatchtowerAlarmBell，警报边沿/节流内触发，
    Alarm 类别 90 m 可闻、每塔 4 s 节流防刷屏）。

方法与照明弹/投掷三件同口径：python3 标准库 math/random/wave/struct，
确定性种子，44100 Hz 单声道 16-bit PCM 中间 WAV，再 ffmpeg
libvorbis -q:a 5 编码 OGG。铃/钟用非谐泛音列合成（真实铃钟的
hum/prime/tierce/quint/nominal 分音），不借用任何录音冒充。
峰值归一 -3 dBFS（循环件按 RMS -18 dBFS 定档、峰值封顶 -3）。

用法（系统环境，需 ffmpeg）：python3 Tools/generate_bell_sfx.py
只重生成某一件：python3 Tools/generate_bell_sfx.py ring|clatter|bell
重跑覆盖同名 OGG（幂等）；改参数后重跑，再跑
Tools/EditorScripts/import_audio_assets.py（FORCE_REIMPORT）刷新资产。
授权与参数记录：Content/Audio/LICENSES/SC_BellSFX_SelfMade.txt。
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
AMBIENT_DIR = os.path.join(AUDIO_DIR, "Ambient")


def lowpass(samples, cutoff_fn):
    """一阶低通，cutoff_fn(t) 给时变截止频率 Hz。"""
    out = []
    y = 0.0
    for i, x in enumerate(samples):
        fc = max(20.0, cutoff_fn(i / SR))
        a = 1.0 - math.exp(-2.0 * math.pi * fc / SR)
        y += a * (x - y)
        out.append(y)
    return out


def normalize(samples, peak_db=-3.0):
    peak = max(abs(v) for v in samples) or 1.0
    target = 10.0 ** (peak_db / 20.0)
    return [v * target / peak for v in samples]


def fade_edges(samples, fade_in_s=0.005, fade_out_s=0.08):
    n = len(samples)
    fi = int(fade_in_s * SR)
    fo = int(fade_out_s * SR)
    for i in range(min(fi, n)):
        samples[i] *= i / float(fi)
    for i in range(min(fo, n)):
        samples[n - 1 - i] *= i / float(fo)
    return samples


def add_partial(out, start, freq, amp, tau, wrap_n=None, phase=0.0):
    """往 out[start:] 叠一个指数衰减正弦分音；wrap_n 非空时尾巴
    取模回绕（循环件接缝两侧分音尾巴连续，无电平跳变）。"""
    # 衰减到约 -60 dB（6.9 个 tau）即停，省生成时间也免尾巴糊底
    length = int(min(tau * 6.9, 3.0) * SR)
    for k in range(length):
        idx = start + k
        if wrap_n is not None:
            idx %= wrap_n
        elif idx >= len(out):
            break
        out[idx] += amp * math.exp(-k / (tau * SR)) \
            * math.sin(2.0 * math.pi * freq * k / SR + phase)


def make_ring_loop():
    """3.00 s 无缝循环：旧闹钟双铃交替敲击（11 击/秒，两铃基频
    2480/3130 Hz，非谐泛音列 1/2.74/5.43/8.21）+ 锤头咔哒 +
    罐内碎玻璃细响 + 发条齿轮嗡鸣底（带通噪声 22 Hz 调幅）+
    铁罐身共鸣（587/881 Hz）。无缝做法：敲击/碎响尾巴取模回绕、
    调幅与呼吸包络取整数周期、齿轮噪声等功率交叉淡化叠回头部。
    RMS -18 dBFS 定档（代码侧基准音量 0.7、发条渐弱段再衰减）。"""
    rng = random.Random(20270121)
    dur = 3.0
    n = int(dur * SR)
    xf = 0.25
    total = n + int(xf * SR)
    # 齿轮嗡鸣：白噪声带通（500~1800 Hz）x 22 Hz 调幅（3 s 内
    # 66 个整周期，接缝相位连续），电平压低只作机芯底噪
    noise = [rng.uniform(-1.0, 1.0) for _ in range(total)]
    band_hi = lowpass(noise, lambda t: 1800.0)
    band_lo = lowpass(noise, lambda t: 500.0)
    base = []
    for i in range(total):
        t = i / SR
        am = 0.55 + 0.45 * math.sin(2.0 * math.pi * 22.0 * t)
        base.append((band_hi[i] - band_lo[i]) * am * 0.35)
    xf_n = int(xf * SR)
    loop = base[:n]
    for i in range(xf_n):
        w = i / float(xf_n)
        loop[i] = loop[i] * math.sin(0.5 * math.pi * w) \
            + base[n + i] * math.cos(0.5 * math.pi * w)

    # 双铃交替敲击：33 击均匀分布在 3 s 内（每击间隔 1/11 s），
    # 幅度带确定性抖动 + 1.5 s 呼吸包络（与引怪脉冲同周期，
    # 听感上铃声随脉冲一胀一收）；每 3 击一个小重音模拟锤头
    # 摆幅不匀。分音尾巴取模回绕保证接缝无断尾。
    bell_partials = [(1.0, 1.0, 0.16), (2.74, 0.55, 0.09),
                     (5.43, 0.28, 0.045), (8.21, 0.12, 0.02)]
    strikes = 33
    for s in range(strikes):
        t0 = s * dur / strikes
        start = int(t0 * SR)
        fundamental = 2480.0 if s % 2 == 0 else 3130.0
        breathe = 0.9 + 0.1 * math.sin(2.0 * math.pi * (2.0 / 3.0) * t0)
        accent = 1.12 if s % 3 == 0 else 0.92
        amp = 0.5 * breathe * accent * rng.uniform(0.88, 1.0)
        for ratio, p_amp, tau in bell_partials:
            add_partial(loop, start, fundamental * ratio,
                        amp * p_amp, tau, wrap_n=n)
        # 罐身共鸣：每击激起铁皮低鸣，左右铃激起不同共鸣点
        add_partial(loop, start, 587.0 if s % 2 == 0 else 881.0,
                    amp * 0.16, 0.25, wrap_n=n)
        # 锤头咔哒：3 ms 高频噪声短爆（高通感靠减低通分量近似，
        # 这里直接用白噪声快衰，电平低不刺耳）
        for k in range(int(0.004 * SR)):
            loop[(start + k) % n] += amp * 0.35 \
                * math.exp(-k / (0.0012 * SR)) * rng.uniform(-1.0, 1.0)

    # 碎玻璃细响：46 个随机高频细响散布全循环（罐子抖动时
    # 玻璃渣互撞），尾巴回绕，密度均匀不堆在接缝一侧
    for _ in range(46):
        pos = int(rng.random() * n)
        amp = rng.uniform(0.04, 0.14)
        decay = rng.uniform(0.006, 0.02)
        for k in range(int(decay * 6 * SR)):
            loop[(pos + k) % n] += amp * math.exp(-k / (decay * SR)) \
                * rng.uniform(-1.0, 1.0)

    # 去直流 + RMS 归一 -18 dBFS，峰值超 -3 dBFS 则整体下压
    mean = sum(loop) / len(loop)
    loop = [v - mean for v in loop]
    rms = math.sqrt(sum(v * v for v in loop) / len(loop)) or 1.0
    gain = (10.0 ** (-18.0 / 20.0)) / rms
    peak = max(abs(v) for v in loop) * gain
    peak_cap = 10.0 ** (-3.0 / 20.0)
    if peak > peak_cap:
        gain *= peak_cap / peak
    return [v * gain for v in loop]


def make_clatter():
    """0.85 s：铁罐砸地主撞（罐身非谐泛音列 392~3320 Hz + 低频
    闷响）+ 0.17/0.31 s 两次弹跳小撞（音高略升、幅度递减）+
    碎玻璃散落细响（前 0.55 s 密度衰减）+ 罐身滚动刮擦底。
    与铃声循环分工：本声只报「落地了」，持续叮铃走循环件。"""
    rng = random.Random(20270122)
    dur = 0.85
    n = int(dur * SR)
    out = [0.0] * n
    can_partials = [(392.0, 0.7, 0.28), (587.0, 0.85, 0.22),
                    (941.0, 1.0, 0.16), (1470.0, 0.6, 0.10),
                    (2210.0, 0.4, 0.06), (3320.0, 0.22, 0.035)]
    for t0, gain, pitch in [(0.0, 1.0, 1.0), (0.17, 0.45, 1.06),
                            (0.31, 0.22, 1.12)]:
        start = int(t0 * SR)
        for freq, p_amp, tau in can_partials:
            add_partial(out, start, freq * pitch, gain * p_amp * 0.55, tau)
        # 撞击闷响：正弦 120->65 Hz 下扫，tau 70 ms（主撞最重）
        phase = 0.0
        for k in range(int(0.25 * SR)):
            idx = start + k
            if idx >= n:
                break
            t = k / SR
            freq = 65.0 + 55.0 * math.exp(-t / 0.03)
            phase += 2.0 * math.pi * freq / SR
            out[idx] += gain * 0.8 * math.sin(phase) * math.exp(-t / 0.07)
        # 撞击噪声爆：低通噪声快衰（铁皮受击的哗啦底）
        burst = [rng.uniform(-1.0, 1.0) for _ in range(int(0.12 * SR))]
        burst = lowpass(burst, lambda t: 2600.0)
        for k, v in enumerate(burst):
            if start + k < n:
                out[start + k] += gain * 0.9 * v \
                    * math.exp(-k / (0.03 * SR))
    # 碎玻璃散落：34 个细响，时刻按平方分布偏向前段
    for _ in range(34):
        pos = int((rng.random() ** 1.6) * 0.55 * SR)
        amp = rng.uniform(0.05, 0.2) * (1.0 - pos / float(n))
        decay = rng.uniform(0.005, 0.018)
        for k in range(int(decay * 6 * SR)):
            if pos + k < n:
                out[pos + k] += amp * math.exp(-k / (decay * SR)) \
                    * rng.uniform(-1.0, 1.0)
    # 滚动刮擦：0.05~0.45 s 低通噪声，包络先起后落
    scrape = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    scrape = lowpass(scrape, lambda t: 900.0)
    for i in range(n):
        t = i / SR
        if 0.05 < t < 0.45:
            env = math.sin(math.pi * (t - 0.05) / 0.40)
            out[i] += scrape[i] * env * 0.18
    return fade_edges(normalize(out), 0.002, 0.10)


def make_watchtower_bell():
    """4.60 s：锈警钟三声（0 / 1.15 / 2.30 s，幅度 1/0.92/0.85，
    急促但不连珠炮；每塔 4 s 节流在代码侧，资产本身三声即一轮
    警报）。基频 329.63 Hz（E4 量级营地钟），分音列按真钟
    hum(0.5)/prime(1)/tierce(1.189)/quint(1.5)/nominal(2) +
    高次非谐 2.74/3.36/4.07/5.43，低分音衰减慢（tau 1.6 s）
    高分音快；prime/nominal 各加 ±0.8 Hz 失谐副音产生锈钟
    拍频粗糙感。钟舌撞击噪声带通短爆 + 低频钟体闷响垫底。"""
    rng = random.Random(20270123)
    dur = 4.60
    n = int(dur * SR)
    out = [0.0] * n
    fundamental = 329.63
    partials = [(0.5, 0.55, 1.60), (1.0, 1.0, 1.25),
                (1.189, 0.50, 0.80), (1.5, 0.35, 0.60),
                (2.0, 0.70, 0.90), (2.74, 0.30, 0.35),
                (3.36, 0.20, 0.22), (4.07, 0.14, 0.15),
                (5.43, 0.07, 0.08)]
    for t0, gain in [(0.0, 1.0), (1.15, 0.92), (2.30, 0.85)]:
        start = int(t0 * SR)
        for ratio, p_amp, tau in partials:
            add_partial(out, start, fundamental * ratio,
                        gain * p_amp * 0.5, tau)
        # 失谐副音（拍频）：prime/nominal 各一份 +0.8 Hz 偏移
        add_partial(out, start, fundamental + 0.8, gain * 0.18, 1.1)
        add_partial(out, start, fundamental * 2.0 - 0.8,
                    gain * 0.14, 0.8)
        # 钟舌撞击：带通噪声（1200~3500 Hz）30 ms 快衰
        burst_len = int(0.09 * SR)
        burst = [rng.uniform(-1.0, 1.0) for _ in range(burst_len)]
        hi = lowpass(burst, lambda t: 3500.0)
        lo = lowpass(burst, lambda t: 1200.0)
        for k in range(burst_len):
            if start + k < n:
                out[start + k] += gain * 0.55 * (hi[k] - lo[k]) \
                    * math.exp(-k / (0.012 * SR))
        # 钟体闷响：98 Hz 正弦 tau 0.35 s，远距离主要靠它传
        add_partial(out, start, 98.0, gain * 0.35, 0.35)
    return fade_edges(normalize(out), 0.003, 0.50)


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
    if only in (None, "ring"):
        write_ogg(make_ring_loop(), "SC_NoiseDecoyRingLoop.ogg",
                  AMBIENT_DIR)
    if only in (None, "clatter"):
        write_ogg(make_clatter(), "SC_NoiseDecoyClatter.ogg", SFX_DIR)
    if only in (None, "bell"):
        write_ogg(make_watchtower_bell(), "SC_WatchtowerAlarmBell.ogg",
                  SFX_DIR)
    print("done: bell sfx -> %s" % os.path.normpath(AUDIO_DIR))


if __name__ == "__main__":
    main()
