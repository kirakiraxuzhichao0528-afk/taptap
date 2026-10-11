// 2D 关卡灰盒：键鼠操作。
//  A/D ←/→ 移动    空格/W 跳跃（漂浮时为蹬水）
//  1/2/3 选形状    E 循环切换形状
//  按住左键：在分裂范围内预览放置，松开生成；滚轮旋转长条/三角；右键取消
//  左键点击范围内的粘土：回收     R：高亮回收范围与可回收粘土
//  F1 名称标签   F5 重置关卡（重新读取 JSON）   F9 导出程序素材 PNG
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Actor.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/ClayPiece.h"
#include "ClayPlayerController.generated.h"

class UProceduralMeshComponent;
class UFlatSpriteComponent;
class AClayPlayer;

/** 放置预览：一个只用于查询的碰撞探针 + 半透明虚影 + 下落箭头 */
UCLASS()
class TAPTAP_API AClayPreview : public AActor
{
	GENERATED_BODY()

public:
	enum class EState : uint8 { Green, Yellow, Red };

	AClayPreview();
	void SetShape(EClayShape NewShape);
	AClayPiece::FPlacementTest Evaluate(const FVector2D& Pos, float Angle, const TArray<const AActor*>& Ignore);
	void Show(bool bVisible);
	EState GetState() const { return State; }

private:
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Probe;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Ghost;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Arrow;

	EClayShape Shape = EClayShape::Count;
	EState State = EState::Yellow;
};

UCLASS()
class TAPTAP_API AClayPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AClayPlayerController();

	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;

	EClayShape GetSelectedShape() const { return Selected; }
	bool IsPlacing() const { return bPlacing; }
	AClayPreview::EState GetPreviewState() const;
	bool GetMouseWorld(FVector2D& Out) const;

private:
	void SelectShape(EClayShape Shape);
	void UpdateHighlights(AClayPlayer* ClayPawn, AClayPiece* Hovered);

	UPROPERTY(Transient)
	TObjectPtr<AClayPreview> Preview;

	EClayShape Selected = EClayShape::Block;
	float Angles[(int32)EClayShape::Count] = { 0.f, 0.f, 0.f };
	bool bPlacing = false;
	float RangeHintTimer = 0.f;
};
