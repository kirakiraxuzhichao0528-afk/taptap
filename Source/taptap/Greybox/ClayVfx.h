// 粒子特效（决策 V1～V5）：组员用 Niagara 做的特效（Content/VFX/NS_*），在 2D 关卡里播放。
// 特效按 Z 朝上做，和 2D 关卡的画面（XZ 平面，相机在 +Y 看向 -Y）一致，原样放；
// 排序优先级放在物件、角色前面（ClayLayer::Fx）。
#pragma once

#include "CoreMinimal.h"

class UObject;
class USceneComponent;
class UNiagaraComponent;

namespace ClayVfx
{
	enum class EEffect : uint8
	{
		Collected,   // 拿到收集物 / 钥匙 / 小星星
		DoorSea,     // 海底关卡的出口打开（水宝宝 + 波纹）
		DoorMusic,   // 音乐关的门打开（音符）
		ClayTail,    // 跳起来时的软泥拖尾（跟着角色走）
		Count
	};

	/** 在关卡坐标 Pos（x, z）放一个，放完自动销毁 */
	UNiagaraComponent* SpawnAt(const UObject* WorldContext, EEffect Effect, const FVector2D& Pos, float Scale = 1.f);
	/** 挂在物件上跟着走（拖尾）；不自动销毁，调用方 Deactivate / Activate */
	UNiagaraComponent* SpawnAttached(EEffect Effect, USceneComponent* AttachTo, const FVector2D& Offset = FVector2D::ZeroVector, float Scale = 1.f);
}
