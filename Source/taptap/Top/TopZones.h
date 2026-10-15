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
	/** 区块类型的 JSON 名字（turntable / magnet / seesaw / bowl / speaker / current / bubbles / staff / piano） */
	bool ParseType(const FString& Name, ETopZoneType& Out);
	const TCHAR* TypeName(ETopZoneType T);
	/** 读一个区块；默认值按类型填 */
	FTopZone FromJson(const FJsonObject& Obj, ETopZoneType Type);

	/** 推进计时（跷跷板倾斜、冲击波、钢琴键） */
	void Tick(FTopZone& Z, float Dt);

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
