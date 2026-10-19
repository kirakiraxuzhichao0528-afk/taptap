# 套圈关03（关卡 7）的初始布局：从负责人 10-17 发来的草图量出的坐标换算成 Content/Greybox/Level7_Layout.json。
# 注意：会覆盖这个文件（包括之后手调的数值）。只在草图大改、要重新生成时用；平时直接改 JSON。
# 草图：art/聚光灯游戏设计文档/图片和附件/1017_r3_overview.png（2576x115）。草图的上下边 = 可玩区的上下边，
# 「玩家出生点」灰框 = 主角大小：横向 1 像素 = 7.12、竖向 1 像素 = 6.6 关卡单位（竖向稍微压一点，平台头顶留出起跳空间）。
# 用法：py -3 -I Tools/prepare_ring03_layout.py   详见 Docs/系统设计/2D关卡-套圈关03.md
import json, collections, os, math

SX = 7.12; SZ = 6.6
X0 = 3; FLOOR = 113
gx = lambda x: round((x - X0) * SX, 1)
gz = lambda y: round((FLOOR - y) * SZ, 1)
r1 = lambda v: round(v, 1)
O = collections.OrderedDict

PLAT_H = 14          # 关卡1 平台图 22 × objectScale 0.65
TUBE_IN = 112        # 玻璃管里面的高 / 宽：状态 3（分裂 2 块，高 100、宽 90）进得去，状态 4（128）进不去
TUBE_WALL = 16

def plat(label, x0, x1, top, raw=False):
    if not raw:
        x0, x1, top = gx(x0), gx(x1), gz(top)
    return O(type="Platform", label=label, x=r1((x0 + x1) / 2), z=r1(top - PLAT_H / 2), w=r1(x1 - x0), h=PLAT_H)

def mover(label, a, b, w=200, speed=110, phase=0.0):
    o = O([("type", "Mover"), ("label", label), ("art", "L1.Platform"), ("w", w), ("h", PLAT_H), ("from", [r1(a[0]), r1(a[1])]), ("to", [r1(b[0]), r1(b[1])]), ("speed", speed), ("pause", 0.3)])
    if phase:
        o["phase"] = phase
    return o

def coins(points, step):  # 折线上每隔 step 一颗（单颗用 type "Coin"）
    return O(type="CoinLine", points=[[r1(x), r1(z)] for x, z in points], step=step)

def arc(x0, x1, base, height, n=9):
    return [(x0 + (x1 - x0) * i / (n - 1), base + height * math.sin(math.pi * i / (n - 1))) for i in range(n)]

def star(label, x, z):
    return O(type="Star", label=label, x=r1(x), z=r1(z))

# ---------------- 玻璃管：按中线（直角折线）算出里面的空间和管壁 ----------------
def tube(center_path, inner=TUBE_IN, wall=TUBE_WALL, cell=4):
    h = inner / 2
    rooms = []
    n = len(center_path) - 1
    for k, ((ax, az), (bx, bz)) in enumerate(zip(center_path, center_path[1:])):
        x0, x1 = min(ax, bx) - h, max(ax, bx) + h
        z0, z1 = min(az, bz) - h, max(az, bz) + h
        # 两头的开口：第一段 / 最后一段在端点处截断（不往外多伸半个管宽），端点外面不加墙
        for (px, pz), first in (((ax, az), k == 0), ((bx, bz), k == n - 1)):
            if not first:
                continue
            if az == bz:
                if px == min(ax, bx): x0 = px
                else: x1 = px
            else:
                if pz == min(az, bz): z0 = pz
                else: z1 = pz
        rooms.append((x0, z0, x1, z1))
    # 两头开口：起点、终点沿管子方向不加管壁
    (sx, sz), (sx2, sz2) = center_path[0], center_path[1]
    (ex, ez), (ex2, ez2) = center_path[-1], center_path[-2]
    def open_end(px, pz, qx, qz):
        # 端点外侧（离开管子的方向）留出一块不加墙的地方
        dx, dz = (px - qx), (pz - qz)
        L = max(abs(dx), abs(dz))
        dx, dz = dx / L, dz / L
        if dx:
            return (px if dx > 0 else px - wall - 4, pz - h, px + wall + 4 if dx > 0 else px, pz + h)
        return (px - h, pz if dz > 0 else pz - wall - 4, px + h, pz + wall + 4 if dz > 0 else pz)
    holes = [open_end(sx, sz, sx2, sz2), open_end(ex, ez, ex2, ez2)]
    x_lo = min(r[0] for r in rooms) - wall; x_hi = max(r[2] for r in rooms) + wall
    z_lo = min(r[1] for r in rooms) - wall; z_hi = max(r[3] for r in rooms) + wall
    nx = int(math.ceil((x_hi - x_lo) / cell)); nz = int(math.ceil((z_hi - z_lo) / cell))
    def inside(rs, x, z, pad=0.0):
        return any(r[0] - pad <= x <= r[2] + pad and r[1] - pad <= z <= r[3] + pad for r in rs)
    grid = [[False] * nx for _ in range(nz)]
    for j in range(nz):
        z = z_lo + (j + 0.5) * cell
        for i in range(nx):
            x = x_lo + (i + 0.5) * cell
            grid[j][i] = (not inside(rooms, x, z)) and inside(rooms, x, z, wall) and not inside(holes, x, z)
    # 合并成矩形：先按行合并，再把上下相同的行合并
    runs = {}
    for j in range(nz):
        i = 0
        while i < nx:
            if grid[j][i]:
                k = i
                while k < nx and grid[j][k]:
                    k += 1
                runs.setdefault((i, k), []).append(j)
                i = k
            else:
                i += 1
    walls = []
    for (i, k), js in runs.items():
        js.sort()
        start = prev = js[0]
        for j in js[1:] + [None]:
            if j is not None and j == prev + 1:
                prev = j
                continue
            walls.append([r1(x_lo + i * cell), r1(z_lo + start * cell), r1(x_lo + k * cell), r1(z_lo + (prev + 1) * cell)])
            if j is not None:
                start = prev = j
    return [[r1(v) for v in r] for r in rooms], walls

o = []
# ---------------- 出生点 → 尖刺上的移动平台（奖励1）→ 台阶 ----------------
o.append(O(type="Spawn", x=gx(23), z=gz(36)))
o.append(plat("出生平台", 7, 47, 36))
o.append(plat("平台（右边）", 77, 110, 52))
o.append(plat("平台（下面）", 45, 78, 79))
o.append(O(type="Coin", x=gx(93), z=gz(52) + 40))
o.append(O(type="Coin", x=gx(61), z=gz(79) + 40))
o.append(O([("type", "Spikes"), ("label", "尖刺（碰到回出生点）"), ("x0", gx(148)), ("x1", gx(232)), ("h", 46)]))
# 草图里移动平台的左端离旁边的平台约 213、跳不过去：轨道左端挪到离平台 120
M1_LEFT = gx(110) + 120
o.append(mover("移动平台（尖刺上面，左右移动）", (M1_LEFT + 100, gz(84) - 7), (gx(235) - 100, gz(84) - 7), w=200, speed=120))
o.append(star("奖励1（站在移动平台上跳起来拿）", gx(183), gz(84) + 160))
o.append(plat("台阶1", 248, 266, 68))
o.append(plat("台阶2", 277, 294, 52))
o.append(plat("台阶3（从这里去挂滑轨）", 306, 323, 37))
# ---------------- 滑轨 → 圆环1 一路推到珊瑚1 ----------------
# 可玩区顶在 783：滑轨靠近顶、绳子短，挂着的满身体脚底约 456，正好在圆环1 的平台（435）上方。
# 10-18 换成带鱼滑索：原来 765 时鱼只露出一条，往下挪 35，整条鱼连背鳍露出来；圆环1 这一串跟着下移 35（决策 L27）
RAIL = 730; ROPE = 40
o.append(O([("type", "Staff"), ("label", "滑轨（带鱼滑索 + 挂钩，决策 L27）"), ("art", "zip"), ("bob", "hook"), ("grabHint", "抓住挂钩了！一直按着空格，滑到头松开就放手"), ("path", [[gx(345), RAIL], [gx(510), RAIL]]), ("rope", ROPE), ("amplitude", 25), ("period", 2.0),
            ("speed", 200), ("release", [1.0, 200]), ("grab", 26), ("artCenter", [r1((gx(338) + gx(500)) / 2), RAIL + 6]), ("artWidth", r1(gx(500) - gx(338)))]))
# 圆环1 这一串比草图低约 105～155（挂在滑轨上的人到不了更高的地方）
R1_TOP = 435
o.append(plat("圆环1 的平台", gx(506), gx(529), R1_TOP, raw=True))
o.append(O(type="Ring", label="圆环1", x=gx(521), z=R1_TOP + 40))
o.append(plat("推圆环的平台A", gx(541), gx(565), R1_TOP - 125, raw=True))
o.append(plat("推圆环的平台B", gx(584), gx(607), R1_TOP - 125, raw=True))
# 平台C 保持 285（不跟着下移）：再低的话到后面的小平台（400）跳不上去
o.append(plat("推圆环的平台C（推下去套珊瑚1）", gx(621), gx(644), 285, raw=True))
o.append(O(type="Coin", x=gx(551), z=R1_TOP - 125 + 40))
CORAL_S = 1.26           # 尖在 317
o.append(O(type="Stick", label="珊瑚1", x=gx(649), z=0, scale=0.95))   # 尖在 239，比推圆环的平台C（285）低
o.append(O(type="Stick", label="珊瑚2（按钮正下方）", x=gx(678), z=0, scale=CORAL_S))
o.append(O(type="Stick", label="珊瑚3", x=gx(704), z=0, scale=CORAL_S))
# ---------------- 顶上的按钮（圆环2）+ 左右浮动的平台 ----------------
o.append(plat("小平台（去左右浮动的平台）", gx(652), gx(667), 400, raw=True))
# 浮动平台的轨道从小平台的右边开始（不从小平台头顶上经过），往右经过按钮下面
m = mover("左右浮动的平台（按钮下面）", (gx(667) + 72, 500 - 7), (gx(711) - 70, 500 - 7), w=140, speed=110)
m["ringPass"] = True   # 按钮放下的圆环穿过这块平台（不然常常落在人脚下的平台上被带走）
o.append(m)
o.append(O([("type", "CeilingButton"), ("label", "顶上的按钮（跳起来顶一下）"), ("x", gx(678)), ("z", 735), ("delay", 1.2), ("ringLabel", "圆环2")]))
# ---------------- 圆环3 + 上下浮动的平台 ----------------
# 草图里上下浮动的平台画在圆环3 平台的左下；那样圆环推下去会落在浮动平台上，挪到右边当上去的电梯（见设计文档）
R3_LEFT = gx(704) + 100
o.append(plat("圆环3 的平台", R3_LEFT, R3_LEFT + 175, 500, raw=True))
o.append(O(type="Ring", label="圆环3", x=r1(R3_LEFT + 60), z=540))
o.append(mover("上下浮动的平台1（小）", (R3_LEFT + 175 + 95, 80), (R3_LEFT + 175 + 95, 430), w=150, speed=90))
# ---------------- 小星星、奖励2、地上的星星 ----------------
o.append(plat("平台a", 779, 804, 57))
o.append(plat("平台b", 838, 864, 57))
o.append(plat("平台c", 892, 919, 57))
o.append(coins(arc(gx(800), gx(846), gz(57) + 60, 120), 40))
o.append(coins(arc(gx(858), gx(905), gz(57) + 60, 120), 40))
o.append(plat("平台d", 934, 960, 73))
o.append(plat("平台e（奖励2）", 981, 1008, 87))
o.append(star("奖励2", gx(997), gz(87) + 50))
o.append(coins([(gx(1036), 70), (gx(1254), 70)], 48))
zig = [(gx(1275) + i * 240, 210 if i % 2 == 0 else 70) for i in range(8)]
o.append(coins(zig, 46))
o.append(coins([(x, z + 55) for x, z in zig], 46))
# ---------------- 上下浮动的平台2 → 玻璃管 ----------------
o.append(mover("上下浮动的平台2", (r1((gx(1531) + gx(1564)) / 2), 30), (r1((gx(1531) + gx(1564)) / 2), 520), w=200, speed=100))
o.append(plat("平台f", 1577, 1616, 32))
T_FLOOR_A = 545
o.append(plat("玻璃管口的平台", gx(1645), gx(1676) + 4, T_FLOOR_A, raw=True))
h = TUBE_IN / 2
xa0 = gx(1676); xa1 = gx(1846); xb1 = gx(1961); xc1 = gx(2064); xd1 = gx(2164)
za = T_FLOOR_A + h; zb = 257 + h; zc = 40 + h; zd = 607 + h
path = [(xa0, za), (xa1, za), (xa1, zb), (xb1, zb), (xb1, zc), (xc1, zc), (xc1, zd), (xd1, zd)]
rooms, walls = tube(path)
o.append(O([("type", "GlassTube"), ("label", "玻璃管（分裂 2 块钻进去）"), ("outer", TUBE_IN + 2 * TUBE_WALL), ("path", [[r1(x), r1(z)] for x, z in path]), ("rooms", rooms), ("walls", walls)]))
o.append(coins([(xa1 + 110, zb - 20), (xb1 - 110, zb - 20)], 46))
# 开关在竖管左边一点（贴着竖管底），喷水口在竖管底：人先走进竖管，再往旁边的开关上放一块粘土（同关卡1 的按钮 + 喷气口，决策 L11）
o.append(O([("type", "Pump"), ("id", "TubeFlow"), ("label", "竖管底的喷水口"), ("x", r1(xc1)), ("z", 40), ("top", r1(zd + 10))]))
o.append(O([("type", "PumpButton"), ("label", "开关（放一块粘土出水流）"), ("x", r1(xc1 - h - 62)), ("z", 40), ("pumps", ["TubeFlow"])]))
o.append(coins([(xc1 + 130, zd - 20), (xd1 - 40, zd - 20)], 46))
# ---------------- 奖励3 → 出口 ----------------
o.append(plat("玻璃管出口的平台（奖励3）", xd1 - 4, gx(2208), 600, raw=True))
o.append(star("奖励3", gx(2188), 600 + 45))       # 分裂到最小（高 60）也碰得到
o.append(plat("平台g", 2216, 2254, 47))
o.append(plat("平台h", 2272, 2310, 68))
o.append(mover("左右浮动的平台（出口前）", (gx(2327) + 100, gz(79) - 7), (gx(2396) - 100, gz(79) - 7), w=200, speed=110))
o.append(mover("上下浮动的平台3", (r1((gx(2412) + gx(2434)) / 2), gz(98)), (r1((gx(2412) + gx(2434)) / 2), gz(45)), w=150, speed=90))
o.append(plat("平台i", 2448, 2486, 32))
o.append(O([("type", "Exit"), ("label", "出口（三个奖励 + 三个圆环后出现）"), ("x", r1((gx(2509) + gx(2547)) / 2)), ("z", gz(43)), ("rise", 120), ("needStars", True),
            ("openMessage", "三个奖励和三个圆环都完成了！出口升起来了")]))

L = O()
L["_comment"] = "套圈关03（关卡 7）灰盒布局：卷轴关卡，沿用关卡1 的游戏机外壳和环境，本关没有水。由 Tools/prepare_ring03_layout.py 按草图 1017_r3_overview.png 生成（横向 1 像素 = 7.12，竖向 6.6），之后可以直接手改；Platform 的 z 是中心。改完按 F5 重载。设计见 Docs/系统设计/2D关卡-套圈关03.md（决策 K11～K18）。"
L["background"] = "L1.Background"
L["backdrop"] = "Art/Backdrop_Sea.json"      # 分层背景（决策 L24）
L["frameDecor"] = "Art/FrameDecor_Sea.json"  # 外壳装饰（决策 L25）
L["levelArtOverride"] = O([("_comment", "长条加长到 200（ClayBar.H 250 × clayScale 0.8）：推圆环的三个缺口约 120～150，太长的长条两头会插进平台"), ("ClayBar.W", 15), ("ClayBar.H", 250)])
L["mission"] = O(title="本关：套圈机03！", items=[O(line1="将三枚圆环套进", line2="珊瑚里 {count}", counter="rings"), O(line1="收集全部奖励", line2="{count}", counter="stars")], footer="加油口牙 |^o^)/*~")
L["tuning"] = O([("objectScale", 0.65), ("clayScale", 0.8), ("underwater", False), ("ringFloorReset", True), ("levelLength", r1(gx(2576))),
                 ("jumpBase", 620), ("jumpPerSplit", 40), ("placeRange", 380), ("clayGravity", 1400), ("clayDamping", 0.5),
                 ("ringGravity", 1400), ("ringDamping", 0.3), ("pegCatch", 40), ("flowSpeed", 320), ("pierceSpeed", 90)])
L["objects"] = o
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Greybox", "Level7_Layout.json")
with open(out, "w", encoding="utf-8", newline="\n") as f:
    json.dump(L, f, ensure_ascii=False, indent=1)
    f.write("\n")
print("wrote", os.path.normpath(out), len(o), "objects;", len(rooms), "tube rooms,", len(walls), "tube walls")
