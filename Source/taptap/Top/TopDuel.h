// 陀螺关：咬合对拼的数值模拟（G-5，决策 G8、G25、G26）。
// 纯数值、不碰画面：GameMode 每帧调 Step 推进，自动测试用 Simulate 拿不同搭配跑胜负来校准难度。
// 公式见 Docs/系统设计/陀螺关-G5Boss与咬合决战.md 第 3 节。
#pragma once

#include "CoreMinimal.h"
#include "Top/TopParts.h"

/** 对拼中弹出的一条事件（配件发动 / Boss 猛击） */
struct FTopDuelEvent
{
	FString Text;
	/** 发动的配件（-1 = Boss 猛击） */
	int32 Part = -1;
	bool bPlayerSide = true;
};

struct FTopDuelState
{
	float PlayerSpin = 0.f;
	float BossSpin = 0.f;
	/** 玩家转速能回到多少（吞噬时 150%） */
	float PlayerCap = 1000.f;
	float BossStart = 1.f;
	float Time = 0.f;

	float NextBurst = 1.f;
	int32 NextSlot = 0;
	float NextSurge = 4.f;
	/** 平轴「疾风」、重盘「压制」剩余时间 */
	float FlatBuff = 0.f;
	float HeavyBuff = 0.f;
	/** 下一次猛击：减掉的比例（橡胶轴）、被挡下（护盾）、反弹（反甲） */
	float SurgeCut = 0.f;
	bool bSurgeBlock = false;
	bool bSurgeReflect = false;

	/** 这一步新发生的事件（GameMode 取走后清空） */
	TArray<FTopDuelEvent> Events;

	bool IsOver() const { return PlayerSpin <= 0.f || BossSpin <= 0.f; }
	bool PlayerWon() const { return BossSpin <= 0.f && PlayerSpin > 0.f; }
};

namespace TopDuel
{
	/** 连打力度（0～1）：最近 1 秒按了几次空格 */
	float MashFromPresses(int32 PressesInLastSecond);
	/** 连打倍数：Boss 打你的伤害 × 这个数（1.15 → 0.85） */
	float MashMul(float Mash);
	/** 减伤倍数（Boss 打你的伤害 × 这个数） */
	float DefenseMul(const FTopLoadout& L);
	/** 你每秒打 Boss 多少（不含疾风） */
	float AttackPerSec(const FTopLoadout& L);
	/** 配件发动的名字 */
	const TCHAR* BurstName(ETopPart P);

	/** 推进 Dt 秒 */
	void Step(FTopDuelState& S, const FTopLoadout& L, float Dt, float Mash);

	/** 从头模拟到分出胜负（最多 60 秒）；返回玩家是否赢 */
	bool Simulate(const FTopLoadout& L, float PlayerSpin, float PlayerCap, float BossSpin, float Mash, float& OutTime, float& OutPlayerLeft, float& OutBossLeft);
}
