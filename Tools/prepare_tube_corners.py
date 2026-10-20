# 套圈关03 玻璃管：用弯头图生成三张「阴影翻转」的变体，让每个弯头和直管的高光 / 阴影朝向一致（决策 T23）。
# 原图 art/套圈关03切图/TubeCorner.png 的阴影是贴着弯的内侧画的：弯头翻过来用（Z 字形拐两次）时阴影会跑到管子另一边，
# 和直管接不上。这里把管子截面上的明暗沿管子中线翻过来（横截 / 竖截那截按中线镜像，拐弯那段按半径 r → 133 - r 镜像）：
#   TubeCorner_RevHV.png：两截都翻
#   TubeCorner_RevV.png ：横的那截不变，拐弯过程中渐变到竖的那截翻
#   TubeCorner_RevH.png ：横的那截翻，渐变到竖的那截不变
# 几何（量自原图 236 x 247）：管外径 132；拐弯是以内角 (104, 132) 为圆心的四分之一圆环（外圆拟合半径 ≈ 134）；
# 横的那截在第 0～131 行（中线 65.5），竖的那截在第 104～233 列。
# 用法：py -3 -I Tools/prepare_tube_corners.py   之后用 Tools/import_art.py 导入 R3.TubeCornerRev*
import os
import numpy as np
from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SRC = os.path.join(ROOT, "art", "套圈关03切图", "TubeCorner.png")
OUT = os.path.join(ROOT, "art", "套圈关03切图", "生成")
CX, CY = 104.0, 132.0      # 拐弯圆心（图里，y 朝下）
# 截面镜像：r → R_SUM - r。横的那截一侧 132、竖的那截一侧 130（竖的那截只有 130 宽），中间按角度渐变，和两截的镜像对齐不留缝
R_SUM_H, R_SUM_V = 132.0, 130.0
H_ROW_SUM = 131.0          # 横的那截：y → 131 - y
V_COL_SUM = 104.0 + 233.0  # 竖的那截：x → 337 - x


def sample(img, x, y):
    """双线性取样（预乘 alpha），越界 = 透明"""
    h, w, _ = img.shape
    x0 = np.floor(x).astype(int); y0 = np.floor(y).astype(int)
    fx = x - x0; fy = y - y0
    acc = np.zeros(x.shape + (4,))
    for dx, dy, wt in ((0, 0, (1 - fx) * (1 - fy)), (1, 0, fx * (1 - fy)), (0, 1, (1 - fx) * fy), (1, 1, fx * fy)):
        xi = x0 + dx; yi = y0 + dy
        ok = (xi >= 0) & (xi < w) & (yi >= 0) & (yi < h)
        px = np.zeros(x.shape + (4,))
        px[ok] = img[yi[ok], xi[ok]]
        acc += px * wt[..., None]
    return acc


def main():
    im = np.asarray(Image.open(SRC).convert("RGBA")).astype(float) / 255.0
    pre = im.copy()
    pre[..., :3] *= pre[..., 3:4]
    h, w, _ = im.shape
    ys, xs = np.mgrid[0:h, 0:w].astype(float)
    xs += 0.5; ys += 0.5  # 像素中心

    # 区域：横的那截（圆心左边）、竖的那截（圆心下面）、拐弯（右上象限）
    in_h = xs < CX
    in_v = ys > CY
    in_bend = ~in_h & ~in_v

    # 镜像后的取样位置
    sx = xs.copy(); sy = ys.copy()
    sy[in_h] = (H_ROW_SUM + 1.0) - ys[in_h]
    sx[in_v] = (V_COL_SUM + 1.0) - xs[in_v]
    dx = xs - CX; dy = CY - ys
    r = np.hypot(dx, dy)
    ang = np.clip(np.arctan2(dy, dx) / (np.pi / 2), 0.0, 1.0)  # 1 = 横的那截一侧，0 = 竖的那截一侧
    rsum = R_SUM_V + (R_SUM_H - R_SUM_V) * ang
    r2 = rsum - r
    scale = np.where(r > 1e-3, r2 / np.maximum(r, 1e-3), 0.0)
    bx = CX + dx * scale; by = CY - dy * scale
    sx[in_bend] = bx[in_bend]; sy[in_bend] = by[in_bend]
    rev = sample(pre, sx - 0.5, sy - 0.5)
    # 拐弯里 r 超出管子的地方保持透明
    outside = in_bend & ((r2 < 0) | (r2 > rsum))
    rev[outside] = 0.0

    # 拐弯角度参数：0 = 横的那截一侧（正上方），1 = 竖的那截一侧（正右方）
    theta = np.arctan2(dy, dx)  # 右 = 0，上 = pi/2
    t = np.clip(1.0 - theta / (np.pi / 2), 0.0, 1.0)
    t = t * t * (3 - 2 * t)
    t = np.where(in_h, 0.0, np.where(in_v, 1.0, t))

    os.makedirs(OUT, exist_ok=True)
    for name, wgt in (("RevHV", np.ones_like(t)), ("RevV", t), ("RevH", 1.0 - t)):
        mix = pre * (1 - wgt[..., None]) + rev * wgt[..., None]
        a = mix[..., 3:4]
        rgb = np.where(a > 1e-4, mix[..., :3] / np.maximum(a, 1e-4), 0.0)
        res = np.concatenate([rgb, a], axis=2)
        Image.fromarray((np.clip(res, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(os.path.join(OUT, "TubeCorner_%s.png" % name))
        print("wrote", "TubeCorner_%s.png" % name)


if __name__ == "__main__":
    main()
