#include "Greybox/ClayHUD.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayPlayerController.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "CanvasItem.h"
#include "Engine/Font.h"
#include "Misc/Paths.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"

namespace
{
	const FLinearColor Ink(0.16f, 0.09f, 0.12f, 1.f);
	const FLinearColor Paper(1.f, 0.98f, 0.99f, 0.88f);
	const FLinearColor Accent(0.69f, 0.34f, 0.49f, 1.f);
	const FLinearColor ClayCol(0.91f, 0.52f, 0.29f, 1.f);

}

void AClayHUD::BeginPlay()
{
	Super::BeginPlay();
	// Canvas 文字必须用 UFont；这里在运行时拼一个带中文回退的复合字体
	HudFont = NewObject<UFont>(this);
	HudFont->FontCacheType = EFontCacheType::Runtime;
	FCompositeFont& Composite = HudFont->GetMutableInternalCompositeFont();
	const FString Dir = FPaths::EngineContentDir() / TEXT("Slate/Fonts");
	Composite.DefaultTypeface.AppendFont(TEXT("Regular"), Dir / TEXT("Roboto-Regular.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	Composite.FallbackTypeface.Typeface.AppendFont(TEXT("Regular"), Dir / TEXT("DroidSansFallback.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
}

FSlateFontInfo AClayHUD::Font(int32 Size) const
{
	return FSlateFontInfo(HudFont.Get(), (float)FMath::Max(Size, 6), TEXT("Regular"));
}

FVector2D AClayHUD::TextSize(const FString& Str, int32 Size) const
{
	if (HudFont && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, Font(Size));
	}
	return FVector2D(Str.Len() * Size * 0.9f, Size * 1.3f);
}

void AClayHUD::Text(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX, bool bBackground)
{
	const int32 Px = FMath::RoundToInt(Size * UIScale);
	const FVector2D Sz = TextSize(Str, Px);
	const float Left = X - Sz.X * AlignX;
	if (bBackground)
	{
		const float Pad = 4.f * UIScale;
		Box(Left - Pad, Y - Pad * 0.5f, Sz.X + Pad * 2.f, Sz.Y + Pad, Paper);
	}
	FCanvasTextItem Item(FVector2D(Left, Y), FText::FromString(Str), Font(Px), Color);
	Canvas->DrawItem(Item);
}

void AClayHUD::Box(float X, float Y, float W, float H, const FLinearColor& Color)
{
	FCanvasTileItem Tile(FVector2D(X, Y), FVector2D(W, H), Color);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
}

void AClayHUD::Frame(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness)
{
	FCanvasBoxItem Item(FVector2D(X, Y), FVector2D(W, H));
	Item.LineThickness = Thickness;
	Item.SetColor(Color);
	Canvas->DrawItem(Item);
}

FVector2D AClayHUD::WorldToScreen(const FVector& World) const
{
	const FVector S = Project(World, false);
	return FVector2D(S.X, S.Y);
}

void AClayHUD::DrawHUD()
{
	Super::DrawHUD();
	AClayGameMode* GM = AClayGameMode::Get(this);
	AClayPlayerController* PC = Cast<AClayPlayerController>(PlayerOwner);
	AClayPlayer* Player = PC ? Cast<AClayPlayer>(PC->GetPawn()) : nullptr;
	if (!GM || !Canvas || !HudFont)
	{
		return;
	}
	const FClayTuning& T = FClayTuning::Get();
	UIScale = Canvas->ClipY / 900.f;
	const float S = UIScale;

	// ---- 物件名称标签（对应设计文档里的灰盒示意图） ----
	if (GM->bShowLabels)
	{
		TArray<AGreyboxActor*> Labeled;
		GM->GetLabeledActors(Labeled);
		for (const AGreyboxActor* A : Labeled)
		{
			const FVector2D P = WorldToScreen(A->GetLabelAnchor());
			Text(A->Label, P.X, P.Y, 12, Ink, 0.5f, true);
		}
	}

	// ---- 左上：身体 ----
	float X = 16.f * S, Y = 14.f * S;
	if (Player)
	{
		Box(X - 6.f * S, Y - 6.f * S, 330.f * S, 92.f * S, Paper);
		Text(TEXT("身体"), X, Y, 15, Ink);
		const float Cell = 22.f * S;
		for (int32 i = 0; i < Player->GetBodyMax(); ++i)
		{
			const float Cx = X + 48.f * S + i * (Cell + 6.f * S);
			if (i < Player->GetBody())
			{
				Box(Cx, Y + 1.f * S, Cell, Cell, ClayCol);
			}
			Frame(Cx, Y + 1.f * S, Cell, Cell, FLinearColor(0.66f, 0.32f, 0.16f, 1.f), 2.f);
		}
		Text(FString::Printf(TEXT("已分裂 %d 块"), Player->Splits()), X + 48.f * S + Player->GetBodyMax() * (Cell + 6.f * S) + 4.f * S, Y + 2.f * S, 13, Ink);
		Text(Player->GetZoneText(), X, Y + 32.f * S, 13, Accent);

		// 形状选择
		const EClayShape Selected = PC->GetSelectedShape();
		const TCHAR* Names[] = { TEXT("1 方块"), TEXT("2 长条"), TEXT("3 三角") };
		for (int32 i = 0; i < 3; ++i)
		{
			const float Sx = X + i * 92.f * S;
			const float Sy = Y + 54.f * S;
			const bool bSel = (int32)Selected == i;
			const FGreyArt Art = GreyArt::Clay(this, (EClayShape)i);
			if (Art.Texture)
			{
				const float Aspect = Art.Size.X / Art.Size.Y;
				const float IconH = 20.f * S;
				const float IconW = FMath::Min(IconH * Aspect, 34.f * S);
				FCanvasTileItem Icon(FVector2D(Sx, Sy + (IconH - IconW / Aspect) * 0.5f), Art.Texture->GetResource(), FVector2D(IconW, IconW / Aspect), FLinearColor::White);
				Icon.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(Icon);
			}
			Text(Names[i], Sx + 38.f * S, Sy + 1.f * S, 13, bSel ? ClayCol : Ink);
			if (bSel)
			{
				Frame(Sx - 4.f * S, Sy - 4.f * S, 88.f * S, 28.f * S, ClayCol, 2.5f);
			}
		}
		Text(TEXT("E 切换"), X + 282.f * S, Y + 56.f * S, 11, Accent);
	}

	// ---- 右上：目标 ----
	{
		const float W = 200.f * S;
		const float Rx = Canvas->ClipX - W - 16.f * S;
		Box(Rx - 6.f * S, Y - 6.f * S, W + 12.f * S, 60.f * S, Paper);
		Text(FString::Printf(TEXT("圆环  %d / %d"), GM->RingsDone, GM->RingsTotal), Rx, Y, 15, GM->RingsDone >= GM->RingsTotal && GM->RingsTotal > 0 ? Accent : Ink);
		Text(FString::Printf(TEXT("奖励  %d / %d"), GM->StarsGot, GM->StarsTotal), Rx, Y + 26.f * S, 15, Ink);
	}

	// ---- 放置状态 ----
	if (PC && PC->IsPlacing())
	{
		FString Hint;
		FLinearColor Col;
		switch (PC->GetPreviewState())
		{
		case AClayPreview::EState::Green: Hint = TEXT("绿色：接触到支点，放下后稳定存在"); Col = FLinearColor(0.15f, 0.55f, 0.25f, 1.f); break;
		case AClayPreview::EState::Yellow: Hint = TEXT("黄色：没有支撑，松手后会立刻下落"); Col = FLinearColor(0.7f, 0.5f, 0.05f, 1.f); break;
		default: Hint = TEXT("红色：和物体重叠，不能放在这里"); Col = FLinearColor(0.75f, 0.15f, 0.15f, 1.f); break;
		}
		Text(Hint, Canvas->ClipX * 0.5f, 50.f * S, 16, Col, 0.5f, true);
	}

	// ---- 消息 ----
	if (GM->MessageTimer > 0.f && !GM->Message.IsEmpty())
	{
		FLinearColor Col = Ink;
		Col.A = FMath::Clamp(GM->MessageTimer * 2.f, 0.f, 1.f);
		Text(GM->Message, Canvas->ClipX * 0.5f, 120.f * S, 18, Col, 0.5f, true);
	}

	// ---- 操作提示 ----
	Text(TEXT("A/D 移动   空格 跳/蹬水   按住左键 放置（滚轮旋转 右键取消）   左键点粘土 回收   R 范围   F1 标签   F5 重置"),
		Canvas->ClipX * 0.5f, 16.f * S, 12, Ink, 0.5f, true);

	// ---- 通关 ----
	if (GM->bComplete)
	{
		Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.2f, 0.05f, 0.12f, 0.35f));
		const float Cx = Canvas->ClipX * 0.5f, Cy = Canvas->ClipY * 0.4f;
		Box(Cx - 220.f * S, Cy - 30.f * S, 440.f * S, 150.f * S, Paper);
		Text(TEXT("通关！"), Cx, Cy - 10.f * S, 36, Accent, 0.5f);
		Text(FString::Printf(TEXT("收集奖励 %d / %d"), GM->StarsGot, GM->StarsTotal), Cx, Cy + 50.f * S, 18, Ink, 0.5f);
		Text(TEXT("按 F5 重新开始"), Cx, Cy + 84.f * S, 14, Ink, 0.5f);
	}
}
