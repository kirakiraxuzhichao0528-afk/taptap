# 音乐关02 / 03 的初始布局：从设计文档草图量出的坐标换算成 Content/Greybox/Level4_Layout.json、Level5_Layout.json。
# 注意：会覆盖这两个文件（包括之后手调的数值）。只在草图大改、要重新生成时用；平时直接改 JSON。
# 用法：py -3 -I Tools/prepare_music_layout.py   详见 Docs/技术档案/2D关卡-音乐关02-03.md
import json, collections, os, math

def r1(v):
    return round(v, 1)

def plat(label, x0, x1, top, art="L2.Platform", h=14, extra=None):
    o = collections.OrderedDict(type="Platform", label=label, art=art, x=r1((x0 + x1) / 2), z=r1(top - h / 2), w=r1(x1 - x0), h=h)
    if extra: o.update(extra)
    return o

def star(label, art, x, z):
    return collections.OrderedDict(type="Star", label=label, art=art, x=r1(x), z=r1(z))

ALBUM = (212, 188); POSTER = (181, 269); PIANO = (227, 45)
# 素材整体放大 1.3 倍（决策 T26）：tuning.objectScale = OS 让所有物件图变大，高度方向按图片尺寸算的位置都乘 OS；
# 横向坐标先按原比例算，最后由 stretch_x() 把「物件占的地方」拉宽 1.3 倍、物件之间的空隙保持原样
# （跳跃距离、长条桥的缺口、摆锤够不够得着都是按空隙调好的，主角的跳跃能力没变）
OS = 1.3
# 地面在画面上的 y（10-18 加了地板和贴墙横条，地面往上挪 80，决策 R25；和 Tools/prepare_music_backdrop.py 的 GROUND 一致）。
# playTop 跟着往上挪到画面外，关卡高度（顶上的墙）还是 1080
GROUND = 1000
# 摆锤画成波浪五线谱 + 飘着的音符，抓手是高音谱号（决策 R26）
STAFF_ART = dict(art="L2.StaffWave", artTile=True, notes="L2.StaffNotes", bob="hook", hookArt="L2.Clef")

# ============================== 音乐关02 ==============================
S = 1.25; X0 = 70; FLOOR = 1416
gx = lambda x: (x - X0) * S
gz = lambda y: (FLOOR - y) * S
o = []
o.append(collections.OrderedDict(type="Spawn", x=r1(gx((114 + 217) / 2)), z=r1(gz(1008))))
o.append(plat("出生平台", gx(114), gx(217), gz(1008)))
# 左右移动的专辑
aw, ah = ALBUM[0] * 0.42 * OS, ALBUM[1] * 0.42 * OS
o.append(collections.OrderedDict(type="Mover", label="唱片（左右移动）", art="L2.Album", scale=0.42,
    **{"from": [r1(gx(269) + aw / 2), r1(gz(1007) - ah / 2)], "to": [r1(gx(481) - aw / 2), r1(gz(1007) - ah / 2)]}, speed=90))
P = [(535, 638, 966), (697, 786, 1017), (837, 923, 951), (973, 1076, 1065), (1167, 1270, 982), (1367, 1470, 1026), (1529, 1632, 1088)]
for i, (a, b, t) in enumerate(P):
    o.append(plat("平台%d" % (i + 1), gx(a), gx(b), gz(t)))
o.append(star("奖励1：拨片", "L2.Pick", gx(880), gz(951) + 45 * OS))
# 上下移动的海报
pw, ph = POSTER[0] * 0.47 * OS, POSTER[1] * 0.47 * OS
cx = gx((1679 + 1747) / 2)
o.append(collections.OrderedDict(type="Mover", label="海报（上下移动）", art="L2.Poster", scale=0.47,
    **{"from": [r1(cx), r1(gz(1212) + ph / 2)], "to": [r1(cx), r1(gz(981) - ph / 2)]}, speed=80))
# 五线谱摆锤
RAIL = 760; ROPE = 110
o.append(collections.OrderedDict(type="Staff", label="五线谱摆锤", path=[[r1(gx(1870)), RAIL], [r1(gx(2364)), RAIL]],
    rope=ROPE, amplitude=35, period=1.8, speed=200, release=[1.4, 380], grab=24, artCenter=[r1(gx(2117)), RAIL + 10], artWidth=r1(gx(2420) - gx(1820)), **STAFF_ART))
o.append(star("奖励2：小吉他（挂在摆锤上滑过去时拿到）", "L2.Guitar", gx(2073), RAIL - ROPE - 70 * OS))
ew, eh = gx(2444) - gx(2361), (gx(2444) - gx(2361)) * ALBUM[1] / ALBUM[0]
o.append(collections.OrderedDict(type="Platform", label="摆锤终点旁的专辑", art="L2.Album", scale=r1(ew / ALBUM[0] / OS * 1000) / 1000, x=r1(gx(2402.5)), z=r1(gz(1017) - eh / 2)))
for i, (a, b, t) in enumerate([(2539, 2642, 1052), (2716, 2819, 991), (2889, 2992, 1079)]):
    o.append(plat("平台%d" % (i + 8), gx(a), gx(b), gz(t)))
# 音箱（开关 + 粘土）
sp = 0.7; sx = gx(3191.5); sb = gz(1241)
o.append(collections.OrderedDict(type="Speaker", id="S1", label="音箱（放粘土到黄色开关上启动）", art="Speaker2", scale=sp, x=r1(sx), z=r1(sb), playing=False, rock=True, beat=0.8, bounce=[300, 340, 380, 420]))
o.append(collections.OrderedDict(type="Switch", label="开关（音箱顶上的黄色按钮）", invisible=True, x=r1(sx + 72 * sp), z=r1(sb + 210 * sp * OS), w=r1(53 * sp), h=r1(15 * sp * OS), speaker="S1"))
aw2, ah2 = ALBUM[0] * 0.43 * OS, ALBUM[1] * 0.43 * OS
o.append(collections.OrderedDict(type="Mover", label="唱片（左右移动）", art="L2.Album", scale=0.43,
    **{"from": [r1(gx(3300) + aw2 / 2), r1(gz(951) - ah2 / 2)], "to": [r1(gx(3512) - aw2 / 2), r1(gz(951) - ah2 / 2)]}, speed=90))
for i, (a, b, t) in enumerate([(3611, 3714, 975), (3797, 3900, 1001), (4137, 4240, 1001)]):
    o.append(plat("平台%d" % (i + 11), gx(a), gx(b), gz(t)))
o.append(star("奖励3：门票", "L2.Ticket", gx(3849), gz(1001) + 45 * OS))
bs = 0.45
o.append(collections.OrderedDict(type="Speaker", id="S2", label="第二台收音机（一直在放，当跳板）", art="Speaker1", scale=bs, antennaSolid=False, x=r1(gx(4014)), z=0, playing=True, beat=0.8, bounce=[480, 520, 560, 600]))
# 斜放的东西放大后上端会变高、贴近上面的平台（角色会卡在中间）：往下挪，让上端留在原来的高度
def tilt_drop(w, h, angle):
    a = math.radians(angle)
    return (OS - 1) * 0.5 * (w * abs(math.sin(a)) + h * abs(math.cos(a)))
o.append(collections.OrderedDict(type="Platform", label="斜放的海报（很滑，向右下滑）", art="L2.Poster", scale=0.51, artRotate=-90, x=r1(gx(4318)),
    z=r1(gz(1109) - tilt_drop(POSTER[1] * 0.51, POSTER[0] * 0.51, -45)), angle=-45, slippery=True))
o.append(collections.OrderedDict(type="Platform", label="斜放的专辑（很滑，向右下滑）", art="L2.Album", scale=0.45, x=r1(gx(4452)),
    z=r1(gz(1238) - tilt_drop(ALBUM[0] * 0.45, ALBUM[1] * 0.45, -35)), angle=-35, slippery=True))
mw = gx(4443) - gx(4340)
o.append(collections.OrderedDict(type="Mover", label="平台（在浅灰范围内左右移动）", art="L2.Platform", w=r1(mw), h=14,
    **{"from": [r1(gx(4296) + mw / 2), r1(gz(1370) - 7)], "to": [r1(gx(4727) - mw / 2), r1(gz(1370) - 7)]}, speed=110))
pivot = gx(4985)
o.append(collections.OrderedDict(type="WeighSeesaw", label="称重跷跷板（小刀那头压下去戳破泡泡）", art=True, x=r1(pivot), pivotZ=r1(88 * OS), maxAngle=14, block=2, launch=[0, 0], target="B1"))
o.append(collections.OrderedDict(type="WaterBaby", id="B1", label="泡泡（里面是钥匙）", content="key", x=r1(pivot - 229), z=r1(32 * OS), r=r1(32 * OS), keyScale=0.55, keyRise=r1(75 * OS)))
SH = 40
pw2, ph2 = POSTER[0] * 0.5 * OS, POSTER[1] * 0.5 * OS
cx2 = gx((5144 + 5213) / 2) + SH
o.append(collections.OrderedDict(type="Mover", label="海报（上下移动）", art="L2.Poster", scale=0.5,
    **{"from": [r1(cx2), r1(ph2 / 2 + 3)], "to": [r1(cx2), r1(gz(947) - ph2 / 2)]}, speed=100))
o.append(plat("门下的台子（离海报 125）", gx(5340) + SH - 30, gx(5475) + SH - 30, gz(1052)))
o.append(collections.OrderedDict(type="LockedDoor", label="上锁的门（出口）", x=r1(gx(5407) + SH - 30), z=r1(gz(1052)), scale=0.71))
L4 = collections.OrderedDict()
L4["_comment"] = "音乐关02（关卡 4）灰盒布局：横向卷轴，按草图比例（高清草图 art/聚光灯游戏设计文档/图片和附件/1015_music02_hd.png 的像素 × 1.25，原点 = 草图边框左下角）。单位同关卡2；Platform 的 z 是中心。改完按 F5 重载。设计见 Docs/系统设计/2D关卡-音乐关02-03.md。"
L4["background"] = "L2.Background"; L4["backdrop"] = "Art/Backdrop_Music.json"; L4["levelArt"] = "Art/LevelArt_L2.json"; L4["frame"] = ""; L4["uiLayout"] = "Art/UILayout_L2.json"
L4["mission"] = collections.OrderedDict(title="本关：音乐关02", items=[{"line1": "集齐全部收集物{count}", "counter": "stars"}, {"line1": "抵达出口", "counter": "exit"}], footer="加油口牙^_—☆")
L4["tuning"] = collections.OrderedDict(underwater=False, fallReset=True, playLeft=0, playTop=GROUND - 1080, playRight=1920, playBottom=GROUND, upperLineZ=2000, levelLength=6900, objectScale=OS,
    placeRange=600, clayScale=0.666667, jumpBase=600, jumpPerSplit=40, clayGravity=1400, clayDamping=0.5)
L4["objects"] = o

# ============================== 音乐关03 ==============================
S = 3.0; X0 = 24; FLOOR = 255
o = []
SHIFT = -12  # 长条桥的间隔从草图的 252 改成 240（决策 M8），后面整体左移 12
def gx(x, shift=True):
    v = (x - X0) * S
    return v + (SHIFT if (shift and x > 800) else 0)
gz = lambda y: (FLOOR - y) * S
sp = 0.6
o.append(collections.OrderedDict(type="Spawn", x=138, z=round(210 * sp * OS, 1)))
o.append(collections.OrderedDict(type="Speaker", id="S1", label="出生的音箱（一直在放；分裂 4 块被震到高空）", art="Speaker2", scale=sp, x=138, z=0, playing=True, rock=True, beat=0.8, bounce=[60, 140, 220, 760]))
RAIL1 = 740; ROPE1 = 130
S1R = 270
o.append(collections.OrderedDict(type="Staff", label="五线谱摆锤1", path=[[r1(S1R), RAIL1], [r1(gx(420)), RAIL1]], rope=ROPE1, amplitude=35, period=2.0, speed=220,
    release=[1.4, 380], grab=26, artCenter=[r1((S1R + gx(420)) / 2), RAIL1 + 10], artWidth=r1(gx(420) - S1R + 300), **STAFF_ART))
PH = 45 * OS  # 钢琴键的厚度
def piano(label, a, b, top, dz=0, extra=None):
    w = (b - a) * S
    o.append(collections.OrderedDict(type="Platform", label=label, art="Top.Piano", x=r1((gx(a) + gx(b)) / 2), z=r1(top + dz - PH / 2), w=r1(w), h=r1(PH), **(extra or {})))
piano("钢琴键A", 442, 522, gz(104))
piano("钢琴键B（比草图低 15，状态 5 跳得上）", 555, 635, gz(68), -15)
piano("钢琴键C", 669, 749, gz(104))
piano("钢琴键D（和 C 隔 240、高 60：状态 5 / 分裂 1 块跳不过，用长条搭桥）", 833, 899, gz(104) + 60)
o.append(star("奖励1：拨片", "L2.Pick", (gx(833) + gx(899)) / 2, gz(104) + 60 + 50 * OS))
# 海报的上端在 D 右边 30、低 60（太近会在 D 和海报之间卡住）；下端滑出去正好落到专辑上
dRight = gx(899); dTop = gz(104) + 60
o.append(collections.OrderedDict(type="Platform", label="斜放的海报（很滑，向右下滑）", art="L2.Poster", scale=0.6, artRotate=-90, x=r1(dRight + 30 + 18), z=r1(dTop - 60 - 95 * OS), angle=-45, slippery=True))
ALB = 0.72; albw, albh = ALBUM[0] * ALB * OS, ALBUM[1] * ALB * OS
albx = dRight + 320  # 海报滑出去的落点（草图里专辑在海报右下方）
o.append(collections.OrderedDict(type="Platform", label="专辑（上面有开关）", art="L2.Album", scale=ALB, x=r1(albx), z=r1(albh / 2)))
o.append(collections.OrderedDict(type="Switch", id="SW1", label="开关（压住 3 秒，右边的钢琴键开往目的地）", latch=False, x=r1(albx - albw / OS / 2 + 28), z=r1(albh), w=50, h=14))
ex = albx + albw / OS / 2 + PIANO[0] / 2 + 6
fx = (gx(1339) + gx(1405)) / 2
o.append(collections.OrderedDict(type="Mover", label="钢琴键（开关控制，开往目的地）", art="Top.Piano", scale=OS, switch="SW1", delay=3,
    **{"from": [r1(ex), r1(albh - PH / 2)], "to": [r1(fx), r1(gz(75) - PH / 2)]}, speed=170))
piano("钢琴键G", 1434, 1500, gz(100))
o.append(star("奖励2：小吉他", "L2.Guitar", (gx(1434) + gx(1500)) / 2, gz(100) + 55 * OS))
piano("钢琴键H", 1525, 1591, gz(115))
piano("钢琴键I", 1622, 1688, gz(90))
piano("钢琴键J（圆环在上面）", 1719, 1785, gz(119))
o.append(collections.OrderedDict(type="Ring", label="圆环", x=r1(gx(1762)), z=r1(gz(119) + 42 * OS)))
piano("钢琴键K（下面的平台）", 1813, 1878, gz(148))
o.append(collections.OrderedDict(type="Stick", label="针（圆环从 K 的右边推下去套中）", x=r1(gx(1894)), z=0, scale=0.6))
piano("钢琴键L（钥匙出现在这里）", 1927, 1992, gz(148))
o.append(collections.OrderedDict(type="Key", label="钥匙（套中后出现）", x=r1(gx(1960)), z=r1(gz(148) + 40 * OS), scale=0.6, appearOn="rings"))
aw3, ah3 = ALBUM[0] * 0.5 * OS, ALBUM[1] * 0.5 * OS
o.append(collections.OrderedDict(type="Mover", label="唱片（左右移动）", art="L2.Album", scale=0.5,
    **{"from": [r1(gx(2025) + aw3 / 2), r1(gz(146) - ah3 / 2)], "to": [r1(gx(2138) - aw3 / 2), r1(gz(146) - ah3 / 2)]}, speed=90))
piano("钢琴键M", 2154, 2219, gz(127))
piano("钢琴键N", 2252, 2317, gz(156))
piano("钢琴键O（比草图低 15）", 2348, 2414, gz(119), -15)
pw3, ph3 = POSTER[0] * 0.56 * OS, POSTER[1] * 0.56 * OS
cx3 = (gx(2455) + gx(2489)) / 2
# 海报变高后上下行程变短：速度按比例调慢，往返时间和原来一样（和摆锤 2 秒的摆动对得上，决策 T26）
travel3 = (gz(43) - gz(251)) - ph3; travel3_0 = (gz(43) - gz(251)) - ph3 / OS
o.append(collections.OrderedDict(type="Mover", label="海报（上下移动）", art="L2.Poster", scale=0.56,
    **{"from": [r1(cx3), r1(gz(251) + ph3 / 2)], "to": [r1(cx3), r1(gz(43) - ph3 / 2)]}, speed=r1(110 * travel3 / travel3_0)))
RAIL2 = 820; ROPE2 = 130
o.append(collections.OrderedDict(type="Staff", label="五线谱摆锤2", path=[[r1(gx(2524)), RAIL2], [r1(gx(2850)), RAIL2]], rope=ROPE2, amplitude=35, period=2.0, speed=220,
    release=[1.4, 380], grab=26, artCenter=[r1((gx(2524) + gx(2850)) / 2), RAIL2 + 10], artWidth=r1(gx(2850) - gx(2524) + 300), **STAFF_ART))
piano("钢琴键P", 2879, 2945, gz(109))
piano("钢琴键Q", 2973, 3039, gz(151))
piano("钢琴键R", 3073, 3139, gz(193))
o.append(collections.OrderedDict(type="Speaker", id="S2", label="收音机（一直在放，当跳板）", art="Speaker1", scale=0.4, antennaSolid=False, x=r1(gx(3239)), z=0, playing=True, beat=0.8, bounce=[520, 560, 600, 640]))
piano("钢琴键S", 3271, 3337, gz(79))
piano("钢琴键T（门在上面）", 3383, 3460, gz(103))
o.append(collections.OrderedDict(type="LockedDoor", label="上锁的门（出口）", x=r1(gx(3440)), z=r1(gz(103)), scale=0.55))
L5 = collections.OrderedDict()
L5["_comment"] = "音乐关03（关卡 5）灰盒布局：横向卷轴，按草图比例（草图 art/聚光灯游戏设计文档/图片和附件/1015_p19_32.png 的像素 × 3，原点 = 草图边框左下角；长条桥以后整体左移 12）。单位同关卡2；Platform 的 z 是中心。改完按 F5 重载。设计见 Docs/系统设计/2D关卡-音乐关02-03.md。"
L5["background"] = "L2.Background"; L5["backdrop"] = "Art/Backdrop_Music.json"; L5["levelArt"] = "Art/LevelArt_L2.json"; L5["frame"] = ""; L5["uiLayout"] = "Art/UILayout_L2.json"
L5["levelArtOverride"] = collections.OrderedDict([("_comment", "长条加长到 260（决策 M8）；木棍 / 圆环借用关卡1 的尺寸"), ("ClayBar.W", 18), ("ClayBar.H", 390),
    ("Stake.W", 112), ("Stake.H", 445), ("Stake.BallTop", 137), ("Stake.BallBottom", 58)])
L5["mission"] = collections.OrderedDict(title="本关：音乐关03", items=[{"line1": "集齐全部收集物{count}", "counter": "stars"}, {"line1": "抵达出口", "counter": "exit"}], footer="加油口牙^_—☆")
L5["tuning"] = collections.OrderedDict(underwater=False, fallReset=True, playLeft=0, playTop=GROUND - 1080, playRight=1920, playBottom=GROUND, upperLineZ=2000, levelLength=10500, objectScale=OS,
    placeRange=600, clayScale=0.666667, jumpBase=600, jumpPerSplit=40, clayGravity=1400, clayDamping=0.5,
    ringGravity=1400, ringDamping=0.3, ringOuter=r1(40 * OS), ringInner=r1(34 * OS), pegCatch=r1(40 * OS))
L5["objects"] = o

# ---------------- 放大：物件拉宽、空隙不变（决策 T26） ----------------
METRICS = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Art", "LevelArt_L2.json"), encoding="utf-8"))["metrics"]
ART_PX = {"Top.Piano": PIANO}

def art_size(key):
    name = key.split(".", 1)[1] if "." in key else key
    if key in ART_PX:
        return ART_PX[key]
    return METRICS.get(name + ".W", 0), METRICS.get(name + ".H", 0)

def extents(ob):
    """物件在横向占的范围（原尺寸，未放大）；点状的物件（星星、钥匙、出生点）返回空"""
    t = ob["type"]; x = ob.get("x")
    if t in ("Platform", "Mover"):
        sc = ob.get("scale", 1.0) / (OS if t == "Mover" and ob.get("art") == "Top.Piano" else 1.0)
        aw, ah = art_size(ob.get("art", ""))
        w = ob.get("w", aw * sc); h = ob.get("h", ah * sc)
        if ob.get("artRotate"):
            w, h = h, w
        a = math.radians(ob.get("angle", 0))
        half = 0.5 * (w * abs(math.cos(a)) + h * abs(math.sin(a)))
        xs = [x] if t == "Platform" else [ob["from"][0], ob["to"][0]]
        return [(min(xs) - half, max(xs) + half)]
    if t == "Staff":
        # 只算轨道本身（五线谱图比轨道宽，算进去的话旁边平台到摆锤的距离也会被拉长，够不着）
        p = [q[0] for q in ob["path"]]
        return [(min(p), max(p))]
    if t == "Speaker":
        w = art_size(ob["art"])[0] * ob.get("scale", 1.0)
        return [(x - w / 2, x + w / 2)]
    if t == "Switch":
        return [(x - ob["w"] / 2, x + ob["w"] / 2)]
    if t == "WeighSeesaw":
        return [(x + METRICS["Seesaw.Left"], x + METRICS["Seesaw.Right"])]
    if t == "WaterBaby":
        r = ob["r"] / OS
        return [(x - r, x + r)]
    if t == "LockedDoor":
        w = METRICS["Door.W"] * ob.get("scale", 1.0)
        return [(x - w / 2, x + w / 2)]
    return []

def stretch_x(L, centers=()):
    """把所有物件占的横向范围合并成区间，区间里拉宽 OS 倍、区间之间的空隙不变。
    centers：按中心点算的物件（label 开头），放大后中心到旁边物件的距离不变，例如角色站在上面去抓摆锤的海报"""
    iv = sorted(r for ob in L["objects"] if not (centers and ob.get("label", "").startswith(centers)) for r in extents(ob))
    merged = []
    for a, b in iv:
        if merged and a <= merged[-1][1]:
            merged[-1][1] = max(merged[-1][1], b)
        else:
            merged.append([a, b])
    def F(x):
        extra = 0.0
        for a, b in merged:
            if x <= a:
                break
            extra += (min(x, b) - a) * (OS - 1)
        return r1(x + extra)
    for ob in L["objects"]:
        if "x" in ob:
            ob["x"] = F(ob["x"])
        for k in ("from", "to", "artCenter"):
            if k in ob:
                ob[k] = [F(ob[k][0]), ob[k][1]]
        if "path" in ob:
            ob["path"] = [[F(q[0]), q[1]] for q in ob["path"]]
        if "artWidth" in ob:
            ob["artWidth"] = r1(ob["artWidth"] * OS)
        if "w" in ob:
            ob["w"] = r1(ob["w"] * OS)
    L["tuning"]["levelLength"] = F(L["tuning"]["levelLength"])
    return F

def tilt_corners(ob, k):
    """斜放物件的四个角（k = 尺寸倍数：1 = 原尺寸，OS = 放大后）"""
    aw, ah = art_size(ob["art"])
    w, h = aw * ob["scale"] * k, ah * ob["scale"] * k
    if ob.get("artRotate"):
        w, h = h, w
    a = math.radians(ob["angle"])
    pts = []
    for sx, sz in ((-1, 1), (1, 1), (1, -1), (-1, -1)):
        lx, lz = sx * w / 2, sz * h / 2
        pts.append((ob["x"] + lx * math.cos(a) - lz * math.sin(a), ob["z"] + lx * math.sin(a) + lz * math.cos(a)))
    return pts

def top_vertex(ob, k):
    return max(tilt_corners(ob, k), key=lambda p: p[1])

def right_vertex(ob, k):
    return max(tilt_corners(ob, k), key=lambda p: p[0])

def find(L, label):
    return next(ob for ob in L["objects"] if ob.get("label", "").startswith(label))

def slide_chain_before(L):
    """平台13 → 斜放的海报 → 斜放的专辑 在原尺寸下的尖角位置（z 加回 tilt_drop，即原布局）"""
    plat13, poster, album = find(L, "平台13"), find(L, "斜放的海报"), find(L, "斜放的专辑")
    orig = lambda ob, d: dict(ob, z=ob["z"] + d)
    p0 = orig(poster, tilt_drop(POSTER[1] * 0.51, POSTER[0] * 0.51, -45))
    a0 = orig(album, tilt_drop(ALBUM[0] * 0.45, ALBUM[1] * 0.45, -35))
    edge = plat13["x"] + plat13["w"] / 2
    pt, pr, at = top_vertex(p0, 1), right_vertex(p0, 1), top_vertex(a0, 1)
    return pt[0] - edge, (at[0] - pr[0], at[1] - pr[1])

def place_by_vertex(ob, vertex_fn, target):
    v = vertex_fn(ob, OS)
    ob["x"] = r1(ob["x"] + target[0] - v[0]); ob["z"] = r1(ob["z"] + target[1] - v[1])

L4_SLIDE = slide_chain_before(L4)
F4 = stretch_x(L4)
F5 = stretch_x(L5, centers=("海报（上下移动）",))
# 放大后按尖角重新摆：海报尖顶离平台13 右边缘的横向距离不变（高度已由 tilt_drop 保持），专辑尖顶相对海报右下角不变
_p13, _poster, _album = find(L4, "平台13"), find(L4, "斜放的海报"), find(L4, "斜放的专辑")
place_by_vertex(_poster, top_vertex, (_p13["x"] + _p13["w"] / 2 + L4_SLIDE[0], top_vertex(_poster, OS)[1]))
_pr = right_vertex(_poster, OS)
place_by_vertex(_album, top_vertex, (_pr[0] + L4_SLIDE[1][0], _pr[1] + L4_SLIDE[1][1]))
# 浅灰范围里的移动平台（10-19 试玩反馈，决策 T35）：原来往左走到斜专辑下面，站在上面的角色被专辑的低角挤下去；往右又离跷跷板太远。
# 左端：平台左边缘在专辑最低点（右下角）的右边；右端：平台右边缘离跷跷板左端 20；两头各停 1.2 秒，留出跳跃的时间
_mover, _seesaw = find(L4, "平台（在浅灰"), find(L4, "称重跷跷板")
_half = _mover["w"] / 2
_left = right_vertex(_album, OS)[0] + _half + 4
_right = _seesaw["x"] + METRICS["Seesaw.Left"] * OS - 20 - _half
_mover["from"] = [r1(_left), _mover["from"][1]]
_mover["to"] = [r1(_right), _mover["to"][1]]
_mover["pause"] = 1.2
print("音乐关03 出生点旁的方块（自动测试用）：", [F5(v) for v in (300, 362, 424, 486)])

def dump(path, d):
    # 物件一行一个，好读好改
    lines = ["{"]
    keys = list(d.keys())
    for i, k in enumerate(keys):
        comma = "," if i < len(keys) - 1 else ""
        if k == "objects":
            lines.append('\t"objects": [')
            for j, ob in enumerate(d[k]):
                lines.append("\t\t" + json.dumps(ob, ensure_ascii=False) + ("," if j < len(d[k]) - 1 else ""))
            lines.append("\t]" + comma)
        elif isinstance(d[k], dict):
            lines.append('\t"%s": %s%s' % (k, json.dumps(d[k], ensure_ascii=False), comma))
        else:
            lines.append('\t"%s": %s%s' % (k, json.dumps(d[k], ensure_ascii=False), comma))
    lines.append("}")
    open(path, "w", encoding="utf-8", newline="\n").write("\n".join(lines) + "\n")

dump(os.path.join(os.path.dirname(__file__), "..", "Content", "Greybox", "Level4_Layout.json"), L4)
dump(os.path.join(os.path.dirname(__file__), "..", "Content", "Greybox", "Level5_Layout.json"), L5)
print("ok")
