# 套圈关02（关卡 6）的初始布局：从设计文档草图量出的坐标换算成 Content/Greybox/Level6_Layout.json。
# 注意：会覆盖这个文件（包括之后手调的数值）。只在草图大改、要重新生成时用；平时直接改 JSON。
# 草图：art/聚光灯游戏设计文档/图片和附件/1016_p18_overview.png（1720x256）。第一屏的边框 x 57～497 = 可玩区 1537 宽，
# 所以 1 像素 = 3.49 关卡单位；原点 = 边框左下角（x 57，地面 y 245）。
# 用法：py -3 -I Tools/prepare_ring02_layout.py   详见 Docs/系统设计/2D关卡-套圈关02.md
import json, collections, os

S = 1537 / 440
X0 = 57; FLOOR = 245
gx = lambda x: round((x - X0) * S, 1)
gz = lambda y: round((FLOOR - y) * S, 1)
r1 = lambda v: round(v, 1)
O = collections.OrderedDict

WATER = 363          # 草图蓝线 y 141
PLAT_H = 14          # 关卡1 平台图 22 × objectScale 0.65
BABY_R = 52          # 水宝宝 161 × 0.65 / 2
RING_LABELS = ("圆环1", "圆环2", "圆环3")

def plat(label, x0, x1, top):
    return O(type="Platform", label=label, x=r1((x0 + x1) / 2), z=r1(top - PLAT_H / 2), w=r1(x1 - x0), h=PLAT_H)

def baby(label, x, top):
    return O(type="WaterBaby", label=label, x=r1(x), z=r1(top + BABY_R + 2), content="star")

def mover(label, track0, track1, top, start_right, speed=120, w=230):
    left = r1(track0 + w / 2); right = r1(track1 - w / 2)
    a, b = [right, r1(top - PLAT_H / 2)], [left, r1(top - PLAT_H / 2)]
    if not start_right:
        a, b = b, a
    return O([("type", "Mover"), ("label", label), ("art", "L1.Platform"), ("w", w), ("h", PLAT_H), ("from", a), ("to", b), ("speed", speed), ("pause", 0.2)])

def coins(points, step):
    return O(type="CoinLine", points=[[r1(x), r1(z)] for x, z in points], step=step)

o = []
# ---------------- 第一屏 ----------------
o.append(O(type="Spawn", x=1400, z=500))
o.append(plat("出生平台", 1197, 1511, 500))
o.append(plat("放青色泡泡的平台", 860, 1100, 540))          # 草图 y 54（≈ 667）；可玩区只有 783 高、主角 149，平台太高一跳就撞顶，第一屏整体往下挪
o.append(baby("奖励水宝宝A（青色泡泡）", 920, 540))      # 偏左放，右边留出主角落脚的地方
o.append(plat("中间平台（往左用长条搭坡）", 520, 800, 520))          # 加宽（原 536～718）：角色站在上面时旁边还有地方放粘土（决策 T33）
o.append(plat("按钮平台", 20, 236, 420))
o.append(O([("type", "RingFeeder"), ("label", "送圈按钮（踩住：平台伸出去托着圆环）"), ("x", 128), ("z", 420),
            ("arm", [236, 420]), ("maxLength", 600), ("speed", 130), ("thickness", PLAT_H), ("rings", 2), ("ringLabel", "按钮送的圆环")]))
o.append(O(type="Stick", label="珊瑚1", x=656, z=49, scale=1.4))
o.append(O(type="Stick", label="珊瑚2", x=778, z=49, scale=1.4))
o.append(coins([(206, 276), (517, 276)], 34))
o.append(coins([(206, 227), (517, 227)], 34))
# ---------------- 水下 ----------------
# 水下管道挪到上方管道（x 1961）旁边，上下两个管口在同一屏里（决策 T21）；锯齿金币跟着缩短到管道前
PIPE_X = 2480
zig = []
x = 1354
for i in range(8):
    zig.append((x + i * 143, 240 if i % 2 == 0 else 90))
o.append(coins(zig, 48))
o.append(coins([(px, pz + 50) for px, pz in zig], 48))
o.append(O([("type", "Pipe"), ("id", "P1"), ("label", "水下管道（分裂 2 块钻进去）"), ("x", PIPE_X), ("z", 133), ("dir", "up"), ("w", 133), ("to", "P2"), ("minSplits", 2)]))
o.append(O([("type", "Fish"), ("label", "鱼（完整形态过不去）"), ("x", 3962), ("z", 162), ("scale", 1.5), ("ring", False)]))
o.append(O(type="Stick", label="珊瑚3", x=4495, z=9, scale=1.15))
# 跷跷板加长（half 230 → 290），角色游在旁边时左端上方也有地方放粘土（决策 T33）；
# 弹出的圆环沿固定弧线飞到珊瑚3 上，最高点压在上方平台下面，不会被顶住、也不会飞不到（决策 T20）
o.append(O([("type", "Seesaw"), ("label", "跷跷板（往左端砸粘土）"), ("x", 4880), ("pivotZ", 80), ("half", 290), ("maxAngle", 14),
            ("ring", True), ("ringLabel", "圆环3"), ("ringReset", True), ("launch", [-770, 560]), ("targetX", 4495), ("apexZ", 440)]))
# ---------------- 上方 ----------------
o.append(O([("type", "Pipe"), ("id", "P2"), ("label", "上方管道（出口）"), ("x", 1961), ("z", 639), ("dir", "down"), ("w", 133)]))
o.append(mover("移动平台（管道下面）", 1714, 2401, 471, start_right=False, speed=110))
o.append(plat("平台", 2460, 2635, 520))
# 可玩区顶在 783、主角 149 高：平台顶高过 ~560 头顶就没有起跳的空间，上方这段整体压低；两组之间留 156 让主角能在下面那组上站着
o.append(mover("上面那组移动平台（从右往左）", 2740, 3884, 560, start_right=True))
o.append(mover("下面那组移动平台（从左往右）", 2740, 3884, 390, start_right=False))
o.append(coins([(2780, 630), (3850, 630)], 60))
o.append(coins([(2780, 460), (3850, 460)], 60))
# 草图的间距 / 高差有几处满身体跳不过（头顶空间也不够），挪近、压低（同音乐关 M6）
P = [(3989, 4157, 540), (4233, 4408, 492), (4460, 4635, 580), (4739, 4914, 558), (5000, 5175, 560), (5300, 5475, 467), (5600, 5775, 560)]
for i, (a, b, t) in enumerate(P):
    o.append(plat("平台%d" % (i + 1), a, b, t))
o.append(baby("奖励水宝宝B", (P[3][0] + P[3][1]) / 2, P[3][2]))
o.append(baby("奖励水宝宝C", (P[6][0] + P[6][1]) / 2, P[6][2]))
o.append(O([("type", "Exit"), ("label", "出口（全部完成后出现在水底）"), ("x", 5900), ("z", 0), ("rise", 0), ("platform", False), ("needStars", True),
            ("openMessage", "三个圆环和三个奖励都完成了！出口出现在右下角的水底")]))

L = O()
L["_comment"] = "套圈关02（关卡 6）灰盒布局：卷轴关卡，沿用关卡1 的游戏机外壳。由 Tools/prepare_ring02_layout.py 按草图 1016_p18_overview.png 生成（1 像素 = 3.49），之后可以直接手改；Platform 的 z 是中心。改完按 F5 重载。设计见 Docs/系统设计/2D关卡-套圈关02.md（决策 K1～K10）。"
L["background"] = "L1.Background"
L["backdrop"] = "Art/Backdrop_Sea.json"      # 分层背景（决策 L24）
L["frameDecor"] = "Art/FrameDecor_Sea.json"  # 外壳装饰（决策 L25）
L["levelArtOverride"] = O([("_comment", "长条加长到 380（ClayBar.H 475 × clayScale 0.8），用来从中间平台搭坡下到按钮平台"), ("ClayBar.W", 15), ("ClayBar.H", 475)])
L["mission"] = O(title="本关：套圈机02！", items=[O(line1="将三枚圆环套进", line2="珊瑚里 {count}", counter="rings"), O(line1="收集水宝宝中的道具", line2="{count}", counter="stars")], footer="加油口牙 |^o^)/*~")
L["tuning"] = O([("objectScale", 0.65), ("clayScale", 0.8), ("underwater", False), ("waterLineZ", WATER), ("swimMinSplits", 1), ("levelLength", 6050),
                 ("jumpBase", 620), ("jumpPerSplit", 40), ("placeRange", 380), ("clayGravity", 700), ("clayDamping", 2.2), ("pierceSpeed", 90),
                 ("ringGravity", 450), ("ringDamping", 1.2), ("seesawImpactSpeed", 120)])
L["objects"] = o
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Greybox", "Level6_Layout.json")
with open(out, "w", encoding="utf-8", newline="\n") as f:
    json.dump(L, f, ensure_ascii=False, indent=1)
    f.write("\n")
print("wrote", os.path.normpath(out), len(o), "objects")
