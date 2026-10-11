// 2D 关卡：主角逐帧动画数据。
// Content/Art/AnimLayout.json（Tools/prepare_anim.py 生成）：每段动画的资源 key、帧数、帧尺寸。
// Content/Art/AnimConfig.json（手动维护）：帧率、跳跃分段、脚底偏移、缩放。
#pragma once

#include "CoreMinimal.h"

struct FClayAnimClip
{
	FString Key;      // 资源清单里的 key，如 Anim.S3.Move
	int32 Frames = 0;
};

struct FClayAnimSet
{
	bool bValid = false;
	FVector2D FrameSize = FVector2D(170.0, 200.0);
	/** "S3.Idle" → 动画；动作名：Idle / Move / Jump / Split（Split = 进入该状态的转换动画） */
	TMap<FString, FClayAnimClip> Clips;
	TMap<FString, float> Fps;

	// 跳跃分段（按 12 帧模板的帧序号，闭区间）
	FIntPoint JumpTakeoff = FIntPoint(0, 3);
	int32 JumpRise = 4;
	int32 JumpApex = 5;
	FIntPoint JumpFall = FIntPoint(6, 7);
	FIntPoint JumpLand = FIntPoint(8, 11);

	float RiseSpeed = 60.f;   // 竖直速度绝对值低于它时显示顶点帧
	float FeetOffset = 3.f;   // 角色脚底到画布底边的距离（像素）
	float Scale = 1.f;

	static const FClayAnimSet& Get();
	static void Reload();

	const FClayAnimClip* Find(int32 State, const TCHAR* Action) const;
	float GetFps(const TCHAR* Name, float Default = 12.f) const;
	/** 把 12 帧模板里的帧序号换算到实际帧数 */
	static int32 MapJumpFrame(int32 TemplateIndex, int32 Frames);
};
