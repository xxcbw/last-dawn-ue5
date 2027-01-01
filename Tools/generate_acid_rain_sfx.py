# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》酸雨环境循环音生成器（自制程序化，无第三方素材）
================================================================
生成一件音频（Catalog 槽位见 Source/LastDawn/Audio/LDAudioManager.h）：
  - Content/Audio/Ambient/SC_AcidRainLoop.ogg
    酸雨持续环境声 8.00 s 无缝循环（循环类放 Ambient/，导入默认
    开 Looping，同 SC_Rain 口径）。ULDAudioManager::SetAcidRainAmbient
    驱动：酸雨开始 2 s 淡入并顶替普通雨/沙尘天气层（不双层叠雨声），
    结束淡出恢复天气层；归环境音量组，切后台暂停/回前台恢复，
    2D 播放不做距离裁剪（与普通雨层同口径，见 Docs/AcidRain.md）。

听感构成（与普通雨声拉开身份，不借用任何录音）：
  - 雨幕本体：带通噪声（约 350~3600 Hz）作持续雨声底，带慢速
    阵风起伏（整数周期调幅，接缝相位连续）；
  - 雨滴敲击：约 900 个随机短促敲击散布全循环（金属/硬地敲击感，
    尾巴取模回绕），密度均匀不堆接缝；
  - 腐蚀滋滋：高频带通噪声（约 4800~10500 Hz）低电平持续 +
    约 260 个随机微爆点（酸液腐蚀表面的细碎滋滋/噼啪），
    这是与普通雨最关键的区分层，电平压低防手机喇叭刺耳；
  - 稀疏滴落：约 26 个带音高的滴答（900~1700 Hz 正弦快衰，
    模拟屋檐/铁皮滴水），只作点缀不抢戏。

方法与铃声/照明弹同口径：python3 标准库 math/random/wave/struct，
确定性种子，44100 Hz 单声道 16-bit PCM 中间 WAV，再 ffmpeg
libvorbis -q:a 5 编码 OGG。无缝做法：连续噪声层生成 n+交叉段、
等功率交叉淡化叠回头部；离散敲击/爆点/滴答尾巴取模回绕；
调幅包络取整数周期。RMS -19 dBFS 定档（代码侧基准音量 0.85，
略高于普通雨 0.8 补偿滋滋层被掩蔽），峰值封顶 -3 dBFS。

用法（系统环境，需 ffmpeg）：python3 Tools/generate_acid_rain_sfx.py
重跑覆盖同名 OGG（幂等）；改参数后重跑，再跑
Tools/EditorScripts/import_audio_assets.py（FORCE_REIMPORT）刷新资产。
授权与参数记录：Content/Audio/LICENSES/SC_AcidRainLoop_SelfMade.txt。
"""

import math
import os
import random
import struct
import subprocess
import tempfile
import wave

SR = 44100
AUDIO_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                         "..", "Content", "Audio")
AMBIENT_DIR = os.path.join(AUDIO_DIR, "Ambient")


def lowpass(samples, cutoff_hz):
    """一阶低通，固定截止频率 Hz。"""
    out = []
    y = 0.0
    a = 1.0 - math.exp(-2.0 * math.pi * cutoff_hz / SR)
    for x in samples:
        y += a * (x - y)
        out.append(y)
    return out


def bandpass_noise(rng, count, low_hz, high_hz):
    """白噪声经两级一阶低通差分近似带通（低通 high 减低通 low）。"""
    noise = [rng.uniform(-1.0, 1.0) for _ in range(count)]
    hi = lowpass(noise, high_hz)
    lo = lowpass(noise, low_hz)
    return [hi[i] - lo[i] for i in range(count)]


def loopify(base, n, xf_n):
    """连续层无缝化：base 长度 n+xf_n，尾段等功率交叉淡化叠回头部。"""
    loop = base[:n]
    for i in range(xf_n):
        w = i / float(xf_n)
        loop[i] = loop[i] * math.sin(0.5 * math.pi * w) \
            + base[n + i] * math.cos(0.5 * math.pi * w)
    return loop


def make_acid_rain_loop():
    """8.00 s 无缝循环：雨幕底 + 雨滴敲击 + 腐蚀滋滋 + 稀疏滴落。"""
    rng = random.Random(20270131)
    dur = 8.0
    n = int(dur * SR)
    xf_n = int(0.5 * SR)
    total = n + xf_n

    # 雨幕本体：带通 350~3600 Hz，阵风起伏 0.125 Hz（8 s 内 1 个
    # 整周期）+ 0.375 Hz（3 个整周期）叠加，接缝相位连续
    rain = bandpass_noise(rng, total, 350.0, 3600.0)
    # 再压一层低通软化高频毛刺，手机喇叭不刺耳
    rain = lowpass(rain, 5200.0)
    for i in range(total):
        t = i / SR
        gust = 0.86 + 0.10 * math.sin(2.0 * math.pi * 0.125 * t + 0.7) \
            + 0.04 * math.sin(2.0 * math.pi * 0.375 * t)
        rain[i] *= gust * 1.15
    loop = loopify(rain, n, xf_n)

    # 腐蚀滋滋持续层：高频带通 4800~10500 Hz，电平低（约雨幕的
    # 1/4），慢速呼吸 0.25 Hz（2 个整周期）防听感发死
    sizzle = bandpass_noise(rng, total, 4800.0, 10500.0)
    for i in range(total):
        t = i / SR
        breathe = 0.8 + 0.2 * math.sin(2.0 * math.pi * 0.25 * t + 2.1)
        sizzle[i] *= breathe * 0.30
    sizzle_loop = loopify(sizzle, n, xf_n)
    for i in range(n):
        loop[i] += sizzle_loop[i]

    # 雨滴敲击：约 900 个短爆（1.5~4 ms 衰减的带通感噪声，
    # 用白噪声乘快衰包络近似），幅度随机拉开层次，尾巴回绕
    for _ in range(900):
        pos = int(rng.random() * n)
        amp = rng.uniform(0.05, 0.30) ** 1.4 * 2.2
        decay = rng.uniform(0.0015, 0.004)
        length = int(decay * 6 * SR)
        for k in range(length):
            loop[(pos + k) % n] += amp * math.exp(-k / (decay * SR)) \
                * rng.uniform(-1.0, 1.0)

    # 腐蚀微爆点：约 260 个更短更尖的爆点（0.6~1.6 ms），
    # 模拟酸液在金属/混凝土表面滋滋冒泡的细碎噼啪，尾巴回绕
    for _ in range(260):
        pos = int(rng.random() * n)
        amp = rng.uniform(0.04, 0.16)
        decay = rng.uniform(0.0006, 0.0016)
        length = int(decay * 6 * SR)
        for k in range(length):
            loop[(pos + k) % n] += amp * math.exp(-k / (decay * SR)) \
                * rng.uniform(-1.0, 1.0)

    # 稀疏滴落：约 26 个带音高滴答（900~1700 Hz 正弦，tau
    # 18~40 ms，起音 1 ms 渐入防咔哒），屋檐/铁皮滴水点缀
    for _ in range(26):
        pos = int(rng.random() * n)
        freq = rng.uniform(900.0, 1700.0)
        amp = rng.uniform(0.05, 0.13)
        tau = rng.uniform(0.018, 0.040)
        length = int(tau * 6.9 * SR)
        for k in range(length):
            attack = min(1.0, k / (0.001 * SR))
            loop[(pos + k) % n] += amp * attack \
                * math.exp(-k / (tau * SR)) \
                * math.sin(2.0 * math.pi * freq * k / SR)

    # 去直流 + RMS 归一 -19 dBFS，峰值超 -3 dBFS 则整体下压
    mean = sum(loop) / len(loop)
    loop = [v - mean for v in loop]
    rms = math.sqrt(sum(v * v for v in loop) / len(loop)) or 1.0
    gain = (10.0 ** (-19.0 / 20.0)) / rms
    peak = max(abs(v) for v in loop) * gain
    peak_cap = 10.0 ** (-3.0 / 20.0)
    if peak > peak_cap:
        gain *= peak_cap / peak
    return [v * gain for v in loop]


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
    write_ogg(make_acid_rain_loop(), "SC_AcidRainLoop.ogg", AMBIENT_DIR)
    print("done: acid rain sfx -> %s" % os.path.normpath(AUDIO_DIR))


if __name__ == "__main__":
    main()
