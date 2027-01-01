# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》寒潮专属风声循环音生成器（自制程序化，无第三方素材）
================================================================
生成一件音频（Catalog 槽位见 Source/LastDawn/Audio/LDAudioManager.h）：
  - Content/Audio/Ambient/SC_ColdSnapWindLoop.ogg
    寒潮持续风声 10.00 s 无缝循环（循环类放 Ambient/，导入默认
    开 Looping，同 SC_WindDay 口径）。ULDAudioManager::
    SetColdSnapAmbient 驱动：寒潮进行中顶替普通昼/夜风声资产
    （同一 WindLoop 声道交叉淡变，不双叠两层风声、不另占声道），
    结束切回昼/夜风声；归环境音量组，切后台暂停/回前台恢复同
    风声口径，2D 播放不做距离裁剪（见 Docs/ColdSnap.md）。

听感构成（与普通风声拉开身份，不借用任何录音；实测普通白天
风声 SC_WindDay 能量集中 400~1000 Hz、RMS 约 -24 dBFS、起伏
平缓，寒潮层反着做——更低、更哨、阵风更深）：
  - 低频轰鸣底：低通噪声（约 60~320 Hz）作寒风压境的体感底，
    能量重心压到普通风声以下；
  - 呼啸主体：带通噪声（约 280~850 Hz）+ 窄带哨音（正弦
    720~1080 Hz 缓慢扫频，模拟寒风过缝隙/枯枝的尖啸），哨音
    电平克制防手机喇叭刺耳；
  - 深阵风起伏：0.1 Hz（10 s 内 1 个整周期）+ 0.3 Hz（3 个
    整周期）调幅，谷底压到约 0.45、峰值冲到约 1.15，一阵阵
    扑面的压迫感，与普通风声的平缓底噪可辨；
  - 稀疏冰碴细响：约 70 个极短干裂小爆点（冻土/冰面细裂），
    电平很低只作质感点缀，尾巴取模回绕。

方法与酸雨/铃声同口径：python3 标准库 math/random/wave/struct，
确定性种子，44100 Hz 单声道 16-bit PCM 中间 WAV，再 ffmpeg
libvorbis -q:a 5 编码 OGG。无缝做法：连续噪声层生成 n+交叉段、
等功率交叉淡化叠回头部；哨音相位解析积分且扫频/调幅均取整数
周期，t=0 与 t=10 s 相位与包络严格重合；离散小爆点尾巴取模
回绕。RMS -21 dBFS 定档（略高于白天风声 -24，配合寒潮期
SetWindIntensity(1.0) 的基准音量拉满形成压境感，又不盖战斗
声），峰值封顶 -3 dBFS。

用法（系统环境，需 ffmpeg）：python3 Tools/generate_cold_snap_sfx.py
重跑覆盖同名 OGG（幂等）；改参数后重跑，再跑
Tools/EditorScripts/import_audio_assets.py（FORCE_REIMPORT）刷新资产。
授权与参数记录：Content/Audio/LICENSES/SC_ColdSnapWindLoop_SelfMade.txt。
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


def gust_envelope(t):
    """深阵风调幅：0.1/0.3 Hz 均为 10 s 整数周期，接缝连续。

    谷底约 0.45、峰值约 1.15，一阵阵扑面；普通风声起伏平缓，
    这是寒潮层最易辨的听感签名。
    """
    return 0.80 + 0.28 * math.sin(2.0 * math.pi * 0.1 * t - 1.2) \
        + 0.07 * math.sin(2.0 * math.pi * 0.3 * t + 0.5)


def make_cold_snap_wind_loop():
    """10.00 s 无缝循环：低频轰鸣 + 呼啸主体/哨音 + 深阵风 + 冰碴细响。"""
    rng = random.Random(20270214)
    dur = 10.0
    n = int(dur * SR)
    xf_n = int(0.75 * SR)
    total = n + xf_n

    # 低频轰鸣底：带通约 60~320 Hz（差分近似），阵风调幅同主体
    # 但略滞后相位（低频后到，体感更沉），电平为主力层
    rumble = bandpass_noise(rng, total, 60.0, 320.0)
    for i in range(total):
        t = i / SR
        lag = 0.80 + 0.28 * math.sin(2.0 * math.pi * 0.1 * t - 1.7) \
            + 0.07 * math.sin(2.0 * math.pi * 0.3 * t)
        rumble[i] *= lag * 2.6
    loop = loopify(rumble, n, xf_n)

    # 呼啸主体：带通约 280~850 Hz，再压一层低通软化毛刺；
    # 阵风调幅拉满（gust_envelope），扑面感主要来自这一层
    howl = bandpass_noise(rng, total, 280.0, 850.0)
    howl = lowpass(howl, 1400.0)
    for i in range(total):
        howl[i] *= gust_envelope(i / SR) * 1.9
    howl_loop = loopify(howl, n, xf_n)
    for i in range(n):
        loop[i] += howl_loop[i]

    # 窄带哨音：正弦扫频 720~1080 Hz（中心 900、摆幅 180，
    # 扫频 0.2 Hz = 10 s 内 2 个整周期），相位解析积分
    # phi(t) = 2*pi*(900*t - 180/(2*pi*0.2)*cos(2*pi*0.2*t))，
    # t=0 与 t=10 相位严格重合（900*10 为整数周期）；幅度随
    # 阵风起伏（阵风峰值时哨音最尖），电平克制防刺耳
    for i in range(n):
        t = i / SR
        phase = 2.0 * math.pi * 900.0 * t \
            - (180.0 / 0.2) * math.cos(2.0 * math.pi * 0.2 * t)
        amp = 0.055 * max(0.0, gust_envelope(t) - 0.35)
        loop[i] += amp * math.sin(phase)
        # 二次谐波极弱叠加，哨音带一点粗糙感不纯得像测试音
        loop[i] += amp * 0.25 * math.sin(2.0 * phase + 0.6)

    # 稀疏冰碴细响：约 70 个极短干裂小爆点（0.5~1.2 ms 衰减），
    # 模拟冻土/冰面细裂与冰粒打在硬物上，电平低、尾巴回绕
    for _ in range(70):
        pos = int(rng.random() * n)
        amp = rng.uniform(0.02, 0.07)
        decay = rng.uniform(0.0005, 0.0012)
        length = int(decay * 6 * SR)
        for k in range(length):
            loop[(pos + k) % n] += amp * math.exp(-k / (decay * SR)) \
                * rng.uniform(-1.0, 1.0)

    # 去直流 + RMS 归一 -21 dBFS，峰值超 -3 dBFS 则整体下压
    mean = sum(loop) / len(loop)
    loop = [v - mean for v in loop]
    rms = math.sqrt(sum(v * v for v in loop) / len(loop)) or 1.0
    gain = (10.0 ** (-21.0 / 20.0)) / rms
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
    write_ogg(make_cold_snap_wind_loop(), "SC_ColdSnapWindLoop.ogg",
              AMBIENT_DIR)
    print("done: cold snap sfx -> %s" % os.path.normpath(AUDIO_DIR))


if __name__ == "__main__":
    main()
