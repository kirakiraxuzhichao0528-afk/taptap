"""把 PSD（或装着 PSD 的 zip）按图层导出成 PNG。

用法：
    python Tools/export_psd.py art/2d关卡ui.zip art/2d操作.zip -o art/UI导出

每个 PSD 输出一个文件夹：
    _预览.png      整张合成图（1920x1080）
    <组>/<图层>.png  每个可见图层、每个组的合成图都单独导出（按内容裁剪）
    layout.json     每个图层在原图中的位置 [left, top, right, bottom]，用来在引擎里摆 UI
依赖：pip install psd-tools
"""
import argparse
import io
import json
import os
import re
import zipfile

from psd_tools import PSDImage


def safe(name: str) -> str:
    name = re.sub(r'[\\/:*?"<>|]', "_", name).strip()
    return name or "未命名"


def zip_name(info: zipfile.ZipInfo) -> str:
    # Windows 压缩的中文文件名通常是 GBK
    if info.flag_bits & 0x800:
        return info.filename
    try:
        return info.filename.encode("cp437").decode("gbk")
    except (UnicodeEncodeError, UnicodeDecodeError):
        return info.filename


def iter_psds(paths):
    for path in paths:
        if path.lower().endswith(".zip"):
            with zipfile.ZipFile(path) as zf:
                for info in zf.infolist():
                    name = zip_name(info)
                    if name.lower().endswith((".psd", ".psb")):
                        yield os.path.splitext(os.path.basename(name))[0], io.BytesIO(zf.read(info))
        else:
            yield os.path.splitext(os.path.basename(path))[0], path


def export_layers(group, folder, rel, layout, used):
    for layer in group:
        if not layer.visible:
            continue
        name = safe(layer.name)
        key = os.path.join(rel, name)
        n = used.get(key, 0)
        used[key] = n + 1
        if n:
            name = f"{name}_{n + 1}"
        out_rel = os.path.join(rel, name)

        try:
            image = layer.composite()
        except Exception as e:  # 个别调整图层无法单独合成
            print(f"    跳过 {out_rel}: {e}")
            image = None
        if image is not None and image.getbbox():
            path = os.path.join(folder, out_rel + ".png")
            os.makedirs(os.path.dirname(path), exist_ok=True)
            image.save(path)
            layout[out_rel.replace(os.sep, "/")] = {"kind": layer.kind, "bbox": list(layer.bbox)}

        if layer.is_group():
            export_layers(layer, folder, out_rel, layout, used)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("inputs", nargs="+", help="psd 或 zip 文件")
    parser.add_argument("-o", "--out", default="art/UI导出")
    args = parser.parse_args()

    for stem, source in iter_psds(args.inputs):
        psd = PSDImage.open(source)
        folder = os.path.join(args.out, safe(stem))
        os.makedirs(folder, exist_ok=True)
        print(f"{stem}  {psd.size}")
        psd.composite().save(os.path.join(folder, "_预览.png"))
        layout = {"_size": list(psd.size)}
        export_layers(psd, folder, "", layout, {})
        with open(os.path.join(folder, "layout.json"), "w", encoding="utf-8") as f:
            json.dump(layout, f, ensure_ascii=False, indent=1)
        print(f"  导出 {len(layout) - 1} 张 → {folder}")


if __name__ == "__main__":
    main()
