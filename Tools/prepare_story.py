"""准备剧情漫画的图：从美术给的压缩包里取出漫画格、主角、背景、回忆气泡框，改成英文名，写进资源清单。

用法（在项目根目录）：
    py -3 -I Tools/prepare_story.py

素材（10-15）：
    art/引导关小漫画.zip   4 格漫画、坐在窗边的主角（小人）、背景图
    art/第二关小漫画.zip   3 格漫画、3 个回忆气泡（回1～3）、空的回忆漫画框、阴险小章鱼（转场用的特写）
输出：
    art/剧情切图/*.png                处理后的图（只裁掉透明边，不改像素）
    Content/Art/ArtManifest.json     更新其中 key 以 "Story." 开头的条目
之后运行 Tools/import_art.py 导入（只导这些：在 -script 参数后面加 key）。
关卡里怎么用见 Content/Greybox/Level0_Layout.json、Level2_Layout.json 的 "story" / "intro"。
"""
import io
import json
import os
import zipfile

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ART = os.path.join(ROOT, "art")
OUT = os.path.join(ART, "剧情切图")
MANIFEST = os.path.join(ROOT, "Content", "Art", "ArtManifest.json")

# (压缩包, 包里的文件名, 输出名)
ITEMS = [
    ("引导关小漫画.zip", "1.png", "L0_Panel1"),
    ("引导关小漫画.zip", "2.png", "L0_Panel2"),
    ("引导关小漫画.zip", "3.png", "L0_Panel3"),
    ("引导关小漫画.zip", "4.png", "L0_Panel4"),
    ("引导关小漫画.zip", "小人.png", "L0_Figure"),
    ("引导关小漫画.zip", "背景图.png", "Background"),
    ("第二关小漫画.zip", "1.png", "L2_Panel1"),
    ("第二关小漫画.zip", "2.png", "L2_Panel2"),
    ("第二关小漫画.zip", "3.png", "L2_Panel3"),
    ("第二关小漫画.zip", "回1.png", "L2_Memory1"),
    ("第二关小漫画.zip", "回2.png", "L2_Memory2"),
    ("第二关小漫画.zip", "回3.png", "L2_Memory3"),
    ("第二关小漫画.zip", "回忆漫画框.png", "L2_MemoryFrame"),
    ("第二关小漫画.zip", "阴险小章鱼.png", "L2_Sneaky"),
]


def read_zip(zip_name):
    """压缩包里的中文文件名是 GBK 编码（没有 UTF-8 标记），按文件名（不含目录）取出"""
    files = {}
    with zipfile.ZipFile(os.path.join(ART, zip_name)) as z:
        for info in z.infolist():
            name = info.filename
            if not info.flag_bits & 0x800:
                name = name.encode("cp437").decode("gbk")
            if not name.endswith("/"):
                files[name.rsplit("/", 1)[-1]] = z.read(info)
    return files


def main():
    os.makedirs(OUT, exist_ok=True)
    cache = {}
    entries = []
    for zip_name, src, name in ITEMS:
        files = cache.setdefault(zip_name, read_zip(zip_name))
        img = Image.open(io.BytesIO(files[src])).convert("RGBA")
        if name != "Background":
            box = img.getchannel("A").point(lambda a: 255 if a > 8 else 0).getbbox()
            if box:
                img = img.crop(box)
        img.save(os.path.join(OUT, name + ".png"))
        key = "Story." + name.replace("_", ".")
        entries.append({"key": key, "source": f"art/剧情切图/{name}.png", "asset": f"/Game/Art/Story/T_Story_{name}"})
        print(f"  {key:22s} {img.width}x{img.height}  ← {zip_name} / {src}")
    with open(MANIFEST, encoding="utf-8") as f:
        manifest = json.load(f)
    manifest["textures"] = [e for e in manifest.get("textures", []) if not e["key"].startswith("Story.")] + entries
    with open(MANIFEST, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent="\t")
    print(f"剧情图 {len(entries)} 张 → art/剧情切图；资源清单已更新")


if __name__ == "__main__":
    main()
