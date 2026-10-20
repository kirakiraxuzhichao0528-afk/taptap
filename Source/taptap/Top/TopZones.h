// 陀螺关：场地区块（G-4，决策 G7、G28～G30）。
// 每种区块对所有陀螺生效：推力（加速度，和体型无关）、额外阻尼、冲量（越重推得越近）。
// 布局写在 Level3_Layout.json 的 "zones"；效果和画面见 Docs/系统设计/陀螺关-G4场地区块.md。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxArt.h"

class ATop;
class ATopProp;
class FJsonObject;

enum class ETopZoneType : uint8
{
	Turntable, // 旋转唱盘
	Magnet,    // 磁铁区
	Seesaw,    // 跷跷板斜面
	Bowl,      // 碗形凹地
	Speaker,   // 音箱冲击波
	Current,   // 水流
	Bubbles,   // 泡泡减速区
	Staff,     // 五线谱音乐流
	Piano,     // 钢琴键弹跳区
	// ---- G-7 陀螺盘上的装置（决策 G41） ----
	Track,     // 环形加速道（五线谱）：盆壁上的一段圆环，沿切线推
	RailKeys,  // 护栏上的钢琴键弹跳段：键依次弹起，碰到弹起的键往盆里弹
	// ---- G-8 场地组件（决策 G45、G46） ----
	Ice,       // 冰面：几乎没摩擦
	Mat,       // 防滑胶垫：抓地强、急停、掉转速
	Hill,      // 小山包：凸起，往外推
	Vortex,    // 小漩涡坑：凹下，往里拉 + 打转
	Rack,      // 齿条护栏段：顺着滚回转速、逆着擦掉转速
	Sweeper,   // 旋转搅拌臂
	Ramp,      // 跳台：冲上去腾空
};

/** 地面对陀螺的影响（G-8 冰面 / 胶垫）：乘在抓地、阻尼、推力上，外加每秒掉的转速 */
struct FTopSurface
{
	float Grip = 1.f;
	float DampMul = 1.f;
	float DampAdd = 0.f;
	float AccelMul = 1.f;
	float Drain = 0.f;
};

struct FTopZone
{
	ETopZoneType Type = ETopZoneType::Bowl;
	FVector2D Pos = FVector2D::ZeroVector;
	/** 圆形区块的半径 */
	float Radius = 400.f;
	/** 长条区块：长、宽、方向（度，逆时针，0 = 向右；水流 / 五线谱沿这个方向推） */
	float Length = 1000.f;
	float Width = 250.f;
	float Angle = 0.f;
	/** 效果强度倍数（1 = 默认） */
	float Strength = 1.f;
	/** 周期（跷跷板一个来回、音箱两次冲击波之间、钢琴键弹起间隔） */
	float Period = 0.f;
	/** G-7 圆环类装置：半径范围、角度范围（度，逆时针，0 = 右）、推的方向（+1 逆时针）、键数 */
	float R0 = 0.f;
	float R1 = 0.f;
	float A0 = 0.f;
	float A1 = 0.f;
	float Dir = 1.f;
	int32 Keys = 8;
	/** G-8 搅拌臂：角速度（度/秒，逆时针为正）、臂数（1 = 一根，2 = 两头） */
	float AngVel = 60.f;
	int32 Arms = 2;

	// ---- 运行时 ----
	float Timer = 0.f;
	/** 跷跷板：-1～1，正 = 沿方向往下坡 */
	float Tilt = 0.f;
	/** 音箱：冲击波当前半径（< 0 = 没有）、第几次 */
	float WaveR = -1.f;
	int32 WaveId = 0;
	/** 钢琴键：当前弹起的键、第几次弹起 */
	int32 Key = -1;
	int32 PopId = 0;
	float SpinAngle = 0.f;
	TArray<TWeakObjectPtr<ATopProp>> Props;

	FVector2D Axis() const;
	FVector2D Side() const { const FVector2D A = Axis(); return FVector2D(-A.Y, A.X); }
	bool IsRect() const;
	/** 点 P 是否在区块内（Margin 向外放宽） */
	bool Contains(const FVector2D& P, float Margin = 0.f) const;
	/** 点 P 在长条坐标里的位置：X 沿方向（-长/2～+长/2），Y 沿侧向 */
	FVector2D ToLocal(const FVector2D& P) const;
	FVector2D FromLocal(const FVector2D& L) const;
};

namespace TopZones
{
	constexpr int32 PianoKeys = 12;
	/** 区块类型的 JSON 名字（turntable / magnet / seesaw / bowl / speaker / current / bubbles / staff / piano / track / railkeys） */
	bool ParseType(const FString& Name, ETopZoneType& Out);
	/** 角度 A 在不在 [A0, A1] 这段弧里（逆时针，可以跨 0°） */
	bool InArc(float A, float A0, float A1);
	/** 钢琴键段：角度 A 下面是第几个键（不在段里 = -1） */
	int32 RailKeyAt(const FTopZone& Z, float A);
	const TCHAR* TypeName(ETopZoneType T);
	/** 读一个区块；默认值按类型填 */
	FTopZone FromJson(const FJsonObject& Obj, ETopZoneType Type);

	/** 推进计时（跷跷板倾斜、冲击波、钢琴键） */
	void Tick(FTopZone& Z, float Dt);

	/** 地形坡度（G-8 小山包 / 漩涡坑，不含盆本身）：P 处往「下坡」的加速度；漩涡另外给打转的加速度 */
	FVector2D TerrainAccel(const FTopZone& Z, const FVector2D& P, FVector2D& OutSwirl);
	/** 地面材质（冰面 / 胶垫），叠到 Surf 上；不在里面返回 false */
	bool Surface(const FTopZone& Z, const FVector2D& P, FTopSurface& Surf);
	/** 搅拌臂的第 Arm 根杆：从支点到端点 */
	void SweeperArm(const FTopZone& Z, int32 Arm, FVector2D& OutA, FVector2D& OutB);

	/** 这个区块对陀螺的推力和额外阻尼（不在区块里时返回 false） */
	bool Force(const FTopZone& Z, const ATop& Top, FVector2D& OutAccel, float& OutExtraDamping);
	/**
	 * 冲量类效果（冲击波、钢琴键）：这一步要不要推这只陀螺。
	 * 每只陀螺每次冲击波 / 每次弹起只吃一次（记在 ATop::ZoneMarks）。
	 */
	bool Impulse(const FTopZone& Z, int32 ZoneIndex, ATop& Top, FVector2D& OutImpulse, float& OutDamage);

	using FMakeProp = TFunctionRef<ATopProp*(const FGreyArt& Art, const FVector2D& Center, const FVector2D& Size, float Angle, int32 Layer, const FLinearColor& Tint)>;
	/** 生成区块的画面 */
	void BuildVisual(FTopZone& Z, const UObject* Ctx, FMakeProp MakeProp);
	/** 每帧更新画面（唱盘转、磁场脉动、木板明暗、冲击波圈、键发亮、泡泡漂） */
	void RenderVisual(FTopZone& Z, float Now);
}
