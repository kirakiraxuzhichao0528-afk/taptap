// 陀螺关：程序合成的音效（决策 T34）。10-19 起音效师给了文件的（冲刺、碰撞、撞墙、选卡、失败）先播文件（ClayAudio，决策 A2），
// 其余还是合成：每种声音第一次用到时按公式生成一段 16 位单声道 PCM，
// 之后每次播放新建一个 USoundWaveProcedural 把它排进去（同 ClaySfx::PlayCoin）。
// 音量 = 系统设置的总音量 × 音效音量；-nosound（自动测试）时没有音频设备，什么也不做。
#pragma once

#include "CoreMinimal.h"

class UObject;

namespace TopSfx
{
	enum class ESound : uint8
	{
		HitLight,   // 撞小的：清脆的金属「叮」
		HitHeavy,   // 暴击：更响、多一层泛音
		HitTaken,   // 被大的撞：低沉的「哐」
		Wall,       // 撞墙 / 护栏：闷响
		Topple,     // 撞倒一只：往下滑的「啵」
		Dash,       // 冲刺：「呼」
		Shard,      // 吸到碎片：小「叮」，连着吸音调往上走
		LevelUp,    // 升级（弹出三选一）：上行琶音
		CardPick,   // 选中配件
		Star5,      // 配件满 5 星质变：闪亮的和弦
		BossAppear, // Boss 出现：低频轰鸣
		DuelStart,  // 咬合开始：大的金属撞击
		Grind,      // 咬合中：金属摩擦（每 0.2 秒一段）
		Mash,       // 连打空格：短促的「咔」
		Win,        // 胜利：上行小号角
		Lose,       // 失败：下行
		Count
	};

	/** Volume：0～1 的力度（撞击按接近速度给）；Pitch：音高倍数 */
	void Play(const UObject* WorldContext, ESound Sound, float Volume = 1.f, float Pitch = 1.f);
	/** 把每种声音写成 wav 试听（启动参数 -TopSfxExport → Saved/TopSfx/），返回写了几个 */
	int32 ExportAll(const FString& Dir);
}
