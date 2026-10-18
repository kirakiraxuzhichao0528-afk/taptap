"""准备关卡2「录音机」的物件图：去杂点、拆分跷跷板、从图形上量出碰撞需要的尺寸。

用法（在项目根目录）：
    python Tools/prepare_level2.py

输出：
    art/关卡2切图/*.png              处理后的物件图
    Content/Art/LevelArt_L2.json    量出来的尺寸（生成文件，请勿手改）。单位：像素 = 关卡单位；
                                    「相对」位置以图片底边中心为原点、Y 向上（另有说明的除外）
    Content/Art/ArtManifest.json    更新其中 key 以 "L2." 开头的条目

之后运行 Tools/import_art.py 导入。依赖：pip install pillow numpy scipy
素材来源：物件用 art/第二关png导出（10-07，专辑 / 海报是正着画的，完好的电线只有这一版）；
         收集物、背景用 art/UI导出/第二关_2（10-12）；门票用 art/第二关更新素材/更小的门票.png（10-15，由 art/第二关更新素材.zip 解压）。
"""
import json
import math
import os

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "art", "第二关png导出")
UI2 = os.path.join(ROOT, "art", "UI导出", "第二关_2")
UPDATE = os.path.join(ROOT, "art", "第二关更新素材")
# 10-18 美术迭代（决策 R22～R26）：播放器1 / 2、大号换新图；新增收集物「摇滚尖刺手环」、两扇窗户、地板、五线谱滑索
NEW = os.path.join(ROOT, "art", "第二关png导出 1018")
OUT = os.path.join(ROOT, "art", "关卡2切图")
METRICS_OUT = os.path.join(ROOT, "Content", "Art", "LevelArt_L2.json")
MANIFEST = os.path.join(ROOT, "Content", "Art", "ArtManifest.json")

ALPHA_MIN = 16
MIN_AREA = 40
entries, metrics = [], {}


def load(path):
    return Image.open(path).convert("RGBA")


def clean(img, keep=None):
    a = np.array(img)[:, :, 3] > ALPHA_MIN
    labels, n = ndimage.label(a)
    sizes = ndimage.sum(a, labels, range(1, n + 1)) if n else []
    ids = [i + 1 for i in np.argsort(-np.asarray(sizes)) if sizes[i] >= MIN_AREA]
    if keep:
        ids = ids[:keep]
    good = np.isin(labels, ids)
    ys, xs = np.nonzero(good)
    arr = np.array(img)
    arr[~good] = (0, 0, 0, 0)
    return Image.fromarray(arr[ys.min():ys.max() + 1, xs.min():xs.max() + 1])


def save(img, name):
    os.makedirs(OUT, exist_ok=True)
    img.save(os.path.join(OUT, name + ".png"))
    entries.append({"key": "L2." + name, "source": f"art/关卡2切图/{name}.png", "asset": f"/Game/Art/Level2/T_L2_{name}"})
    metrics[f"{name}.W"], metrics[f"{name}.H"] = img.size
    return np.array(img)[:, :, 3] > ALPHA_MIN


def body_top(mask, ratio, run=20):
    """机身顶面离图片底边的高度：从这一行往下连续 run 行，宽度都超过最宽处 ratio 倍（提手、天线只有几行宽）。"""
    wide = mask.sum(axis=1) >= mask.sum(axis=1).max() * ratio
    for row in range(len(wide) - run):
        if wide[row:row + run].all():
            return mask.shape[0] - row
    return mask.shape[0]


def main():
    # ---- 直接使用的物件 ----
    for src, name in (("平台.png", "Platform"), ("门.png", "Door"), ("钥匙.png", "Key"),
                      ("电源线1.png", "Cord"), ("电源线2.png", "CordCut"), ("专辑1.png", "Album"), ("海报.png", "Poster")):
        save(clean(load(os.path.join(SRC, src))), name)
    for src, name in (("门票.png", "Ticket"), ("拨片.png", "Pick"), ("乐队徽章.png", "Guitar")):  # 图层「乐队徽章」画的是小吉他（B1）
        path = os.path.join(UI2, "收集物", src)
        if name == "Ticket" and os.path.isfile(os.path.join(UPDATE, "更小的门票.png")):
            path = os.path.join(UPDATE, "更小的门票.png")  # 10-15 美术换了一张更小的门票
        save(clean(load(path)), name)

    # ---- 播放器1：机身顶面、斜的天线（底端 / 顶端，相对图片底边中心） ----
    # 摇滚尖刺手环（决策 R24）：效果图里三个叠在地板上，当地面装饰。拼成一堆：后面一个高一点，前面左右各一个
    band = clean(load(os.path.join(NEW, "摇滚尖刺手环.png")))
    save(band, "Band")
    pile = Image.new("RGBA", (240, 112), (0, 0, 0, 0))
    for dx, dy, ang in ((70, 2, 4.0), (6, 44, -9.0), (138, 48, 8.0)):
        r = band.rotate(ang, resample=Image.BICUBIC, expand=True)
        pile.alpha_composite(r, (dx, dy))
    save(clean(pile), "BandPile")
    # 背景装饰：两扇窗户、地板（地板 + 上沿的横条，左右能接着铺）、五线谱滑索（波浪五线谱 + 飘着的音符 + 高音谱号把手）
    for src, name in (("窗户1.png", "Window1"), ("窗户2.png", "Window2"), ("五线谱滑索/音符.png", "Clef"), ("五线谱滑索/装饰用音符.png", "StaffNotes")):
        save(clean(load(os.path.join(NEW, src))), name)
    for src, name in (("地面/地板.png", "Floor"), ("地面/横条装饰.png", "FloorStrip"), ("五线谱滑索/五线谱.png", "StaffWave")):
        save(load(os.path.join(NEW, src)), name)  # 要左右接着铺，不裁边

    m = save(clean(load(os.path.join(NEW, "播放器1.png"))), "Speaker1")
    h, w = m.shape
    top = body_top(m, 0.6)
    metrics["Speaker1.BodyTop"] = top
    above = m[: h - top - 30]                       # 提手以上只剩天线
    labels, n = ndimage.label(above)
    sizes = ndimage.sum(above, labels, range(1, n + 1))
    ys, xs = np.nonzero(labels == int(np.argmax(sizes)) + 1)
    tip_i, bot_i = int(np.argmin(ys)), int(np.argmax(ys))
    metrics["Speaker1.AntennaTopX"] = round(float(xs[tip_i]) - w / 2.0, 1)
    metrics["Speaker1.AntennaTopZ"] = h - int(ys[tip_i])
    # 天线底端：顺着天线的方向一直延伸到机身顶面
    x_b, y_b = float(xs[bot_i]), float(ys[bot_i])
    x_t, y_t = float(xs[tip_i]), float(ys[tip_i])
    t = ((h - top) - y_t) / max(y_b - y_t, 1.0)
    metrics["Speaker1.AntennaBottomX"] = round(x_t + (x_b - x_t) * t - w / 2.0, 1)
    metrics["Speaker1.AntennaBottomZ"] = top

    # ---- 播放器2：机身顶面、黄色按钮（开关） ----
    m = save(clean(load(os.path.join(NEW, "播放器2.png"))), "Speaker2")
    h, w = m.shape
    metrics["Speaker2.BodyTop"] = body_top(m, 0.85)
    arr = np.array(load(os.path.join(OUT, "Speaker2.png"))).astype(int)
    yellow = (arr[:, :, 0] > 200) & (arr[:, :, 1] > 180) & (arr[:, :, 2] < 140) & (arr[:, :, 3] > 200)
    ys, xs = np.nonzero(yellow)
    metrics["Speaker2.SwitchX"] = round((xs.min() + xs.max() + 1) / 2.0 - w / 2.0, 1)
    metrics["Speaker2.SwitchW"] = int(xs.max() - xs.min() + 1)
    metrics["Speaker2.SwitchTop"] = h - int(ys.min())

    # ---- 跷跷板：图里有两块不相连的部分——「板 + 小刀」和三角支点。板是斜的，量出倾斜角，显示时由程序转正 ----
    img = load(os.path.join(SRC, "跷跷板.png"))
    a = np.array(img)[:, :, 3] > ALPHA_MIN
    labels, n = ndimage.label(a)
    sizes = ndimage.sum(a, labels, range(1, n + 1))
    order = [int(i) + 1 for i in np.argsort(-sizes)[:2]]
    spans = [np.ptp(np.nonzero(labels == i)[1]) for i in order]
    plank_id, pivot_id = (order[0], order[1]) if spans[0] >= spans[1] else (order[1], order[0])
    full = np.array(img)

    def part(label_id):
        ys, xs = np.nonzero(labels == label_id)
        arr = full.copy()
        arr[labels != label_id] = (0, 0, 0, 0)
        return Image.fromarray(arr[ys.min():ys.max() + 1, xs.min():xs.max() + 1]), int(xs.min()), int(ys.min()), xs, ys

    plank_img, px0, py0, pxs, pys = part(plank_id)
    pivot_img, vx0, vy0, vxs, vys = part(pivot_id)
    save(plank_img, "SeesawPlank")
    save(pivot_img, "SeesawPivot")
    # 板的方向：像素的主轴（Y 向上，逆时针为正）
    pts = np.stack([pxs.astype(float), -pys.astype(float)], axis=1)
    c = pts.mean(axis=0)
    _, _, vt = np.linalg.svd(pts - c, full_matrices=False)
    d = vt[0] if vt[0][0] > 0 else -vt[0]
    angle = math.degrees(math.atan2(d[1], d[0]))
    # 转动中心 = 支点的尖（支点最上面的像素）
    apex_i = int(np.argmin(vys))
    apex = np.array([float(vxs[apex_i]), -float(vys[apex_i])])
    s = (pts - apex) @ d
    # 板图片中心相对转动中心的位置（Y 向上）、板沿方向的两端
    plank_center = np.array([px0 + plank_img.size[0] / 2.0, -(py0 + plank_img.size[1] / 2.0)])
    metrics["Seesaw.Angle"] = round(angle, 2)
    metrics["Seesaw.PlankCenterX"] = round(float(plank_center[0] - apex[0]), 1)
    metrics["Seesaw.PlankCenterY"] = round(float(plank_center[1] - apex[1]), 1)
    metrics["Seesaw.Left"] = round(float(s.min()), 1)      # 左端（小刀尖）离转动中心的距离（负数）
    metrics["Seesaw.Right"] = round(float(s.max()), 1)
    # 板的厚度：垂直方向的分布（取 90% 的像素）
    perp = (pts - apex) @ np.array([-d[1], d[0]])
    metrics["Seesaw.Thick"] = round(float(np.percentile(perp, 95) - np.percentile(perp, 5)), 1)
    metrics["Seesaw.PivotHeight"] = int(vys.max() - vys.min() + 1)
    metrics["Seesaw.PivotApexX"] = round(float(vxs[apex_i] - vx0) - pivot_img.size[0] / 2.0, 1)

    # ---- 大号：喇叭口（最上面的 100 行里最宽那一行）的左右范围，相对图片底边中心 ----
    m = save(clean(load(os.path.join(NEW, "大号新.png"))), "Tuba")
    # 左下角细管的管口（出口，决策 T25 / R24）：最左边一列的中间，相对底边中心
    cols = np.nonzero(m.any(axis=0))[0]
    lx = int(cols.min())
    ys = np.nonzero(m[:, lx:lx + 6].any(axis=1))[0]
    metrics["Tuba.MouthX"] = round(float(lx) - m.shape[1] / 2.0, 1)
    metrics["Tuba.MouthZ"] = round(m.shape[0] - (ys.min() + ys.max()) / 2.0, 1)
    h, w = m.shape
    widths = m[:100].sum(axis=1)
    row = int(np.argmax(widths))
    xs = np.nonzero(m[row])[0]
    metrics["Tuba.BellLeft"] = round(float(xs.min()) - w / 2.0, 1)
    metrics["Tuba.BellRight"] = round(float(xs.max() + 1) - w / 2.0, 1)
    metrics["Tuba.BellZ"] = h - row                        # 喇叭口（能站的面）离底边的高度
    # 喇叭口的斜边：每一列最上面的像素连成的线，取最左一列和最高的一列为两端（相对底边中心，Y 向上）
    # 只看上半截：新图（10-18）左下角的细管口比喇叭口还靠左
    tops = [(x, int(np.nonzero(m[:, x])[0].min())) for x in range(w) if m[:, x].any()]
    tops = [t for t in tops if t[1] < h * 0.45]
    lx, ly = tops[0]
    rx, ry = min(tops, key=lambda t: t[1])
    metrics["Tuba.LipLeftX"] = round(float(lx) - w / 2.0, 1)
    metrics["Tuba.LipLeftZ"] = h - ly
    metrics["Tuba.LipRightX"] = round(float(rx) - w / 2.0, 1)
    metrics["Tuba.LipRightZ"] = h - ry
    # 管身碰撞（相对底边中心）：下半截（0～SplitZ）只到大圈的左边，左下角卷起来的细管外面空着当出口；
    # 上半截（SplitZ～喇叭口）是大圈 + 喇叭管。看 10-18 新图的轮廓定的
    metrics["Tuba.SplitZ"] = round(h * 0.27, 1)
    metrics["Tuba.LowLeft"], metrics["Tuba.LowRight"] = round(-w * 0.14, 1), round(w * 0.48, 1)
    metrics["Tuba.UpLeft"], metrics["Tuba.UpRight"] = round(-w * 0.27, 1), round(w * 0.44, 1)

    # ---- 开窗大号（决策 R23）：管身上开了个带栏杆的小窗，里面放着奖励；拿走后换成空栏杆 ----
    # 窗户图层在 PSD 里是「底色」（栏杆 + 星星）透视变形后贴上去的。空窗 = 同样的透视贴「栏杆」，四个角是拿「底色」对 PSD 图层拟合出来的
    win_dir = os.path.join(NEW, "开窗大号")
    tuba_src = load(os.path.join(NEW, "大号新.png"))
    with_star = load(os.path.join(win_dir, "窗户_带星星.png"))
    x0, y0, x1, y1 = with_star.getbbox()
    corners = [(-0.5, 12.75), (30.5, 1.0), (47.0, 41.0), (16.25, 53.0)]   # 窗户在 (215, 219) 起的 47x54 里的四个角
    src_c = [(0, 0), (38, 0), (38, 50), (0, 50)]
    A, B = [], []
    for (x, y), (u, v) in zip(corners, src_c):
        A += [[x, y, 1, 0, 0, 0, -u * x, -u * y], [0, 0, 0, x, y, 1, -v * x, -v * y]]
        B += [u, v]
    coeffs = tuple(np.linalg.solve(np.array(A, float), np.array(B, float)))
    bars = load(os.path.join(win_dir, "栏杆.png")).transform((x1 - x0, y1 - y0), Image.PERSPECTIVE, coeffs, Image.BICUBIC)
    bars_arr = np.array(bars)
    bars_arr[:, :, 3] = np.array(with_star.crop((x0, y0, x1, y1)))[:, :, 3]   # 边缘跟 PSD 图层一样
    empty = Image.new("RGBA", tuba_src.size, (0, 0, 0, 0))
    empty.paste(Image.fromarray(bars_arr), (x0, y0))
    for img, name in ((with_star, "TubaWin"), (empty, "TubaWinEmpty")):
        t = tuba_src.copy()
        t.alpha_composite(img)
        save(clean(t), name)
    # 窗户中心（奖励的位置，拿到时在这里冒星星），相对底边中心
    metrics["TubaWin.WindowX"] = round((x0 + x1) / 2.0 - tuba_src.size[0] / 2.0, 1)
    metrics["TubaWin.WindowZ"] = round(tuba_src.size[1] - (y0 + y1) / 2.0, 1)

    # ---- 背景：底色 + 上下两块音符图案（按第二关_2 稿的位置拼成 1920x1080） ----
    layout = json.load(open(os.path.join(UI2, "layout.json"), encoding="utf-8"))
    bg = Image.new("RGBA", (1920, 1080), (0, 0, 0, 0))
    for layer in ("背景图/图层 47", "背景图/图案填充 1_2", "背景图/图案填充 1"):
        l, t = layout[layer]["bbox"][:2]
        bg.alpha_composite(load(os.path.join(UI2, layer + ".png")), (max(l, 0), max(t, 0)))
    save(bg, "Background")

    with open(METRICS_OUT, "w", encoding="utf-8") as f:
        json.dump({"_comment": "由 Tools/prepare_level2.py 从关卡2 美术图量出，请勿手改。单位：像素 = 关卡单位；相对位置以图片底边中心为原点、Y 向上（跷跷板以支点的尖为原点）。", "metrics": metrics}, f, ensure_ascii=False, indent=1)
    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    keys = {e["key"] for e in entries}
    manifest["textures"] = [e for e in manifest.get("textures", []) if e["key"] not in keys] + entries
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent="\t")

    print(f"物件图 {len(entries)} 张 → art/关卡2切图；尺寸 → Content/Art/LevelArt_L2.json")
    for k, v in metrics.items():
        print(f"  {k} = {v}")


if __name__ == "__main__":
    main()
