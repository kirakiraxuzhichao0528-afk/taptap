// 2D 关卡灰盒：角色分裂出来的一块粘土（方块 / 长条 / 三角）。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Greybox/ClayTuning.h"
#include "ClayPiece.generated.h"

class UProceduralMeshComponent;
class UFlatSpriteComponent;
class AClayPlayer;

UCLASS()
class TAPTAP_API AClayPiece : public AActor
{
	GENERATED_BODY()

public:
	AClayPiece();

	/** 生成后立即调用。bStuck = 绿色放置（黏住不动）；否则是会下落的动态刚体 */
	void Init(EClayShape InShape, float InAngle, bool bInStuck, bool bInBonus);

	virtual void Tick(float DeltaSeconds) override;

	void SetStuck(bool bNewStuck);
	void BeginRecall(AClayPlayer* Target);
	/** 0 = 普通，1 = 鼠标悬停可回收，2 = 按 R 时的范围高亮 */
	void SetHighlight(int32 Mode);

	bool ContainsPoint(const FVector2D& P) const;
	void GetWorldOutline(TArray<FVector2D>& Out, float Inflate = 0.f) const;
	FVector2D GetTipWorld() const;
	FVector2D GetPos2D() const;
	float GetAngle() const;

	EClayShape GetShape() const { return Shape; }
	bool IsStuck() const { return bStuck; }
	bool IsBonus() const { return bBonus; }
	bool IsRecalling() const { return bRecalling; }

	UProceduralMeshComponent* GetBody() const { return Body; }

	/** 生成碰撞体（局部坐标轮廓沿 Y 挤出） */
	static void BuildConvex(UProceduralMeshComponent* Mesh, EClayShape Shape, float Inflate);

	/** 放置判定结果 */
	struct FPlacementTest
	{
		bool bBlocked = false; // 与实体重叠，不能放
		bool bTouch = false;   // 接触到任意支点（预览绿色）
		bool bSticky = false;  // 接触到静态支点（放下后黏住）
	};
	/** 用 Probe 的碰撞形状在给定位姿做重叠测试；Ignore 中的 Actor 不参与 */
	static FPlacementTest TestPlacement(const UWorld* World, const UPrimitiveComponent* Probe, const FVector& Pos, const FQuat& Rot, const TArray<const AActor*>& Ignore);

private:
	UFUNCTION()
	void OnBodyHit(UPrimitiveComponent* HitComp, AActor* Other, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProceduralMeshComponent> Body;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Glow;

	EClayShape Shape = EClayShape::Block;
	bool bStuck = false;
	bool bBonus = false;
	bool bRecalling = false;
	int32 Highlight = 0;
	float RecallAlpha = 0.f;
	FVector RecallStart;
	TWeakObjectPtr<AClayPlayer> RecallTarget;
	FVector LastVelocity = FVector::ZeroVector;
	float Time = 0.f;
};
