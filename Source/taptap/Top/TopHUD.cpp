#include "Top/TopHUD.h"
#include "Top/TopActor.h"
#include "Top/TopGameMode.h"
#include "Top/TopTuning.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "CanvasItem.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Misc/Paths.h"

namespace
{
	const FLinearColor Cream(0.96f, 0.92f, 0.82f, 1.f);
	const FLinearColor Panel(0.16f, 0.12f, 0.11f, 0.72f);
	const TCHAR* FontFacePath = TEXT("/Game/Art/UI/FF_IPix.FF_IPix");
}

void ATopHUD::BeginPlay()
{
	Super::BeginPlay();
	// 同 2D 关卡的 HUD：运行时拼复合字体，主字体 IPix，缺字时用 DroidSansFallback
	HudFont = NewObject<UFont>(this);
	HudFont->FontCacheType = EFontCacheType::Runtime;
	FCompositeFont& Composite = HudFont->GetMutableInternalCompositeFont();
	const FString SlateFonts = FPaths::EngineContentDir() / TEXT("Slate/Fonts");
	if (const UFontFace* Face = LoadObject<UFontFace>(nullptr, FontFacePath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		FTypefaceEntry& Entry = Composite.DefaultTypeface.Fonts.Add_GetRef(FTypefaceEntry(TEXT("Regular")));
		Entry.Font = FFontData(Face);
	}
	else
	{
		Composite.DefaultTypeface.AppendFont(TEXT("Regular"), SlateFonts / TEXT("Roboto-Regular.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}
	Composite.FallbackTypeface.Typeface.AppendFont(TEXT("Regular"), SlateFonts / TEXT("DroidSansFallback.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
}

FVector2D ATopHUD::TextSize(const FString& Str, int32 Px) const
{
	if (HudFont && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, FSlateFontInfo(HudFont.Get(), (float)Px, TEXT("Regular")));
	}
	return FVector2D(Str.Len() * Px * 0.9f, Px * 1.3f);
}

void ATopHUD::Text(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX)
{
	const int32 Px = FMath::Max(6, FMath::RoundToInt(Size * UIScale));
	const FVector2D Sz = TextSize(Str, Px);
	FCanvasTextItem Item(FVector2D(X * UIScale - Sz.X * AlignX, Y * UIScale), FText::FromString(Str), FSlateFontInfo(HudFont.Get(), (float)Px, TEXT("Regular")), Color);
	Canvas->DrawItem(Item);
}

void ATopHUD::Box(float X, float Y, float W, float H, const FLinearColor& Color)
{
	FCanvasTileItem Tile(FVector2D(X, Y) * UIScale, FVector2D(W, H) * UIScale, Color);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
}

void ATopHUD::DrawHUD()
{
	Super::DrawHUD();
	ATopGameMode* GM = ATopGameMode::Get(this);
	if (!GM || !Canvas || !HudFont)
	{
		return;
	}
	UIScale = Canvas->ClipX / 1920.f;
	const FTopTuning& T = FTopTuning::Get();
	const ATop* P = GM->GetPlayerTop();

	// ---- 左上：转速 + 冲刺 ----
	Box(24.f, 24.f, 470.f, 112.f, Panel);
	if (P)
	{
		const float Frac = P->SpinFrac();
		Text(TEXT("转速"), 44.f, 36.f, 26, Cream);
		Text(FString::Printf(TEXT("%.0f / %.0f"), FMath::Max(P->Spin, 0.f), T.MaxSpin), 474.f, 38.f, 22, Cream, 1.f);
		const FLinearColor BarColor = Frac > 0.5f ? FLinearColor(0.45f, 0.8f, 0.4f, 1.f)
			: Frac > T.LowSpinFrac ? FLinearColor(0.95f, 0.78f, 0.3f, 1.f) : FLinearColor(0.92f, 0.32f, 0.26f, 1.f);
		Box(44.f, 74.f, 430.f, 18.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		Box(44.f, 74.f, 430.f * Frac, 18.f, BarColor);

		const float Ready = T.DashCooldown > 0.f ? 1.f - P->DashCooldownLeft / T.DashCooldown : 1.f;
		Text(TEXT("冲刺"), 44.f, 100.f, 20, Cream);
		Box(110.f, 108.f, 160.f, 10.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		Box(110.f, 108.f, 160.f * Ready, 10.f, Ready >= 1.f ? FLinearColor(0.5f, 0.75f, 0.98f, 1.f) : FLinearColor(0.5f, 0.55f, 0.6f, 1.f));
		if (P->bBrake && P->IsAlive())
		{
			Text(TEXT("稳住中"), 300.f, 100.f, 20, FLinearColor(0.5f, 0.75f, 0.98f, 1.f));
		}
	}

	// ---- 左下：按键提示 ----
	Box(24.f, 1080.f - 64.f, 1060.f, 40.f, Panel);
	Text(TEXT("WASD 移动    空格 冲刺    Shift 稳住    R 重来    F5 重读布局    F1 调试"), 44.f, 1080.f - 58.f, 22, Cream);

	// ---- 中间：消息 ----
	if (GM->MessageTimer > 0.f && !GM->Message.IsEmpty())
	{
		const int32 Px = FMath::RoundToInt(40 * UIScale);
		const FVector2D Sz = TextSize(GM->Message, Px) / UIScale;
		Box(960.f - Sz.X * 0.5f - 30.f, 220.f, Sz.X + 60.f, Sz.Y + 30.f, Panel);
		Text(GM->Message, 960.f, 235.f, 40, Cream, 0.5f);
	}

	// ---- F1：调试 ----
	if (GM->bShowDebug && P)
	{
		const FTopHitInfo& H = GM->LastHit;
		TArray<FString> Lines;
		Lines.Add(FString::Printf(TEXT("位置 (%.0f, %.0f)  速度 %.0f"), P->Pos.X, P->Pos.Y, P->Vel.Size()));
		Lines.Add(FString::Printf(TEXT("半径 %.0f  质量 %.2f%s"), P->Radius, P->Mass, P->bBrake ? TEXT("（稳住 ×抗撞)") : TEXT("")));
		if (H.Time >= 0.0)
		{
			Lines.Add(FString::Printf(TEXT("上次撞击：接近 %.0f，我掉 %.1f，对方掉 %.1f"), H.Closing, H.DamageToPlayer, H.DamageToOther));
			Lines.Add(H.OtherRadius > 0.f ? FString::Printf(TEXT("对方半径 %.0f（%.1f 倍）"), H.OtherRadius, H.OtherRadius / P->Radius) : FString(TEXT("撞的是墙 / 柱")));
		}
		Lines.Add(FString::Printf(TEXT("陀螺 %d 只"), GM->GetTops().Num()));
		const float X = 1920.f - 24.f - 560.f;
		Box(X, 24.f, 560.f, 20.f + Lines.Num() * 30.f, Panel);
		for (int32 i = 0; i < Lines.Num(); ++i)
		{
			Text(Lines[i], X + 18.f, 34.f + i * 30.f, 20, Cream);
		}
	}
}
