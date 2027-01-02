# -*- coding: utf-8 -*-
"""
《最后曙光 LAST DAWN》物品图标生成器（自制素材，无授权问题）
==============================================================
用系统 python3 + PIL 本地程序化绘制 110 件物品图标，输出到
Content/UI/Icons/T_Icon_<ItemId>.png（256x256、透明底）。
风格：末世灰黄低饱和、深褐描边、简单可辨识剪影，不用鲜艳网游色；
与 Docs/ArtDirection.md 及 LDUICommon.h 的 LDUIColors 口径一致。

用法（工程外/系统环境，不是 UE 编辑器 Python——编辑器 Python 未必有 PIL）：
    python3 Tools/generate_item_icons.py
重跑即覆盖同名 PNG（幂等）；改画法后重跑，再跑
Tools/EditorScripts/import_item_icons.py（FORCE_REIMPORT=True）刷新资产。

ItemId 清单与 Source/LastDawn/Systems/LDItemTypes.cpp 内置默认表逐字一致；
新增物品时三处同步：LDItemTypes.cpp、这里的 DRAWERS、
import_item_icons.py 的 CATALOG。
"""

import math
import os
import sys

try:
    from PIL import Image, ImageDraw
except ImportError:
    sys.exit("需要 Pillow：pip install Pillow 后再跑本脚本")

SS = 4                      # 超采样倍数，画 1024 缩 256 抗锯齿
SIZE = 256 * SS
OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                       "..", "Content", "UI", "Icons")

# —— 低饱和灰黄调色板（RGBA）——
INK    = (43, 36, 28, 255)      # 深褐描边
WOOD   = (128, 99, 66, 255)
WOOD_D = (99, 74, 47, 255)
WOOD_L = (163, 130, 90, 255)
STONE  = (122, 118, 110, 255)
STONE_D = (92, 89, 83, 255)
STONE_L = (152, 148, 138, 255)
RUST   = (150, 92, 56, 255)
RUST_D = (116, 68, 42, 255)
METAL  = (128, 126, 118, 255)
METAL_D = (94, 93, 87, 255)
BRASS  = (166, 138, 78, 255)
BRASS_D = (130, 106, 58, 255)
FIBER  = (172, 154, 104, 255)
FIBER_D = (138, 120, 76, 255)
LEAF   = (106, 122, 80, 255)    # 灰绿，非鲜绿
LEAF_D = (80, 94, 60, 255)
WATER  = (110, 132, 138, 255)   # 灰蓝
WATER_D = (82, 102, 108, 255)
MURK   = (122, 106, 70, 255)    # 浑水土黄
MURK_D = (94, 80, 52, 255)
GLASS  = (168, 172, 160, 110)
PAPER  = (196, 182, 148, 255)
PAPER_D = (160, 146, 112, 255)
MEAT   = (150, 96, 72, 255)
MEAT_D = (118, 72, 54, 255)
BONE   = (204, 192, 164, 255)
SHELL  = (140, 74, 58, 255)     # 霰弹壳暗红（压饱和）
FLAME  = (196, 124, 62, 255)    # 火把焰锈橙
FLAME_L = (222, 170, 96, 255)
CLOTH  = (186, 174, 148, 255)
CLOTH_D = (148, 136, 110, 255)
HIDE   = (156, 120, 84, 255)    # 兽皮棕褐
HIDE_D = (120, 90, 60, 255)
HIDE_L = (190, 158, 116, 255)
RAW    = (164, 96, 84, 255)     # 生肉暗红（压饱和，与烤食 MEAT 区分）
RAW_D  = (128, 70, 60, 255)
FAT    = (214, 196, 168, 255)   # 脂肪纹
SEED   = (148, 124, 78, 255)
TEA    = (122, 128, 82, 255)    # 草药茶汤灰绿
STEW   = (138, 94, 58, 255)     # 炖汤棕褐
SOUP   = (174, 168, 140, 255)   # 鱼汤奶灰
GAS    = (116, 112, 74, 255)    # 汽油桶橄榄灰（压饱和军绿）
GAS_D  = (86, 84, 52, 255)
RAD    = (158, 148, 82, 255)    # 防辐射服橄榄黄（压饱和，非鲜黄）
RAD_D  = (120, 110, 58, 255)
FOIL   = (170, 168, 158, 255)   # 药片铝塑泡罩银灰
BOTTLE = (108, 116, 70, 255)    # 燃烧瓶脏琥珀绿玻璃（压饱和）
BOTTLE_D = (78, 86, 50, 255)
AMBER  = (152, 104, 52, 255)    # 燃烧瓶内燃油琥珀色

W = 9 * SS // 2                 # 主描边宽（1024 画布口径约 18px）


def canvas():
    img = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    return img, ImageDraw.Draw(img)


def save(img, item_id):
    img.resize((256, 256), Image.LANCZOS).save(
        os.path.join(OUT_DIR, "T_Icon_%s.png" % item_id))


def poly(d, pts, fill, outline=INK, width=W):
    d.polygon(pts, fill=fill)
    d.line(pts + [pts[0]], fill=outline, width=width, joint="curve")


def ellipse(d, box, fill, outline=INK, width=W):
    d.ellipse(box, fill=fill, outline=outline, width=width)


def rrect(d, box, radius, fill, outline=INK, width=W):
    d.rounded_rectangle(box, radius=radius, fill=fill,
                        outline=outline, width=width)


def line(d, pts, fill=INK, width=W):
    d.line(pts, fill=fill, width=width, joint="curve")


def rotated(img, draw_fn, angle):
    """在独立图层上画再旋转贴回（画原木/斧柄等斜件）。"""
    layer = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    draw_fn(ImageDraw.Draw(layer))
    img.alpha_composite(layer.rotate(angle, resample=Image.BICUBIC,
                                     center=(SIZE // 2, SIZE // 2)))


def s(v):
    return v * SS


# ---------------------------------------------------------------- 各物品画法
# 坐标按 256 口径写，s() 放大到超采样画布。

def draw_wood(img, d):
    def log(dd, cy, fill):
        rrect(dd, [s(38), s(cy - 26), s(196), s(cy + 26)], s(26), fill)
        ellipse(dd, [s(172), s(cy - 26), s(224), s(cy + 26)], WOOD_L)
        ellipse(dd, [s(186), s(cy - 13), s(212), s(cy + 13)], fill=None,
                outline=WOOD_D, width=s(4))
        line(dd, [(s(58), s(cy - 8)), (s(150), s(cy - 8))], WOOD_D, s(4))
        line(dd, [(s(66), s(cy + 9)), (s(142), s(cy + 9))], WOOD_D, s(4))
    rotated(img, lambda dd: log(dd, 100, WOOD), 18)
    rotated(img, lambda dd: log(dd, 158, WOOD_D), -14)


def draw_stone(img, d):
    poly(d, [(s(48), s(196)), (s(62), s(104)), (s(118), s(58)),
             (s(182), s(76)), (s(212), s(140)), (s(196), s(200))], STONE)
    poly(d, [(s(62), s(104)), (s(118), s(58)), (s(128), s(128)),
             (s(84), s(168))], STONE_L, width=s(4))
    poly(d, [(s(128), s(128)), (s(182), s(76)), (s(212), s(140)),
             (s(160), s(178))], STONE_D, width=s(4))
    line(d, [(s(96), s(188)), (s(150), s(150))], STONE_D, s(4))


def draw_scrap(img, d):
    cx, cy, r_out, r_in, teeth = s(128), s(128), s(84), s(64), 8
    pts = []
    for i in range(teeth * 4):
        ang = math.pi * i / (teeth * 2)
        r = r_out if (i // 2) % 2 == 0 else r_in
        pts.append((cx + r * math.cos(ang), cy + r * math.sin(ang)))
    poly(d, pts, METAL)
    ellipse(d, [cx - s(30), cy - s(30), cx + s(30), cy + s(30)], None)
    # 锈斑
    for (x, y, r) in [(92, 84, 13), (168, 150, 16), (120, 182, 11), (176, 92, 9)]:
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], RUST,
                outline=RUST_D, width=s(3))


def draw_fiber(img, d):
    for i, dx in enumerate([-52, -26, 0, 26, 52]):
        col = FIBER if i % 2 == 0 else FIBER_D
        line(d, [(s(128 + dx // 3), s(206)), (s(128 + dx), s(120)),
                 (s(128 + dx * 3 // 2), s(52))], col, s(11))
        line(d, [(s(128 + dx // 3), s(206)), (s(128 + dx), s(120)),
                 (s(128 + dx * 3 // 2), s(52))], INK, s(2))
    rrect(d, [s(88), s(178), s(168), s(212)], s(10), WOOD_D)
    line(d, [(s(96), s(186)), (s(160), s(204))], WOOD_L, s(4))
    line(d, [(s(96), s(204)), (s(160), s(186))], WOOD_L, s(4))


def draw_herb(img, d):
    line(d, [(s(128), s(214)), (s(128), s(96))], LEAF_D, s(8))
    for (side, y, ln) in [(-1, 170, 62), (1, 146, 68), (-1, 118, 58),
                          (1, 94, 52), (0, 66, 0)]:
        if side == 0:
            poly(d, [(s(128), s(38)), (s(150), s(84)), (s(128), s(104)),
                     (s(106), s(84))], LEAF)
        else:
            tip = (s(128 + side * ln), s(y - 34))
            poly(d, [(s(128), s(y)), tip,
                     (s(128 + side * ln // 2), s(y + 16))], LEAF, width=s(4))
            line(d, [(s(128), s(y)), tip], LEAF_D, s(3))


def draw_plank(img, d):
    def plank(dd, cy, fill):
        rrect(dd, [s(34), s(cy - 24), s(222), s(cy + 24)], s(8), fill)
        for dy in (-10, 2, 12):
            line(dd, [(s(48), s(cy + dy)), (s(208), s(cy + dy))],
                 WOOD_D, s(3))
        for x in (56, 200):
            ellipse(dd, [s(x - 5), s(cy - 5), s(x + 5), s(cy + 5)],
                    METAL_D, outline=INK, width=s(2))
    rotated(img, lambda dd: plank(dd, 104, WOOD_L), 10)
    rotated(img, lambda dd: plank(dd, 156, WOOD), -8)


def _bottle(d, liquid, liquid_d, level=118, sediment=False):
    # 瓶身
    poly(d, [(s(104), s(52)), (s(152), s(52)), (s(152), s(84)),
             (s(176), s(118)), (s(176), s(202)), (s(164), s(216)),
             (s(92), s(216)), (s(80), s(202)), (s(80), s(118)),
             (s(104), s(84))], GLASS)
    # 液体（裁在瓶身内近似：画在瓶身轮廓内侧）
    poly(d, [(s(88), s(level)), (s(168), s(level)), (s(168), s(200)),
             (s(158), s(208)), (s(98), s(208)), (s(88), s(200))],
         liquid, outline=liquid_d, width=s(3))
    if sediment:
        poly(d, [(s(88), s(188)), (s(168), s(182)), (s(168), s(200)),
                 (s(158), s(208)), (s(98), s(208)), (s(88), s(200))],
             MURK_D, outline=MURK_D, width=s(2))
        for (x, y) in [(112, 150), (140, 166), (124, 132)]:
            ellipse(d, [s(x - 4), s(y - 4), s(x + 4), s(y + 4)], MURK_D,
                    outline=MURK_D, width=s(1))
    # 瓶盖 + 高光
    rrect(d, [s(100), s(34), s(156), s(56)], s(6), RUST_D)
    line(d, [(s(96), s(128)), (s(96), s(192))], (220, 222, 210, 160), s(6))


def draw_dirty_water(img, d):
    _bottle(d, MURK, MURK_D, level=112, sediment=True)


def draw_clean_water(img, d):
    _bottle(d, WATER, WATER_D, level=104)
    # 水滴标记
    poly(d, [(s(128), s(140)), (s(146), s(168)), (s(128), s(184)),
             (s(110), s(168))], (196, 210, 212, 255), outline=WATER_D,
         width=s(3))


def draw_arrow(img, d):
    def arrow(dd):
        line(dd, [(s(52), s(204)), (s(196), s(60))], WOOD, s(10))
        line(dd, [(s(52), s(204)), (s(196), s(60))], INK, s(2))
        poly(dd, [(s(196), s(40)), (s(216), s(40)), (s(196), s(84)),
                  (s(172), s(64))], METAL)                      # 箭头
        poly(dd, [(s(52), s(204)), (s(38), s(160)), (s(78), s(178))],
             RUST, width=s(4))                                  # 羽毛
        poly(dd, [(s(52), s(204)), (s(96), s(218)), (s(78), s(178))],
             PAPER_D, width=s(4))
    arrow(d)


def _cartridge(d, cx, top, case_h, tip_h, case_col=BRASS, shell=False):
    # 弹头/弹壳口
    if shell:
        rrect(d, [s(cx - 17), s(top), s(cx + 17), s(top + case_h)], s(5),
              SHELL)
        rrect(d, [s(cx - 19), s(top + case_h), s(cx + 19),
                  s(top + case_h + 30)], s(5), BRASS)
        line(d, [(s(cx - 17), s(top + 18)), (s(cx + 17), s(top + 18))],
             INK, s(3))
    else:
        poly(d, [(s(cx - 13), s(top + tip_h)), (s(cx - 9), s(top + 8)),
                 (s(cx), s(top)), (s(cx + 9), s(top + 8)),
                 (s(cx + 13), s(top + tip_h))], METAL_D)        # 弹头
        rrect(d, [s(cx - 16), s(top + tip_h), s(cx + 16),
                  s(top + tip_h + case_h)], s(4), case_col)     # 弹壳
        rrect(d, [s(cx - 18), s(top + tip_h + case_h - 12), s(cx + 18),
                  s(top + tip_h + case_h + 4)], s(4), BRASS_D)  # 底缘


def draw_ammo_9mm(img, d):
    _cartridge(d, 96, 84, 84, 44)
    _cartridge(d, 160, 84, 84, 44)


def draw_ammo_556(img, d):
    _cartridge(d, 92, 40, 128, 52)
    _cartridge(d, 164, 40, 128, 52)
    line(d, [(s(76), s(150)), (s(108), s(150))], BRASS_D, s(4))  # 瓶颈收口
    line(d, [(s(148), s(150)), (s(180), s(150))], BRASS_D, s(4))


def draw_ammo_12g(img, d):
    _cartridge(d, 94, 52, 118, 0, shell=True)
    _cartridge(d, 162, 52, 118, 0, shell=True)


def draw_food(img, d):
    rrect(d, [s(66), s(66), s(190), s(206)], s(14), METAL)
    ellipse(d, [s(66), s(52), s(190), s(92)], METAL_D)           # 罐盖
    ellipse(d, [s(92), s(60), s(164), s(84)], None, outline=INK, width=s(3))
    rrect(d, [s(66), s(112), s(190), s(168)], s(4), PAPER)       # 标签
    line(d, [(s(84), s(132)), (s(172), s(132))], PAPER_D, s(5))
    line(d, [(s(96), s(150)), (s(160), s(150))], PAPER_D, s(5))
    for (x, y, r) in [(86, 188, 10), (170, 96, 8)]:               # 锈斑
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], RUST,
                outline=RUST_D, width=s(3))


def draw_cooked_food(img, d):
    # 烤肉块 + 骨头
    ellipse(d, [s(58), s(58), s(196), s(178)], MEAT)
    ellipse(d, [s(84), s(82), s(150), s(128)], MEAT_D, outline=MEAT_D,
            width=s(2))
    for (x1, y1, x2, y2) in [(92, 150, 130, 118), (120, 162, 156, 130)]:
        line(d, [(s(x1), s(y1)), (s(x2), s(y2))], MEAT_D, s(6))  # 烤痕
    line(d, [(s(168), s(158)), (s(204), s(196))], BONE, s(16))
    ellipse(d, [s(188), s(182), s(220), s(214)], BONE)
    ellipse(d, [s(172), s(196), s(204), s(228)], BONE)


def draw_bandage(img, d):
    ellipse(d, [s(52), s(66), s(178), s(192)], CLOTH)            # 卷
    ellipse(d, [s(84), s(98), s(146), s(160)], None, outline=CLOTH_D,
            width=s(6))
    ellipse(d, [s(104), s(118), s(126), s(140)], CLOTH_D,
            outline=CLOTH_D, width=s(2))
    poly(d, [(s(150), s(150)), (s(222), s(172)), (s(214), s(216)),
             (s(140), s(192))], CLOTH)                           # 展开尾
    # 十字标记（暗红压饱和）
    cx, cy = 196, 190
    rrect(d, [s(cx - 6), s(cy - 17), s(cx + 6), s(cy + 17)], s(3),
          SHELL, outline=SHELL, width=s(1))
    rrect(d, [s(cx - 17), s(cy - 6), s(cx + 17), s(cy + 6)], s(3),
          SHELL, outline=SHELL, width=s(1))


def draw_stone_axe(img, d):
    def axe(dd):
        line(dd, [(s(84), s(222)), (s(150), s(70))], WOOD, s(17))  # 柄
        line(dd, [(s(84), s(222)), (s(150), s(70))], INK, s(2))
        poly(dd, [(s(118), s(52)), (s(196), s(38)), (s(214), s(86)),
                  (s(196), s(140)), (s(140), s(126)), (s(122), s(92))],
             STONE)                                              # 石刃
        poly(dd, [(s(196), s(38)), (s(214), s(86)), (s(196), s(140)),
                  (s(184), s(88))], STONE_L, width=s(4))         # 刃口
        for t in (0.76, 0.85, 0.94):                             # 绑绳（斧头根部）
            x = 84 + (150 - 84) * t
            y = 222 + (70 - 222) * t
            line(dd, [(s(x - 15), s(y - 6)), (s(x + 15), s(y + 6))],
                 FIBER_D, s(6))
    axe(d)


def draw_wooden_club(img, d):
    def club(dd):
        poly(dd, [(s(96), s(224)), (s(112), s(120)), (s(128), s(48)),
                  (s(158), s(36)), (s(180), s(66)), (s(168), s(140)),
                  (s(140), s(224))], WOOD)
        ellipse(dd, [s(132), s(84), s(158), s(110)], WOOD_D,
                outline=WOOD_D, width=s(2))                      # 木节
        line(dd, [(s(122), s(160)), (s(134), s(210))], WOOD_D, s(4))
        for dy in (0, 12, 24):                                   # 握把缠绳
            line(dd, [(s(100), s(196 + dy)), (s(138), s(196 + dy))],
                 FIBER_D, s(5))
    rotated(img, club, 24)


def draw_torch(img, d):
    line(d, [(s(104), s(226)), (s(124), s(120))], WOOD_D, s(18))
    line(d, [(s(104), s(226)), (s(124), s(120))], INK, s(2))
    for t in (0.72, 0.84, 0.96):                                 # 缠布
        x = 104 + (124 - 104) * t
        y = 226 + (120 - 226) * t
        line(d, [(s(x - 16), s(y)), (s(x + 16), s(y))], CLOTH_D, s(8))
    poly(d, [(s(128), s(24)), (s(162), s(76)), (s(156), s(116)),
             (s(128), s(132)), (s(100), s(116)), (s(96), s(72))], FLAME)
    poly(d, [(s(128), s(58)), (s(146), s(92)), (s(128), s(118)),
             (s(112), s(92))], FLAME_L, outline=FLAME, width=s(3))


def draw_cloth_cap(img, d):
    # 布帽：半圆帽身 + 帽檐 + 缝线
    d.pieslice([s(52), s(66), s(204), s(218)], 180, 360, fill=CLOTH,
               outline=INK, width=W)
    rrect(d, [s(40), s(138), s(216), s(166)], s(12), CLOTH_D)
    line(d, [(s(128), s(70)), (s(128), s(140))], CLOTH_D, s(4))
    line(d, [(s(84), s(92)), (s(96), s(140))], CLOTH_D, s(4))
    line(d, [(s(172), s(92)), (s(160), s(140))], CLOTH_D, s(4))
    ellipse(d, [s(116), s(56), s(140), s(80)], CLOTH_D)          # 帽顶钮
    # 下垂护耳片
    poly(d, [(s(58), s(162)), (s(92), s(162)), (s(88), s(206)),
             (s(62), s(200))], CLOTH, width=s(4))
    poly(d, [(s(198), s(162)), (s(164), s(162)), (s(168), s(206)),
             (s(194), s(200))], CLOTH, width=s(4))


def draw_cloth_jacket(img, d):
    # 布夹克：衣身 + 双袖 + 拉链/口袋
    poly(d, [(s(88), s(52)), (s(52), s(72)), (s(38), s(168)),
             (s(74), s(178)), (s(80), s(128)), (s(80), s(214)),
             (s(176), s(214)), (s(176), s(128)), (s(182), s(178)),
             (s(218), s(168)), (s(204), s(72)), (s(168), s(52)),
             (s(146), s(74)), (s(110), s(74))], CLOTH)
    line(d, [(s(128), s(74)), (s(128), s(214))], CLOTH_D, s(5))  # 门襟
    rrect(d, [s(90), s(150), s(118), s(182)], s(4), CLOTH_D, width=s(3))
    rrect(d, [s(138), s(150), s(166), s(182)], s(4), CLOTH_D, width=s(3))
    line(d, [(s(80), s(196)), (s(176), s(196))], CLOTH_D, s(4))  # 下摆缝
    poly(d, [(s(104), s(52)), (s(128), s(86)), (s(152), s(52)),
             (s(168), s(52)), (s(128), s(104)), (s(88), s(52))],
         CLOTH_D, width=s(3))                                    # 领口


def draw_cloth_pants(img, d):
    # 布长裤：裤腰 + 双裤腿 + 补丁
    poly(d, [(s(76), s(44)), (s(180), s(44)), (s(188), s(216)),
             (s(140), s(216)), (s(128), s(118)), (s(116), s(216)),
             (s(68), s(216))], CLOTH)
    rrect(d, [s(76), s(44), s(180), s(76)], s(6), CLOTH_D)       # 裤腰
    line(d, [(s(128), s(76)), (s(128), s(118))], CLOTH_D, s(4))
    rrect(d, [s(146), s(150), s(176), s(184)], s(4), HIDE, width=s(3))  # 补丁
    line(d, [(s(146), s(150)), (s(176), s(184))], HIDE_D, s(3))
    line(d, [(s(72), s(200)), (s(114), s(200))], CLOTH_D, s(4))  # 裤脚缝
    line(d, [(s(142), s(200)), (s(186), s(200))], CLOTH_D, s(4))


def _stitch_h(d, x0, x1, y):
    # 横向缝线（浅色虚线，皮革件标志，与布衣实线缝区分）
    for x in range(x0, x1 - 8, 16):
        line(d, [(s(x), s(y)), (s(x + 8), s(y))], HIDE_L, s(4))


def draw_leather_cap(img, d):
    # 皮帽：皮革帽身 + 帽檐带 + 护耳片 + 缝线（布帽剪影、皮革色）
    d.pieslice([s(52), s(66), s(204), s(218)], 180, 360, fill=HIDE,
               outline=INK, width=W)
    rrect(d, [s(40), s(138), s(216), s(166)], s(12), HIDE_D)
    _stitch_h(d, 52, 204, 152)                                   # 帽檐缝线
    line(d, [(s(128), s(70)), (s(128), s(140))], HIDE_D, s(4))
    line(d, [(s(84), s(92)), (s(96), s(140))], HIDE_D, s(4))
    line(d, [(s(172), s(92)), (s(160), s(140))], HIDE_D, s(4))
    ellipse(d, [s(116), s(56), s(140), s(80)], HIDE_D)           # 帽顶钮
    poly(d, [(s(58), s(162)), (s(92), s(162)), (s(88), s(206)),
             (s(62), s(200))], HIDE, width=s(4))                 # 护耳片
    poly(d, [(s(198), s(162)), (s(164), s(162)), (s(168), s(206)),
             (s(194), s(200))], HIDE, width=s(4))
    _stitch_h(d, 64, 88, 188)
    _stitch_h(d, 168, 192, 188)


def draw_leather_jacket(img, d):
    # 皮夹克：衣身 + 双袖 + 加厚胸片 + 门襟拉链 + 缝线下摆
    poly(d, [(s(88), s(52)), (s(52), s(72)), (s(38), s(168)),
             (s(74), s(178)), (s(80), s(128)), (s(80), s(214)),
             (s(176), s(214)), (s(176), s(128)), (s(182), s(178)),
             (s(218), s(168)), (s(204), s(72)), (s(168), s(52)),
             (s(146), s(74)), (s(110), s(74))], HIDE)
    poly(d, [(s(88), s(96)), (s(168), s(96)), (s(172), s(146)),
             (s(84), s(146))], HIDE_L, width=s(3))               # 加厚胸片
    line(d, [(s(128), s(74)), (s(128), s(214))], INK, s(5))      # 门襟
    for y in range(84, 206, 14):                                 # 拉链齿
        line(d, [(s(120), s(y)), (s(136), s(y))], BRASS_D, s(3))
    rrect(d, [s(90), s(160), s(118), s(190)], s(4), HIDE_D, width=s(3))
    rrect(d, [s(138), s(160), s(166), s(190)], s(4), HIDE_D, width=s(3))
    _stitch_h(d, 84, 172, 204)                                   # 下摆缝线
    _stitch_h(d, 90, 166, 104)                                   # 胸片缝线
    poly(d, [(s(104), s(52)), (s(128), s(86)), (s(152), s(52)),
             (s(168), s(52)), (s(128), s(104)), (s(88), s(52))],
         HIDE_D, width=s(3))                                     # 领口


def draw_leather_pants(img, d):
    # 皮裤：裤腰 + 双裤腿 + 膝盖双层加固片 + 缝线
    poly(d, [(s(76), s(44)), (s(180), s(44)), (s(188), s(216)),
             (s(140), s(216)), (s(128), s(118)), (s(116), s(216)),
             (s(68), s(216))], HIDE)
    rrect(d, [s(76), s(44), s(180), s(76)], s(6), HIDE_D)        # 裤腰
    _stitch_h(d, 84, 172, 60)                                    # 裤腰缝线
    line(d, [(s(128), s(76)), (s(128), s(118))], HIDE_D, s(4))
    for (x0, x1) in [(82, 112), (144, 174)]:                     # 膝盖加固片
        rrect(d, [s(x0), s(138), s(x1), s(176)], s(6), HIDE_L, width=s(3))
        _stitch_h(d, x0 + 4, x1 - 2, 148)
        _stitch_h(d, x0 + 4, x1 - 2, 166)
    _stitch_h(d, 74, 112, 204)                                   # 裤脚缝线
    _stitch_h(d, 144, 184, 204)


def _rivets(d, pts):
    for (x, y) in pts:
        ellipse(d, [s(x - 6), s(y - 6), s(x + 6), s(y + 6)], METAL_D,
                outline=INK, width=s(2))


def draw_scrap_helmet(img, d):
    # 废铁头盔：金属圆盔 + 眼缝 + 铆钉 + 锈斑
    d.pieslice([s(48), s(52), s(208), s(212)], 180, 360, fill=METAL,
               outline=INK, width=W)
    rrect(d, [s(48), s(128), s(208), s(196)], s(10), METAL)      # 盔身下段
    rrect(d, [s(76), s(140), s(180), s(158)], s(8), INK,
          outline=INK, width=s(2))                               # 眼缝
    line(d, [(s(128), s(58)), (s(128), s(128))], METAL_D, s(6))  # 中脊焊缝
    line(d, [(s(56), s(178)), (s(200), s(178))], METAL_D, s(4))
    _rivets(d, [(72, 116), (184, 116), (72, 186), (184, 186)])
    for (x, y, r) in [(96, 92, 12), (166, 170, 10)]:              # 锈斑
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], RUST,
                outline=RUST_D, width=s(3))


def draw_scrap_chestplate(img, d):
    # 废铁胸甲：胸板轮廓 + 肩带 + 横向加固条 + 铆钉
    poly(d, [(s(84), s(48)), (s(64), s(84)), (s(72), s(196)),
             (s(96), s(218)), (s(160), s(218)), (s(184), s(196)),
             (s(192), s(84)), (s(172), s(48)), (s(146), s(70)),
             (s(110), s(70))], METAL)
    poly(d, [(s(84), s(48)), (s(110), s(70)), (s(104), s(96)),
             (s(78), s(84))], HIDE, width=s(3))                  # 肩带
    poly(d, [(s(172), s(48)), (s(146), s(70)), (s(152), s(96)),
             (s(178), s(84))], HIDE, width=s(3))
    line(d, [(s(128), s(76)), (s(128), s(212))], METAL_D, s(5))  # 中缝
    for y in (118, 152, 186):                                    # 加固条
        line(d, [(s(74), s(y)), (s(182), s(y))], METAL_D, s(5))
    _rivets(d, [(88, 100), (168, 100), (88, 200), (168, 200)])
    ellipse(d, [s(140), s(126), s(166), s(148)], RUST,
            outline=RUST_D, width=s(3))                          # 锈斑


def draw_scrap_leggings(img, d):
    # 废铁护腿：双腿甲片 + 膝盖圆片 + 绑带
    for cx in (92, 164):
        poly(d, [(s(cx - 34), s(52)), (s(cx + 34), s(52)),
                 (s(cx + 28), s(214)), (s(cx - 28), s(214))], METAL)
        ellipse(d, [s(cx - 24), s(112), s(cx + 24), s(160)],
                METAL_D)                                         # 膝盖片
        line(d, [(s(cx - 32), s(84)), (s(cx + 32), s(84))], HIDE, s(9))
        line(d, [(s(cx - 30), s(178)), (s(cx + 30), s(178))], HIDE, s(9))
        _rivets(d, [(cx - 20, 64), (cx + 20, 64)])
    ellipse(d, [s(72), s(150), s(94), s(170)], RUST,
            outline=RUST_D, width=s(3))                          # 锈斑


def draw_crop_seed(img, d):
    # 作物种子：布种袋 + 袋口种子 + 小芽
    poly(d, [(s(84), s(96)), (s(172), s(96)), (s(196), s(160)),
             (s(182), s(216)), (s(74), s(216)), (s(60), s(160))], PAPER)
    rrect(d, [s(80), s(84), s(176), s(112)], s(10), PAPER_D)     # 袋口卷边
    for (x, y) in [(104, 92), (128, 86), (152, 92)]:             # 露出的种子
        ellipse(d, [s(x - 11), s(y - 8), s(x + 11), s(y + 8)], SEED,
                outline=INK, width=s(3))
    line(d, [(s(128), s(196)), (s(128), s(150))], LEAF_D, s(6))  # 芽茎
    poly(d, [(s(128), s(162)), (s(96), s(138)), (s(122), s(136))],
         LEAF, width=s(3))
    poly(d, [(s(128), s(150)), (s(162), s(126)), (s(136), s(124))],
         LEAF, width=s(3))
    line(d, [(s(84), s(206)), (s(172), s(206))], PAPER_D, s(4))


def draw_raw_meat(img, d):
    # 生肉：暗红肉块 + 脂肪纹（无骨、无烤痕，与烤食区分）
    poly(d, [(s(58), s(96)), (s(96), s(56)), (s(168), s(52)),
             (s(208), s(96)), (s(196), s(168)), (s(140), s(206)),
             (s(76), s(196)), (s(48), s(144))], RAW)
    ellipse(d, [s(92), s(88), s(166), s(140)], RAW_D, outline=RAW_D,
            width=s(2))
    for (x1, y1, x2, y2) in [(76, 170, 128, 132), (118, 188, 172, 140),
                             (84, 108, 130, 84)]:
        line(d, [(s(x1), s(y1)), (s(x2), s(y2))], FAT, s(7))     # 脂肪纹
    ellipse(d, [s(150), s(66), s(186), s(92)], FAT, outline=FAT,
            width=s(2))                                          # 脂肪块


def draw_hide(img, d):
    # 兽皮：展开的皮形（四肢凸起）+ 内面浅色
    poly(d, [(s(96), s(44)), (s(160), s(44)), (s(176), s(84)),
             (s(216), s(104)), (s(200), s(140)), (s(184), s(132)),
             (s(188), s(208)), (s(148), s(196)), (s(128), s(168)),
             (s(108), s(196)), (s(68), s(208)), (s(72), s(132)),
             (s(56), s(140)), (s(40), s(104)), (s(80), s(84))], HIDE)
    poly(d, [(s(104), s(72)), (s(152), s(72)), (s(164), s(104)),
             (s(168), s(178)), (s(140), s(168)), (s(128), s(146)),
             (s(116), s(168)), (s(88), s(178)), (s(92), s(104))],
         HIDE_L, width=s(3))
    line(d, [(s(128), s(84)), (s(128), s(140))], HIDE_D, s(4))


def draw_bone(img, d):
    # 兽骨：斜置长骨（两端骨节）
    def bone(dd):
        line(dd, [(s(84), s(172)), (s(172), s(84))], BONE, s(30))
        line(dd, [(s(84), s(172)), (s(172), s(84))], INK, s(2))
        for (x, y) in [(66, 158), (96, 188), (160, 68), (190, 98)]:
            ellipse(dd, [s(x - 26), s(y - 26), s(x + 26), s(y + 26)], BONE)
        line(dd, [(s(104), s(140)), (s(146), s(98))], PAPER_D, s(5))
    bone(d)


def draw_feather(img, d):
    # 羽毛：斜置羽片 + 羽轴 + 羽纹
    poly(d, [(s(196), s(44)), (s(206), s(110)), (s(168), s(176)),
             (s(104), s(204)), (s(76), s(196)), (s(104), s(128)),
             (s(150), s(72))], PAPER)
    line(d, [(s(196), s(44)), (s(64), s(220))], PAPER_D, s(7))   # 羽轴
    for t in (0.25, 0.45, 0.65, 0.85):                           # 羽纹
        x = 196 + (104 - 196) * t
        y = 44 + (204 - 44) * t
        line(d, [(s(x), s(y)), (s(x - 34), s(y + 6))], PAPER_D, s(4))
        line(d, [(s(x), s(y)), (s(x + 10), s(y - 34))], PAPER_D, s(4))


def _fish_body(d, body, dark):
    poly(d, [(s(196), s(88)), (s(238), s(58)), (s(232), s(128)),
             (s(238), s(198)), (s(196), s(168))], dark)          # 尾鳍
    ellipse(d, [s(28), s(76), s(216), s(180)], body)            # 鱼身
    poly(d, [(s(96), s(80)), (s(132), s(52)), (s(152), s(82))], dark)  # 背鳍
    ellipse(d, [s(52), s(108), s(72), s(128)], INK, outline=INK, width=s(2))  # 眼
    line(d, [(s(88), s(92)), (s(80), s(128)), (s(88), s(164))], dark, s(5))    # 鳃盖
    for x in (116, 142, 168):
        line(d, [(s(x), s(98)), (s(x - 10), s(128)), (s(x), s(158))], dark, s(4))  # 鳞纹


def draw_raw_fish(img, d):
    _fish_body(d, WATER, WATER_D)
    line(d, [(s(40), s(212)), (s(88), s(200)), (s(136), s(212)),
             (s(184), s(200)), (s(224), s(212))], WATER_D, s(5))  # 水纹


def draw_cooked_fish(img, d):
    line(d, [(s(36), s(224)), (s(128), s(150))], WOOD_D, s(7))   # 木签
    _fish_body(d, (176, 128, 76, 255), RUST_D)                    # 焦黄鱼身
    for x in (104, 134, 164):
        line(d, [(s(x), s(104)), (s(x + 14), s(152))], INK, s(5))  # 烤痕
    poly(d, [(s(52), s(226)), (s(72), s(196)), (s(88), s(220)),
             (s(104), s(200)), (s(112), s(228))], FLAME)          # 火苗


def draw_anti_infection_serum(img, d):
    # 抗感染药剂：灰绿药液小瓶（金属压盖+纸标签十字）+ 斜置注射器，
    # 与净水/浑水大瓶区分（瓶身更窄、药液灰绿、带注射器）
    rrect(d, [s(66), s(92), s(150), s(222)], s(16), GLASS)       # 瓶身
    poly(d, [(s(74), s(140)), (s(142), s(140)), (s(142), s(206)),
             (s(132), s(214)), (s(84), s(214)), (s(74), s(206))],
         LEAF, outline=LEAF_D, width=s(3))                       # 灰绿药液
    rrect(d, [s(84), s(64), s(132), s(96)], s(6), GLASS)        # 瓶颈
    rrect(d, [s(78), s(38), s(138), s(68)], s(6), METAL_D)       # 压盖
    line(d, [(s(78), s(53)), (s(138), s(53))], METAL, s(4))
    rrect(d, [s(82), s(156), s(134), s(202)], s(4), PAPER)       # 标签
    cx, cy = 108, 179                                            # 标签十字
    rrect(d, [s(cx - 6), s(cy - 16), s(cx + 6), s(cy + 16)], s(3),
          LEAF_D, outline=LEAF_D, width=s(1))
    rrect(d, [s(cx - 16), s(cy - 6), s(cx + 16), s(cy + 6)], s(3),
          LEAF_D, outline=LEAF_D, width=s(1))
    line(d, [(s(82), s(112)), (s(82), s(196))], (220, 222, 210, 160), s(5))
    # 注射器（斜置右侧）：针头 + 针筒 + 活塞柄
    line(d, [(s(196), s(52)), (s(222), s(26))], METAL, s(4))     # 针头
    poly(d, [(s(168), s(84)), (s(196), s(56)), (s(216), s(76)),
             (s(188), s(104))], GLASS)                           # 针筒
    poly(d, [(s(176), s(92)), (s(196), s(72)), (s(206), s(82)),
             (s(186), s(102))], LEAF, width=s(3))                # 筒内药液
    line(d, [(s(188), s(104)), (s(158), s(134))], METAL_D, s(7))  # 推杆
    line(d, [(s(142), s(118)), (s(174), s(150))], METAL_D, s(8))  # 拇指柄
    line(d, [(s(168), s(84)), (s(148), s(104))], METAL_D, s(6))   # 指托


def draw_disinfectant_bandage(img, d):
    # 消毒绷带：密封纱布包（锯齿撕口+灰绿消毒带+十字+草药叶标），
    # 与普通绷带卷区分（方包而非卷、灰绿标而非暗红十字）
    rrect(d, [s(52), s(62), s(204), s(214)], s(12), CLOTH)       # 纱布包
    for x in range(64, 196, 16):                                 # 顶部锯齿撕口
        poly(d, [(s(x), s(62)), (s(x + 8), s(46)), (s(x + 16), s(62))],
             CLOTH, width=s(3))
    rrect(d, [s(52), s(62), s(204), s(92)], s(8), LEAF_D)        # 消毒封带
    line(d, [(s(52), s(196)), (s(204), s(196))], CLOTH_D, s(4))  # 封口缝
    line(d, [(s(68), s(108)), (s(68), s(184))], CLOTH_D, s(3))   # 纱布纹
    line(d, [(s(188), s(108)), (s(188), s(184))], CLOTH_D, s(3))
    cx, cy = 112, 146                                            # 十字
    rrect(d, [s(cx - 9), s(cy - 27), s(cx + 9), s(cy + 27)], s(4),
          SHELL, outline=SHELL, width=s(1))
    rrect(d, [s(cx - 27), s(cy - 9), s(cx + 27), s(cy + 9)], s(4),
          SHELL, outline=SHELL, width=s(1))
    # 草药叶标（右下角，表消毒药液浸润）
    poly(d, [(s(156), s(192)), (s(162), s(164)), (s(180), s(148)),
             (s(194), s(146)), (s(190), s(172)), (s(176), s(190))],
         LEAF, width=s(3))
    line(d, [(s(160), s(188)), (s(188), s(152))], LEAF_D, s(3))


def _steam(d, xs, y_top=34, y_bot=84):
    # 热气：灰白波浪线（压饱和，不抢主体）
    for x in xs:
        line(d, [(s(x), s(y_bot)), (s(x - 9), s((y_bot + y_top) // 2 + 8)),
                 (s(x + 7), s((y_bot + y_top) // 2 - 10)),
                 (s(x - 4), s(y_top))], (206, 200, 182, 220), s(6))


def draw_herb_tea(img, d):
    # 草药茶：掉瓷搪瓷杯（灰绿茶汤面+漂浮草药叶）+ 热气，
    # 与净水/浑水瓶、药剂小瓶区分（杯形+把手+叶标）
    _steam(d, [92, 128, 164])
    ellipse(d, [s(172), s(126), s(234), s(198)], None,
            outline=METAL_D, width=s(13))                        # 杯把
    rrect(d, [s(56), s(104), s(196), s(224)], s(14), CLOTH)     # 杯身
    ellipse(d, [s(56), s(82), s(196), s(126)], TEA)             # 茶汤面
    ellipse(d, [s(76), s(90), s(176), s(118)], None,
            outline=LEAF_D, width=s(3))                          # 汤面涟漪
    poly(d, [(s(104), s(110)), (s(126), s(92)), (s(150), s(94)),
             (s(140), s(112)), (s(118), s(116))], LEAF, width=s(3))  # 草药叶
    line(d, [(s(108), s(109)), (s(144), s(98))], LEAF_D, s(3))
    line(d, [(s(56), s(146)), (s(196), s(146))], CLOTH_D, s(5))  # 杯身环纹
    for (x, y, r) in [(84, 188, 9), (168, 204, 7), (72, 128, 6)]:  # 掉瓷锈斑
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], RUST,
                outline=RUST_D, width=s(3))
    line(d, [(s(76), s(160)), (s(76), s(206))], (222, 214, 192, 255), s(6))


def draw_hearty_stew(img, d):
    # 营地炖肉：深色铁锅（双耳+木勺）+ 棕褐炖汤面（肉块/土豆/香草），
    # 与烤食带骨肉块区分（锅形+汤面配料）
    _steam(d, [84, 122, 160], y_top=30, y_bot=76)
    line(d, [(s(158), s(104)), (s(216), s(44))], WOOD, s(11))   # 木勺柄
    line(d, [(s(158), s(104)), (s(216), s(44))], INK, s(2))
    ellipse(d, [s(196), s(28), s(234), s(62)], WOOD_L)          # 勺头
    ellipse(d, [s(28), s(128), s(66), s(166)], None,
            outline=METAL_D, width=s(11))                        # 左锅耳
    ellipse(d, [s(190), s(128), s(228), s(166)], None,
            outline=METAL_D, width=s(11))                        # 右锅耳
    rrect(d, [s(48), s(108), s(208), s(226)], s(18), METAL_D)   # 锅身
    ellipse(d, [s(40), s(80), s(216), s(134)], STEW)            # 炖汤面
    ellipse(d, [s(72), s(92), s(118), s(118)], MEAT, width=s(4))  # 肉块
    ellipse(d, [s(128), s(100), s(168), s(124)], MEAT_D, width=s(4))
    ellipse(d, [s(98), s(108), s(132), s(128)], PAPER_D, width=s(4))  # 土豆
    ellipse(d, [s(158), s(88), s(188), s(106)], RUST, width=s(4))  # 胡萝卜块
    for (x, y) in [(84, 104), (146, 112), (178, 118)]:           # 香草碎
        ellipse(d, [s(x - 7), s(y - 4), s(x + 7), s(y + 4)], LEAF,
                outline=LEAF_D, width=s(2))
    line(d, [(s(48), s(164)), (s(208), s(164))], INK, s(4))      # 锅身箍纹
    _rivets(d, [(70, 146), (186, 146)])
    for (x, y, r) in [(96, 196, 10), (164, 184, 8)]:             # 锅底锈斑/烟熏
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], RUST_D,
                outline=RUST_D, width=s(2))
    line(d, [(s(70), s(140)), (s(70), s(204))], METAL, s(6))     # 高光


def draw_fish_soup(img, d):
    # 鱼汤：浅口陶碗 + 奶灰汤面 + 整鱼浮面（鱼尾翘出碗沿）+ 香草碎，
    # 与炖肉铁锅区分（浅碗+浅色汤+鱼形）、与烤鱼区分（无签无火）
    _steam(d, [88, 126, 164], y_top=30, y_bot=78)
    poly(d, [(s(168), s(108)), (s(214), s(70)), (s(210), s(118)),
             (s(222), s(140)), (s(176), s(130))], WATER_D)       # 翘出碗沿的鱼尾
    poly(d, [(s(36), s(116)), (s(48), s(162)), (s(74), s(198)),
             (s(104), s(214)), (s(152), s(214)), (s(182), s(198)),
             (s(208), s(162)), (s(220), s(116))], CLOTH_D)       # 碗身
    ellipse(d, [s(36), s(90), s(220), s(142)], SOUP)            # 汤面
    ellipse(d, [s(62), s(96), s(182), s(136)], WATER)           # 浮面整鱼
    poly(d, [(s(96), s(98)), (s(124), s(84)), (s(142), s(100))],
         WATER_D, width=s(3))                                    # 背鳍
    ellipse(d, [s(78), s(108), s(94), s(124)], INK, outline=INK,
            width=s(2))                                          # 鱼眼
    line(d, [(s(104), s(100)), (s(98), s(116)), (s(104), s(132))],
         WATER_D, s(4))                                          # 鳃盖
    for x in (124, 146):
        line(d, [(s(x), s(104)), (s(x - 8), s(116)), (s(x), s(128))],
             WATER_D, s(3))                                      # 鳞纹
    for (x, y) in [(56, 112), (196, 122), (168, 104)]:           # 香草碎
        ellipse(d, [s(x - 7), s(y - 4), s(x + 7), s(y + 4)], LEAF,
                outline=LEAF_D, width=s(2))
    line(d, [(s(52), s(158)), (s(84), s(188)), (s(128), s(198)),
             (s(172), s(188)), (s(204), s(158))], PAPER_D, s(5))  # 碗身纹
    rrect(d, [s(98), s(212), s(158), s(228)], s(5), CLOTH_D)     # 碗足


def draw_old_coin(img, d):
    # 旧世币：叠放的暗黄铜旧币（方孔+齿纹边+磨损锈斑/铜绿），
    # 灰黄低饱和不用亮金，与废铁齿轮/弹壳黄铜区分（圆币+方孔剪影）
    def coin(cx, cy, r, face, rim):
        ellipse(d, [s(cx - r), s(cy - r), s(cx + r), s(cy + r)], face)
        ellipse(d, [s(cx - r + 13), s(cy - r + 13), s(cx + r - 13),
                    s(cy + r - 13)], None, outline=rim, width=s(5))
        for i in range(28):                                      # 齿纹边
            ang = 2 * math.pi * i / 28
            x1, y1 = cx + (r - 4) * math.cos(ang), cy + (r - 4) * math.sin(ang)
            x2, y2 = cx + (r - 11) * math.cos(ang), cy + (r - 11) * math.sin(ang)
            line(d, [(s(x1), s(y1)), (s(x2), s(y2))], rim, s(3))
        h = max(11, r // 4)                                      # 方孔
        rrect(d, [s(cx - h), s(cy - h), s(cx + h), s(cy + h)], s(3), INK,
              outline=rim, width=s(4))
    coin(174, 82, 58, BRASS_D, WOOD_D)                           # 后币（右上）
    coin(112, 142, 80, BRASS, BRASS_D)                           # 主币
    coin(196, 196, 38, BRASS, BRASS_D)                           # 小币（右下）
    # 主币磨损：高光弧、划痕、锈斑与铜绿（压饱和）
    d.arc([s(48), s(78), s(176), s(206)], 140, 235,
          fill=(206, 182, 120, 255), width=s(7))
    for (x1, y1, x2, y2) in [(66, 108, 96, 128), (128, 196, 158, 176),
                             (148, 96, 168, 118)]:
        line(d, [(s(x1), s(y1)), (s(x2), s(y2))], BRASS_D, s(3))
    for (x, y, r, col) in [(76, 168, 10, RUST), (158, 152, 8, LEAF_D),
                           (96, 84, 7, RUST_D), (206, 210, 6, RUST)]:
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], col,
                outline=col, width=s(2))
    # 四个压印圆点（方孔四周，旧币面纹）
    for (x, y) in [(112, 96), (112, 188), (66, 142), (158, 142)]:
        ellipse(d, [s(x - 6), s(y - 6), s(x + 6), s(y + 6)], None,
                outline=BRASS_D, width=s(4))



def _trefoil(d, cx, cy, r, color):
    # 辐射三叶标：中心圆 + 三片 60 度扇叶（通用警示符号，
    # 程序化绘制无授权问题），扇叶间隔 60 度
    for start in (240, 0, 120):
        d.pieslice([s(cx - r), s(cy - r), s(cx + r), s(cy + r)],
                   start, start + 60, fill=color)
    ellipse(d, [s(cx - r * 0.22), s(cy - r * 0.22),
                s(cx + r * 0.22), s(cy + r * 0.22)], color,
            outline=color, width=s(1))


def draw_anti_rad_pill(img, d):
    # 抗辐射片：铝塑泡罩板（2x3 圆药片凹泡）+ 顶部纸签三叶标，
    # 与抗感染药剂小瓶/消毒绷带方包区分（泡罩板+圆片剪影）
    rrect(d, [s(56), s(40), s(200), s(224)], s(14), FOIL)      # 泡罩板
    rrect(d, [s(56), s(40), s(200), s(84)], s(12), RAD)        # 顶部纸签
    _trefoil(d, 86, 62, 17, INK)
    line(d, [(s(114), s(54)), (s(186), s(54))], INK, s(5))      # 签面字行
    line(d, [(s(114), s(70)), (s(168), s(70))], RAD_D, s(5))
    for cy in (112, 156, 200):                                  # 药片凹泡
        for cx in (94, 162):
            ellipse(d, [s(cx - 26), s(cy - 26), s(cx + 26), s(cy + 26)],
                    PAPER, outline=METAL_D, width=s(4))
            ellipse(d, [s(cx - 17), s(cy - 17), s(cx + 17), s(cy + 17)],
                    PAPER_D, outline=PAPER_D, width=s(2))
            line(d, [(s(cx - 15), s(cy)), (s(cx + 15), s(cy))],
                 PAPER, s(4))                                   # 药片刻痕
    line(d, [(s(128), s(92)), (s(128), s(216))], METAL_D, s(3))  # 泡罩压线


def draw_hazmat_suit(img, d):
    # 防辐射服：连体密封服（头罩面窗+拉链门襟+束口袖/裤脚）
    # + 胸口三叶标贴，与布夹克/废铁胸甲区分（头罩+连体裤剪影）
    poly(d, [(s(96), s(66)), (s(64), s(84)), (s(48), s(168)),
             (s(78), s(176)), (s(84), s(132)), (s(86), s(224)),
             (s(118), s(224)), (s(128), s(156)), (s(138), s(224)),
             (s(170), s(224)), (s(172), s(132)), (s(178), s(176)),
             (s(208), s(168)), (s(192), s(84)), (s(160), s(66))], RAD)
    ellipse(d, [s(96), s(28), s(160), s(92)], RAD)              # 头罩
    ellipse(d, [s(108), s(42), s(148), s(80)], WATER_D)         # 面窗
    line(d, [(s(116), s(72)), (s(140), s(48))],
         (206, 210, 198, 200), s(5))                            # 面窗反光
    line(d, [(s(128), s(92)), (s(128), s(150))], RAD_D, s(5))   # 拉链门襟
    line(d, [(s(86), s(150)), (s(170), s(150))], RAD_D, s(6))   # 腰封
    rrect(d, [s(116), s(142), s(140), s(158)], s(3), METAL_D)   # 腰带扣
    _trefoil(d, 104, 118, 16, INK)                              # 胸口三叶贴
    line(d, [(s(52), s(156)), (s(80), s(164))], RAD_D, s(6))    # 袖口束带
    line(d, [(s(176), s(164)), (s(204), s(156))], RAD_D, s(6))
    line(d, [(s(88), s(210)), (s(116), s(210))], RAD_D, s(6))   # 裤脚束带
    line(d, [(s(140), s(210)), (s(168), s(210))], RAD_D, s(6))
    ellipse(d, [s(146), s(104), s(166), s(122)], RUST,
            outline=RUST_D, width=s(3))                         # 污渍磨损


def draw_gas_can(img, d):
    # 汽油桶：橄榄灰铁皮油桶（提手+桶盖+X 形加强筋+锈斑），
    # 摩托燃料剪影；灰黄低饱和不用鲜红油桶色，与废铁齿轮区分
    # 提手（三段横梁经典油桶提手）
    rrect(d, [s(74), s(30), s(182), s(58)], s(8), GAS_D)
    rrect(d, [s(88), s(40), s(168), s(52)], s(5), (0, 0, 0, 0),
          outline=INK, width=s(4))
    line(d, [(s(112), s(34)), (s(112), s(54))], INK, s(5))
    line(d, [(s(144), s(34)), (s(144), s(54))], INK, s(5))
    # 桶身
    rrect(d, [s(58), s(54), s(198), s(226)], s(14), GAS)
    rrect(d, [s(58), s(54), s(198), s(226)], s(14), None,
          outline=GAS_D, width=s(6))
    # X 形加强筋（油桶标志性压筋）
    line(d, [(s(76), s(84)), (s(180), s(202))], GAS_D, s(9))
    line(d, [(s(180), s(84)), (s(76), s(202))], GAS_D, s(9))
    ellipse(d, [s(112), s(127), s(144), s(159)], GAS_D)         # 筋心圆
    ellipse(d, [s(120), s(135), s(136), s(151)], FLAME)         # 油滴/火标心
    # 桶盖（右上斜口盖）
    poly(d, [(s(168), s(54)), (s(198), s(38)), (s(212), s(58)),
             (s(188), s(76))], METAL_D)
    ellipse(d, [s(188), s(42), s(210), s(64)], RUST)
    # 锈斑与划痕（末世旧桶）
    for (x, y, r) in [(82, 196, 9), (172, 110, 7), (96, 96, 6)]:
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], RUST,
                outline=RUST_D, width=s(2))
    line(d, [(s(70), s(140)), (s(96), s(128))], GAS_D, s(4))
    line(d, [(s(160), s(188)), (s(186), s(176))], GAS_D, s(4))


def draw_red_dot_sight(img, d):
    rrect(d, [s(70), s(150), s(186), s(190)], s(8), METAL_D)   # 底座
    ellipse(d, [s(68), s(52), s(188), s(172)], METAL)          # 镜筒环
    ellipse(d, [s(92), s(76), s(164), s(148)], WATER_D)        # 镜片
    ellipse(d, [s(120), s(104), s(136), s(120)], SHELL, outline=SHELL)  # 红点
    rrect(d, [s(112), s(190), s(144), s(222)], s(6), METAL_D)  # 导轨脚


def draw_scope_4x(img, d):
    rrect(d, [s(36), s(104), s(220), s(152)], s(20), METAL_D)  # 长镜身
    ellipse(d, [s(176), s(88), s(228), s(168)], METAL)         # 物镜
    ellipse(d, [s(192), s(104), s(216), s(152)], WATER_D)
    ellipse(d, [s(28), s(96), s(68), s(160)], METAL)           # 目镜
    rrect(d, [s(104), s(64), s(140), s(108)], s(8), RUST_D)    # 调节钮
    rrect(d, [s(84), s(152), s(112), s(196)], s(6), METAL_D)   # 镜环脚
    rrect(d, [s(148), s(152), s(176), s(196)], s(6), METAL_D)


def draw_suppressor(img, d):
    rrect(d, [s(44), s(96), s(212), s(160)], s(28), METAL_D)   # 筒身
    for x in (84, 124, 164):
        line(d, [(s(x), s(100)), (s(x), s(156))], INK, s(5))   # 节段
    ellipse(d, [s(196), s(112), s(224), s(144)], INK)          # 出气口
    rrect(d, [s(28), s(112), s(52), s(144)], s(6), RUST_D)     # 螺纹口
    ellipse(d, [s(70), s(118), s(92), s(140)], RUST, outline=RUST_D, width=s(2))


def draw_compensator(img, d):
    rrect(d, [s(52), s(100), s(204), s(156)], s(14), METAL)    # 枪口件
    for x in (92, 128, 164):
        rrect(d, [s(x), s(76), s(x + 18), s(112)], s(6), METAL_D)  # 上泄气槽
    ellipse(d, [s(188), s(112), s(216), s(144)], INK)
    rrect(d, [s(36), s(112), s(60), s(144)], s(6), RUST_D)


def draw_extended_mag(img, d):
    poly(d, [(s(92), s(36)), (s(164), s(36)), (s(176), s(196)),
             (s(104), s(212))], METAL_D)                       # 长弹匣弯身
    for y in (84, 124, 164):
        line(d, [(s(98), s(y)), (s(168), s(y - 8))], INK, s(5))
    rrect(d, [s(96), s(196), s(184), s(224)], s(8), RUST_D)    # 底盖
    rrect(d, [s(104), s(24), s(152), s(48)], s(6), BRASS)      # 供弹口


def draw_quick_mag(img, d):
    poly(d, [(s(88), s(48)), (s(160), s(48)), (s(168), s(176)),
             (s(96), s(188))], METAL)
    line(d, [(s(94), s(104)), (s(162), s(98))], INK, s(5))
    poly(d, [(s(168), s(120)), (s(212), s(150)), (s(196), s(184)),
             (s(164), s(168))], FIBER)                         # 拉环带
    ellipse(d, [s(186), s(140), s(214), s(168)], None, outline=FIBER_D, width=s(6))
    rrect(d, [s(92), s(180), s(176), s(208)], s(8), RUST_D)


def draw_drum_mag(img, d):
    ellipse(d, [s(44), s(64), s(212), s(232)], METAL_D)        # 弹鼓圆盘
    ellipse(d, [s(76), s(96), s(180), s(200)], METAL)
    ellipse(d, [s(112), s(132), s(144), s(164)], RUST_D)      # 轴心
    for ang in (30, 110, 190, 270, 330):
        x = 128 + 58 * math.cos(math.radians(ang))
        y = 148 + 58 * math.sin(math.radians(ang))
        ellipse(d, [s(x - 10), s(y - 10), s(x + 10), s(y + 10)], BRASS)
    rrect(d, [s(104), s(28), s(152), s(72)], s(8), METAL_D)    # 供弹颈


def draw_vertical_grip(img, d):
    rrect(d, [s(64), s(44), s(192), s(76)], s(10), METAL_D)    # 导轨座
    poly(d, [(s(104), s(76)), (s(152), s(76)), (s(164), s(196)),
             (s(116), s(212))], HIDE_D)                        # 握把身
    for y in (112, 144, 176):
        line(d, [(s(110), s(y)), (s(156), s(y - 6))], INK, s(5))
    rrect(d, [s(108), s(200), s(172), s(226)], s(8), METAL_D)


def draw_laser_sight(img, d):
    rrect(d, [s(56), s(96), s(176), s(160)], s(16), METAL_D)   # 盒身
    ellipse(d, [s(160), s(108), s(196), s(148)], METAL)        # 发射口
    ellipse(d, [s(176), s(120), s(192), s(136)], SHELL, outline=SHELL)
    line(d, [(s(192), s(128)), (s(232), s(128))], SHELL, s(4))  # 激光束
    rrect(d, [s(84), s(160), s(148), s(188)], s(6), METAL_D)   # 底座
    ellipse(d, [s(84), s(116), s(108), s(140)], BRASS)         # 调节钮


def draw_grip_wrap(img, d):
    poly(d, [(s(96), s(32)), (s(152), s(32)), (s(168), s(200)),
             (s(112), s(216))], HIDE)                          # 缠带握柄
    for i, y in enumerate((64, 100, 136, 172)):
        line(d, [(s(100 + i * 4), s(y + 20)), (s(156 + i * 3), s(y))],
             HIDE_D, s(10))                                    # 斜缠纹
    poly(d, [(s(152), s(180)), (s(204), s(204)), (s(188), s(228)),
             (s(140), s(208))], FIBER)                         # 带尾



def draw_molotov(img, d):
    # 燃烧瓶：脏琥珀绿瓶身 + 瓶口灰布芯 + 橙火苗（与水瓶
    # 剪影区分：瓶身更矮宽、布芯火苗代替瓶盖）
    # 火苗（先画，压在布芯之后）
    poly(d, [(s(128), s(12)), (s(162), s(48)), (s(158), s(86)),
             (s(128), s(100)), (s(98), s(86)), (s(94), s(46))], FLAME)
    poly(d, [(s(128), s(38)), (s(148), s(66)), (s(128), s(92)),
             (s(108), s(66))], FLAME_L, outline=FLAME, width=s(3))
    # 瓶身（矮宽轮廓）
    poly(d, [(s(104), s(88)), (s(152), s(88)), (s(152), s(112)),
             (s(182), s(146)), (s(182), s(208)), (s(168), s(224)),
             (s(88), s(224)), (s(74), s(208)), (s(74), s(146)),
             (s(104), s(112))], BOTTLE)
    # 瓶内燃油（下半截琥珀色，裁在瓶身内侧近似）
    poly(d, [(s(82), s(158)), (s(174), s(158)), (s(174), s(206)),
             (s(162), s(216)), (s(94), s(216)), (s(82), s(206))],
         AMBER, outline=BOTTLE_D, width=s(3))
    # 脏污与高光
    for (x, y, r) in [(102, 136, 7), (156, 128, 6), (138, 188, 8)]:
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], BOTTLE_D,
                outline=BOTTLE_D, width=s(2))
    line(d, [(s(90), s(152)), (s(90), s(200))],
         (214, 216, 192, 170), s(6))
    # 瓶口灰布芯（塞口布团 + 缠口布条，盖住瓶颈上沿）
    poly(d, [(s(110), s(96)), (s(146), s(96)), (s(140), s(70)),
             (s(128), s(62)), (s(116), s(70))], CLOTH_D)
    line(d, [(s(106), s(84)), (s(150), s(80))], CLOTH, s(7))
    line(d, [(s(108), s(94)), (s(148), s(92))], INK, s(4))


def draw_pipe_bomb(img, d):
    # 土制手雷：锈铁横管 + 两端深铁盖 + 灰黄引线火星
    # 引线（先画，管体压住其根部）
    line(d, [(s(158), s(104)), (s(178), s(72)), (s(204), s(56))],
         FIBER_D, s(8))
    line(d, [(s(158), s(104)), (s(178), s(72)), (s(204), s(56))],
         FIBER, s(3))
    # 火星（引线末端星芒）
    for (dx, dy) in [(0, -18), (14, -12), (18, 2), (10, 14),
                     (-4, 16), (-16, 6), (-14, -10)]:
        line(d, [(s(210), s(50)), (s(210 + dx), s(50 + dy))],
             FLAME, s(5))
    ellipse(d, [s(200), s(40), s(220), s(60)], FLAME_L,
            outline=FLAME, width=s(3))
    # 管身（锈铁横管）
    rrect(d, [s(62), s(98), s(194), s(186)], s(24), RUST)
    line(d, [(s(84), s(116)), (s(172), s(116))],
         (196, 150, 104, 200), s(7))                    # 管面高光
    for x in (104, 128, 152):                            # 缠绕铁丝节
        line(d, [(s(x), s(102)), (s(x), s(182))], RUST_D, s(6))
    for (x, y, r) in [(90, 158, 8), (142, 140, 7), (168, 166, 6)]:
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], RUST_D,
                outline=RUST_D, width=s(2))              # 锈斑
    # 两端深铁盖（压住管口，铆钉点缀）
    rrect(d, [s(34), s(106), s(74), s(178)], s(12), METAL_D)
    rrect(d, [s(182), s(106), s(222), s(178)], s(12), METAL_D)
    for (x, y) in [(54, 124), (54, 160), (202, 124), (202, 160)]:
        ellipse(d, [s(x - 6), s(y - 6), s(x + 6), s(y + 6)], METAL,
                outline=INK, width=s(2))


def draw_egg(img, d):
    # 鸡蛋：草窝上两枚米白蛋（畜牧围栏鸡栏产出）
    for (cx, cy, rx, ry) in [(104, 118, 44, 58), (154, 128, 40, 52)]:
        ellipse(d, [s(cx - rx), s(cy - ry), s(cx + rx), s(cy + ry)],
                (222, 210, 182, 255))
        ellipse(d, [s(cx - rx + 14), s(cy - ry + 18),
                    s(cx - rx + 34), s(cy - ry + 52)],
                (240, 232, 208, 200), outline=(222, 210, 182, 255),
                width=s(2))
    # 草窝（纤维色弧线层叠，压住蛋下沿）
    for i, y in enumerate((168, 188, 206)):
        line(d, [(s(48), s(y)), (s(96), s(y + 16)), (s(150), s(y + 12)),
                 (s(208), s(y - 4))], FIBER_D if i % 2 else FIBER, s(9))
    for (x1, y1, x2, y2) in [(58, 196, 92, 222), (120, 204, 150, 226),
                             (176, 196, 204, 216)]:
        line(d, [(s(x1), s(y1)), (s(x2), s(y2))], FIBER_D, s(6))


def draw_sheep_milk(img, d):
    # 羊奶：陶罐 + 奶白液面 + 木塞（羊栏产出，与净水瓶区分：
    # 罐身矮宽、液面奶白不透明）
    poly(d, [(s(104), s(64)), (s(152), s(64)), (s(158), s(92)),
             (s(186), s(128)), (s(186), s(204)), (s(170), s(222)),
             (s(86), s(222)), (s(70), s(204)), (s(70), s(128)),
             (s(98), s(92))], (168, 138, 104, 255))
    # 奶液（罐口下奶白带 + 滴落）
    poly(d, [(s(78), s(132)), (s(178), s(132)), (s(178), s(200)),
             (s(164), s(214)), (s(92), s(214)), (s(78), s(200))],
         (236, 230, 212, 255), outline=(196, 182, 148, 255), width=s(3))
    line(d, [(s(128), s(92)), (s(128), s(128))],
         (236, 230, 212, 255), s(10))
    # 木塞 + 罐口绳结
    rrect(d, [s(108), s(40), s(148), s(70)], s(8), WOOD)
    line(d, [(s(100), s(84)), (s(156), s(84))], FIBER_D, s(7))
    line(d, [(s(88), s(150)), (s(88), s(196))],
         (250, 246, 232, 180), s(6))


def draw_flare(img, d):
    # 照明弹：暗红弹筒斜置 + 黄铜底座 + 顶部星芒（与霰弹
    # 区分：筒身更粗长、带降落伞绳结）
    # 星芒（先画，压在筒口之后）
    for (dx, dy) in [(0, -26), (20, -16), (26, 4), (14, 20),
                     (-8, 24), (-24, 8), (-20, -14)]:
        line(d, [(s(178), s(52)), (s(178 + dx), s(52 + dy))],
             FLAME, s(6))
    ellipse(d, [s(164), s(38), s(192), s(66)], FLAME_L,
            outline=FLAME, width=s(3))
    # 弹筒（斜置暗红管，左下到右上）
    poly(d, [(s(58), s(188)), (s(146), s(76)), (s(186), s(102)),
             (s(102), s(218))], SHELL)
    poly(d, [(s(146), s(76)), (s(186), s(102)), (s(172), s(122)),
             (s(134), s(96))], (172, 96, 72, 255))
    # 筒身标带 + 伞绳结
    line(d, [(s(92), s(158)), (s(136), s(186))], PAPER, s(14))
    line(d, [(s(104), s(138)), (s(148), s(166))], FIBER_D, s(6))
    # 黄铜底座（左下端）
    poly(d, [(s(44), s(176)), (s(72), s(164)), (s(116), s(224)),
             (s(88), s(236))], BRASS)
    line(d, [(s(58), s(196)), (s(100), s(228))], BRASS_D, s(6))


def draw_sniper_rifle(img, d):
    # 长夜狙击步枪：长枪管 + 本体 4 倍镜 + 木枪托 + 两脚架，
    # 横置剪影（工程首件枪械本体图标，与配件图标同灰黄色系）
    poly(d, [(s(28), s(148)), (s(80), s(136)), (s(98), s(144)),
             (s(94), s(168)), (s(58), s(180)), (s(32), s(184))],
         WOOD_D)                                            # 枪托
    rrect(d, [s(84), s(130), s(152), s(154)], s(6), METAL_D)  # 机匣
    poly(d, [(s(128), s(150)), (s(198), s(148)), (s(194), s(164)),
             (s(134), s(166))], WOOD)                      # 前托木
    rrect(d, [s(148), s(136), s(226), s(146)], s(4), METAL)   # 长枪管
    rrect(d, [s(220), s(131), s(240), s(151)], s(4), METAL_D)  # 制退器
    line(d, [(s(227), s(134)), (s(227), s(148))], INK, s(3))
    line(d, [(s(234), s(134)), (s(234), s(148))], INK, s(3))
    rrect(d, [s(96), s(104), s(168), s(122)], s(9), METAL_D)  # 本体镜身
    ellipse(d, [s(156), s(97), s(184), s(129)], METAL)        # 物镜
    ellipse(d, [s(165), s(105), s(179), s(121)], WATER_D)     # 镜片
    ellipse(d, [s(86), s(101), s(108), s(125)], METAL)        # 目镜
    rrect(d, [s(123), s(87), s(142), s(106)], s(5), RUST_D)   # 调节钮
    rrect(d, [s(107), s(120), s(116), s(134)], s(3), METAL_D)  # 镜环脚
    rrect(d, [s(147), s(120), s(156), s(134)], s(3), METAL_D)
    line(d, [(s(120), s(152)), (s(105), s(171))], INK, s(6))  # 拉栓柄
    ellipse(d, [s(96), s(165), s(114), s(183)], WOOD_L)       # 栓球
    poly(d, [(s(90), s(154)), (s(107), s(154)), (s(101), s(188)),
             (s(84), s(184))], WOOD_D)                      # 握把
    poly(d, [(s(121), s(154)), (s(143), s(154)), (s(139), s(186)),
             (s(119), s(182))], METAL_D)                    # 5 发弹匣
    line(d, [(s(196), s(162)), (s(180), s(208))], METAL_D, s(7))  # 两脚架
    line(d, [(s(196), s(162)), (s(216), s(208))], METAL_D, s(7))
    line(d, [(s(168), s(208)), (s(192), s(208))], INK, s(5))
    line(d, [(s(204), s(208)), (s(228), s(208))], INK, s(5))


def draw_ammo_762(img, d):
    # 7.62 狙击弹：比 5.56 更高更长 + 弹壳锈红识别带区分
    _cartridge(d, 92, 24, 142, 64)
    _cartridge(d, 164, 24, 142, 64)
    line(d, [(s(76), s(132)), (s(108), s(132))], BRASS_D, s(4))  # 瓶颈收口
    line(d, [(s(148), s(132)), (s(180), s(132))], BRASS_D, s(4))
    line(d, [(s(77), s(198)), (s(107), s(198))], RUST, s(7))     # 识别带
    line(d, [(s(149), s(198)), (s(179), s(198))], RUST, s(7))


def draw_simple_splint(img, d):
    # 简易夹板：两块木板斜夹 + 三道纤维绑带 + 暗红十字标记
    # （与绷带卷区分：直板+绑带剪影，灰黄低饱和）
    poly(d, [(s(66), s(196)), (s(150), s(44)), (s(182), s(58)),
             (s(100), s(214))], WOOD)                       # 主木板
    poly(d, [(s(104), s(214)), (s(188), s(62)), (s(214), s(76)),
             (s(132), s(226))], WOOD_L)                     # 侧木板
    line(d, [(s(96), s(196)), (s(166), s(66))], WOOD_D, s(5))  # 木纹
    line(d, [(s(136), s(206)), (s(198), s(84))], WOOD_D, s(5))
    # 三道纤维绑带（横跨两板）
    for (x1, y1, x2, y2) in [(86, 168, 156, 196), (108, 122, 178, 150),
                             (130, 76, 200, 104)]:
        line(d, [(s(x1), s(y1)), (s(x2), s(y2))], FIBER, s(15))
        line(d, [(s(x1), s(y1)), (s(x2), s(y2))], FIBER_D, s(4))
    # 十字标记（暗红压饱和，与绷带同医疗识别）
    cx, cy = 62, 66
    rrect(d, [s(cx - 7), s(cy - 20), s(cx + 7), s(cy + 20)], s(3),
          SHELL, outline=SHELL, width=s(1))
    rrect(d, [s(cx - 20), s(cy - 7), s(cx + 20), s(cy + 7)], s(3),
          SHELL, outline=SHELL, width=s(1))


def draw_wooden_bow(img, d):
    # 木弓：右凸弓身弧 + 左侧直弦 + 横搭箭矢（与箭矢图标
    # 区分：主体是弓身剪影，箭只作搭弦示意；灰黄低饱和）
    top, bottom = (106, 30), (106, 226)          # 弓梢
    # 弓弦（先画，压在箭尾之后）
    line(d, [(s(top[0]), s(top[1])), (s(bottom[0]), s(bottom[1]))],
         FIBER_D, s(4))
    # 搭弦箭矢：尾羽在弦左、箭头穿过弓身指向右
    line(d, [(s(66), s(128)), (s(216), s(128))], INK, s(10))
    line(d, [(s(66), s(128)), (s(216), s(128))], WOOD_L, s(6))
    poly(d, [(s(212), s(111)), (s(244), s(128)), (s(212), s(145))],
         STONE)                                  # 石箭头
    poly(d, [(s(64), s(128)), (s(96), s(104)), (s(98), s(128))],
         RUST, width=s(4))                       # 上尾羽
    poly(d, [(s(64), s(128)), (s(96), s(152)), (s(98), s(128))],
         PAPER_D, width=s(4))                    # 下尾羽
    # 弓身：二次贝塞尔弧（控制点右推，弓腹约 x=175），
    # 深褐描边底 + 木色面 + 浅木高光三层同弧
    pts = []
    for i in range(25):
        t = i / 24.0
        x = (1 - t) ** 2 * top[0] + 2 * (1 - t) * t * 244 + t ** 2 * bottom[0]
        y = (1 - t) ** 2 * top[1] + 2 * (1 - t) * t * 128 + t ** 2 * bottom[1]
        pts.append((s(x), s(y)))
    line(d, pts, INK, s(20))
    line(d, pts, WOOD, s(14))
    line(d, [(x - s(3), y) for (x, y) in pts], WOOD_L, s(4))
    # 弓梢弦槽绑绳 + 握把纤维缠带（压住箭杆交点）
    for (tx, ty) in (top, bottom):
        ellipse(d, [s(tx - 10), s(ty - 10), s(tx + 10), s(ty + 10)],
                WOOD_D, width=s(3))
    line(d, [(s(169), s(105)), (s(176), s(128)), (s(169), s(151))],
         FIBER, s(17))
    for dy in (-14, 0, 14):
        line(d, [(s(164), s(128 + dy)), (s(184), s(128 + dy))],
             FIBER_D, s(4))


def draw_roasted_egg(img, d):
    # 烤蛋：裂开的蛋壳杯托着凝固蛋白+琥珀蛋黄，壳盖碎片
    # 斜靠左上、热气升腾（与生鸡蛋草窝双蛋区分：已烹熟
    # 的摊开形态，灰黄低饱和）
    _steam(d, [104, 148], y_top=28, y_bot=76)
    # 蛋白（凝固摊开的奶白团，略不规则双椭圆叠）
    ellipse(d, [s(50), s(94), s(206), s(198)], (238, 230, 210, 255))
    ellipse(d, [s(66), s(84), s(190), s(186)], (238, 230, 210, 255),
            outline=(238, 230, 210, 255), width=s(2))
    # 烤焦小斑（蛋白边缘焦黄点）
    for (x, y, r) in [(76, 118, 7), (184, 128, 6), (168, 96, 5)]:
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)],
                (196, 158, 96, 255), outline=(170, 128, 72, 255),
                width=s(2))
    # 蛋黄（琥珀圆丘+高光，压饱和非鲜黄）
    ellipse(d, [s(94), s(104), s(166), s(176)], (198, 148, 66, 255),
            outline=(158, 110, 46, 255), width=s(4))
    ellipse(d, [s(108), s(114), s(134), s(136)],
            (226, 188, 110, 220), outline=(198, 148, 66, 255),
            width=s(2))
    # 下半蛋壳（锯齿裂口的壳杯，压住蛋白/蛋黄下沿）
    poly(d, [(s(56), s(164)), (s(82), s(182)), (s(106), s(164)),
             (s(130), s(184)), (s(154), s(164)), (s(178), s(182)),
             (s(200), s(164)), (s(194), s(204)), (s(164), s(226)),
             (s(92), s(226)), (s(62), s(204))], (222, 210, 182, 255))
    line(d, [(s(76), s(196)), (s(104), s(212)), (s(152), s(212)),
             (s(182), s(194))], (196, 182, 148, 255), s(5))  # 壳面阴影弧
    # 上半壳盖碎片（斜靠左上，锯齿边朝下）
    poly(d, [(s(42), s(88)), (s(58), s(58)), (s(92), s(44)),
             (s(120), s(56)), (s(124), s(82)), (s(102), s(72)),
             (s(84), s(88)), (s(64), s(74))], (222, 210, 182, 255))
    line(d, [(s(60), s(66)), (s(88), s(56))],
         (240, 232, 208, 220), s(5))                          # 壳盖高光


def draw_noise_decoy(img, d):
    # 锈铃罐：锈铁罐身 + 暗红漆环 + 双黄铜铃铛 + 发条钥匙
    # + 两侧声波弧（与土制手雷横管/照明弹弹筒区分：竖罐
    # 带铃，一眼是发声引怪工具；灰黄低饱和同罐体模型口径）
    # 声波弧（先画，罐身压住内侧；左右各两道）
    for (box, start, end) in [
            ([s(6), s(84), s(86), s(188)], 110, 250),
            ([s(22), s(102), s(82), s(170)], 110, 250),
            ([s(170), s(84), s(250), s(188)], 290, 70),
            ([s(174), s(102), s(234), s(170)], 290, 70)]:
        d.arc(box, start=start, end=end, fill=BRASS, width=s(6))
    # 发条钥匙（罐顶右上斜出：柄 + 双叶匙头，罐盖压住根部）
    line(d, [(s(162), s(70)), (s(196), s(42))], METAL_D, s(9))
    ellipse(d, [s(182), s(18), s(216), s(44)], None,
            outline=BRASS_D, width=s(7))
    ellipse(d, [s(202), s(34), s(232), s(60)], None,
            outline=BRASS_D, width=s(7))
    # 罐身（锈铁竖罐）
    rrect(d, [s(74), s(76), s(182), s(224)], s(16), RUST)
    line(d, [(s(92), s(96)), (s(92), s(206))],
         (196, 150, 104, 200), s(7))                    # 罐面高光
    for x in (112, 144):                                # 罐身压痕竖纹
        line(d, [(s(x), s(88)), (s(x), s(212))], RUST_D, s(4))
    for (x, y, r) in [(164, 104, 7), (96, 196, 8), (158, 204, 6)]:
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)], RUST_D,
                outline=RUST_D, width=s(2))              # 锈斑
    # 罐盖（深铁椭圆盖 + 内圈）
    ellipse(d, [s(70), s(54), s(186), s(94)], METAL_D)
    ellipse(d, [s(88), s(62), s(168), s(86)], METAL,
            outline=METAL_D, width=s(3))
    # 暗红漆环（罐身中段标带，压住竖纹）
    poly(d, [(s(74), s(126)), (s(182), s(126)), (s(182), s(158)),
             (s(74), s(158))], SHELL, width=s(4))
    line(d, [(s(82), s(142)), (s(174), s(142))], PAPER_D, s(4))
    # 双黄铜铃铛（纤维绳系在漆环下沿，铃口朝下+铃舌）
    for cx in (102, 154):
        line(d, [(s(cx), s(158)), (s(cx), s(172))], FIBER_D, s(5))
        poly(d, [(s(cx - 10), s(172)), (s(cx + 10), s(172)),
                 (s(cx + 20), s(202)), (s(cx - 20), s(202))], BRASS)
        ellipse(d, [s(cx - 20), s(194), s(cx + 20), s(212)], BRASS_D,
                outline=INK, width=s(3))
        ellipse(d, [s(cx - 6), s(204), s(cx + 6), s(216)], METAL_D,
                outline=INK, width=s(2))                 # 铃舌


def _dog_collar(img, d, scout):
    # 项圈：兽皮环带（椭圆环）+ 黄铜扣/吊牌；侦察款加反光片与小铃
    ellipse(d, [s(38), s(62), s(218), s(196)], HIDE)
    ellipse(d, [s(72), s(92), s(184), s(166)], (0, 0, 0, 0),
            outline=HIDE_D, width=s(6))
    # 环带内圈挖空（透明）：用目标模式清掉内椭圆
    hole = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hole)
    hd.ellipse([s(74), s(94), s(182), s(164)], fill=(0, 0, 0, 255))
    img.paste((0, 0, 0, 0), (0, 0), hole)
    d.ellipse([s(72), s(92), s(184), s(166)], outline=HIDE_D, width=s(5))
    if scout:
        for cx in (66, 128, 190):  # 反光片
            rrect(d, [s(cx - 12), s(66), s(cx + 12), s(86)], s(4), FOIL,
                  outline=INK, width=s(3))
        poly(d, [(s(116), s(178)), (s(140), s(178)), (s(150), s(206)),
                 (s(106), s(206))], BRASS)  # 小铃
        ellipse(d, [s(120), s(202), s(136), s(216)], METAL_D,
                outline=INK, width=s(2))
    else:
        rrect(d, [s(112), s(176), s(144), s(214)], s(6), BRASS)  # 吊牌
        ellipse(d, [s(122), s(186), s(134), s(198)], BRASS_D,
                outline=INK, width=s(2))


def draw_dog_collar(img, d):
    _dog_collar(img, d, False)


def draw_dog_scout_collar(img, d):
    _dog_collar(img, d, True)


def _dog_saddlebag(img, d, reinforced):
    # 鞍袋：横搭带 + 两侧袋体（翻盖+扣带）；加固款废铁铆钉+铁边
    rrect(d, [s(52), s(52), s(204), s(84)], s(8),
          METAL_D if reinforced else HIDE_D)
    for x0 in (40, 140):
        rrect(d, [s(x0), s(84), s(x0 + 76), s(208)], s(10),
              HIDE if not reinforced else HIDE_D)
        poly(d, [(s(x0), s(84)), (s(x0 + 76), s(84)), (s(x0 + 76), s(128)),
                 (s(x0), s(140))], HIDE_L if not reinforced else HIDE)
        rrect(d, [s(x0 + 30), s(118), s(x0 + 46), s(178)], s(4), FIBER_D,
              outline=INK, width=s(3))  # 扣带
        rrect(d, [s(x0 + 26), s(146), s(x0 + 50), s(168)], s(4), BRASS,
              outline=INK, width=s(3))  # 铜扣
        if reinforced:
            for cx, cy in ((x0 + 12, 96), (x0 + 64, 96),
                           (x0 + 12, 194), (x0 + 64, 194)):
                ellipse(d, [s(cx - 6), s(cy - 6), s(cx + 6), s(cy + 6)],
                        METAL, outline=INK, width=s(2))


def draw_dog_saddlebag(img, d):
    _dog_saddlebag(img, d, False)


def draw_dog_reinforced_saddlebag(img, d):
    _dog_saddlebag(img, d, True)


def _dog_vest(img, d, scrap):
    # 背心：犬身轮廓护甲片（颈口+躯干片+腹带）；废铁款铁片拼接
    body = [(s(58), s(70)), (s(110), s(52)), (s(176), s(62)),
            (s(208), s(104)), (s(196), s(178)), (s(84), s(190)),
            (s(52), s(140))]
    poly(d, body, METAL if scrap else HIDE)
    ellipse(d, [s(52), s(52), s(116), s(116)],
            METAL_D if scrap else HIDE_D)  # 颈圈
    ellipse(d, [s(70), s(68), s(100), s(100)], (0, 0, 0, 0),
            outline=INK, width=s(4))
    if scrap:
        for x0 in (118, 158):  # 铁片竖拼缝+铆钉
            line(d, [(s(x0), s(66)), (s(x0 - 6), s(182))], METAL_D, s(5))
            for cy in (84, 124, 164):
                ellipse(d, [s(x0 - 6), s(cy - 6), s(x0 + 6), s(cy + 6)],
                        RUST, outline=INK, width=s(2))
    else:
        for x0 in (120, 156):  # 兽皮缝线
            line(d, [(s(x0), s(68)), (s(x0 - 6), s(180))], HIDE_D, s(4))
    rrect(d, [s(96), s(176), s(196), s(202)], s(6), FIBER_D)  # 腹带
    rrect(d, [s(138), s(178), s(164), s(200)], s(4), BRASS,
          outline=INK, width=s(3))


def draw_dog_hide_vest(img, d):
    _dog_vest(img, d, False)


def draw_dog_scrap_vest(img, d):
    _dog_vest(img, d, True)


def draw_fermented_brew(img, d):
    # 营地发酵酿：木塞陶瓶（琥珀浊酿液面+气泡+麻绳封口），
    # 与净水/浑水瓶、草药茶杯区分（陶瓶形+木塞+绳结）
    rrect(d, [s(106), s(34), s(150), s(72)], s(8), WOOD_L)       # 木塞
    line(d, [(s(106), s(52)), (s(150), s(52))], WOOD_D, s(4))
    poly(d, [(s(104), s(70)), (s(152), s(70)), (s(176), s(118)),
             (s(188), s(150)), (s(188), s(218)), (s(68), s(218)),
             (s(68), s(150)), (s(80), s(118))], (140, 108, 76, 255))  # 陶瓶身
    poly(d, [(s(80), s(150)), (s(176), s(150)), (s(176), s(206)),
             (s(80), s(206))], AMBER, width=s(4))                # 浊酿液面下
    for (x, y, r) in [(104, 176, 7), (138, 192, 9), (158, 168, 6),
                      (118, 160, 5)]:                            # 发酵气泡
        ellipse(d, [s(x - r), s(y - r), s(x + r), s(y + r)],
                (196, 160, 104, 255), outline=INK, width=s(2))
    line(d, [(s(96), s(84)), (s(160), s(84))], FIBER_D, s(9))    # 麻绳封口
    line(d, [(s(96), s(98)), (s(160), s(98))], FIBER, s(7))
    ellipse(d, [s(156), s(78), s(184), s(104)], None,
            outline=FIBER_D, width=s(6))                         # 绳结
    line(d, [(s(86), s(126)), (s(86), s(200))],
         (206, 182, 140, 255), s(6))                             # 瓶身高光


def _coating_bottle(d, liquid, liquid_d):
    # 涂层剂共用小药瓶：木塞+短颈+圆肩瓶身+液面，种类靠
    # 液色与瓶身标记区分（毒滴/火焰/闪电）
    rrect(d, [s(110), s(30), s(146), s(64)], s(7), WOOD_L)       # 木塞
    line(d, [(s(110), s(47)), (s(146), s(47))], WOOD_D, s(4))
    poly(d, [(s(106), s(62)), (s(150), s(62)), (s(174), s(104)),
             (s(184), s(140)), (s(184), s(220)), (s(72), s(220)),
             (s(72), s(140)), (s(82), s(104))], (150, 146, 132, 255))  # 瓶身
    poly(d, [(s(82), s(146)), (s(174), s(146)), (s(174), s(208)),
             (s(82), s(208))], liquid, width=s(4))               # 涂层液
    line(d, [(s(82), s(146)), (s(174), s(146))], liquid_d, s(5))  # 液面
    line(d, [(s(90), s(118)), (s(90), s(196))],
         (214, 208, 188, 255), s(6))                             # 瓶身高光


def draw_venom_coating(img, d):
    # 毒涂层剂：灰绿液+瓶身毒滴标记
    _coating_bottle(d, LEAF, LEAF_D)
    poly(d, [(s(128), s(156)), (s(144), s(184)), (s(140), s(200)),
             (s(116), s(200)), (s(112), s(184))], (196, 206, 168, 255),
         width=s(3))                                             # 毒滴


def draw_incendiary_coating(img, d):
    # 燃烧涂层剂：锈橙液+瓶身火焰标记
    _coating_bottle(d, FLAME, RUST_D)
    poly(d, [(s(128), s(152)), (s(146), s(182)), (s(138), s(202)),
             (s(118), s(202)), (s(110), s(182))], FLAME_L,
         width=s(3))                                             # 火焰


def draw_paralyzing_coating(img, d):
    # 麻痹涂层剂：灰蓝液+瓶身闪电标记
    _coating_bottle(d, WATER, WATER_D)
    poly(d, [(s(138), s(152)), (s(112), s(186)), (s(126), s(186)),
             (s(118), s(206)), (s(146), s(174)), (s(131), s(174))],
         (220, 214, 178, 255), width=s(3))                       # 闪电


def draw_electronic_parts(img, d):
    # 电子元件：灰橄榄电路板（压饱和）+ 黄铜走线/焊点 + 中央芯片
    # + 两只电容圆柱，末世拆机件剪影
    board = (92, 102, 70, 255)       # 灰橄榄板基（非鲜绿）
    board_d = (66, 76, 50, 255)
    rrect(d, [s(36), s(56), s(220), s(200)], s(12), board)
    rrect(d, [s(48), s(68), s(208), s(188)], s(8), board_d, width=s(3))
    # 走线（黄铜折线）
    for pts in ([(58, 88), (96, 88), (96, 118)],
                [(58, 168), (110, 168), (110, 142)],
                [(198, 84), (164, 84), (164, 112)],
                [(198, 172), (150, 172), (150, 146)],
                [(128, 76), (128, 96)], [(128, 160), (128, 182)]):
        line(d, [(s(x), s(y)) for x, y in pts], BRASS, s(5))
    # 焊点
    for x, y in ((58, 88), (58, 168), (198, 84), (198, 172),
                 (128, 76), (128, 182)):
        ellipse(d, [s(x - 7), s(y - 7), s(x + 7), s(y + 7)], BRASS,
                width=s(3))
    # 中央芯片 + 引脚
    for i in range(4):
        y = 104 + i * 16
        line(d, [(s(82), s(y)), (s(98), s(y))], METAL, s(5))
        line(d, [(s(158), s(y)), (s(174), s(y))], METAL, s(5))
    rrect(d, [s(98), s(94), s(158), s(162)], s(6), (62, 60, 56, 255))
    ellipse(d, [s(118), s(114), s(138), s(134)], None,
            outline=BRASS, width=s(4))          # 芯片标记圈
    line(d, [(s(108), s(148)), (s(148), s(148))], METAL_D, s(4))
    # 电容两只（左下/右上小圆柱）
    for x, y in ((66, 128), (190, 128)):
        ellipse(d, [s(x - 13), s(y - 13), s(x + 13), s(y + 13)],
                METAL_D, width=s(4))
        ellipse(d, [s(x - 6), s(y - 6), s(x + 6), s(y + 6)],
                METAL, width=s(3))


def draw_dried_meat(img, d):
    # 肉干：麻绳横杆下垂三条风干肉条（深褐红、干缩纹、无脂肪
    # 光泽，与生肉暗红块/烤食区分；末世灰黄低饱和）
    line(d, [(s(36), s(52)), (s(220), s(52))], FIBER_D, s(8))    # 横绳
    for cx, h in [(76, 150), (128, 168), (180, 142)]:
        line(d, [(s(cx), s(52)), (s(cx), s(72))], FIBER, s(6))   # 吊绳
        poly(d, [(s(cx - 20), s(72)), (s(cx + 20), s(72)),
                 (s(cx + 16), s(72 + h)), (s(cx), s(84 + h)),
                 (s(cx - 16), s(72 + h))], MEAT_D)               # 肉条
        line(d, [(s(cx - 7), s(92)), (s(cx - 4), s(56 + h))],
             RAW_D, s(5))                                        # 干缩纹
        line(d, [(s(cx + 8), s(96)), (s(cx + 5), s(48 + h))],
             (146, 104, 76, 255), s(4))                          # 干边高光


def draw_dried_fish(img, d):
    # 鱼干：麻绳吊整条风干鱼（灰褐扁身、剖腹线、干鳞纹，与
    # 生鱼灰蓝/烤鱼焦黄区分）
    line(d, [(s(128), s(30)), (s(128), s(66))], FIBER_D, s(7))   # 吊绳
    poly(d, [(s(104), s(196)), (s(128), s(232)), (s(152), s(196)),
             (s(140), s(178)), (s(116), s(178))],
         (128, 104, 78, 255))                                    # 尾鳍
    ellipse(d, [s(78), s(62), s(178), s(202)],
            (156, 130, 96, 255))                                 # 干鱼身
    ellipse(d, [s(104), s(76), s(128), s(100)], INK,
            outline=INK, width=s(2))                             # 眼
    line(d, [(s(128), s(104)), (s(128), s(188))], MEAT_D, s(5))  # 剖腹线
    for y in (118, 140, 162):
        line(d, [(s(96), s(y)), (s(118), s(y + 10))],
             (128, 104, 78, 255), s(4))                          # 干鳞纹
        line(d, [(s(160), s(y)), (s(138), s(y + 10))],
             (128, 104, 78, 255), s(4))


def draw_fertilizer(img, d):
    # 有机肥：麻布肥料袋（灰褐布袋+扎口绳+土褐肥堆+灰绿芽叶，
    # 末世灰黄低饱和，与食料袋/种子区分靠芽叶）
    poly(d, [(s(66), s(96)), (s(190), s(96)), (s(204), s(216)),
             (s(52), s(216))], (146, 124, 92, 255))            # 布袋
    poly(d, [(s(92), s(96)), (s(104), s(58)), (s(128), s(76)),
             (s(152), s(58)), (s(164), s(96))],
         (128, 106, 76, 255))                                   # 扎口布褶
    line(d, [(s(84), s(102)), (s(172), s(102))], FIBER_D, s(8))  # 扎绳
    ellipse(d, [s(84), s(150), s(172), s(204)],
            (92, 72, 50, 255), width=s(4))                      # 肥土堆印
    line(d, [(s(128), s(176)), (s(128), s(140))], LEAF_D, s(6))  # 芽茎
    ellipse(d, [s(102), s(122), s(128), s(144)], LEAF, width=s(4))
    ellipse(d, [s(128), s(122), s(154), s(144)], LEAF, width=s(4))


def draw_honey(img, d):
    # 蜂蜜：蜜罐（灰褐陶罐+木盖+琥珀蜜面滴落+蜜勺柄，
    # 琥珀压饱和，与发酵酿陶罐区分靠蜜滴）
    line(d, [(s(168), s(44)), (s(196), s(96))], WOOD_D, s(10))  # 蜜勺柄
    ellipse(d, [s(152), s(84), s(196), s(122)],
            (176, 128, 58, 255), width=s(4))                    # 蜜勺头
    rrect(d, [s(84), s(66), s(172), s(92)], s(8), WOOD)         # 木盖
    poly(d, [(s(76), s(92)), (s(180), s(92)), (s(196), s(150)),
             (s(188), s(216)), (s(68), s(216)), (s(60), s(150))],
         (156, 120, 84, 255))                                   # 陶罐身
    poly(d, [(s(76), s(108)), (s(180), s(108)), (s(188), s(140)),
             (s(168), s(132)), (s(150), s(158)), (s(132), s(134)),
             (s(112), s(152)), (s(96), s(130)), (s(72), s(138))],
         (176, 128, 58, 255), width=s(4))                       # 蜜面滴落
    ellipse(d, [s(104), s(168), s(152), s(200)], None,
            outline=(120, 92, 60, 255), width=s(4))             # 罐身纹


def draw_beeswax(img, d):
    # 蜂蜡：蜡块（灰黄蜡锭+六边蜂巢孔纹，与蜂蜜罐区分）
    poly(d, [(s(58), s(110)), (s(104), s(74)), (s(198), s(74)),
             (s(198), s(182)), (s(152), s(218)), (s(58), s(218))],
         (196, 164, 92, 255))                                   # 蜡锭
    poly(d, [(s(58), s(110)), (s(104), s(74)), (s(198), s(74)),
             (s(152), s(110))], (214, 186, 116, 255), width=s(4))  # 顶面
    poly(d, [(s(152), s(110)), (s(198), s(74)), (s(198), s(182)),
             (s(152), s(218))], (172, 140, 78, 255), width=s(4))   # 侧面
    for cx, cy in ((92, 146), (124, 146), (108, 174), (140, 174),
                   (92, 196), (124, 196)):
        pts = [(s(cx + 13 * math.cos(math.radians(60 * k + 30))),
                s(cy + 13 * math.sin(math.radians(60 * k + 30))))
               for k in range(6)]
        poly(d, pts, (172, 140, 78, 255), width=s(3))           # 蜂巢孔


def draw_leather(img, d):
    # 皮革：鞣成的整张皮（棕褐皮张+卷边+缝线，与生兽皮
    # 四肢皮形区分：规整裁切、浅 tan 鞣面）
    poly(d, [(s(52), s(64)), (s(188), s(52)), (s(206), s(88)),
             (s(196), s(196)), (s(160), s(214)), (s(64), s(204)),
             (s(46), s(120))], (166, 124, 82, 255))            # 皮张
    poly(d, [(s(52), s(64)), (s(188), s(52)), (s(206), s(88)),
             (s(172), s(96)), (s(76), s(102))],
         (190, 150, 104, 255), width=s(4))                      # 顶部卷边
    poly(d, [(s(196), s(196)), (s(160), s(214)), (s(64), s(204)),
             (s(84), s(184)), (s(168), s(178))],
         (140, 102, 64, 255), width=s(4))                       # 底部卷边
    for x in range(76, 181, 18):                                # 缝线
        line(d, [(s(x), s(122)), (s(x + 9), s(122))],
             (214, 188, 146, 255), s(4))
        line(d, [(s(x), s(158)), (s(x + 9), s(158))],
             (214, 188, 146, 255), s(4))

def draw_charcoal(img, d):
    # 木炭：三块黑炭堆（深灰黑不规则炭块+灰白炭灰边+一粒
    # 暗红余烬点，与石头灰/废铁区分靠炭黑与余烬；低饱和）
    poly(d, [(s(52), s(196)), (s(66), s(132)), (s(124), s(112)),
             (s(142), s(196))], (52, 48, 44, 255))               # 左炭块
    poly(d, [(s(118), s(200)), (s(132), s(120)), (s(192), s(104)),
             (s(206), s(200))], (64, 58, 52, 255))               # 右炭块
    poly(d, [(s(84), s(124)), (s(108), s(70)), (s(158), s(62)),
             (s(172), s(122)), (s(128), s(142))],
         (44, 40, 38, 255))                                      # 顶炭块
    line(d, [(s(88), s(150)), (s(116), s(138))],
         (150, 142, 128, 255), s(5))                             # 炭灰边
    line(d, [(s(146), s(164)), (s(178), s(150))],
         (150, 142, 128, 255), s(5))
    line(d, [(s(112), s(96)), (s(140), s(86))],
         (168, 160, 144, 255), s(5))
    ellipse(d, [s(120), s(168), s(142), s(190)],
            (150, 76, 48, 255), width=s(3))                      # 余烬点


def draw_smoked_meat(img, d):
    # 熏肉：麻绳吊一整块深红褐熏肉（挂绳+烟熏深色表皮+
    # 脂肪纹+切面浅纹，与肉干三条/生肉暗红块区分靠整块
    # 厚切与挂绳；末世灰黄低饱和）
    line(d, [(s(128), s(28)), (s(128), s(74))], FIBER_D, s(8))   # 挂绳
    ellipse(d, [s(112), s(62), s(144), s(92)], None,
            outline=FIBER_D, width=s(7))                         # 绳圈
    poly(d, [(s(72), s(92)), (s(184), s(92)), (s(198), s(150)),
             (s(182), s(214)), (s(128), s(228)), (s(74), s(214)),
             (s(58), s(150))], (116, 66, 48, 255))               # 熏肉块
    poly(d, [(s(72), s(92)), (s(184), s(92)), (s(192), s(126)),
             (s(128), s(140)), (s(64), s(126))],
         (138, 82, 56, 255), width=s(4))                         # 烟熏表皮
    for x, y in ((92, 158), (128, 170), (162, 156)):             # 脂肪纹
        line(d, [(s(x - 16), s(y)), (s(x + 14), s(y + 10))],
             FAT, s(6))
    line(d, [(s(96), s(196)), (s(160), s(196))],
         (92, 52, 40, 255), s(5))                                # 切面纹


def draw_cloth(img, d):
    # 布料：叠好的粗布卷（米灰布面+横向织纹+卷边，与皮革
    # 棕褐皮张/纤维束区分靠规整矩形叠层与织纹；低饱和）
    poly(d, [(s(48), s(84)), (s(208), s(84)), (s(208), s(196)),
             (s(48), s(196))], (178, 164, 132, 255))            # 布面
    poly(d, [(s(48), s(84)), (s(208), s(84)), (s(208), s(112)),
             (s(48), s(112))], (196, 182, 150, 255), width=s(4))  # 顶部折边
    poly(d, [(s(48), s(168)), (s(208), s(168)), (s(208), s(196)),
             (s(48), s(196))], (156, 142, 112, 255), width=s(4))  # 底部叠层
    for y in (128, 144, 160):                                    # 横向织纹
        line(d, [(s(58), s(y)), (s(198), s(y))],
             (138, 124, 94, 255), s(4))
    for x in range(72, 197, 24):                                 # 纵向织纹
        line(d, [(s(x), s(118)), (s(x), s(164))],
             (150, 136, 106, 255), s(3))
    line(d, [(s(48), s(84)), (s(48), s(196))], INK, s(5))        # 左描边

def draw_salt(img, d):
    # 盐：陶碗粗盐堆（灰褐浅碗+暖白盐丘+散落盐粒，盐面可白
    # 但压暖灰不刺眼；与蜂蜡蜡锭/布料叠层区分靠碗形+盐丘）
    poly(d, [(s(44), s(128)), (s(212), s(128)), (s(188), s(204)),
             (s(68), s(204))], (128, 106, 84, 255))              # 陶碗
    poly(d, [(s(44), s(128)), (s(212), s(128)), (s(204), s(152)),
             (s(52), s(152))], (150, 128, 100, 255), width=s(4))  # 碗沿
    poly(d, [(s(64), s(128)), (s(96), s(84)), (s(128), s(66)),
             (s(160), s(84)), (s(192), s(128))],
         (222, 214, 196, 255))                                  # 盐丘
    poly(d, [(s(128), s(66)), (s(160), s(84)), (s(192), s(128)),
             (s(128), s(128))], (204, 194, 172, 255), width=s(4))  # 盐丘暗面
    for cx, cy in ((104, 104), (140, 96), (122, 118), (162, 114),
                   (88, 120)):                                  # 盐粒闪点
        ellipse(d, [s(cx - 5), s(cy - 5), s(cx + 5), s(cy + 5)],
                (238, 232, 216, 255), width=s(2))
    for cx, cy in ((58, 222), (96, 230), (150, 228), (196, 220)):
        ellipse(d, [s(cx - 6), s(cy - 4), s(cx + 6), s(cy + 4)],
                (214, 204, 182, 255), width=s(2))               # 散落盐粒

def draw_cheese(img, d):
    # 奶酪：楔形酪块（灰黄酪身+深黄酪皮+气孔，与蜂蜡蜡锭
    # 六边孔纹/布料叠层区分靠楔形+圆气孔；压饱和不鲜黄）
    poly(d, [(s(52), s(168)), (s(196), s(96)), (s(196), s(196)),
             (s(52), s(196))], (198, 164, 96, 255))            # 酪身
    poly(d, [(s(52), s(168)), (s(196), s(96)), (s(196), s(120)),
             (s(66), s(182))], (172, 136, 72, 255), width=s(4))  # 酪皮斜面
    poly(d, [(s(52), s(168)), (s(66), s(182)), (s(66), s(196)),
             (s(52), s(196))], (214, 182, 116, 255), width=s(4))  # 切面
    for cx, cy, r in ((150, 150, 16), (112, 176, 11),
                      (176, 182, 9), (128, 140, 8)):          # 气孔
        ellipse(d, [s(cx - r), s(cy - r), s(cx + r), s(cy + r)],
                (166, 130, 68, 255), width=s(3))
    line(d, [(s(52), s(196)), (s(196), s(196))], INK, s(5))   # 底描边


def draw_glass_jar(img, d):
    # 玻璃罐：粗玻璃罐（灰绿半透罐身+厚罐口+木塞+高光，
    # 与蜂蜜陶罐/发酵陶罐区分靠透光罐身与塞子；低饱和）
    rrect(d, [s(96), s(52), s(160), s(84)], s(6), WOOD)       # 木塞
    poly(d, [(s(88), s(84)), (s(168), s(84)), (s(176), s(104)),
             (s(188), s(140)), (s(184), s(212)), (s(72), s(212)),
             (s(68), s(140)), (s(80), s(104))],
         (150, 162, 148, 190))                                # 罐身
    poly(d, [(s(88), s(84)), (s(168), s(84)), (s(172), s(100)),
             (s(84), s(100))], (126, 140, 126, 220), width=s(4))  # 厚罐口
    poly(d, [(s(84), s(118)), (s(104), s(118)), (s(100), s(200)),
             (s(82), s(200))], (196, 204, 190, 160), width=s(3))  # 高光
    line(d, [(s(72), s(212)), (s(184), s(212))], INK, s(5))   # 底描边
    line(d, [(s(68), s(140)), (s(72), s(212))], INK, s(4))    # 左描边
    line(d, [(s(188), s(140)), (s(184), s(212))], INK, s(4))  # 右描边


def draw_cheese_stew(img, d):
    # 奶酪炖肉：铁锅 + 化开的灰黄奶酪面（气泡孔+沿锅沿垂下的
    # 酪滴）+ 探出酪面的肉块，与营地炖肉棕褐汤面、奶酪楔形块
    # 区分（锅形+酪面）；酪色与 draw_cheese 同色系压饱和
    _steam(d, [84, 122, 160], y_top=30, y_bot=76)
    line(d, [(s(158), s(104)), (s(216), s(44))], WOOD, s(11))   # 木勺柄
    line(d, [(s(158), s(104)), (s(216), s(44))], INK, s(2))
    ellipse(d, [s(196), s(28), s(234), s(62)], WOOD_L)          # 勺头
    ellipse(d, [s(28), s(128), s(66), s(166)], None,
            outline=METAL_D, width=s(11))                        # 左锅耳
    ellipse(d, [s(190), s(128), s(228), s(166)], None,
            outline=METAL_D, width=s(11))                        # 右锅耳
    rrect(d, [s(48), s(108), s(208), s(226)], s(18), METAL_D)   # 锅身
    ellipse(d, [s(40), s(80), s(216), s(134)], (198, 164, 96, 255))  # 酪面
    ellipse(d, [s(64), s(88), s(192), s(126)], (214, 182, 116, 255),
            outline=(172, 136, 72, 255), width=s(4))             # 酪面高光层
    ellipse(d, [s(76), s(94), s(118), s(120)], MEAT, width=s(4))  # 肉块
    ellipse(d, [s(140), s(100), s(178), s(124)], MEAT_D, width=s(4))
    for cx, cy, r in ((128, 96, 7), (104, 116, 5), (186, 108, 6)):
        ellipse(d, [s(cx - r), s(cy - r), s(cx + r), s(cy + r)],
                (166, 130, 68, 255), width=s(3))                 # 酪面气泡孔
    for x, y_bot in ((78, 168), (128, 184), (178, 160)):         # 酪滴垂沿
        rrect(d, [s(x - 9), s(122), s(x + 9), s(y_bot)], s(9),
              (198, 164, 96, 255))
    line(d, [(s(48), s(196)), (s(208), s(196))], INK, s(4))      # 锅身箍纹
    _rivets(d, [(62, 146), (194, 146)])
    line(d, [(s(62), s(140)), (s(62), s(204))], METAL, s(6))     # 高光

def draw_canned_meat(img, d):
    # 罐装烤肉：玻璃罐装肉块（灰绿半透罐身+罐内棕红肉块
    # +木塞热封，与空玻璃罐区分靠罐内肉块；低饱和）
    rrect(d, [s(96), s(52), s(160), s(84)], s(6), WOOD)       # 木塞
    poly(d, [(s(88), s(84)), (s(168), s(84)), (s(176), s(104)),
             (s(188), s(140)), (s(184), s(212)), (s(72), s(212)),
             (s(68), s(140)), (s(80), s(104))],
         (150, 162, 148, 190))                                # 罐身
    for cx, cy, r in ((104, 168, 26), (148, 156, 24),
                      (126, 192, 24), (158, 190, 20)):        # 肉块
        ellipse(d, [s(cx - r), s(cy - r * 3 // 4),
                    s(cx + r), s(cy + r * 3 // 4)], MEAT, width=s(3))
    ellipse(d, [s(92), s(150), s(118), s(168)], MEAT_D, width=s(2))
    poly(d, [(s(88), s(84)), (s(168), s(84)), (s(172), s(100)),
             (s(84), s(100))], (126, 140, 126, 220), width=s(4))  # 厚罐口
    poly(d, [(s(84), s(118)), (s(100), s(118)), (s(98), s(200)),
             (s(82), s(200))], (196, 204, 190, 140), width=s(3))  # 高光
    line(d, [(s(72), s(212)), (s(184), s(212))], INK, s(5))   # 底描边
    line(d, [(s(68), s(140)), (s(72), s(212))], INK, s(4))
    line(d, [(s(188), s(140)), (s(184), s(212))], INK, s(4))


def draw_pickled_egg(img, d):
    # 腌蛋罐头：玻璃罐装腌蛋（灰绿半透罐身+罐内暖白蛋形
    # +盐水面线+木塞，与罐装烤肉区分靠蛋形；低饱和）
    rrect(d, [s(96), s(52), s(160), s(84)], s(6), WOOD)       # 木塞
    poly(d, [(s(88), s(84)), (s(168), s(84)), (s(176), s(104)),
             (s(188), s(140)), (s(184), s(212)), (s(72), s(212)),
             (s(68), s(140)), (s(80), s(104))],
         (150, 162, 148, 190))                                # 罐身
    poly(d, [(s(76), s(124)), (s(180), s(124)), (s(184), s(212)),
             (s(72), s(212))], (168, 158, 116, 120), width=s(3))  # 盐水
    for cx, cy in ((104, 162), (150, 152), (126, 190)):       # 腌蛋
        ellipse(d, [s(cx - 20), s(cy - 26), s(cx + 20), s(cy + 26)],
                (224, 210, 182, 255), width=s(3))
        ellipse(d, [s(cx - 8), s(cy - 4), s(cx + 8), s(cy + 12)],
                (198, 164, 96, 255), width=s(2))              # 蛋黄透影
    poly(d, [(s(88), s(84)), (s(168), s(84)), (s(172), s(100)),
             (s(84), s(100))], (126, 140, 126, 220), width=s(4))  # 厚罐口
    poly(d, [(s(84), s(118)), (s(100), s(118)), (s(98), s(200)),
             (s(82), s(200))], (196, 204, 190, 140), width=s(3))  # 高光
    line(d, [(s(72), s(212)), (s(184), s(212))], INK, s(5))   # 底描边
    line(d, [(s(68), s(140)), (s(72), s(212))], INK, s(4))
    line(d, [(s(188), s(140)), (s(184), s(212))], INK, s(4))

def draw_wheat(img, d):
    # 小麦：三束麦穗（灰黄麦粒交错+麦芒+束绳，与纤维束/草药
    # 区分靠穗头麦粒列；压饱和不鲜黄）
    for cx, top in ((84, 62), (128, 42), (172, 62)):
        line(d, [(s(cx), s(226)), (s(cx), s(top + 44))], FIBER_D, s(6))  # 麦秆
        for i in range(5):
            y = top + i * 17
            ellipse(d, [s(cx - 19), s(y), s(cx - 2), s(y + 24)],
                    (190, 158, 92, 255), width=s(3))             # 左麦粒
            ellipse(d, [s(cx + 2), s(y), s(cx + 19), s(y + 24)],
                    (172, 140, 78, 255), width=s(3))             # 右麦粒
        for dx in (-16, 0, 16):                                  # 麦芒
            line(d, [(s(cx + dx // 2), s(top + 6)),
                     (s(cx + dx), s(top - 22))], FIBER, s(3))
    rrect(d, [s(66), s(196), s(190), s(220)], s(6), RUST_D)      # 束绳
    line(d, [(s(66), s(208)), (s(190), s(208))], RUST, s(4))


def draw_flour(img, d):
    # 面粉：粗布面粉袋（米灰袋身+扎口+暖白粉面+散粉，与盐碗/
    # 布料叠层区分靠袋形+扎口；低饱和）
    poly(d, [(s(66), s(108)), (s(190), s(108)), (s(204), s(216)),
             (s(52), s(216))], (176, 160, 128, 255))             # 袋身
    poly(d, [(s(66), s(108)), (s(190), s(108)), (s(196), s(140)),
             (s(60), s(140))], (156, 140, 108, 255), width=s(4))  # 袋口折边
    ellipse(d, [s(76), s(82), s(180), s(118)],
            (226, 216, 196, 255))                                # 粉面
    ellipse(d, [s(104), s(70), s(152), s(96)],
            (236, 228, 210, 255), width=s(3))                     # 粉丘
    line(d, [(s(60), s(140)), (s(196), s(140))], RUST_D, s(7))   # 扎绳
    for cx, cy in ((92, 176), (128, 190), (162, 172)):           # 袋面粉印
        ellipse(d, [s(cx - 13), s(cy - 8), s(cx + 13), s(cy + 8)],
                (208, 196, 168, 255), width=s(2))
    line(d, [(s(52), s(216)), (s(204), s(216))], INK, s(5))      # 底描边


def draw_bread(img, d):
    # 面包：粗面包整条（灰黄面包皮+斜割口+切面，与烤食/奶酪
    # 区分靠长条+割口；压饱和不鲜黄）
    rrect(d, [s(36), s(92), s(220), s(196)], s(44),
          (178, 138, 84, 255))                                   # 面包身
    rrect(d, [s(36), s(92), s(220), s(140)], s(44),
          (196, 158, 100, 255), width=s(4))                       # 面包皮顶光
    for cx in (84, 128, 172):                                    # 斜割口
        line(d, [(s(cx - 18), s(140)), (s(cx + 14), s(112))],
             (226, 200, 152, 255), s(9))
        line(d, [(s(cx - 18), s(146)), (s(cx + 14), s(118))],
             (140, 104, 60, 255), s(3))
    line(d, [(s(52), s(196)), (s(204), s(196))], INK, s(5))      # 底描边
    for cx, cy in ((72, 222), (128, 228), (184, 220)):           # 散落面包屑
        ellipse(d, [s(cx - 7), s(cy - 5), s(cx + 7), s(cy + 5)],
                (190, 152, 96, 255), width=s(2))


def draw_cooking_oil(img, d):
    # 食用油：深琥珀油罐（陶罐+木塞+油面高光+油滴标，与玻璃
    # 罐/蜂蜜罐区分靠深琥珀油色+油滴；低饱和）
    rrect(d, [s(98), s(40), s(158), s(72)], s(6), WOOD)          # 木塞
    poly(d, [(s(90), s(72)), (s(166), s(72)), (s(184), s(112)),
             (s(188), s(204)), (s(178), s(218)), (s(78), s(218)),
             (s(68), s(204)), (s(72), s(112))],
         (140, 104, 66, 255))                                    # 陶罐身
    poly(d, [(s(76), s(124)), (s(180), s(124)), (s(184), s(200)),
             (s(174), s(210)), (s(82), s(210)), (s(72), s(200))],
         (168, 116, 48, 255), width=s(4))                        # 深琥珀油面
    poly(d, [(s(86), s(132)), (s(106), s(132)), (s(102), s(202)),
             (s(84), s(202))], (206, 158, 88, 200), width=s(3))  # 油光高光
    ellipse(d, [s(118), s(150), s(140), s(182)],
            (222, 176, 96, 255), width=s(3))                     # 油滴标
    line(d, [(s(78), s(218)), (s(178), s(218))], INK, s(5))      # 底描边


def draw_fried_fish(img, d):
    # 油炸鱼：金黄炸鱼（焦金鱼身+油泡+脆皮纹，与烤鱼区分靠
    # 无木签火苗、多油泡脆皮；压饱和不鲜黄）
    _fish_body(d, (192, 144, 72, 255), (140, 96, 48, 255))        # 焦金鱼身
    for x in (100, 128, 156, 182):                               # 脆皮纹
        line(d, [(s(x), s(100)), (s(x - 8), s(128)),
                 (s(x), s(156))], (150, 104, 52, 255), s(5))
    for cx, cy, r in ((92, 196, 10), (128, 206, 13), (166, 198, 10),
                      (200, 210, 8), (60, 206, 8)):              # 油泡
        ellipse(d, [s(cx - r), s(cy - r), s(cx + r), s(cy + r)],
                (206, 164, 92, 200), outline=(150, 110, 58, 255),
                width=s(3))
    for cx, cy in ((112, 116), (146, 140), (176, 118)):          # 油光点
        ellipse(d, [s(cx - 6), s(cy - 4), s(cx + 6), s(cy + 4)],
                (232, 196, 128, 255), width=s(2))

def draw_wheat_seed(img, d):
    # 小麦种子：扎口种袋 + 袋面单束麦穗标 + 袋口露麦粒（与
    # CropSeed 种袋小芽标、Wheat 三束麦穗区分靠穗标+麦粒；
    # 灰黄低饱和、压饱和不鲜黄）
    poly(d, [(s(72), s(104)), (s(184), s(104)), (s(200), s(170)),
             (s(188), s(220)), (s(68), s(220)), (s(56), s(170))],
         (172, 154, 116, 255))                                   # 袋身
    poly(d, [(s(72), s(104)), (s(184), s(104)), (s(190), s(132)),
             (s(66), s(132))], (148, 130, 94, 255), width=s(4))  # 袋口折边
    for (x, y) in [(96, 96), (128, 88), (160, 96)]:              # 袋口麦粒
        ellipse(d, [s(x - 12), s(y - 9), s(x + 12), s(y + 9)],
                (190, 158, 92, 255), width=s(3))
        line(d, [(s(x), s(y - 9)), (s(x), s(y + 9))],
             (138, 110, 62, 255), s(3))                          # 麦粒腹沟
    line(d, [(s(64), s(132)), (s(192), s(132))], RUST_D, s(7))   # 扎绳
    # 袋面麦穗标：单秆 + 两侧麦粒列
    line(d, [(s(128), s(212)), (s(128), s(168))], FIBER_D, s(6))
    for i in range(3):
        y = 146 + i * 16
        ellipse(d, [s(108), s(y), s(126), s(y + 22)],
                (190, 158, 92, 255), width=s(3))
        ellipse(d, [s(130), s(y), s(148), s(y + 22)],
                (172, 140, 78, 255), width=s(3))
    for dx in (-14, 0, 14):                                      # 麦芒
        line(d, [(s(128 + dx // 2), s(150)), (s(128 + dx), s(130))],
             FIBER, s(3))
    line(d, [(s(68), s(220)), (s(188), s(220))], INK, s(5))      # 底描边



def draw_clay(img, d):
    # 黏土：湿黏土块堆（暗赭褐土块+指压凹痕+湿光，与石头
    # 灰块/面粉区分靠赭褐+软边凹痕；低饱和）
    poly(d, [(s(48), s(196)), (s(62), s(128)), (s(104), s(96)),
             (s(160), s(92)), (s(202), s(128)), (s(212), s(196)),
             (s(188), s(214)), (s(70), s(214))],
         (128, 96, 70, 255))                                    # 土块身
    poly(d, [(s(62), s(128)), (s(104), s(96)), (s(160), s(92)),
             (s(202), s(128)), (s(170), s(140)), (s(96), s(142))],
         (150, 116, 86, 255), width=s(4))                       # 顶面湿光
    for cx, cy in ((96, 168), (140, 178), (176, 160)):          # 指压凹痕
        ellipse(d, [s(cx - 16), s(cy - 8), s(cx + 16), s(cy + 8)],
                (104, 78, 56, 255), width=s(3))
    line(d, [(s(70), s(214)), (s(188), s(214))], INK, s(5))     # 底描边
    for cx, cy in ((58, 230), (128, 234), (196, 230)):          # 散落土粒
        ellipse(d, [s(cx - 8), s(cy - 5), s(cx + 8), s(cy + 5)],
                (140, 108, 78, 255), width=s(2))


def draw_clay_pot(img, d):
    # 陶罐：粗陶罐（赭褐罐身+宽口沿+绳纹腰线，与食用油罐
    # 区分靠无木塞无油面、宽口敞口；低饱和）
    rrect(d, [s(74), s(52), s(182), s(82)], s(10),
          (152, 108, 72, 255))                                  # 宽口沿
    ellipse(d, [s(92), s(58), s(164), s(76)],
            (84, 62, 44, 255), width=s(3))                      # 罐口暗面
    poly(d, [(s(86), s(82)), (s(170), s(82)), (s(196), s(128)),
             (s(192), s(196)), (s(172), s(216)), (s(84), s(216)),
             (s(64), s(196)), (s(60), s(128))],
         (144, 100, 66, 255))                                   # 罐身
    poly(d, [(s(78), s(104)), (s(98), s(104)), (s(92), s(204)),
             (s(74), s(204))], (172, 128, 88, 200), width=s(3)) # 侧光
    for y in (140, 158):                                        # 绳纹腰线
        line(d, [(s(64), s(y)), (s(192), s(y))],
             (112, 78, 50, 255), s(5))
    line(d, [(s(84), s(216)), (s(172), s(216))], INK, s(5))     # 底描边

def draw_silk_thread(img, d):
    # 蚕丝：蚕茧+缫丝线团（暖白茧形+细丝缠绕线，与纤维束
    # 区分靠茧形与光泽细线；低饱和暖白不刺眼）
    ellipse(d, [s(52), s(66), s(140), s(190)],
            (226, 216, 192, 255))                               # 蚕茧
    ellipse(d, [s(140), s(92), s(212), s(196)],
            (214, 200, 168, 255))                               # 丝线团
    for y in (96, 120, 144, 168):                               # 茧面丝纹
        line(d, [(s(62), s(y)), (s(130), s(y - 10))],
             (196, 182, 148, 255), s(4))
    for y in (116, 138, 160):                                   # 线团缠绕
        line(d, [(s(146), s(y)), (s(206), s(y - 8))],
             (182, 166, 130, 255), s(4))
    line(d, [(s(128), s(84)), (s(168), s(56)), (s(208), s(64))],
         (232, 224, 200, 255), s(5))                            # 抽出的丝头

def draw_silk_cloth(img, d):
    # 丝绸：垂顺丝绸卷（暖白偏金布面+斜向光泽带+卷轴，与
    # 粗布料米灰叠层区分靠光泽带与卷轴端面；低饱和）
    poly(d, [(s(56), s(70)), (s(200), s(70)), (s(200), s(200)),
             (s(56), s(200))], (220, 204, 168, 255))            # 绸面
    poly(d, [(s(84), s(70)), (s(128), s(70)), (s(96), s(200)),
             (s(56), s(200))], (236, 224, 192, 220), width=s(3))  # 光泽带
    poly(d, [(s(152), s(70)), (s(176), s(70)), (s(152), s(200)),
             (s(132), s(200))], (204, 186, 146, 220), width=s(3)) # 暗纹带
    ellipse(d, [s(44), s(52), s(212), s(88)],
            (196, 174, 132, 255))                               # 卷轴
    ellipse(d, [s(44), s(52), s(76), s(88)],
            (168, 146, 106, 255), width=s(3))                   # 卷端
    line(d, [(s(56), s(200)), (s(200), s(200))], INK, s(5))     # 下摆描边

def draw_mulberry_leaf(img, d):
    # 桑叶：单片宽卵形大叶+叶脉+茎边桑葚串（与草药束
    # draw_herb 的多叶茎区分靠单叶大面与桑葚；灰绿低饱和）
    poly(d, [(s(140), s(30)), (s(196), s(78)), (s(204), s(140)),
             (s(168), s(196)), (s(112), s(210)), (s(64), s(176)),
             (s(52), s(116)), (s(76), s(62))], LEAF)            # 叶身
    poly(d, [(s(140), s(30)), (s(196), s(78)), (s(204), s(140)),
             (s(168), s(196)), (s(128), s(206)), (s(128), s(64))],
         (122, 136, 92, 160), width=s(3))                       # 右半叶面光
    line(d, [(s(112), s(210)), (s(128), s(120)), (s(140), s(34))],
         LEAF_D, s(5))                                          # 主脉
    for (x0, y0, x1, y1) in [(122, 160, 76, 132), (126, 118, 70, 92),
                             (132, 80, 92, 58), (124, 162, 176, 140),
                             (128, 118, 188, 96), (134, 78, 178, 62)]:
        line(d, [(s(x0), s(y0)), (s(x1), s(y1))], LEAF_D, s(3))  # 侧脉
    line(d, [(s(112), s(210)), (s(92), s(236))], LEAF_D, s(7))  # 叶柄
    for (cx, cy, r) in [(76, 196, 13), (94, 206, 14), (66, 214, 12),
                        (84, 222, 13), (102, 220, 11)]:
        ellipse(d, [s(cx - r), s(cy - r), s(cx + r), s(cy + r)],
                (102, 82, 96, 255), width=s(3))                 # 桑葚粒（灰紫压饱和）


# 丝绸内衬色（暖白绸面，与蚕丝/丝绸图标同色系，低饱和）
SILK = (232, 224, 200, 255)
SILK_D = (204, 186, 146, 255)


def draw_leather_silk_cap(img, d):
    # 丝绸内衬皮帽：皮革帽剪影 + 帽檐下暖白绸衬边 + 护耳绸衬
    d.pieslice([s(52), s(66), s(204), s(218)], 180, 360, fill=HIDE,
               outline=INK, width=W)
    rrect(d, [s(40), s(138), s(216), s(166)], s(12), HIDE_D)
    rrect(d, [s(48), s(158), s(208), s(172)], s(6), SILK)       # 绸衬边
    _stitch_h(d, 52, 204, 152)
    line(d, [(s(128), s(70)), (s(128), s(140))], HIDE_D, s(4))
    line(d, [(s(84), s(92)), (s(96), s(140))], HIDE_D, s(4))
    line(d, [(s(172), s(92)), (s(160), s(140))], HIDE_D, s(4))
    ellipse(d, [s(116), s(56), s(140), s(80)], HIDE_D)
    poly(d, [(s(58), s(172)), (s(92), s(172)), (s(88), s(206)),
             (s(62), s(200))], HIDE, width=s(4))                # 护耳片
    poly(d, [(s(198), s(172)), (s(164), s(172)), (s(168), s(206)),
             (s(194), s(200))], HIDE, width=s(4))
    poly(d, [(s(66), s(178)), (s(86), s(178)), (s(84), s(198)),
             (s(68), s(194))], SILK, width=s(3))                # 护耳绸衬
    poly(d, [(s(190), s(178)), (s(170), s(178)), (s(172), s(198)),
             (s(188), s(194))], SILK, width=s(3))


def draw_leather_silk_jacket(img, d):
    # 丝绸内衬皮夹克：皮夹克剪影 + 门襟两侧露出的暖白绸衬
    poly(d, [(s(88), s(52)), (s(52), s(72)), (s(38), s(168)),
             (s(74), s(178)), (s(80), s(128)), (s(80), s(214)),
             (s(176), s(214)), (s(176), s(128)), (s(182), s(178)),
             (s(218), s(168)), (s(204), s(72)), (s(168), s(52)),
             (s(146), s(74)), (s(110), s(74))], HIDE)
    poly(d, [(s(104), s(52)), (s(128), s(86)), (s(152), s(52)),
             (s(168), s(52)), (s(128), s(104)), (s(88), s(52))],
         SILK, width=s(3))                                      # 领口绸衬
    poly(d, [(s(114), s(96)), (s(128), s(110)), (s(128), s(214)),
             (s(112), s(214))], SILK, width=s(3))               # 左门襟绸衬
    poly(d, [(s(142), s(96)), (s(128), s(110)), (s(128), s(214)),
             (s(144), s(214))], SILK_D, width=s(3))             # 右门襟绸衬
    line(d, [(s(128), s(104)), (s(128), s(214))], INK, s(5))    # 门襟
    rrect(d, [s(90), s(160), s(108), s(190)], s(4), HIDE_D, width=s(3))
    rrect(d, [s(148), s(160), s(166), s(190)], s(4), HIDE_D, width=s(3))
    _stitch_h(d, 84, 108, 204)
    _stitch_h(d, 148, 172, 204)


def draw_leather_silk_pants(img, d):
    # 丝绸内衬皮裤：皮裤剪影 + 裤腰内绸衬边 + 膝盖绸衬叠层
    poly(d, [(s(76), s(44)), (s(180), s(44)), (s(188), s(216)),
             (s(140), s(216)), (s(128), s(118)), (s(116), s(216)),
             (s(68), s(216))], HIDE)
    rrect(d, [s(76), s(44), s(180), s(76)], s(6), HIDE_D)       # 裤腰
    rrect(d, [s(76), s(66), s(180), s(80)], s(4), SILK)         # 腰内绸衬边
    _stitch_h(d, 84, 172, 56)
    line(d, [(s(128), s(80)), (s(128), s(118))], HIDE_D, s(4))
    for (x0, x1) in [(82, 112), (144, 174)]:                    # 膝盖绸衬
        rrect(d, [s(x0), s(138), s(x1), s(176)], s(6), SILK, width=s(3))
        line(d, [(s(x0 + 4), s(150)), (s(x1 - 4), s(150))], SILK_D, s(3))
        line(d, [(s(x0 + 4), s(164)), (s(x1 - 4), s(164))], SILK_D, s(3))
    _stitch_h(d, 74, 112, 204)
    _stitch_h(d, 144, 184, 204)


# 染坊批迷彩色（灰绿低饱和，与布料米灰/丝绸米黄区分靠
# 迷彩斑块；不鲜绿）
CAMO = (106, 118, 82, 255)
CAMO_D = (78, 90, 60, 255)
CAMO_L = (134, 142, 104, 255)
CAMO_B = (112, 96, 68, 255)      # 迷彩土褐斑


def _camo_patches(d, spots):
    # 迷彩斑块（不规则多边形小块，压饱和三色轮换）
    cols = [CAMO_D, CAMO_L, CAMO_B, CAMO_D]
    for i, (cx, cy, r) in enumerate(spots):
        poly(d, [(s(cx - r), s(cy - r // 3)), (s(cx - r // 3), s(cy - r)),
                 (s(cx + r), s(cy - r // 2)), (s(cx + r // 2), s(cy + r)),
                 (s(cx - r // 2), s(cy + r * 2 // 3))],
             cols[i % len(cols)], width=s(3))


def draw_dyed_cloth(img, d):
    # 迷彩布：叠好的布卷染灰绿迷彩（形同 draw_cloth 叠层，
    # 靠迷彩斑块与米灰布料区分；低饱和）
    poly(d, [(s(48), s(84)), (s(208), s(84)), (s(208), s(196)),
             (s(48), s(196))], CAMO)                            # 布面
    poly(d, [(s(48), s(84)), (s(208), s(84)), (s(208), s(112)),
             (s(48), s(112))], CAMO_L, width=s(4))               # 顶部折边
    poly(d, [(s(48), s(168)), (s(208), s(168)), (s(208), s(196)),
             (s(48), s(196))], CAMO_D, width=s(4))               # 底部叠层
    _camo_patches(d, [(84, 136, 26), (150, 122, 20), (182, 152, 24),
                      (112, 162, 18), (196, 98, 14), (66, 98, 14)])
    line(d, [(s(48), s(84)), (s(48), s(196))], INK, s(5))        # 左描边


def draw_dyed_silk(img, d):
    # 染色丝绸：丝绸卷染灰绿（形同 draw_silk_cloth 卷轴，
    # 靠灰绿绸面+光泽带与米黄丝绸/粗糙迷彩布区分；低饱和）
    poly(d, [(s(56), s(70)), (s(200), s(70)), (s(200), s(200)),
             (s(56), s(200))], (128, 140, 102, 255))             # 绸面
    poly(d, [(s(84), s(70)), (s(128), s(70)), (s(96), s(200)),
             (s(56), s(200))], (158, 168, 128, 220), width=s(3))  # 光泽带
    poly(d, [(s(152), s(70)), (s(176), s(70)), (s(152), s(200)),
             (s(132), s(200))], CAMO_D, width=s(3))               # 暗纹带
    _camo_patches(d, [(170, 110, 16), (104, 164, 18), (186, 176, 13)])
    ellipse(d, [s(44), s(52), s(212), s(88)],
            (116, 128, 92, 255))                                 # 卷轴
    ellipse(d, [s(44), s(52), s(76), s(88)],
            CAMO_D, width=s(3))                                  # 卷端
    line(d, [(s(56), s(200)), (s(200), s(200))], INK, s(5))      # 下摆描边


def draw_camo_jacket(img, d):
    # 迷彩外套：衣身+双袖同 draw_cloth_jacket 形，灰绿迷彩
    # 斑块与米灰布夹克/棕褐皮夹克区分；低饱和
    poly(d, [(s(88), s(52)), (s(52), s(72)), (s(38), s(168)),
             (s(74), s(178)), (s(80), s(128)), (s(80), s(214)),
             (s(176), s(214)), (s(176), s(128)), (s(182), s(178)),
             (s(218), s(168)), (s(204), s(72)), (s(168), s(52)),
             (s(146), s(74)), (s(110), s(74))], CAMO)
    _camo_patches(d, [(104, 112, 22), (156, 96, 18), (132, 172, 24),
                      (58, 118, 14), (198, 122, 14), (96, 196, 15)])
    line(d, [(s(128), s(74)), (s(128), s(214))], CAMO_D, s(5))   # 门襟
    rrect(d, [s(90), s(150), s(118), s(182)], s(4), CAMO_D, width=s(3))
    rrect(d, [s(138), s(150), s(166), s(182)], s(4), CAMO_D, width=s(3))
    line(d, [(s(80), s(196)), (s(176), s(196))], CAMO_D, s(4))   # 下摆缝
    poly(d, [(s(104), s(52)), (s(128), s(86)), (s(152), s(52)),
             (s(168), s(52)), (s(128), s(104)), (s(88), s(52))],
         CAMO_D, width=s(3))                                     # 领口


def draw_camo_cap(img, d):
    # 迷彩帽：布帽剪影染灰绿迷彩 + 前伸帽檐（与布帽/皮帽
    # 靠迷彩斑块+帽檐区分；低饱和）
    d.pieslice([s(52), s(66), s(204), s(218)], 180, 360, fill=CAMO,
               outline=INK, width=W)
    _camo_patches(d, [(96, 104, 20), (160, 96, 16), (128, 128, 14)])
    rrect(d, [s(40), s(138), s(216), s(166)], s(12), CAMO_D)    # 帽带
    rrect(d, [s(96), s(158), s(224), s(182)], s(10), CAMO_D)    # 帽檐
    line(d, [(s(128), s(70)), (s(128), s(140))], CAMO_D, s(4))
    line(d, [(s(84), s(92)), (s(96), s(140))], CAMO_D, s(4))
    line(d, [(s(172), s(92)), (s(160), s(140))], CAMO_D, s(4))
    ellipse(d, [s(116), s(56), s(140), s(80)], CAMO_D)          # 帽顶钮
    poly(d, [(s(58), s(162)), (s(92), s(162)), (s(88), s(206)),
             (s(62), s(200))], CAMO, width=s(4))                # 护耳片
    _camo_patches(d, [(74, 184, 11)])


def draw_camo_pants(img, d):
    # 迷彩裤：布长裤剪影染灰绿迷彩 + 双膝贴片（与布长裤/
    # 皮裤靠迷彩斑块区分；低饱和）
    poly(d, [(s(76), s(44)), (s(180), s(44)), (s(188), s(216)),
             (s(140), s(216)), (s(128), s(118)), (s(116), s(216)),
             (s(68), s(216))], CAMO)
    _camo_patches(d, [(104, 104, 18), (158, 96, 15), (92, 188, 14),
                      (164, 192, 14)])
    rrect(d, [s(76), s(44), s(180), s(76)], s(6), CAMO_D)       # 裤腰
    line(d, [(s(128), s(76)), (s(128), s(118))], CAMO_D, s(4))
    for (x0, x1) in [(82, 112), (144, 174)]:                    # 膝贴片
        rrect(d, [s(x0), s(138), s(x1), s(176)], s(6), CAMO_D,
              width=s(3))
    line(d, [(s(72), s(200)), (s(114), s(200))], CAMO_D, s(4))  # 裤脚缝
    line(d, [(s(142), s(200)), (s(186), s(200))], CAMO_D, s(4))


def draw_spirits(img, d):
    # 烈酒：细长玻璃瓶（清亮琥珀酒液+锈红酒标+火焰标记），
    # 与发酵酿陶瓶（浊酿气泡+麻绳）区分（高瓶形+酒标）
    rrect(d, [s(112), s(24), s(144), s(56)], s(6), WOOD_L)       # 木塞
    line(d, [(s(112), s(40)), (s(144), s(40))], WOOD_D, s(4))
    poly(d, [(s(110), s(54)), (s(146), s(54)), (s(146), s(96)),
             (s(178), s(132)), (s(178), s(222)), (s(78), s(222)),
             (s(78), s(132)), (s(110), s(96))],
         (172, 168, 150, 255))                                    # 玻璃瓶身
    poly(d, [(s(86), s(140)), (s(170), s(140)), (s(170), s(214)),
             (s(86), s(214))], AMBER, width=s(4))                 # 清亮酒液
    line(d, [(s(86), s(140)), (s(170), s(140))],
         (196, 148, 84, 255), s(5))                               # 酒液面
    rrect(d, [s(96), s(156), s(160), s(200)], s(4), PAPER,
          outline=INK, width=s(3))                                # 酒标
    poly(d, [(s(128), s(162)), (s(142), s(182)), (s(136), s(194)),
             (s(120), s(194)), (s(114), s(182))], FLAME,
         width=s(3))                                              # 火焰标记
    line(d, [(s(94), s(116)), (s(94), s(206))],
         (222, 216, 196, 255), s(6))                              # 瓶身高光


DRAWERS = {
    "Wood": draw_wood, "Stone": draw_stone, "Scrap": draw_scrap,
    "Fiber": draw_fiber, "Herb": draw_herb, "Plank": draw_plank,
    "DirtyWater": draw_dirty_water, "Ammo_Arrow": draw_arrow,
    "Ammo_9mm": draw_ammo_9mm, "Ammo_556": draw_ammo_556,
    "Ammo_12g": draw_ammo_12g, "Food": draw_food,
    "CookedFood": draw_cooked_food, "CleanWater": draw_clean_water,
    "Bandage": draw_bandage, "StoneAxe": draw_stone_axe,
    "WoodenClub": draw_wooden_club, "Torch": draw_torch,
    # 护甲 6 + 种植/狩猎 5（2026-12-31 补齐，与物品表同步）
    "ClothCap": draw_cloth_cap, "ClothJacket": draw_cloth_jacket,
    "ClothPants": draw_cloth_pants, "ScrapHelmet": draw_scrap_helmet,
    "ScrapChestplate": draw_scrap_chestplate,
    "ScrapLeggings": draw_scrap_leggings, "CropSeed": draw_crop_seed,
    "RawMeat": draw_raw_meat, "Hide": draw_hide, "Bone": draw_bone,
    "Feather": draw_feather,
    "RawFish": draw_raw_fish, "CookedFish": draw_cooked_fish,
    # 抗感染 2（2027-01-01 补齐，与感染值系统物品表同步）
    "AntiInfectionSerum": draw_anti_infection_serum,
    "DisinfectantBandage": draw_disinfectant_bandage,
    # 餐食 3（2027-01-01 补齐，与餐食增益系统物品表同步）
    "HerbTea": draw_herb_tea, "HeartyStew": draw_hearty_stew,
    "FishSoup": draw_fish_soup,
    # 旧世币 1（2027-01-01 补齐）
    "OldCoin": draw_old_coin,
    # 防辐射 2（2027-01-01 补齐，与辐射区物品表同步）
    "AntiRadPill": draw_anti_rad_pill, "HazmatSuit": draw_hazmat_suit,
    # 汽油桶 1（2027-01-01 摩托加油批补齐，默认表 40 件齐全）
    "GasCan": draw_gas_can,
    # 武器配件 10（v17 补齐，与物品表同步）
    "RedDotSight": draw_red_dot_sight, "Scope4x": draw_scope_4x,
    "Suppressor": draw_suppressor, "Compensator": draw_compensator,
    "ExtendedMag": draw_extended_mag, "QuickMag": draw_quick_mag,
    "DrumMag": draw_drum_mag, "VerticalGrip": draw_vertical_grip,
    "LaserSight": draw_laser_sight, "GripWrap": draw_grip_wrap,
    # 投掷物 2（2027-01-01 集成批补齐）
    "Molotov": draw_molotov, "PipeBomb": draw_pipe_bomb,
    # 畜牧产出 2 + 照明弹 1（2027-01-01 集成批补齐，默认表 55 件齐全）
    "Egg": draw_egg, "SheepMilk": draw_sheep_milk, "Flare": draw_flare,
    # 狙击线 2（2027-01-01 补齐，默认表 57 件齐全）
    "SniperRifle": draw_sniper_rifle, "Ammo_762": draw_ammo_762,
    # 伤势医疗 1（2027-01-01 集成批补齐，默认表 58 件齐全）
    "SimpleSplint": draw_simple_splint,
    # 木弓 1（2027-01-01 弓物品登记批补齐，默认表 59 件齐全）
    "WoodenBow": draw_wooden_bow,
    # 蛋奶烹饪 1（2027-01-01 补齐，默认表 68 件齐全）
    "RoastedEgg": draw_roasted_egg,
    # 噪音诱饵 1（2027-01-01 集成批补齐）
    "NoiseDecoy": draw_noise_decoy,
    # 伙伴犬装备 6（2027-01-01 集成批补齐，默认表 68 件齐全）
    "DogCollar": draw_dog_collar, "DogScoutCollar": draw_dog_scout_collar,
    "DogSaddlebag": draw_dog_saddlebag,
    "DogReinforcedSaddlebag": draw_dog_reinforced_saddlebag,
    "DogHideVest": draw_dog_hide_vest, "DogScrapVest": draw_dog_scrap_vest,
    # 发酵酿造 1（2027-01-01 补齐，默认表 68 件齐全）
    "FermentedBrew": draw_fermented_brew,
    # 弹药涂层 3（2027-01-01 集成批补齐，默认表 71 件齐全）
    "VenomCoating": draw_venom_coating,
    "IncendiaryCoating": draw_incendiary_coating,
    "ParalyzingCoating": draw_paralyzing_coating,
    # 电子元件 1（2027-01-01 电子元件批补齐，默认表 72 件齐全）
    "ElectronicParts": draw_electronic_parts,
    # 晾晒干货 2（2027-01-01 晾晒架线补齐，默认表 74 件齐全）
    "DriedMeat": draw_dried_meat, "DriedFish": draw_dried_fish,
    # 堆肥/养蜂产出 3（2027-01-01 三系统集成批补齐，默认表 87 件齐全）
    "Fertilizer": draw_fertilizer, "Honey": draw_honey,
    "Beeswax": draw_beeswax,
    # 皮革 1（2027-01-01 烛台/鞣皮架集成批补齐，默认表 87 件齐全）
    "Leather": draw_leather,
    # 皮革护甲套 3（2027-01-01 皮革护甲批补齐，默认表 87 件齐全）
    "LeatherCap": draw_leather_cap, "LeatherJacket": draw_leather_jacket,
    "LeatherPants": draw_leather_pants,
    # 木炭/熏肉 2（2027-01-01 风机/土窑/熏肉架集成批补齐，
    # 默认表 87 件齐全）
    "Charcoal": draw_charcoal, "SmokedMeat": draw_smoked_meat,
    "Cloth": draw_cloth,
    # 盐 1（2027-01-01 捕鱼笼/制盐盘/储水罐集成批补齐，
    # 默认表 87 件齐全）
    "Salt": draw_salt,
    # 奶酪/玻璃罐 2（2027-01-01 奶酪压制架/玻璃工坊/稻草人
    # 集成批补齐）
    "Cheese": draw_cheese, "GlassJar": draw_glass_jar,
    # 奶酪炖肉 1（2027-01-01 奶酪下游配方批补齐，默认表
    # 90 件齐全）
    "CheeseStew": draw_cheese_stew,
    # 玻璃罐下游罐头 2（2027-01-01 GlassJar 下游批补齐，
    # 默认表 90 件齐全）
    "CannedMeat": draw_canned_meat,
    "PickledEgg": draw_pickled_egg,
    # 小麦/面粉/面包 3（2027-01-01 石磨磨坊集成批补齐，
    # 默认表 95 件齐全）
    "Wheat": draw_wheat, "Flour": draw_flour, "Bread": draw_bread,
    # 食用油/油炸鱼 2（2027-01-01 榨油坊集成批补齐，默认
    # 表 95 件齐全）
    "CookingOil": draw_cooking_oil, "FriedFish": draw_fried_fish,
    # 小麦种子 1（2027-01-01 小麦种植线补齐）+ 黏土/陶罐 2（同批陶器坊，默认表 98 件齐全）
    "WheatSeed": draw_wheat_seed,
    # 黏土/陶罐 2（2027-01-01 陶器坊批补齐，默认表 98 件齐全）
    "Clay": draw_clay, "ClayPot": draw_clay_pot,
    # 蚕丝/丝绸 2（2027-01-02 蚕架集成批补齐，默认表 100 件齐全）
    "SilkThread": draw_silk_thread, "SilkCloth": draw_silk_cloth,
    # 桑叶 1（2027-01-02 桑叶饲料线补齐；计数同步由主线统一处理）
    "MulberryLeaf": draw_mulberry_leaf,
    # 丝绸内衬皮甲套 3（2027-01-02 丝绸下游批补齐；计数同步由主线统一处理）
    "LeatherSilkCap": draw_leather_silk_cap,
    "LeatherSilkJacket": draw_leather_silk_jacket,
    "LeatherSilkPants": draw_leather_silk_pants,
    # 迷彩布/染色丝绸/迷彩外套 3（2027-01-02 染坊批补齐；
    # 计数同步由主线统一处理）
    "DyedCloth": draw_dyed_cloth, "DyedSilk": draw_dyed_silk,
    "CamoJacket": draw_camo_jacket,
    # 迷彩帽/迷彩裤 2（2027-01-02 迷彩套装批补齐，默认表
    # 109 件齐全）
    "CamoCap": draw_camo_cap, "CamoPants": draw_camo_pants,
    # 烈酒 1（2027-01-02 蒸馏器批补齐，默认表 110 件齐全）
    "Spirits": draw_spirits,
}


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    for item_id, fn in DRAWERS.items():
        img, d = canvas()
        fn(img, d)
        save(img, item_id)
        print("wrote T_Icon_%s.png" % item_id)
    print("done: %d icons -> %s" % (len(DRAWERS), os.path.normpath(OUT_DIR)))


if __name__ == "__main__":
    main()
