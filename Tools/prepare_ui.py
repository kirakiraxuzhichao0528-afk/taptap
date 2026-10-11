"""从 UI 稿的导出图（art/UI导出）准备 HUD 用的切图和布局数据。

用法（在项目根目录）：
    python Tools/prepare_ui.py

输出：
    art/UI切图/*.png             HUD 用到的每一张图（已去掉杂点、按内容裁剪）
    Content/Art/UILayout.json    每个 HUD 元素在 1920x1080 画面中的位置、轮盘每格相对圆心的位置等
    Content/Art/ArtManifest.json 自动更新其中 key 以 "UI." 开头的条目（其他条目不动）

之后运行 Tools/import_art.py 把图导入成 UE 贴图。
美术更新 UI 稿后的流程：export_psd.py 重新导出 → 本脚本 → import_art.py。
依赖：pip install pillow numpy scipy
"""
import json
import math
import os

import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXPORT = os.path.join(ROOT, "art", "UI导出")
OUT_DIR = os.path.join(ROOT, "art", "UI切图")
LAYOUT_OUT = os.path.join(ROOT, "Content", "Art", "UILayout.json")
MANIFEST = os.path.join(ROOT, "Content", "Art", "ArtManifest.json")

LEVEL_UI = "关卡1"          # HUD 位置以关卡1 UI 稿为准
PARTS = "2d房间ui部分拆分"   # UI 零件拆分图

ALPHA_MIN = 16      # 低于这个透明度的像素视为杂点
MIN_AREA = 40       # 小于这个面积的连通块视为杂点

manifest_entries = []


def load_layout(name):
    with open(os.path.join(EXPORT, name, "layout.json"), encoding="utf-8") as f:
        return json.load(f)


def open_layer(psd, layer):
    return Image.open(os.path.join(EXPORT, psd, layer + ".png")).convert("RGBA")


def clean(img, keep=None):
    """去掉杂点并按内容裁剪。返回 (裁剪后的图, 左上角在原图中的偏移)。
    keep=N 时只保留面积最大的 N 个连通块。"""
    a = np.array(img)[:, :, 3]
    mask = a > ALPHA_MIN
    labels, n = ndimage.label(mask)
    if n == 0:
        return img, (0, 0)
    sizes = ndimage.sum(mask, labels, range(1, n + 1))
    order = np.argsort(-sizes)
    ids = [i + 1 for i in order if sizes[i] >= MIN_AREA]
    if keep:
        ids = ids[:keep]
    good = np.isin(labels, ids)
    ys, xs = np.nonzero(good)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    arr = np.array(img)
    arr[~good] = (0, 0, 0, 0)
    return Image.fromarray(arr[y0:y1, x0:x1]), (int(x0), int(y0))


def save(img, name, key):
    os.makedirs(OUT_DIR, exist_ok=True)
    img.save(os.path.join(OUT_DIR, name + ".png"))
    asset = "/Game/Art/UI/T_UI_" + name
    manifest_entries.append({"key": key, "source": f"art/UI切图/{name}.png", "asset": asset})
    return img.size


def element(layout, psd, layer, name, key):
    """导出一个 UI 稿图层，返回它在画面中的矩形 [l, t, r, b]。"""
    img, (ox, oy) = clean(open_layer(psd, layer))
    w, h = save(img, name, key)
    l, t = layout[layer]["bbox"][:2]
    return [l + ox, t + oy, l + ox + w, t + oy + h]


def split_columns(img):
    """按透明的竖缝把一排格子切开，返回每格的 (x0, x1)。"""
    a = np.array(img)[:, :, 3] > ALPHA_MIN
    cols = a.any(axis=0)
    spans, start = [], None
    for x, on in enumerate(cols):
        if on and start is None:
            start = x
        if not on and start is not None:
            spans.append((start, x))
            start = None
    if start is not None:
        spans.append((start, len(cols)))
    return spans


def fit_circle(points):
    """最小二乘拟合圆心（Kasa 法）。"""
    p = np.asarray(points, dtype=float)
    A = np.c_[2 * p[:, 0], 2 * p[:, 1], np.ones(len(p))]
    b = (p ** 2).sum(axis=1)
    cx, cy, _ = np.linalg.lstsq(A, b, rcond=None)[0]
    return cx, cy


def wheel(layout, plates_layer, prefix, key_prefix, icons_layer=None):
    """把一整张轮盘图拆成 4 格，按角度排成 长条 / 方块 / 三角 / ×。
    icons_layer：图标单独放在另一个图层时（如「黏土-选中」），按位置把每个图标并进最近的那一格。
    返回每格相对弧圆心的矩形 [dx, dy, w, h]（画面像素，y 向下）。"""
    plates = np.array(open_layer(PARTS, plates_layer))
    a = plates[:, :, 3] > ALPHA_MIN
    labels, n = ndimage.label(a)
    sizes = ndimage.sum(a, labels, range(1, n + 1))
    ids = [i + 1 for i in np.argsort(-sizes)[:4]]
    combined = plates.copy()
    owner = np.where(np.isin(labels, ids), labels, 0)

    if icons_layer:
        icons = np.array(open_layer(PARTS, icons_layer))
        ix = layout[icons_layer]["bbox"][0] - layout[plates_layer]["bbox"][0]
        iy = layout[icons_layer]["bbox"][1] - layout[plates_layer]["bbox"][1]
        ia = icons[:, :, 3] > ALPHA_MIN
        ilabels, m = ndimage.label(ia)
        isizes = ndimage.sum(ia, ilabels, range(1, m + 1))
        centroids = {lid: np.argwhere(labels == lid).mean(axis=0) for lid in ids}  # (y, x)
        for k in range(1, m + 1):
            if isizes[k - 1] < MIN_AREA:
                continue
            ys, xs = np.nonzero(ilabels == k)
            cy, cx = ys.mean() + iy, xs.mean() + ix
            nearest = min(ids, key=lambda lid: (centroids[lid][0] - cy) ** 2 + (centroids[lid][1] - cx) ** 2)
            for y, x in zip(ys, xs):
                ty, tx = y + iy, x + ix
                if 0 <= ty < combined.shape[0] and 0 <= tx < combined.shape[1]:
                    src = icons[y, x].astype(float)
                    dst = combined[ty, tx].astype(float)
                    alpha = src[3] / 255.0
                    combined[ty, tx, :3] = (src[:3] * alpha + dst[:3] * (1 - alpha)).astype(np.uint8)
                    combined[ty, tx, 3] = max(int(dst[3]), int(src[3]))
                    owner[ty, tx] = nearest

    pts = np.argwhere(np.isin(labels, ids))[:, ::-1]  # (x, y)
    cx, cy = fit_circle(pts)
    cells = []
    for lid in ids:
        ys, xs = np.nonzero(owner == lid)
        ang = math.degrees(math.atan2(-(ys.mean() - cy), xs.mean() - cx))  # 屏幕 y 向下，取反
        cells.append((ang % 360, lid, xs.min(), xs.max() + 1, ys.min(), ys.max() + 1))
    cells.sort()  # 角度从小到大：右上的长条 → 方块 → 三角 → 左下的 ×
    names = ["Bar", "Block", "Triangle", "Cancel"]
    out = []
    for (ang, lid, x0, x1, y0, y1), nm in zip(cells, names):
        cell = combined[y0:y1, x0:x1].copy()
        cell[owner[y0:y1, x0:x1] != lid] = (0, 0, 0, 0)
        save(Image.fromarray(cell), f"{prefix}{nm}", f"{key_prefix}.{nm}")
        out.append([round(x0 - cx, 1), round(y0 - cy, 1), int(x1 - x0), int(y1 - y0)])
    return out


def main():
    L = load_layout(LEVEL_UI)
    P = load_layout(PARTS)
    data = {"_comment": "由 Tools/prepare_ui.py 生成，请勿手改。坐标为 1920x1080 画面像素，[left, top, right, bottom]。"}

    # ---- 顶部栏 ----
    data["topBar"] = element(L, LEVEL_UI, "游戏机边框/上组框", "TopBar", "UI.TopBar")
    data["menuButton"] = element(L, LEVEL_UI, "UI/上组/菜单", "MenuButton", "UI.MenuButton")
    data["keyHints"] = element(L, LEVEL_UI, "UI/上组/提示按键", "KeyHints", "UI.KeyHints")
    data["bodyLabel"] = element(L, LEVEL_UI, "UI/上组/身体碎片hud/身体碎片", "BodyLabel", "UI.BodyLabel")
    data["bodyIcon"] = element(L, LEVEL_UI, "UI/上组/身体碎片hud/椭圆 3", "BodyIcon", "UI.BodyIcon")
    data["countBox"] = element(L, LEVEL_UI, "UI/上组/身体碎片hud/矩形 5", "CountBox", "UI.CountBox")

    # ---- 身体碎片格子：从关卡1 的整条格子图里量出 5 个格位，切出蓝色格；深色格、底衬来自拆分图 ----
    strip_layer = "UI/上组/身体碎片hud/矩形 3 拷贝"
    strip = open_layer(LEVEL_UI, strip_layer)
    sl, st = L[strip_layer]["bbox"][:2]
    spans = split_columns(strip)
    if len(spans) == 1:
        # 格子之间是浅色底衬连在一起的，没有透明缝：UI 稿里这一条正好是 5 格，按 5 等分
        x0, x1 = spans[0]
        w = (x1 - x0) / 5.0
        spans = [(int(round(x0 + i * w)), int(round(x0 + (i + 1) * w))) for i in range(5)]
    a = np.array(strip)[:, :, 3] > ALPHA_MIN
    rows = np.nonzero(a.any(axis=1))[0]
    y0, y1 = int(rows.min()), int(rows.max()) + 1
    data["cellSlots"] = [[sl + x0, st + y0, sl + x1, st + y1] for x0, x1 in spans]
    bx0, bx1 = spans[0]
    save(strip.crop((bx0, y0, bx1, y1)), "CellBlue", "UI.CellBlue")
    save(clean(open_layer(PARTS, "身体碎片hud/矩形 3 拷贝"))[0], "CellDark", "UI.CellDark")
    save(clean(open_layer(PARTS, "身体碎片hud/矩形 3 拷贝_5"))[0], "CellBase", "UI.CellBase")

    # ---- Mission 面板：底图和标题用图，文字位置取自文字图层 ----
    data["missionPanel"] = element(L, LEVEL_UI, "UI/mission/任务面板", "MissionPanel", "UI.MissionPanel")
    data["missionIcons"] = element(L, LEVEL_UI, "UI/mission/图标", "MissionIcons", "UI.MissionIcons")
    data["missionTitle"] = element(L, LEVEL_UI, "UI/mission/mission", "MissionTitle", "UI.MissionTitle")
    data["missionText"] = {
        "title": L["UI/mission/本关"]["bbox"],
        "item1Line1": L["UI/mission/任务1-2"]["bbox"],
        "item1Line2": L["UI/mission/任务1-1"]["bbox"],
        "item2Line1": L["UI/mission/任务2"]["bbox"],
        "item2Line2": L["UI/mission/任务2-2"]["bbox"],
        "footer": L["UI/mission/加油口牙"]["bbox"],
    }
    data["missionChecks"] = [L["UI/mission/任务打钩框"]["bbox"], L["UI/mission/任务打钩框_2"]["bbox"]]

    # ---- 分裂轮盘：普通 / 选中 两整张图各拆成 4 格 ----
    data["wheel"] = {
        "normal": wheel(P, "轮盘/轮盘-普", "WheelNormal", "UI.Wheel.Normal"),
        "selected": wheel(P, "轮盘/轮盘-选中", "WheelSelected", "UI.Wheel.Selected", icons_layer="轮盘/黏土-选中"),
    }

    # ---- 放置预览 ----
    for color, folder, names in (("Yellow", "黄色边框", {"Block": "黄色方块", "Triangle": "黄色三角", "Bar": "黄色长条"}),
                                 ("Green", "绿色边框", {"Block": "绿色正方形", "Triangle": "绿色三角", "Bar": "绿色长条"})):
        for shape, layer in names.items():
            save(clean(open_layer(PARTS, f"{folder}/{layer}"), keep=1)[0], f"Preview{color}{shape}", f"UI.Preview.{color}.{shape}")
    save(clean(open_layer(PARTS, "黄色边框/箭头"), keep=1)[0], "PreviewArrow", "UI.Preview.Arrow")

    # ---- NoteBook 窗口（暂停菜单、提示消息借用）：九宫格边距 [左, 上, 右, 下] ----
    save(clean(open_layer(PARTS, "旁白框/旁白底图"))[0], "NoteBook", "UI.NoteBook")
    save(clean(open_layer(PARTS, "旁白框/notebook"))[0], "NoteBookTitle", "UI.NoteBookTitle")
    data["noteBook"] = {"slice": [16, 40, 50, 40], "titleOffset": [24, 20]}

    with open(LAYOUT_OUT, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=1)

    # ---- 更新资源清单：替换所有 UI.* 条目 ----
    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    manifest["textures"] = [e for e in manifest.get("textures", []) if not e["key"].startswith("UI.")] + manifest_entries
    fonts = [e for e in manifest.get("fonts", []) if e["key"] != "UI.Font"]
    fonts.append({"key": "UI.Font", "source": "art/IPix中文像素字体.ttf", "asset": "/Game/Art/UI/FF_IPix"})
    manifest["fonts"] = fonts
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent="\t")

    print(f"切图 {len(manifest_entries)} 张 → art/UI切图；布局 → Content/Art/UILayout.json；资源清单已更新")


if __name__ == "__main__":
    main()
