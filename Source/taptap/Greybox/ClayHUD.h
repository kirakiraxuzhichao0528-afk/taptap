// 2D 关卡灰盒：HUD（身体格数、当前形状、圆环/奖励进度、物件名称标签、操作提示）
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ClayHUD.generated.h"

UCLASS()
class TAPTAP_API AClayHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;

private:
	FSlateFontInfo Font(int32 Size) const;

	FVector2D TextSize(const FString& Text, int32 Size) const;
	void Text(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX = 0.f, bool bBackground = false);
	void Box(float X, float Y, float W, float H, const FLinearColor& Color);
	void Frame(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness = 2.f);
	FVector2D WorldToScreen(const FVector& World) const;

	/** 运行时字体：Roboto + DroidSansFallback（中文） */
	UPROPERTY(Transient)
	TObjectPtr<class UFont> HudFont;

	float UIScale = 1.f;
};
