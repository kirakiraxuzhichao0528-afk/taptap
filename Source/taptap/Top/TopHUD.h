// 陀螺关：HUD（G-1 灰盒版）。左上转速条 + 冲刺冷却，左下按键提示，F1 调试面板，中间消息。
// 正式 UI（沿用顶部栏、暂停菜单）在 G-6 再接。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "TopHUD.generated.h"

class UFont;

UCLASS()
class TAPTAP_API ATopHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

private:
	void Text(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX = 0.f);
	void Box(float X, float Y, float W, float H, const FLinearColor& Color);
	FVector2D TextSize(const FString& Str, int32 Px) const;

	UPROPERTY(Transient)
	TObjectPtr<UFont> HudFont;

	/** 1920 宽画面 → 实际画布的缩放 */
	float UIScale = 1.f;
};
