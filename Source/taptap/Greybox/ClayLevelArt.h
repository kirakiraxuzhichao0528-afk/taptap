// 2D 关卡：关卡物件的美术尺寸。读取 Content/Art/LevelArt_L1.json（由 Tools/prepare_level.py 从美术图量出）。
// 碰撞体、尖刺位置、圆环落点都从这里取，美术换图后重新运行脚本即可，不用改代码。
// 单位：像素 = 关卡单位；相对位置以物件中心为原点、Y 向上。
#pragma once

#include "CoreMinimal.h"

struct FClayLevelArt
{
	/**
	 * 取一个尺寸，例如 "Fish.SpikeTipY"；没有时返回 Default。
	 * 会乘上缩放：粘土（Clay*）乘 tuning.clayScale，其他物件乘 tuning.objectScale。
	 */
	static float Get(const TCHAR* Key, float Default);
	/** 取图片尺寸 "<Name>.W" / "<Name>.H"（已缩放） */
	static FVector2D Size(const TCHAR* Name, const FVector2D& Default);
	/** 美术原尺寸（不缩放），用于不跟着缩放的物件（出口的门和平台） */
	static float GetRaw(const TCHAR* Key, float Default);
	static FVector2D SizeRaw(const TCHAR* Name, const FVector2D& Default);
	/** 重新读取（F5 重置关卡时调用）。RelPath 相对 Content 目录 */
	static void Reload(const FString& RelPath = TEXT("Art/LevelArt_L1.json"));
	/** 覆盖一个尺寸（布局 JSON 的 "levelArtOverride"，例如音乐关03 的长条加长，决策 M8）；Reload 后失效 */
	static void Override(const FString& Key, float Value);
};
