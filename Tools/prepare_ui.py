"""从 UI 稿的导出图（art/UI导出）准备 HUD 用的切图和布局数据。

用法（在项目根目录）：
    python Tools/prepare_ui.py

输出：
    art/UI切图/*.png             HUD 用到的每一张图（已去掉杂点、按内容裁剪）
    Content/Art/UILayout.json    每个 HUD 元素在 1920x1080 画面中的位置、轮盘每格相对圆心的位置等（关卡1，在掌机边框里）
    Content/Art/UILayout_L2.json 关卡2 的位置（全屏、没有边框，按「第二关_2」稿；图和关卡1 共用）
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
LEVEL2_UI = "第二关_2"      # 关卡2（全屏）的 HUD 位置
LAYOUT_L2_OUT = os.path.join(ROOT, "Content", "Art", "UILayout_L2.json")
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


def place(layout, psd, layer):
    """只量位置不导出：图层去杂点后在画面中的矩形 [l, t, r, b]。"""
    img, (ox, oy) = clean(open_layer(psd, layer))
    l, t = layout[layer]["bbox"][:2]
    return [l + ox, t + oy, l + ox + img.size[0], t + oy + img.size[1]]


def cell_slots(layout, psd, layer):
    """身体碎片的整条格子图按 5 等分（格子之间没有透明缝）。"""
    strip = open_layer(psd, layer)
    sl, st = layout[layer]["bbox"][:2]
    spans = split_columns(strip)
    if len(spans) == 1:
        x0, x1 = spans[0]
        w = (x1 - x0) / 5.0
        spans = [(int(round(x0 + i * w)), int(round(x0 + (i + 1) * w))) for i in range(5)]
    a = np.array(strip)[:, :, 3] > ALPHA_MIN
    rows = np.nonzero(a.any(axis=1))[0]
    y0, y1 = int(rows.min()), int(rows.max()) + 1
    return [[sl + x0, st + y0, sl + x1, st + y1] for x0, x1 in spans], (spans[0], y0, y1, strip)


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


# ============================================================================
# 暂停目录、确认框、系统设置、完成界面（暂停.psd、完成.psd；关卡2 的位置按第二关_2 稿）
# ============================================================================

PAUSE_UI = "暂停"
COMPLETE_UI = "完成"


def compose(psd, layout, layers, rect=None):
    """把几个图层按原位置叠成一张图。rect 不填时取这些图层的外接矩形。"""
    boxes = [layout[l]["bbox"] for l in layers]
    if rect is None:
        rect = [min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes)]
    pad = 600
    canvas = Image.new("RGBA", (1920 + pad * 2, 1080 + pad * 2), (0, 0, 0, 0))
    for layer, b in zip(layers, boxes):
        canvas.alpha_composite(open_layer(psd, layer), (b[0] + pad, b[1] + pad))
    return canvas.crop((rect[0] + pad, rect[1] + pad, rect[2] + pad, rect[3] + pad)), list(rect)


def map_rect(r, src, dst):
    """把 src 面板里的矩形 r 按比例映射到 dst 面板（关卡2 的界面是同一套图放大摆放）。"""
    sx = (dst[2] - dst[0]) / (src[2] - src[0])
    sy = (dst[3] - dst[1]) / (src[3] - src[1])
    return [round(dst[0] + (r[0] - src[0]) * sx), round(dst[1] + (r[1] - src[1]) * sy),
            round(dst[0] + (r[2] - src[0]) * sx), round(dst[1] + (r[3] - src[1]) * sy)]


def mask_color(psd, layer):
    a = np.array(open_layer(psd, layer))
    h, w = a.shape[:2]
    r, g, b, al = a[h // 2, w // 2]
    return [round(r / 255, 3), round(g / 255, 3), round(b / 255, 3), round(al / 255, 3)]


def erase_tofu(img):
    """擦掉文字图层里缺字显示成的「口」：一个约 5x12 的空心深色小方框，用框里面的底色盖掉。"""
    a = np.array(img.convert("RGBA"))
    dark = (a[:, :, :3].astype(int).sum(axis=2) < 300) & (a[:, :, 3] > 128)
    lab, n = ndimage.label(dark)
    erased = 0
    for i, sl in enumerate(ndimage.find_objects(lab), 1):
        h = sl[0].stop - sl[0].start
        w = sl[1].stop - sl[1].start
        if not (3 <= w <= 8 and 9 <= h <= 16):
            continue
        box = lab[sl] == i
        inner = box[1:-1, 1:-1]
        if inner.size == 0 or inner.any() or not (box[0].all() and box[-1].all() and box[:, 0].all() and box[:, -1].all()):
            continue                      # 不是空心方框（真正的笔画）
        fill = a[sl[0].start + h // 2, sl[1].start + w // 2].copy()
        a[sl[0].start - 1:sl[0].stop + 1, sl[1].start - 1:sl[1].stop + 1] = fill
        erased += 1
    print(f"  擦掉缺字方框 {erased} 个")
    return Image.fromarray(a)


def prepare_menus(data, d2):
    P = load_layout(PAUSE_UI)
    C = load_layout(COMPLETE_UI)
    L2 = load_layout(LEVEL2_UI)
    u = "UI/"

    # ---- 暂停目录（系统设置 / 重启游戏 / 关机） ----
    menu_layers = [u + "按下菜单后的界面/" + n for n in ("菜单-目录框框", "白底框", "白底框_2", "白底框_3", "系统设置", "重启游戏", "关机", "设置图标", "重启图标", "关机图标")]
    frame_rect = P[u + "按下菜单后的界面/菜单-目录框框"]["bbox"]
    img, menu_rect = compose(PAUSE_UI, P, menu_layers, frame_rect)
    save(erase_tofu(img), "PauseMenu", "UI.Pause.Menu")
    rows = [P[u + "按下菜单后的界面/" + n]["bbox"] for n in ("白底框", "白底框_2", "白底框_3")]

    # ---- 警告确认框：重启游戏 / 关机（两张图一样大，按钮位置相同） ----
    save(open_layer(PAUSE_UI, u + "重启游戏"), "ConfirmRestart", "UI.Pause.ConfirmRestart")
    save(open_layer(PAUSE_UI, u + "关机警告"), "ConfirmQuit", "UI.Pause.ConfirmQuit")
    confirm_rect = P[u + "重启游戏"]["bbox"]
    confirm_ok = P[u + "重启游戏/选择框2"]["bbox"]
    confirm_cancel = P[u + "重启游戏/选择框1"]["bbox"]
    confirm_question = P[u + "重启游戏/是否退出"]["bbox"]

    # ---- 系统设置：底图不含会变的部分（滑条、画质的字、全屏的圆点），这些由程序画 ----
    s = u + "设置/"
    k = s + "内容/"
    base_layers = [s + "深色底框", s + "白色底框", k + "白底框", k + "声音", k + "画面", k + "其他", k + "齿轮图标", k + "系统设置",
                   k + "画质/箭头下框", k + "画质/箭头下框_2", k + "画质/左箭头", k + "画质/右箭头",
                   k + "全屏/是否退出", k + "全屏/是否退出_2"]
    settings_rect = P[s[:-1]]["bbox"]
    img, _ = compose(PAUSE_UI, P, base_layers, settings_rect)
    save(img, "SettingsBase", "UI.Settings.Base")
    track_layers = [k + "滑索/滑索/图层 111", k + "滑索/滑索_2/图层 113", k + "滑索/滑索_3/图层 115", k + "滑索/滑索_4/图层 117", k + "滑索/滑索_5/图层 119"]
    track = open_layer(PAUSE_UI, track_layers[0])
    save(track, "SliderTrack", "UI.Settings.Track")
    knob_w, knob_h = save(open_layer(PAUSE_UI, k + "滑索/滑索/图层 112"), "SliderKnob", "UI.Settings.Knob")
    # 滑条里深色的填充区（按亮度量），和填充区外面浅色底的颜色：数值小于 1 时，用浅色盖住填充区的右边一段
    t = np.array(track).astype(int)
    lum = t[:, :, :3].mean(axis=2)
    dark = (lum < 110) & (t[:, :, 3] > 200)
    # 外圈的深色描边碰到图片边缘；里面的填充区被浅色圈隔开、不碰边缘，取其中最大的一块
    labels, n = ndimage.label(dark)
    best, best_area = None, 0
    for i in range(1, n + 1):
        ys, xs = np.nonzero(labels == i)
        if xs.min() == 0 or ys.min() == 0 or xs.max() == track.size[0] - 1 or ys.max() == track.size[1] - 1:
            continue
        if len(xs) > best_area:
            best, best_area = (xs, ys), len(xs)
    xs, ys = best
    fill = [int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1]
    light = (lum > 200) & (t[:, :, 3] > 200)
    ly, lx = np.nonzero(light)
    empty = [round(float(c) / 255, 3) for c in t[ly[len(ly) // 2], lx[len(lx) // 2], :3]]
    save(open_layer(PAUSE_UI, k + "全屏/椭圆 4"), "RadioOff", "UI.Settings.RadioOff")
    save(open_layer(PAUSE_UI, k + "全屏/椭圆 4_2"), "RadioOn", "UI.Settings.RadioOn")

    by_y = sorted((P[k + "白底框/" + n]["bbox"] for n in [x for x in P if x.startswith(k + "白底框/选择框1")] for n in [n.split("/")[-1]]), key=lambda b: b[1])
    # 12 行（从上到下）：声音标题、总音量、背景音乐、音效、互动、画面标题、亮度、画质、全屏、其他标题、恢复默认、返回游戏
    names = ["soundHeader", "master", "music", "sfx", "interact", "screenHeader", "brightness", "quality", "fullscreen", "otherHeader", "reset", "back"]
    row_map = {n: b for n, b in zip(names, by_y) if not n.endswith("Header")}

    settings = {
        "panel": settings_rect,
        "rows": row_map,
        "sliders": [P[l]["bbox"] for l in track_layers],   # 总音量、背景音乐、音效、互动、亮度
        "trackFill": fill,                                  # 滑条图里深色填充区 [x0, y0, x1, y1]（图内像素）
        "trackEmpty": empty,                                # 盖住未填满部分用的浅色
        "knobSize": [knob_w, knob_h],
        "qualityText": P[k + "画质/画质-中"]["bbox"],
        "qualityLeft": P[k + "画质/箭头下框"]["bbox"],
        "qualityRight": P[k + "画质/箭头下框_2"]["bbox"],
        "radioYes": P[k + "全屏/椭圆 4"]["bbox"],
        "radioNo": P[k + "全屏/椭圆 4_2"]["bbox"],
    }
    pause = {
        "menu": menu_rect,
        "menuRows": rows,
        "mask": mask_color(PAUSE_UI, u + "按下菜单后的界面/黑色蒙版"),
        "confirm": confirm_rect,
        "confirmOk": confirm_ok,
        "confirmCancel": confirm_cancel,
        "confirmQuestion": confirm_question,
    }

    # ---- 完成界面：每关一张（任务完成 + Win-win.exe 弹窗 + 确认），关卡1 在掌机屏幕里，关卡2 全屏 ----
    def complete(group, popup, name, key):
        layers = [f"{group}/{popup}", f"{group}/完成-中文", f"{group}/完成-英文", f"{group}/确认"]
        img, rect = compose(COMPLETE_UI, C, layers)
        save(img, name, key)
        return {"panel": rect, "button": C[f"{group}/{popup}/选择框"]["bbox"], "mask": mask_color(COMPLETE_UI, "黑色蒙版"), "art": key}
    complete1 = complete("完成关卡第一关", "弹窗", "CompleteL1", "UI.Complete.L1")
    complete2 = complete("完成关卡第二关", "旁白框", "CompleteL2", "UI.Complete.L2")

    data["pause"], data["settings"], data["complete"] = pause, settings, complete1

    # ---- 关卡2：同一套图放大摆放，位置按第二关_2 稿的面板换算 ----
    q = "暂停/"
    menu2 = L2[q + "按下菜单后的界面/菜单-目录框框"]["bbox"]
    confirm2 = L2[q + "重启游戏"]["bbox"]
    settings2 = L2[q + "设置"]["bbox"]
    m = lambda r, a, b: map_rect(r, a, b)
    d2["pause"] = {
        "menu": menu2,
        "menuRows": [m(r, menu_rect, menu2) for r in rows],
        "mask": pause["mask"],
        "confirm": confirm2,
        "confirmOk": m(confirm_ok, confirm_rect, confirm2),
        "confirmCancel": m(confirm_cancel, confirm_rect, confirm2),
        "confirmQuestion": m(confirm_question, confirm_rect, confirm2),
    }
    d2["settings"] = dict(settings)
    for key2 in ("qualityText", "qualityLeft", "qualityRight", "radioYes", "radioNo"):
        d2["settings"][key2] = m(settings[key2], settings_rect, settings2)
    d2["settings"]["panel"] = settings2
    d2["settings"]["rows"] = {n: m(b, settings_rect, settings2) for n, b in row_map.items()}
    d2["settings"]["sliders"] = [m(b, settings_rect, settings2) for b in settings["sliders"]]
    sc = (settings2[2] - settings2[0]) / (settings_rect[2] - settings_rect[0])
    d2["settings"]["knobSize"] = [round(knob_w * sc), round(knob_h * sc)]
    d2["complete"] = complete2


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

    # ---- 关卡2：全屏，没有掌机边框。位置按「第二关_2」稿，图和关卡1 共用；任务面板 3 项 ----
    L2 = load_layout(LEVEL2_UI)
    d2 = json.loads(json.dumps(data))
    d2["_comment"] = data["_comment"] + " 关卡2（全屏）版本，图和关卡1 共用。"
    d2["topBar"] = place(L2, LEVEL2_UI, "上组/上组框")
    d2["menuButton"] = place(L2, LEVEL2_UI, "上组/菜单")
    d2["keyHints"] = place(L2, LEVEL2_UI, "上组/提示按键")
    d2["bodyLabel"] = place(L2, LEVEL2_UI, "上组/身体碎片hud/身体碎片")
    d2["bodyIcon"] = place(L2, LEVEL2_UI, "上组/身体碎片hud/椭圆 3")
    d2["countBox"] = place(L2, LEVEL2_UI, "上组/身体碎片hud/矩形 5")
    d2["cellSlots"] = cell_slots(L2, LEVEL2_UI, "上组/身体碎片hud/矩形 3 拷贝")[0]
    d2["missionPanel"] = place(L2, LEVEL2_UI, "mission/任务面板")
    d2["missionIcons"] = place(L2, LEVEL2_UI, "mission/图标")
    d2["missionTitle"] = place(L2, LEVEL2_UI, "mission/mission")
    # 第 2 项的计数和文字在同一行（任务2-2），第 3 项「抵达出口」只有一行
    d2["missionText"] = {
        "title": L2["mission/本关"]["bbox"],
        "item1Line1": L2["mission/任务1-2"]["bbox"],
        "item1Line2": L2["mission/任务1-1"]["bbox"],
        # 计数（任务2-2）在同一行，文字框连同计数一起算
        "item2Line1": L2["mission/任务2"]["bbox"][:2] + L2["mission/任务2-2"]["bbox"][2:],
        "item3Line1": L2["mission/任务2_2"]["bbox"],
        "footer": L2["mission/加油口牙"]["bbox"],
    }
    d2["missionChecks"] = [L2["mission/任务打钩框"]["bbox"], L2["mission/任务打钩框_2"]["bbox"], L2["mission/任务打钩框_3"]["bbox"]]
    d2["enterKey"] = element(L2, LEVEL2_UI, "enter按键", "EnterKey", "UI.EnterKey")

    prepare_menus(data, d2)
    with open(LAYOUT_OUT, "w", encoding="utf-8") as f:
        json.dump(data, f, ensure_ascii=False, indent=1)
    with open(LAYOUT_L2_OUT, "w", encoding="utf-8") as f:
        json.dump(d2, f, ensure_ascii=False, indent=1)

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
