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
	// 参考坐标 = 1920x1080 画面像素（与 UI 稿一致）；借助相机投影换算成屏幕坐标，自动处理窗口缩放和黑边
	auto Ref = [&](float Px, float Py)
	{
		const FVector2D L = T.ScreenToLevel(Px, Py);
		return WorldToScreen(FVector(L.X, 0.0, L.Y));
	};
	UIScale = FMath::Max((Ref(100.f, 0.f).X - Ref(0.f, 0.f).X) / 100.f, 0.1f);
	const float S = UIScale;

	// ---- 物件名称标签（F1） ----
	if (GM->bShowLabels)
	{
		TArray<AGreyboxActor*> Labeled;
		GM->GetLabeledActors(Labeled);
		for (const AGreyboxActor* A : Labeled)
		{
			const FVector2D P = WorldToScreen(A->GetLabelAnchor());
			Text(A->Label, P.X, P.Y, 14, Ink, 0.5f, true);
		}
	}

	// ---- 顶部栏（临时布局，第 3 步按 UI 稿换成美术图） ----
	{
		const FVector2D BarMin = Ref(162.f, 94.f), BarMax = Ref(1764.f, 178.f);
		Box(BarMin.X, BarMin.Y, BarMax.X - BarMin.X, BarMax.Y - BarMin.Y, FLinearColor(0.94f, 0.9f, 0.84f, 1.f));
	}
	const FVector2D Line1 = Ref(205.f, 104.f), Line2 = Ref(205.f, 140.f);
	if (Player)
	{
		// 左：身体格子 + 分裂状态
		Text(TEXT("身体"), Line1.X, Line1.Y, 17, Ink);
		const float Cell = 22.f * S;
		for (int32 i = 0; i < Player->GetBodyMax(); ++i)
		{
			const float Cx = Line1.X + 52.f * S + i * (Cell + 6.f * S);
			if (i < Player->GetBody())
			{
				Box(Cx, Line1.Y + 2.f * S, Cell, Cell, ClayCol);
			}
			Frame(Cx, Line1.Y + 2.f * S, Cell, Cell, FLinearColor(0.66f, 0.32f, 0.16f, 1.f), 2.f);
		}
		Text(FString::Printf(TEXT("%d / %d"), Player->GetBody(), Player->GetBodyMax()), Line1.X + 58.f * S + Player->GetBodyMax() * (Cell + 6.f * S), Line1.Y + 2.f * S, 15, Ink);

		const bool bSplit = PC->GetMode() != AClayPlayerController::EMode::Normal;
		const TCHAR* ShapeNames[] = { TEXT("方块"), TEXT("长条"), TEXT("三角"), TEXT("× 取消") };
		FString State;
		if (bSplit)
		{
			State = FString::Printf(TEXT("分裂中：%s（右键切换 · 左键拖动放置 · Shift 退出）"), ShapeNames[(int32)PC->GetSelectedShape()]);
		}
		else
		{
			State = Player->CanSplit() ? TEXT("Shift 分裂") : TEXT("已经是最小形态");
		}
		Text(State, Line2.X, Line2.Y, 15, bSplit ? ClayCol : Ink);

		// 中：水中状态
		const FVector2D Mid = Ref(760.f, 104.f);
		Text(Player->GetZoneText(), Mid.X, Mid.Y, 15, Accent);
	}
	// 中下：操作提示
	{
		const FVector2D Hint = Ref(760.f, 140.f);
		Text(TEXT("A/D 移动 · 空格 跳 · Shift 分裂 · 右键 切换 · 滚轮 旋转 · 点粘土 回收 · Esc 菜单"), Hint.X, Hint.Y, 13, Ink);
	}
	// 右：目标
	{
		const FVector2D R1 = Ref(1500.f, 104.f), R2 = Ref(1500.f, 140.f);
		Text(FString::Printf(TEXT("圆环  %d / %d"), GM->RingsDone, GM->RingsTotal), R1.X, R1.Y, 17, GM->RingsDone >= GM->RingsTotal && GM->RingsTotal > 0 ? Accent : Ink);
		Text(FString::Printf(TEXT("奖励  %d / %d"), GM->StarsGot, GM->StarsTotal), R2.X, R2.Y, 17, Ink);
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
		const FVector2D P = Ref(960.f, 196.f);
		Text(Hint, P.X, P.Y, 18, Col, 0.5f, true);
	}

	// ---- 消息 ----
	if (GM->MessageTimer > 0.f && !GM->Message.IsEmpty())
	{
		FLinearColor Col = Ink;
		Col.A = FMath::Clamp(GM->MessageTimer * 2.f, 0.f, 1.f);
		const FVector2D P = Ref(960.f, 246.f);
		Text(GM->Message, P.X, P.Y, 20, Col, 0.5f, true);
	}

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

	// ---- 暂停菜单（正式样式等 UI 稿） ----
	if (PC && PC->IsMenuOpen())
	{
		Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.1f, 0.05f, 0.08f, 0.45f));
		const float Cx = Canvas->ClipX * 0.5f;
		const float PanelW = 320.f * S, ItemH = 52.f * S;
		const float Top = Canvas->ClipY * 0.5f - (AClayPlayerController::NumMenuItems * ItemH + 90.f * S) * 0.5f;
		Box(Cx - PanelW * 0.5f, Top, PanelW, AClayPlayerController::NumMenuItems * ItemH + 110.f * S, Paper);
		Text(TEXT("暂停"), Cx, Top + 18.f * S, 26, Accent, 0.5f);

		TArray<FBox2D> Rects;
		for (int32 i = 0; i < AClayPlayerController::NumMenuItems; ++i)
		{
			const float Iy = Top + 72.f * S + i * ItemH;
			const FBox2D Rect(FVector2D(Cx - PanelW * 0.4f, Iy), FVector2D(Cx + PanelW * 0.4f, Iy + ItemH - 8.f * S));
			Rects.Add(Rect);
			const bool bSel = i == PC->GetMenuIndex();
			if (bSel)
			{
				Box(Rect.Min.X, Rect.Min.Y, Rect.GetSize().X, Rect.GetSize().Y, FLinearColor(0.91f, 0.52f, 0.29f, 0.25f));
				Frame(Rect.Min.X, Rect.Min.Y, Rect.GetSize().X, Rect.GetSize().Y, ClayCol, 2.f);
			}
			Text(AClayPlayerController::MenuItemName(i), Cx, Iy + 8.f * S, 18, bSel ? ClayCol : Ink, 0.5f);
		}
		PC->SetMenuRects(Rects);
		if (!PC->GetMenuNote().IsEmpty())
		{
			Text(PC->GetMenuNote(), Cx, Top + 72.f * S + AClayPlayerController::NumMenuItems * ItemH + 4.f * S, 13, Accent, 0.5f);
		}
	}
}
