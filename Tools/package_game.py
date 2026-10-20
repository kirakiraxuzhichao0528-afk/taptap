"""把整个游戏打成 Windows 包（给策划送审 / 上传用）。

用法（在项目根目录，编辑器要关掉）：
    python Tools/package_game.py                 # Shipping 包，输出到 E:/epic/taptap_build/<日期时间>/
    python Tools/package_game.py --dev           # Development 包（带控制台和日志，查问题用）
    python Tools/package_game.py --out D:/xxx    # 指定输出目录

做两件事：
1. 调引擎的 RunUAT BuildCookRun：编译游戏目标、烹饪（Config/DefaultGame.ini 里的 MapsToCook / DirectoriesToAlwaysCook）、打 pak、归档。
   代码里按路径加载、又没有地图引用的资源（比如精灵用的 /Paper2D 材质、开机页 /Game/UI/Title）必须写进 DirectoriesToAlwaysCook，
   否则打出来的包里没有（10-20 第一次打包时画面全黑就是缺了 /Paper2D）。
2. 把 Content/Art 下的 JSON（资源清单、尺寸、背景、界面布局……）拷进包里的 Content/Art：
   这些文件是运行时直接从硬盘读的；Content/Greybox 的 JSON 由 DirectoriesToAlwaysStageAsNonUFS 自动带上，
   Content/Art 里还有 .uasset，不能整个目录按原样带（会把未烹饪的资源也拷进去），所以单独拷 JSON。
打完会检查包里的 JSON 和 exe 都在。
"""
import argparse
import datetime
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ENGINE = os.path.normpath(os.path.join(ROOT, "..", "UE_5.7"))
UAT = os.path.join(ENGINE, "Engine", "Build", "BatchFiles", "RunUAT.bat")
PROJECT = os.path.join(ROOT, "taptap.uproject")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dev", action="store_true", help="Development 包")
    ap.add_argument("--out", default=None)
    ap.add_argument("--skip-build", action="store_true", help="只拷 JSON（包已经打好时补拷）")
    ap.add_argument("--iterate", action="store_true", help="增量烹饪（只烹饪改过的资源，快很多）")
    args = ap.parse_args()
    config = "Development" if args.dev else "Shipping"
    out = args.out or os.path.join(os.path.dirname(ROOT), "taptap_build", datetime.datetime.now().strftime("%m%d_%H%M") + ("_dev" if args.dev else ""))
    out = os.path.normpath(out)
    if not args.skip_build:
        cmd = [UAT, "BuildCookRun", "-project=" + PROJECT, "-noP4", "-platform=Win64", "-clientconfig=" + config,
               "-build", "-cook", "-stage", "-pak", "-iostore", "-archive", "-archivedirectory=" + out,
               "-prereqs", "-utf8output", "-unattended", "-nocompileeditor"] + (["-iterate"] if args.iterate else [])
        print("打包：", " ".join(cmd))
        r = subprocess.run(cmd, cwd=ROOT)
        if r.returncode != 0:
            raise SystemExit("打包失败（RunUAT 返回 %d），看上面的日志" % r.returncode)
    game = os.path.join(out, "Windows")
    content = os.path.join(game, "taptap", "Content")
    if not os.path.isdir(content):
        raise SystemExit("找不到包里的 Content：" + content)
    n = 0
    src_art = os.path.join(ROOT, "Content", "Art")
    for dirpath, _, files in os.walk(src_art):
        for f in files:
            if f.lower().endswith(".json"):
                rel = os.path.relpath(os.path.join(dirpath, f), os.path.join(ROOT, "Content"))
                dst = os.path.join(content, rel)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                shutil.copy2(os.path.join(dirpath, f), dst)
                n += 1
    print("拷了 %d 个 Content/Art 的 JSON" % n)
    # 检查
    missing = [p for p in ("Art/ArtManifest.json", "Greybox/Level1_Layout.json", "Greybox/SoundManifest.json") if not os.path.isfile(os.path.join(content, p))]
    exe = os.path.join(game, "taptap.exe")
    if missing or not os.path.isfile(exe):
        raise SystemExit("包不完整：缺 %s%s" % (missing, "" if os.path.isfile(exe) else "，没有 taptap.exe"))
    size = sum(os.path.getsize(os.path.join(a, f)) for a, _, fs in os.walk(game) for f in fs)
    print("完成：%s（%.1f GB），启动 %s" % (game, size / 1024 ** 3, exe))


if __name__ == "__main__":
    main()
