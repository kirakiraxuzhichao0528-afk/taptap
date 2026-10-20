// 陀螺关 G-7：程序化网格画面（决策 G37）。三角形 + 每个顶点一个颜色，材质沿用 2D 关卡的半透明不受光精灵材质 + 白贴图，
// 同一个网格里按添加顺序从下往上画。光照方向统一在左上（LightDir），金属高光固定不随陀螺转。
// 场地（盆、护栏、外壳、切割垫）、装置、陀螺的各个组件、轴尖划痕都用它画；UI 不用。
// 设计见 Docs/系统设计/陀螺关-G7陀螺盘战场.md 第 5 节。
#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "GameFramework/Actor.h"
#include "TopMesh.generated.h"

class ATop;
struct FTopZone;
struct FTopPillar;
struct FTopBall;

/** 一支画笔：往缓冲里加三角形，Commit 时一次性提交 */
UCLASS()
class TAPTAP_API UTopMeshComponent : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	UTopMeshComponent(const FObjectInitializer& ObjectInitializer);

	/** 半透明排序（同 UFlatSpriteComponent::SetLayer） */
	void SetLayer(int32 SortPriority);

	void Begin();
	void Commit();
	int32 NumVerts() const { return Verts.Num(); }

	void Tri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& CA, const FLinearColor& CB, const FLinearColor& CC);
	void Tri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Col) { Tri(A, B, C, Col, Col, Col); }
	void Quad(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, const FLinearColor& CA, const FLinearColor& CB, const FLinearColor& CC, const FLinearColor& CD);
	void Quad(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, const FLinearColor& Col) { Quad(A, B, C, D, Col, Col, Col, Col); }
	/** 实心圆（中心色 → 边缘色渐变） */
	void Disc(const FVector2D& C, float R, const FLinearColor& Center, const FLinearColor& Edge, int32 Seg = 32);
	void Disc(const FVector2D& C, float R, const FLinearColor& Col, int32 Seg = 32) { Disc(C, R, Col, Col, Seg); }
	/** 圆环的一段（角度：度，逆时针；内圈色 → 外圈色） */
	void Ring(const FVector2D& C, float R0, float R1, const FLinearColor& Inner, const FLinearColor& Outer, float A0 = 0.f, float A1 = 360.f, int32 Seg = 64);
	/** 粗线段 */
	void Line(const FVector2D& A, const FVector2D& B, float Width, const FLinearColor& Col);
	void Line(const FVector2D& A, const FVector2D& B, float Width, const FLinearColor& CA, const FLinearColor& CB);
	/** 凸多边形 / 星形（以 Center 为扇心） */
	void Fan(const FVector2D& Center, const TArray<FVector2D>& Outline, const FLinearColor& CenterCol, const FLinearColor& EdgeCol);
	/** 每个顶点自己的颜色的扇形 */
	void FanColored(const FVector2D& Center, const FLinearColor& CenterCol, const TArray<FVector2D>& Outline, const TArray<FLinearColor>& EdgeCols);

private:
	TArray<FVector> Verts;
	TArray<int32> Tris;
	TArray<FLinearColor> Colors;
	bool bCreated = false;
	int32 LastVertCount = -1;
	int32 LastTriCount = -1;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> Material;
};

/** 统一的配色、光照 */
namespace TopLook
{
	FLinearColor Hex(uint32 RGB, float A = 1.f);
	/** 线性颜色（KindColor 之类）→ 顶点色用的值 */
	FLinearColor FromLinear(const FLinearColor& C);
	FLinearColor Mul(const FLinearColor& C, float K, float A = -1.f);
	FLinearColor WithA(const FLinearColor& C, float A);
	/** 光从左上照过来：法线（俯视的 xy 偏移 + z）的亮度 0～1 */
	float Light(const FVector2D& NormalXY, float NormalZ);
	/** 金属高光：方向 Dir（俯视）对着左上时最亮 */
	float Metal(const FVector2D& Dir);
}

/** 陀螺盘场地：切割垫、外壳、护栏、盆（静态，建一次），装置、轴尖划痕（每帧更新） */
UCLASS()
class TAPTAP_API ATopStadiumVisual : public AActor
{
	GENERATED_BODY()

public:
	ATopStadiumVisual();
	/** 建静态的部分 */
	void Build(const TArray<FTopZone>& Zones, const TArray<FTopPillar>& Pillars);
	/** 每帧：转盘、加速道箭头、钢琴键、磁铁脉动、谱号底座、划痕 */
	void Render(const TArray<FTopZone>& Zones, const TArray<FTopPillar>& Pillars, const TArray<TWeakObjectPtr<ATop>>& Tops, const TArray<FTopBall>& Balls, float Now);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTopMeshComponent> Ground;     // 切割垫 + 外壳 + 盆 + 护栏（静态）
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTopMeshComponent> Devices;    // 装置（每帧）
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTopMeshComponent> Trails;     // 轴尖划痕（每帧）
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTopMeshComponent> RailTop;    // 护栏上的钢琴键（每帧，盖在陀螺下面一层）
};

namespace TopBodyMesh
{
	/** 按配件 / 种类 / 转速 / 倾斜画一只陀螺（影子、轴尖、配重盘、攻击环、核心、转向箭头、运动模糊） */
	void Draw(UTopMeshComponent& M, const ATop& Top, float SpinRate, float Opacity, float Pop);
}
