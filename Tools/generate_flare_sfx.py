# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》照明弹音效生成器（自制程序化，无第三方素材）
================================================================
生成两件一次性 SFX 到 Content/Audio/SFX/ + 一件燃烧循环到
Content/Audio/Ambient/（循环类放 Ambient/，导入表外兜底默认开
Looping，同 MolotovBurnLoop 口径；放 SFX/ 会被导成不循环）：
  - SC_FlareLaunch.ogg  发射「砰」+ 弹体升空呼啸（ALDFlare::OnFlareLaunched）
  - SC_FlareDeploy.ogg  开伞「噗」+ 镁光点燃嘶声（ALDFlare::OnFlareDeployed）
  - SC_FlareBurnLoop.ogg 镁光燃烧嘶嘶+噼啪无缝循环（开伞后至熄灭，
    ALDFlare 自带 UAudioComponent 播放，见 Docs/Flare.md）

方法与投掷三件同口径（见 Content/Audio/LICENSES/SC_ThrowableSFX_SelfMade.txt）：
python3 标准库 math/random/wave/struct，确定性种子，44100 Hz 单声道
16-bit PCM 中间 WAV，再 ffmpeg libvorbis -q:a 5 编码 OGG，峰值归一 -3 dBFS。
不借用投掷物音效冒充：发射是低频砰+上扫呼啸（区别于手雷爆炸的塌陷噪声与
投掷破空的钟形带通），开伞是低通气团+高频嘶声渐入（区别于碎瓶玻璃音）。

用法（系统环境，需 ffmpeg）：python3 Tools/generate_flare_sfx.py
只重生成燃烧循环：python3 Tools/generate_flare_sfx.py burnloop
重跑覆盖同名 OGG（幂等）；改参数后重跑，再跑
Tools/EditorScripts/import_audio_assets.py（FORCE_REIMPORT）刷新资产。
授权与参数记录：Content/Audio/LICENSES/SC_FlareSFX_SelfMade.txt。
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
AMBIENT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                           "..", "Content", "Audio", "Ambient")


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


def make_launch():
    """0.90 s：发射筒低频砰（正弦 170->55 Hz）+ 弹体升空呼啸
    （带通噪声中心随时间上扫后衰减）+ 少量火药 crackle。"""
    rng = random.Random(20270111)
    dur = 0.90
    n = int(dur * SR)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    # 呼啸：低通截止 500 Hz 起按 tau 0.35 s 扫至约 2600 Hz，
    # 减 300 Hz 低通分量去隆隆底，做带通感。
    hi = lowpass(noise, lambda t: 500.0 + 2100.0 * (1.0 - math.exp(-t / 0.35)))
    lo = lowpass(noise, lambda t: 300.0)
    out = []
    phase = 0.0
    for i in range(n):
        t = i / SR
        # 砰：频率下扫正弦，tau 0.09 s 衰减
        freq = 55.0 + 115.0 * math.exp(-t / 0.06)
        phase += 2.0 * math.pi * freq / SR
        thump = math.sin(phase) * math.exp(-t / 0.09) * 1.1
        # 初始火药 crack：高频噪声 tau 25 ms
        crack = (noise[i] - lo[i]) * math.exp(-t / 0.025) * 0.7
        # 升空呼啸：0.04 s 攻击后 tau 0.38 s 衰减（弹体远去）
        attack = 1.0 - math.exp(-t / 0.04)
        whoosh = (hi[i] - lo[i]) * attack * math.exp(-t / 0.38) * 1.6
        out.append(thump + crack + whoosh)
    # 火药颗粒 crackle：前 0.3 s 稀疏短脉冲
    for _ in range(22):
        pos = int((rng.random() ** 1.8) * 0.30 * SR)
        amp = rng.uniform(0.08, 0.3)
        for k in range(90):
            if pos + k < n:
                out[pos + k] += amp * math.exp(-k / 18.0) * rng.uniform(-1, 1)
    return fade_edges(normalize(out), 0.003, 0.10)


def make_deploy():
    """1.20 s：开伞气团「噗」（低通噪声快攻慢衰）+ 伞衣扑动
    （低频调幅）+ 镁光点燃嘶声（高通噪声 0.15 s 后渐入、
    尾部自然衰减，不做持续燃烧循环）。"""
    rng = random.Random(20270112)
    dur = 1.20
    n = int(dur * SR)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(n)]
    puff = lowpass(noise, lambda t: 420.0 + 500.0 * math.exp(-t / 0.18))
    hiss_src = [noise[i] - puff[i] for i in range(n)]
    hiss = lowpass(hiss_src, lambda t: 6500.0)
    out = []
    for i in range(n):
        t = i / SR
        # 噗：攻击 tau 30 ms、衰减 tau 0.28 s；伞衣扑动约 7 Hz 调幅
        flap = 0.75 + 0.25 * math.sin(2.0 * math.pi * 7.0 * t)
        puff_env = (1.0 - math.exp(-t / 0.03)) * math.exp(-t / 0.28)
        puff_v = puff[i] * puff_env * flap * 2.2
        # 点燃小爆点：0.12 s 处短促高频脉冲
        pop = 0.0
        if 0.12 <= t < 0.16:
            pop = hiss_src[i] * math.exp(-(t - 0.12) / 0.012) * 0.8
        # 嘶声：0.15 s 后渐入（tau 0.12 s），0.75 s 后衰减
        hiss_env = 0.0
        if t > 0.15:
            hiss_env = (1.0 - math.exp(-(t - 0.15) / 0.12)) \
                * math.exp(-max(0.0, t - 0.75) / 0.30)
        hiss_v = hiss[i] * hiss_env * 0.55
        out.append(puff_v + pop + hiss_v)
    return fade_edges(normalize(out), 0.005, 0.15)


def make_burn_loop():
    """5.00 s 无缝循环：镁光燃烧嘶嘶（高通噪声经 8.5 kHz 低通，
    慢速幅值游走）+ 低频吼声底（400 Hz 低通噪声小增益）+ 噼啪
    爆点（约 90 个短脉冲 + 少量大吐火星）。无缝做法：多生成
    0.5 s 尾巴，等功率交叉淡化叠回头部（滤波器状态在接缝处
    由淡化抹平）；幅值游走用整数周期正弦、爆点尾巴取模回绕，
    接缝处无电平跳变。响度按 RMS -19 dBFS 归一（循环声以
    RMS 定档，峰值封顶 -3 dBFS），代码侧基准音量 0.6。"""
    rng = random.Random(20270113)
    dur = 5.0
    xf = 0.5  # 交叉淡化时长 s
    n = int(dur * SR)
    total = n + int(xf * SR)
    noise = [rng.uniform(-1.0, 1.0) for _ in range(total)]
    low = lowpass(noise, lambda t: 700.0)
    hiss_src = [noise[i] - low[i] for i in range(total)]
    hiss = lowpass(hiss_src, lambda t: 8500.0)
    body = lowpass(noise, lambda t: 400.0)
    out = []
    for i in range(total):
        t = i / SR
        # 幅值游走：0.2/0.6/1.4 Hz 均为 5 s 内整数周期（1/3/7
        # 个周期），循环接缝处相位连续；镁光燃烧强度本就不稳
        wander = 0.86 \
            + 0.08 * math.sin(2.0 * math.pi * 0.2 * t) \
            + 0.05 * math.sin(2.0 * math.pi * 0.6 * t + 1.3) \
            + 0.04 * math.sin(2.0 * math.pi * 1.4 * t + 4.1)
        out.append((hiss[i] * 1.0 + body[i] * 0.35) * wander)
    # 噼啪爆点：位置在 [0, dur) 内均匀散布，尾巴取模回绕进
    # 交叉淡化区，保证接缝两侧爆点密度一致
    for _ in range(90):
        pos = int(rng.random() * n)
        amp = rng.uniform(0.10, 0.45) ** 1.5 * 2.2
        decay = rng.uniform(25.0, 110.0)
        length = int(decay * 6)
        sign = 1.0 if rng.random() < 0.5 else -1.0
        for k in range(length):
            out[(pos + k) % total] += sign * amp \
                * math.exp(-k / decay) * rng.uniform(0.4, 1.0)
    # 大吐火星：约每秒一次的较长嘶爆（镁粉团爆燃）
    for _ in range(5):
        pos = int(rng.random() * n)
        amp = rng.uniform(0.35, 0.6)
        decay = rng.uniform(900.0, 1600.0)
        for k in range(int(decay * 5)):
            out[(pos + k) % total] += amp * math.exp(-k / decay) \
                * (noise[(pos + k) % total] - low[(pos + k) % total])
    # 等功率交叉淡化：尾巴 xf 秒叠回头部，输出恰好 dur 秒
    xf_n = int(xf * SR)
    loop = out[:n]
    for i in range(xf_n):
        w = i / float(xf_n)
        loop[i] = loop[i] * math.sin(0.5 * math.pi * w) \
            + out[n + i] * math.cos(0.5 * math.pi * w)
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


def main():
    only_burn_loop = len(sys.argv) > 1 and sys.argv[1] == "burnloop"
    if not only_burn_loop:
        write_ogg(make_launch(), "SC_FlareLaunch.ogg")
        write_ogg(make_deploy(), "SC_FlareDeploy.ogg")
    write_ogg(make_burn_loop(), "SC_FlareBurnLoop.ogg", AMBIENT_DIR)
    print("done: flare sfx -> %s / burn loop -> %s"
          % (os.path.normpath(OUT_DIR), os.path.normpath(AMBIENT_DIR)))


if __name__ == "__main__":
    main()
