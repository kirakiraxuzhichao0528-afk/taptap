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
	constexpr int32 Frame = 200; // 游戏机边框，盖在关卡最前面
}

// 2D 平面约定：世界 X = 屏幕右，世界 Z = 屏幕上，Y 为深度（相机在 +Y 看向 -Y）
struct FClayTuning
{
	// ---- 画面与关卡空间 ----
	// 1 关卡单位 = 1920x1080 画面中的 1 像素；关卡原点在掌机屏幕可玩区的左下角
	float ScreenWidth = 1920.f;
	float ScreenHeight = 1080.f;
	float PlayLeft = 188.f;       // 可玩区在画面中的像素范围（量自游戏机边框图与 UI 稿）
	float PlayTop = 178.f;
	float PlayRight = 1725.f;
	float PlayBottom = 961.f;
	float LevelWidth = 1537.f;    // = PlayRight - PlayLeft（加载时自动推算）
	float LevelHeight = 783.f;    // = PlayBottom - PlayTop（加载时自动推算）
	float LevelLength = 0.f;      // 关卡总长（横向卷轴关卡大于一屏）；不填或小于一屏时 = LevelWidth（单屏关卡）
	bool bUnderwater = true;      // 是否在水里：水里按浮力分层（关卡1），不在水里时所有状态都正常走跳（关卡2，决策 R3）
	float FloorZ = 0.f;           // 地面顶 = 可玩区下边界（美术背景没有画海底地面）
	float UpperLineZ = 566.f;     // 上1/3 与 下2/3 的分界（以美术背景为准），水流也只把物体推到这里
	float FloatTargetZ = 675.f;   // 分裂>=3块时悬浮的目标高度（上1/3中部）
	/**
	 * 水位线（套圈关02，决策 K2）：> 0 时只有这条线以下是水。角色进了水：分裂不到 SwimMinSplits 块沉底，
	 * 够了就游（低重力 + 空格蹬水），头顶被水面挡住、出不了水（只能走管道）。粘土、圆环在线以上用 Air* 的重力和阻尼
	 */
	float WaterLineZ = -1.f;
	int32 SwimMinSplits = 1;
	float AirClayGravity = 1400.f;
	float AirClayDamping = 0.5f;
	float AirRingGravity = 1400.f;
	float AirRingDamping = 0.3f;
	bool HasWaterLine() const { return WaterLineZ > 0.f; }
	/** 这个高度在不在水里（整关都在水里的关卡1 永远是） */
	bool IsWaterAt(float Z) const { return bUnderwater || (HasWaterLine() && Z < WaterLineZ); }

	// ---- 角色 ----
	int32 BodyMax = 5;
	// 状态 1~5 的身高 / 身宽 = 美术逐帧动画里角色的实际尺寸（决策 P18）；状态 6 按状态 5
	float BodyHeights[5] = { 60.f, 79.f, 100.f, 128.f, 149.f };
	float BodyWidths[5] = { 60.f, 139.f, 112.f, 141.f, 147.f };
	float BodyRadiusRatio = 0.4f; // 胶囊半径 = 身宽 × 此比例（不超过半身高）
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
	float SlideMaxSpeed = 300.f;    // 在很滑的斜面上、以及刚滑出去的一小会儿，水平速度不超过这个值（滑出去的落点稳定）

	// ---- 粘土 ----
	float ClayGravity = 700.f;      // 水中下沉加速度
	float ClayDamping = 2.2f;       // 水阻（线性阻尼）
	float ClayMassKg = 10.f;
	float PierceSpeed = 90.f;       // 三角尖端刺破所需速度
	float RotateStep = 15.f;        // 滚轮每格旋转角度
	float WheelScale = 0.75f;       // 分裂轮盘美术图的缩放（试玩反馈：1.0 太大）
	float RecallTime = 0.25f;
	float SplitLockTime = 0.6f;     // 分裂/回收转换动画时长，期间不能再次分裂

	// ---- 圆环 ----
	float RingGravity = 450.f;
	float RingDamping = 1.2f;
	float RingMassKg = 2.f;
	float RingOuter = 38.f;         // 有美术图时由 LevelArt_L1.json 的 Ring.Outer / Ring.Inner 覆盖（54 / 46）
	float RingInner = 26.f;
	float PegCatch = 26.f;          // 木棍捕获区半宽
	float RingPushRatio = 0.85f;    // 角色推圆环：圆环水平速度 = 角色速度 × 此比例
	float RingPushMax = 220.f;      // 推动时圆环的最大水平速度
	float RingLiftMax = 150.f;      // 从下往上顶圆环时给的最大向上速度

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
	/** 关卡物件美术图的缩放（不影响主角、粘土、出口的门和平台）。1 = 美术原尺寸；碰撞、尖刺、落点一起缩放 */
	float ObjectScale = 1.f;
	/** 粘土（方块 / 三角 / 长条）的缩放，图和碰撞一起缩放 */
	float ClayScale = 1.f;

	// ---- 关卡规则 ----
	/** 掉到地面：角色回出生点、放下的粘土全部收回，自由的圆环回原位（音乐关02 / 03，决策 M4、M10） */
	bool bFallReset = false;
	/** 只有圆环掉到地面 1 秒后回原位，角色掉到地面不回起点（套圈关03 的地面能走，决策 K16、K18） */
	bool bRingFloorReset = false;

	static FClayTuning& Get();
	void LoadFromJson(const TSharedPtr<FJsonObject>& Json);

	float BodyHeight(int32 Body) const { return BodyHeights[FMath::Clamp(Body, 1, 5) - 1]; }
	/** 画面像素坐标（左上为原点）→ 关卡坐标 */
	FVector2D ScreenToLevel(float Px, float Py) const { return FVector2D(Px - PlayLeft, PlayBottom - Py); }
	/** 整张 1920x1080 画面的中心在关卡坐标中的位置（相机、背景、边框都对准这里） */
	FVector2D ScreenCenter() const { return ScreenToLevel(ScreenWidth * 0.5f, ScreenHeight * 0.5f); }
	float BodyRadius(int32 Body) const { return FMath::Min(BodyWidths[FMath::Clamp(Body, 1, 5) - 1] * BodyRadiusRatio, BodyHeight(Body) * 0.5f); }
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
