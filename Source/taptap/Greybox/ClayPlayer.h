// 2D 关卡灰盒：粘土小人。身体由若干块粘土组成，分裂越多越小越轻，水中可活动的高度区间随之改变。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ClayPlayer.generated.h"

class UFlatSpriteComponent;
class AClayPiece;

UCLASS()
class TAPTAP_API AClayPlayer : public ACharacter
{
	GENERATED_BODY()

public:
	AClayPlayer(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void MoveInput(float Axis);
	void JumpInput();

	// ---- 身体 ----
	int32 GetBodyMax() const { return BodyMax; }
	int32 GetBody() const { return BodyMax - Splits(); }
	int32 Splits() const;
	bool CanSplit() const { return GetBody() >= 2; }
	/** 分裂 / 回收的转换动画期间，不能再次分裂 */
	bool IsTransforming() const { return TransformTimer > 0.f; }
	void OnPiecePlaced(AClayPiece* Piece);
	void OnPieceReturned(AClayPiece* Piece);
	bool OwnsPiece(const AClayPiece* Piece) const;

	FVector2D GetCenter2D() const;
	bool InRange(const FVector2D& Point) const;
	void SetRangeVisible(bool bVisible, float Opacity = 1.f);

	/** 水中状态描述（HUD 用） */
	FString GetZoneText() const;

private:
	void ApplyBodySize(bool bInitial);
	/** 角色推圆环：不走物理碰撞（会被弹飞），按角色速度可控地推着走 */
	void PushRings();
	void UpdateVertical(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> RangeSprite;

	TArray<TWeakObjectPtr<AClayPiece>> Pieces;
	int32 BodyMax = 5;
	int32 AppliedBody = -1;
	float KickCooldown = 0.f;
	float TransformTimer = 0.f;
	float Time = 0.f;
	float SquashTime = 0.f;
	bool bFacingLeft = false;
	bool bInFlow = false;
};
