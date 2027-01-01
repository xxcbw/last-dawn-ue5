# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》照明弹熄灭 + 涉水音效生成器（自制程序化，无第三方素材）
================================================================
补齐两个明确标注待补的音效口子，生成三件一次性 SFX 到
Content/Audio/SFX/（均为一次性、不循环，故放 SFX/ 不放 Ambient/）：
  - SC_FlareExtinguish.ogg 照明弹熄灭：镁光嘶嘶衰减 + 余烬噼啪
    （ALDFlare::OnFlareExtinguished，燃烧循环淡出时叠播，见
    Docs/WaterFlareAudio.md）
  - SC_WaterSplash.ogg     入水/出水水花（ALDWaterVolume::
    OnWaterSplash 的入水/出水拍）
  - SC_WaterWade.ogg       涉水划水短声（OnWaterSplash 的移动节流拍，
    约 0.45 s 一声连播，必须不刺耳）

方法与照明弹/投掷先例同口径（见 Content/Audio/LICENSES/
SC_FlareSFX_SelfMade.txt）：python3 标准库 math/random/wave/struct，
确定性种子，44100 Hz 单声道 16-bit PCM 中间 WAV，再 ffmpeg
libvorbis -q:a 5 编码 OGG。

手机喇叭友好（本项目踩过电报音坑，硬约束）：全部声源先经一阶低通
级联（两级）压到约 3.5 kHz 以下，噼啪/水滴爆点一律用低通后的噪声
短包络、不用原始符号脉冲，避免 4 kHz 以上尖锐高频脉冲；峰值归一
-3 dBFS（涉水连播声 -6 dBFS），不削波。

用法（系统环境，需 ffmpeg）：python3 Tools/generate_water_flare_sfx.py
只重生成单件：python3 Tools/generate_water_flare_sfx.py extinguish|splash|wade
重跑覆盖同名 OGG（幂等）；改参数后重跑，再跑
Tools/EditorScripts/import_audio_assets.py（FORCE_REIMPORT）刷新资产。
授权与参数记录：Content/Audio/LICENSES/SC_WaterFlareSFX_SelfMade.txt。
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
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                       "..", "Content", "Audio", "SFX")


def lowpass(samples, cutoff_fn, passes=1):
    """一阶低通（可级联 passes 级压陡滚降），cutoff_fn(t) 给时变截止 Hz。"""
    out = samples
    for _ in range(passes):
        nxt = []
        y = 0.0
        for i, x in enumerate(out):
            fc = max(20.0, cutoff_fn(i / SR))
            a = 1.0 - math.exp(-2.0 * math.pi * fc / SR)
            y += a * (x - y)
            nxt.append(y)
        out = nxt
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


def add_soft_pops(out, rng, count, t_max, amp_lo, amp_hi, decay_lo_ms,
                  decay_hi_ms, cutoff_hz, density_power=1.0, t_min=0.0):
    """往 out 里撒低通噪声短包络爆点（余烬噼啪/水滴）。
    爆点源是白噪声经两级低通后的柔化噪声，不用原始脉冲，
    4 kHz 以上能量被压住，手机喇叭不刺耳。位置按
    rng.random()**density_power 分布（>1 时前密后疏）。"""
    n = len(out)
    src = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    soft = lowpass(src, lambda t: cutoff_hz, passes=2)
    # 低通后幅度被压小，按 RMS 粗归一回可比量级
    rms = math.sqrt(sum(v * v for v in soft) / n) or 1.0
    soft = [v * 0.35 / rms for v in soft]
    for _ in range(count):
        pos = int((t_min + (rng.random() ** density_power)
                   * (t_max - t_min)) * SR)
        amp = rng.uniform(amp_lo, amp_hi)
        decay = rng.uniform(decay_lo_ms, decay_hi_ms) * SR / 1000.0
        length = int(decay * 5)
        for k in range(length):
            if pos + k < n:
                out[pos + k] += amp * math.exp(-k / decay) * soft[pos + k]
    return out


def make_extinguish():
    """1.50 s：镁光熄灭。嘶嘶声（带通噪声 500 Hz~3.2 kHz）从
    燃烧强度起、tau 0.45 s 衰减，叠随机游走的 sputter 抖动
    （镁粉烧尽前忽强忽弱、尾段断续）；低频余温底（350 Hz 低通
    小增益）；余烬噼啪约 46 个柔化爆点前密后疏、幅度随时间衰减。
    与燃烧循环 0.8 s 淡出叠播：本声开头即满强度嘶声接住循环，
    尾巴只剩稀疏余烬。峰值 -3 dBFS。"""
    rng = random.Random(20270121)
    dur = 1.50
    n = int(dur * SR)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    # 带通嘶声：3.2 kHz 两级低通减 500 Hz 低通分量（去隆隆底，
    # 同时把 4 kHz 以上压到可忽略，避开电报音式尖锐高频）
    hi = lowpass(noise, lambda t: 3200.0, passes=2)
    lo = lowpass(noise, lambda t: 500.0)
    body = lowpass(noise, lambda t: 350.0, passes=2)
    # sputter 随机游走：每 30 ms 一个控制点、线性插值平滑，
    # 尾段游走幅度加大做出断续感
    step = int(0.03 * SR)
    points = [rng.uniform(0.35, 1.0) for _ in range(n // step + 2)]
    out = []
    for i in range(n):
        t = i / SR
        idx = i // step
        frac = (i - idx * step) / float(step)
        wander = points[idx] * (1.0 - frac) + points[idx + 1] * frac
        # 抖动深度随时间加深：开头稳烧、尾段断续
        depth = 0.25 + 0.55 * min(1.0, t / 1.0)
        sputter = (1.0 - depth) + depth * wander
        hiss_env = math.exp(-t / 0.45) * sputter
        out.append((hi[i] - lo[i]) * hiss_env * 1.5
                   + body[i] * math.exp(-t / 0.30) * 0.5)
    # 余烬噼啪：前密后疏（密度幂 1.6），单个爆点衰减 6~22 ms，
    # 截止 2.6 kHz 两级低通柔化，不出尖锐脉冲
    add_soft_pops(out, rng, 46, 1.35, 0.10, 0.42, 6.0, 22.0,
                  2600.0, density_power=1.6)
    # 最后几颗余烬单独放尾段（0.9~1.45 s、更小声），收尾有交代
    add_soft_pops(out, rng, 7, 1.45, 0.05, 0.14, 8.0, 26.0, 2200.0,
                  t_min=0.9)
    return fade_edges(normalize(out, -3.0), 0.004, 0.18)


def make_splash():
    """0.80 s：入水水花。入水「扑通」低频体（正弦 300->85 Hz
    下扫、tau 0.10 s）+ 水花噪声团（低通截止 2.8 kHz 按
    tau 0.16 s 落到约 700 Hz，攻击 6 ms、衰减 tau 0.20 s）+
    水滴回落噼啪约 26 个柔化爆点（0.04~0.6 s、前密后疏）。
    出水复用本声、代码侧音量打折（见 Docs/WaterFlareAudio.md）。
    峰值 -3 dBFS。"""
    rng = random.Random(20270122)
    dur = 0.80
    n = int(dur * SR)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    # 水花噪声：截止随时间下落模拟水团散开变闷；两级低通压高频
    spray = lowpass(
        noise, lambda t: 700.0 + 2100.0 * math.exp(-t / 0.16), passes=2)
    body = lowpass(noise, lambda t: 420.0, passes=2)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        # 扑通：频率下扫正弦，tau 0.10 s 衰减
        freq = 85.0 + 215.0 * math.exp(-t / 0.05)
        phase += 2.0 * math.pi * freq / SR
        plop = math.sin(phase) * math.exp(-t / 0.10) * 0.9
        # 水花团：快攻慢衰
        spray_env = (1.0 - math.exp(-t / 0.006)) * math.exp(-t / 0.20)
        out.append(plop + spray[i] * spray_env * 2.4
                   + body[i] * spray_env * 0.8)
    # 水滴回落：截止 2.4 kHz 柔化爆点，衰减 5~16 ms
    add_soft_pops(out, rng, 26, 0.62, 0.06, 0.30, 5.0, 16.0,
                  2400.0, density_power=1.5)
    return fade_edges(normalize(out, -3.0), 0.003, 0.12)


def make_wade():
    """0.60 s：涉水划水短声，约 0.45 s 一声连播。带通噪声
    （250 Hz~1.8 kHz）sin^2 包络缓起缓落（无攻击尖峰、首尾
    近零电平，连播接缝不咔哒）+ 3~5 颗极小水滴。峰值只归一
    -6 dBFS、代码侧音量再压（浅 0.35/深 0.5），长时间涉水
    不刺耳不抢战斗声。音高由管理器 Water 类别 ±6% 随机防机械。"""
    rng = random.Random(20270123)
    dur = 0.60
    n = int(dur * SR)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    hi = lowpass(noise, lambda t: 1800.0, passes=2)
    lo = lowpass(noise, lambda t: 250.0)
    out = []
    for i in range(n):
        t = i / SR
        # sin^2 包络：0.30 s 处峰值，首尾归零
        env = math.sin(math.pi * t / dur) ** 2
        # 划水涌动：约 2.5 Hz 轻微调幅模拟推水波浪
        surge = 0.85 + 0.15 * math.sin(2.0 * math.pi * 2.5 * t - 1.2)
        out.append((hi[i] - lo[i]) * env * surge * 1.6)
    # 少量小水滴点缀（截止 2.0 kHz、幅度小，不做攻击点）
    add_soft_pops(out, rng, 4, 0.50, 0.04, 0.10, 6.0, 14.0, 2000.0)
    return fade_edges(normalize(out, -6.0), 0.02, 0.06)


def write_ogg(samples, name, out_dir=OUT_DIR):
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
        print("wrote %s (%.2f s, %d bytes)"
              % (name, len(samples) / SR, os.path.getsize(ogg_path)))
    finally:
        os.unlink(wav_path)


BUILDERS = {
    "extinguish": (make_extinguish, "SC_FlareExtinguish.ogg"),
    "splash": (make_splash, "SC_WaterSplash.ogg"),
    "wade": (make_wade, "SC_WaterWade.ogg"),
}


def main():
    keys = list(BUILDERS)
    if len(sys.argv) > 1:
        if sys.argv[1] not in BUILDERS:
            print("usage: generate_water_flare_sfx.py [%s]"
                  % "|".join(keys))
            return 2
        keys = [sys.argv[1]]
    for key in keys:
        builder, name = BUILDERS[key]
        write_ogg(builder(), name)
    print("done: water/flare sfx -> %s" % os.path.normpath(OUT_DIR))
    return 0


if __name__ == "__main__":
    sys.exit(main())
