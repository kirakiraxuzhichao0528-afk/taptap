"""3D 房间 ↔ 2D 关卡的对接（决策 F11～F14）：
  1. 在 /Game/Levels/ 建每关一张空的「关卡入口地图」LV_<Level Id>（复制房间自带的空测试地图 /Game/RoomTests/LV_Test_<Level Id>；
     它的 World Settings 里的测试 GameMode 不生效，地图名对上以后由我们的游戏实例换成 2D 关卡 / 陀螺关的 GameMode）。
     打开后 UTaptapGameInstance 按地图名选 GameMode 和关卡号（Source/taptap/TaptapGameInstance.cpp 的 RoomLevels 表）。
  2. 把房间的关卡表 /Game/RoomTests/DA_RoomLevels 里每关的 Map 换成对应的入口地图；Music01（关卡2 录音机）目标数改成 3。

运行（编辑器需关闭）：
  UnrealEditor-Cmd.exe <项目>/taptap.uproject -run=pythonscript -script="<项目>/Tools/setup_room_levels.py"
结果写在 Saved/Logs/taptap.log，搜索 [room_levels]。
"""
import unreal

LEVELS = ["Tutorial", "Ring01", "Ring02", "Ring03", "Music01", "Music02", "Music03", "Top01"]
OBJECTIVES = {"Music01": 3}  # 其余每关 2 个目标（房间默认）
CATALOG = "/Game/RoomTests/DA_RoomLevels.DA_RoomLevels"


def log(msg):
    unreal.log("[room_levels] " + msg)


def ensure_maps():
    lib = unreal.EditorAssetLibrary
    for lid in LEVELS:
        path = "/Game/Levels/LV_" + lid
        if lib.does_asset_exist(path):
            log("已有 " + path)
            continue
        if lib.duplicate_asset("/Game/RoomTests/LV_Test_" + lid, path):
            lib.save_asset(path, only_if_is_dirty=False)
            log("新建 " + path)
        else:
            unreal.log_error("[room_levels] 建不了 " + path)


def update_catalog():
    da = unreal.load_asset(CATALOG)
    if not da:
        unreal.log_error("[room_levels] 找不到房间关卡表 " + CATALOG)
        return
    # get_editor_property 拿到的数组元素是副本：改完要按下标写回去
    levels = list(da.get_editor_property("levels"))
    for i, lv in enumerate(levels):
        lid = str(lv.get_editor_property("level_id"))
        if lid not in LEVELS:
            log("关卡表里的 %s 不是我们的关卡，不动" % lid)
            continue
        world = unreal.load_asset("/Game/Levels/LV_" + lid)
        lv.set_editor_property("map", world)
        if lid in OBJECTIVES:
            lv.set_editor_property("objective_count", OBJECTIVES[lid])
        levels[i] = lv
        log("%s → /Game/Levels/LV_%s，目标 %d 个" % (lid, lid, lv.get_editor_property("objective_count")))
    da.set_editor_property("levels", levels)
    da.modify()
    if unreal.EditorAssetLibrary.save_loaded_asset(da, only_if_is_dirty=False):
        for lv in da.get_editor_property("levels"):
            log("  保存后：%s → %s" % (lv.get_editor_property("level_id"), lv.get_editor_property("map")))
        log("关卡表已保存")
    else:
        unreal.log_error("[room_levels] 关卡表没保存成功（文件只读？先 git lfs lock）")


ensure_maps()
update_catalog()
