// 2D 关卡灰盒：全局调参。默认值写在这里，运行时会被 Content/Greybox/Level1_Layout.json 的 "tuning" 段覆盖。
#pragma once

#include "CoreMinimal.h"

class FJsonObject;

enum class EClayShape : uint8
{
	Block,
	Bar,
	Triangle,
	Count
};

// 渲染排序层（TranslucencySortPriority），数值越大越靠前
namespace ClayLayer
{
	constexpr int32 Background = 0;
	constexpr int32 Ground = 5;
	constexpr int32 BackProp = 10;
	constexpr int32 Stick = 20;
	constexpr int32 Flow = 25;
	constexpr int32 Prop = 30;
	constexpr int32 Ring = 40;
	constexpr int32 Clay = 50;
	constexpr int32 Player = 60;
	constexpr int32 FrontProp = 70;
	constexpr int32 Preview = 80;
	constexpr int32 Fx = 90;
}

// 2D 平面约定：世界 X = 屏幕右，世界 Z = 屏幕上，Y 为深度（相机在 +Y 看向 -Y）
struct FClayTuning
{
	// ---- 关卡空间 ----
	float LevelWidth = 1600.f;
	float LevelHeight = 900.f;
	float FloorZ = 40.f;          // 地面顶
	float UpperLineZ = 600.f;     // 上1/3 与 下2/3 的分界（虚线），水流也只把物体推到这里
	float FloatTargetZ = 760.f;   // 分裂>=3块时悬浮的目标高度（上1/3中部）

	// ---- 角色 ----
	int32 BodyMax = 5;
	float HeightBase = 50.f;      // 身高 = HeightBase + HeightPerBody * 身体块数
	float HeightPerBody = 16.f;
	float WidthRatio = 0.62f;     // 宽 = 身高 * WidthRatio
	float WalkSpeedBase = 380.f;  // 速度 = WalkSpeedBase - WalkSpeedPerBody * 身体块数
	float WalkSpeedPerBody = 20.f;
	float HeavyGravityScale = 1.6f; // 分裂0~1块：正常重力（相对 980）
	float JumpBase = 520.f;         // 分裂0~1块的起跳速度 + JumpPerSplit * 分裂数
	float JumpPerSplit = 30.f;
	float SwimGravity = 250.f;      // 分裂2块：低重力
	float SwimMaxFall = 160.f;
	float SwimKick = 300.f;         // 分裂2块：水中蹬水
	float SwimHover = 24.f;         // 分裂2块：离下方支撑「微微上浮悬空」的高度
	float KickCooldown = 0.3f;
	float FloatSpring = 4.f;        // 分裂>=3块：向 FloatTargetZ 的回复力
	float FloatDamping = 2.5f;
	float FloatMaxSpeed = 260.f;
	float FloatKick = 220.f;
	float ZoneSoftness = 5.f;       // 区域边界软挡的强度
	float PlaceRange = 380.f;       // 分裂 / 回收范围（半径）
	float PushForce = 6000.f;       // 角色推动物理物体的力

	// ---- 粘土 ----
	float ClayGravity = 700.f;      // 水中下沉加速度
	float ClayDamping = 2.2f;       // 水阻（线性阻尼）
	float ClayMassKg = 10.f;
	float PierceSpeed = 90.f;       // 三角尖端刺破所需速度
	float RotateStep = 15.f;        // 滚轮每格旋转角度
	float RecallTime = 0.25f;

	// ---- 圆环 ----
	float RingGravity = 450.f;
	float RingDamping = 1.2f;
	float RingMassKg = 2.f;
	float RingOuter = 38.f;
	float RingInner = 26.f;
	float PegCatch = 26.f;          // 木棍捕获区半宽

	// ---- 水流 ----
	float FlowSpeed = 260.f;        // 水流把物体推上去的最大速度
	float FlowFade = 120.f;         // 接近分界线时速度衰减的距离
	float FlowGain = 6.f;           // 速度追随强度
	float FlowCentering = 3.f;      // 把物体往水柱中线拉的强度

	// ---- 跷跷板 ----
	float SeesawTiltSpeed = 0.6f;   // 普通倾斜角速度 rad/s
	float SeesawFlipSpeed = 9.f;    // 被砸时的翻转角速度 rad/s
	float SeesawImpactSpeed = 120.f;// 砸下触发翻转所需速度

	// ---- 画面 ----
	float ExposureBias = 0.f;

	static FClayTuning& Get();
	void LoadFromJson(const TSharedPtr<FJsonObject>& Json);

	float BodyHeight(int32 Body) const { return HeightBase + HeightPerBody * Body; }
	float BodyRadius(int32 Body) const { return FMath::Min(BodyHeight(Body) * WidthRatio * 0.5f, BodyHeight(Body) * 0.5f); }
};

// 2D 小工具
namespace Clay2D
{
	inline FVector2D To2D(const FVector& V) { return FVector2D(V.X, V.Z); }
	inline FVector To3D(const FVector2D& V, float Y = 0.f) { return FVector(V.X, Y, V.Y); }
	// 绕 Y 轴旋转（屏幕上逆时针为正，对应 FRotator 的 Pitch）
	inline FVector2D Rotate(const FVector2D& V, float AngleDeg)
	{
		float S, C;
		FMath::SinCos(&S, &C, FMath::DegreesToRadians(AngleDeg));
		return FVector2D(V.X * C - V.Y * S, V.X * S + V.Y * C);
	}
	inline FRotator AngleToRot(float AngleDeg) { return FRotator(AngleDeg, 0.f, 0.f); }
	bool PointInPolygon(const FVector2D& P, const TArray<FVector2D>& Poly);
}
