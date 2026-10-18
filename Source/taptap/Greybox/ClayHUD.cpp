#include "Greybox/ClayHUD.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayPlayerController.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/GreyboxPauseMenu.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "Engine/Texture2D.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "CanvasItem.h"
#include "Misc/Paths.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"

namespace
{
	// 颜色取自 UI 稿
	const FLinearColor Ink(0.22f, 0.17f, 0.15f, 1.f);        // 深棕：正文
	const FLinearColor Cream(0.96f, 0.92f, 0.82f, 1.f);      // 米白：深色底上的字
	const FLinearColor Paper(0.95f, 0.91f, 0.84f, 0.95f);    // 灰盒底板
	const FLinearColor Accent(0.69f, 0.34f, 0.49f, 1.f);     // 粉紫：强调
	const FLinearColor CheckGreen(0.38f, 0.52f, 0.24f, 1.f); // 勾选

}

// ============================================================================
// 参考坐标（相机投影）
// ============================================================================








FVector2D AClayHUD::Ref(float Px, float Py) const
{
	// 画面像素 → 关卡坐标 → 相机投影：自动处理窗口缩放和黑边；横向卷轴时加上相机的滚动距离
	const FVector2D L = FClayTuning::Get().ScreenToLevel(Px, Py);
	const AClayGameMode* GM = AClayGameMode::Get(this);
	return WorldToScreen(FVector(L.X + (GM ? GM->GetScrollX() : 0.f), 0.0, L.Y));
}





// ============================================================================
// 顶部栏
// ============================================================================

void AClayHUD::DrawTopBar(AClayGameMode* GM, AClayPlayerController* PC, AClayPlayer* Player)
{
	const FClayUILayout& L = FClayUILayout::Get();
	// 顶部栏底板由 ABackdrop 画在游戏机边框下面（和 UI 稿的图层顺序一致）；没有美术图时这里画灰盒底板
	if (!GreyArt::HasManifestArt(this, TEXT("UI.TopBar")))
	{
		const FBox2D S = RefBox(FBox2D(FVector2D(162.0, 94.0), FVector2D(1764.0, 178.0)));
		Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Paper);
	}

	// 菜单按钮：悬停高亮，点击由控制器处理（和按 Esc 一样）
	if (PC)
	{
		const FBox2D Btn = RefBox(L.MenuButton);
		PC->SetMenuButtonRect(Btn);
		float MouseX = 0.f, MouseY = 0.f;
		const bool bHover = PC->GetMousePosition(MouseX, MouseY) && Btn.IsInside(FVector2D(MouseX, MouseY));
		if (bHover)
		{
			Box(Btn.Min.X - 4.f * UIScale, Btn.Min.Y - 2.f * UIScale, Btn.GetSize().X + 8.f * UIScale, Btn.GetSize().Y + 4.f * UIScale, FLinearColor(1.f, 1.f, 1.f, 0.35f));
		}
		if (!DrawArt(TEXT("UI.MenuButton"), L.MenuButton))
		{
			Text(TEXT("菜单 Esc"), Btn.Min.X, Btn.Min.Y, 18, Ink);
		}
	}
	DrawArt(TEXT("UI.KeyHints"), L.KeyHints);
	DrawArt(TEXT("UI.BodyLabel"), L.BodyLabel);
	DrawArt(TEXT("UI.BodyIcon"), L.BodyIcon);

	// 小星星（套圈关02，决策 K5）：不算目标，只在有的关卡显示数量；放在按键提示和「身体碎片」之间
	if (GM && GM->CoinsTotal > 0 && L.BodyLabel.bIsValid)
	{
		const FString Coins = FString::Printf(TEXT("★ %d / %d"), GM->CoinsGot, GM->CoinsTotal);
		const FVector2D TextRef = RefTextSize(Coins, 18);
		const FVector2D P = Ref(L.BodyLabel.Min.X - 40.f - TextRef.X, L.BodyLabel.GetCenter().Y - TextRef.Y * 0.5f);
		Text(Coins, P.X, P.Y, 18, Ink);
	}

	if (!Player || L.CellSlots.Num() == 0)
	{
		return;
	}

	// 身体碎片：每格先画浅色底衬，再画蓝色（还在身上）或深色（已分裂出去）。
	// 吸收临时粘土后向右多排一格；蓝色格数 = 还能用的粘土总数（本体剩余 + 临时粘土）
	const int32 Max = Player->GetTotalMax();
	const int32 Body = Player->GetTotalBody();
	const double Pitch = L.CellSlots.Num() > 1 ? L.CellSlots[1].Min.X - L.CellSlots[0].Min.X : L.CellSlots[0].GetSize().X;
	for (int32 i = 0; i < Max; ++i)
	{
		const int32 Src = FMath::Min(i, L.CellSlots.Num() - 1);
		const FBox2D Slot = L.CellSlots[Src].ShiftBy(FVector2D(Pitch * (i - Src), 0.0));
		DrawArt(TEXT("UI.CellBase"), Slot);
		// 蓝色格的切图自带浅色边，铺满格位；深色格往里缩，露出底衬的边
		const FBox2D Inner = i < Body ? Slot : Slot.ExpandBy(-4.0);
		if (!DrawArt(i < Body ? TEXT("UI.CellBlue") : TEXT("UI.CellDark"), Inner))
		{
			const FBox2D S = RefBox(Inner);
			Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, i < Body ? FLinearColor(0.15f, 0.35f, 0.75f, 1.f) : FLinearColor(0.22f, 0.2f, 0.12f, 1.f));
		}
	}

	// 右侧「剩余 / 上限」
	const FBox2D Count = L.CountBox.ShiftBy(FVector2D(Pitch * FMath::Max(0, Max - L.CellSlots.Num()), 0.0));
	DrawArt(TEXT("UI.CountBox"), Count);
	const FString Num = FString::Printf(TEXT("%d/%d"), Body, Max);
	const FVector2D TextRef = RefTextSize(Num, 18);
	const FVector2D P = Ref(Count.GetCenter().X, Count.GetCenter().Y - TextRef.Y * 0.5f);
	Text(Num, P.X, P.Y, 18, Cream, 0.5f);
}

// ============================================================================
// Mission 面板
// ============================================================================

bool AClayHUD::IsMissionCovering(AClayGameMode* GM, AClayPlayer* Player) const
{
	const FClayUILayout& L = FClayUILayout::Get();
	return L.MissionPanel.bIsValid && IsRectCovering(L.MissionPanel, GM, Player);
}

void AClayHUD::DrawFrameDecor(AClayGameMode* GM, AClayPlayer* Player)
{
	const ABackdrop* Backdrop = nullptr;
	for (TActorIterator<ABackdrop> It(GetWorld()); It; ++It)
	{
		Backdrop = *It;
		break;
	}
	if (!Backdrop)
	{
		return;
	}
	const TArray<FFrameDecor>& Decor = Backdrop->GetFrameDecor();
	DecorAlpha.SetNum(Decor.Num());
	const float Dt = FMath::Min(GetWorld()->GetDeltaSeconds(), 0.1f);
	for (int32 i = 0; i < Decor.Num(); ++i)
	{
		const float Target = IsRectCovering(Decor[i].Rect, GM, Player) ? 0.25f : 1.f;
		DecorAlpha[i] = DecorAlpha[i] <= 0.f ? Target : FMath::FInterpConstantTo(DecorAlpha[i], Target, Dt, 3.f);
		DrawArt(*Decor[i].Art, Decor[i].Rect, FLinearColor(1.f, 1.f, 1.f, DecorAlpha[i]));
	}
}

bool AClayHUD::IsRectCovering(const FBox2D& RefRect, AClayGameMode* GM, AClayPlayer* Player) const
{
	const FBox2D Panel = RefBox(RefRect);
	// 世界里的包围盒 → 屏幕上的矩形
	auto ScreenOf = [this](const FBox& B)
	{
		const FVector2D A = WorldToScreen(FVector(B.Min.X, 0.0, B.Max.Z));
		const FVector2D C = WorldToScreen(FVector(B.Max.X, 0.0, B.Min.Z));
		return FBox2D(FVector2D(FMath::Min(A.X, C.X), FMath::Min(A.Y, C.Y)), FVector2D(FMath::Max(A.X, C.X), FMath::Max(A.Y, C.Y)));
	};
	if (Player && Panel.Intersect(ScreenOf(Player->GetComponentsBoundingBox())))
	{
		return true;
	}
	// 平台：布局里有名字的物件上挡人的碰撞体（四周的边界墙没有名字，不算）
	TArray<AGreyboxActor*> Labeled;
	GM->GetLabeledActors(Labeled);
	for (const AGreyboxActor* A : Labeled)
	{
		bool bHit = false;
		A->ForEachComponent<UPrimitiveComponent>(false, [&](const UPrimitiveComponent* Comp)
		{
			if (!bHit && Comp->IsCollisionEnabled() && Comp->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
			{
				bHit = Panel.Intersect(ScreenOf(Comp->Bounds.GetBox()));
			}
		});
		if (bHit)
		{
			return true;
		}
	}
	return false;
}

void AClayHUD::DrawMission(AClayGameMode* GM, AClayPlayer* Player)
{
	const FClayUILayout& L = FClayUILayout::Get();
	// 压住角色 / 平台时变成 70% 透明（决策 T22）
	const double Now = GetWorld()->GetRealTimeSeconds();
	const float Dt = MissionAlphaTime < 0.0 ? 1.f : (float)FMath::Min(Now - MissionAlphaTime, 0.1);
	MissionAlphaTime = Now;
	MissionAlpha = FMath::FInterpConstantTo(MissionAlpha, IsMissionCovering(GM, Player) ? 0.3f : 1.f, Dt, 3.f);
	const FLinearColor Fade(1.f, 1.f, 1.f, MissionAlpha);
	if (!DrawArt(TEXT("UI.MissionPanel"), L.MissionPanel, Fade) && L.MissionPanel.bIsValid)
	{
		const FBox2D S = RefBox(L.MissionPanel);
		Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, FLinearColor(Paper.R, Paper.G, Paper.B, Paper.A * MissionAlpha));
	}
	DrawArt(TEXT("UI.MissionIcons"), L.MissionIcons, Fade);
	DrawArt(TEXT("UI.MissionTitle"), L.MissionTitle, Fade);

	auto TextAt = [&](const TCHAR* Slot, const FString& Str, const FLinearColor& Color)
	{
		if (const FBox2D* R = L.MissionText.Find(Slot))
		{
			// 字比稿子里的文字框宽时自动缩小，不超出面板（允许比文字框宽 8 像素）
			int32 Size = 16;
			const float Room = R->GetSize().X + 8.f;
			const float Width = RefTextSize(Str, Size).X;
			if (Width > Room)
			{
				Size = FMath::Max(11, FMath::FloorToInt(Size * Room / Width));
			}
			const FVector2D P = Ref(R->Min.X, R->Min.Y - 1.f);
			Text(Str, P.X, P.Y, Size, FLinearColor(Color.R, Color.G, Color.B, Color.A * MissionAlpha));
		}
	};

	const FMissionInfo& M = GM->Mission;
	TextAt(TEXT("title"), M.Title, Ink);
	// 每项占用布局里的 item<n>Line1 / item<n>Line2（关卡1 两项，关卡2 三项）；布局里没有的行不画
	for (int32 i = 0; i < M.Items.Num(); ++i)
	{
		const FMissionItem& Item = M.Items[i];
		int32 Done = 0, Total = 0;
		const bool bHasCount = GM->GetMissionProgress(Item.Counter, Done, Total);
		const bool bComplete = bHasCount && Total > 0 && Done >= Total;
		const FString Line2 = Item.Line2.Replace(TEXT("{count}"), *FString::Printf(TEXT("(%d/%d)"), Done, Total));
		const FLinearColor Color = bComplete ? CheckGreen : Ink;
		const FString Line1 = Item.Line1.Replace(TEXT("{count}"), *FString::Printf(TEXT("(%d/%d)"), Done, Total));
		TextAt(*FString::Printf(TEXT("item%dLine1"), i + 1), Line1, Color);
		TextAt(*FString::Printf(TEXT("item%dLine2"), i + 1), Line2, Color);

		// 勾选框
		if (L.MissionChecks.IsValidIndex(i))
		{
			const FBox2D S = RefBox(L.MissionChecks[i]);
			Frame(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, FLinearColor(Ink.R, Ink.G, Ink.B, Ink.A * MissionAlpha), 2.f * UIScale);
			if (bComplete)
			{
				const FVector2D A = S.Min + S.GetSize() * FVector2D(0.18, 0.5);
				const FVector2D B = S.Min + S.GetSize() * FVector2D(0.42, 0.78);
				const FVector2D C = S.Min + S.GetSize() * FVector2D(0.88, 0.12);
				FCanvasLineItem L1(A, B), L2(B, C);
				L1.LineThickness = L2.LineThickness = 3.f * UIScale;
				const FLinearColor Check(CheckGreen.R, CheckGreen.G, CheckGreen.B, CheckGreen.A * MissionAlpha);
				L1.SetColor(Check);
				L2.SetColor(Check);
				Canvas->DrawItem(L1);
				Canvas->DrawItem(L2);
			}
		}
	}
	TextAt(TEXT("footer"), M.Footer, Ink);

	// 水中状态（灰盒调试信息，UI 稿里没有）：放在面板下方
	if (Player && L.MissionPanel.bIsValid && !Player->GetZoneText().IsEmpty())
	{
		const FVector2D P = Ref(L.MissionPanel.Min.X + 6.f, L.MissionPanel.Max.Y + 10.f);
		Text(Player->GetZoneText(), P.X, P.Y, 13, Accent, 0.f, true);
	}
}

// ============================================================================
// 提示消息 / 暂停菜单 / 通关
// ============================================================================


void AClayHUD::DrawPlayMask(const FLinearColor& Color)
{
	// 蒙版盖住可玩区（关卡1 是掌机屏幕，边框露在外面；关卡2 全屏）
	const FClayTuning& T = FClayTuning::Get();
	// 没有边框（可玩区横向占满）的关卡：整个画面都盖住（音乐关的地板画在可玩区下边界以下，决策 R25）
	const bool bFull = T.PlayLeft <= 0.f && T.PlayRight >= T.ScreenWidth;
	const FBox2D S = RefBox(bFull ? FBox2D(FVector2D(0.0, 0.0), FVector2D(T.ScreenWidth, T.ScreenHeight)) : FBox2D(FVector2D(T.PlayLeft, T.PlayTop), FVector2D(T.PlayRight, T.PlayBottom)));
	Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Color);
}




void AClayHUD::DrawPauseMenu(AClayPlayerController* PC)
{
	DrawPauseMenu(PC->GetPauseMenu());
}

void AClayHUD::DrawComplete(AClayGameMode* GM)
{
	const FClayUILayout& L = FClayUILayout::Get();
	if (!L.CompleteArt.IsEmpty() && L.Complete.bIsValid)
	{
		// 完成稿：任务完成 + Win-win.exe 弹窗（各关文字不同）+ 确认（决策 U16）
		DrawPlayMask(L.CompleteMask);
		if (DrawArt(L.CompleteArt, L.Complete))
		{
			AddHit(TEXT("completeOk"), L.CompleteButton);
			float X = 0.f, Y = 0.f;
			if (PlayerOwner && PlayerOwner->GetMousePosition(X, Y) && RefBox(L.CompleteButton).IsInside(FVector2D(X, Y)))
			{
				Highlight(L.CompleteButton, true);
			}
			return;
		}
	}
	Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.2f, 0.05f, 0.12f, 0.35f));
	const FBox2D Win(FVector2D(720.f, 380.f), FVector2D(1200.f, 600.f));
	DrawNoteBook(Win, TEXT("通关"));
	FVector2D P = Ref(960.f, 440.f);
	Text(TEXT("通关！"), P.X, P.Y, 40, Accent, 0.5f);
	P = Ref(960.f, 505.f);
	Text(FString::Printf(TEXT("收集奖励 %d / %d"), GM->StarsGot, GM->StarsTotal), P.X, P.Y, 20, Ink, 0.5f);
	P = Ref(960.f, 545.f);
	Text(TEXT("按回车确认"), P.X, P.Y, 16, Ink, 0.5f);
}

// ============================================================================
// 引导关：文本框、剧情漫画（灰盒）、圆形转场（决策 F6～F8）
// ============================================================================

void AClayHUD::RefLines(const FString& Str, float CenterX, float Top, int32 Size, const FLinearColor& Color, float LineGap)
{
	TArray<FString> Lines;
	Str.ParseIntoArray(Lines, TEXT("\n"), false);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		const FVector2D P = Ref(CenterX, Top + i * RefTextSize(TEXT("国"), Size).Y * LineGap);
		Text(Lines[i], P.X, P.Y, Size, Color, 0.5f);
	}
}

void AClayHUD::DrawDialog(AClayGameMode* GM)
{
	if (GM->DialogText.IsEmpty() || GM->IsStoryActive())
	{
		return;
	}
	// 设计文档写的是「下方文本框」，但引导关的家具都贴着地板，放在下面会挡住角色，所以放在顶部栏下面（Mission 面板左边）
	const FBox2D Win(FVector2D(300.f, 84.f), FVector2D(1300.f, 224.f));
	DrawNoteBook(Win);
	RefLines(GM->DialogText, 800.f, 132.f, 22, Ink);
	if (!GM->bDialogWaitAction)
	{
		const FVector2D P = Ref(1260.f, 194.f);
		Text(TEXT("点击继续 >"), P.X, P.Y, 14, FLinearColor(Ink.R, Ink.G, Ink.B, 0.55f), 1.f);
	}
}

void AClayHUD::DrawStoryArt(AClayGameMode* GM)
{
	// 美术图（决策 S1）：整屏背景 + 下方主角 + 漫画格按顺序淡入；格子下面可以写台词
	Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.10f, 0.11f, 0.20f, 1.f));
	if (!DrawArt(GM->StoryBackground, FBox2D(FVector2D(0.f, 0.f), FVector2D(1920.f, 1080.f))))
	{
		const FBox2D S = RefBox(FBox2D(FVector2D(0.f, 0.f), FVector2D(1920.f, 1080.f)));
		Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Paper);
	}
	if (!GM->StoryFigureArt.IsEmpty())
	{
		DrawArt(GM->StoryFigureArt, GM->StoryFigureRect);
	}
	const int32 Shown = FMath::Min(GM->StoryStage, GM->StoryPanels.Num());
	for (int32 i = 0; i < Shown; ++i)
	{
		const FStoryPanel& P = GM->StoryPanels[i];
		// 最新的一格：0.25 秒淡入，同时从 92% 放大到原大小
		const float A = i == Shown - 1 ? FMath::Clamp(GM->StoryStageTime / 0.25f, 0.f, 1.f) : 1.f;
		const FVector2D Half = P.Rect.GetExtent() * (0.92f + 0.08f * A);
		const FBox2D R(P.Rect.GetCenter() - Half, P.Rect.GetCenter() + Half);
		if (!DrawArt(P.Art, R, FLinearColor(1.f, 1.f, 1.f, A)))
		{
			const FBox2D S = RefBox(R);
			Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, FLinearColor(0.96f, 0.93f, 0.86f, A));
			Frame(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Ink, 3.f);
		}
		if (!P.Caption.IsEmpty())
		{
			RefLines(P.Caption, P.Rect.GetCenter().X, P.Rect.Max.Y + 12.f, 24, FLinearColor(Ink.R, Ink.G, Ink.B, A));
		}
	}
	// 最后的特写：压暗画面，特写从中间放大到盖满（关卡2 的阴险脸，放大后画面全黑，接上圆形张开）
	if (GM->StoryFinaleTime >= 0.f)
	{
		const float T = FMath::Clamp(GM->StoryFinaleTime / AClayGameMode::StoryFinaleDuration, 0.f, 1.f);
		Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.f, 0.f, 0.f, 0.65f * FMath::Min(T * 3.f, 1.f)));
		UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
		const FGreyArt Art = Sub ? Sub->FindArt(GM->StoryFinaleArt) : FGreyArt();
		const FVector2D Size = Art.Texture ? Art.Size : FVector2D(300.0, 300.0);
		const float Scale = FMath::Lerp(1.2f, 9.f, FMath::InterpEaseIn(0.f, 1.f, T, 3.f));
		// 放大的中心在脸上（图片 55% 高处），画在屏幕中间
		const FVector2D Focus(Size.X * 0.5, Size.Y * 0.45);
		const FVector2D Min = FVector2D(960.0, 540.0) - Focus * Scale;
		DrawArt(GM->StoryFinaleArt, FBox2D(Min, Min + Size * Scale));
		if (T > 0.75f)
		{
			Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.f, 0.f, 0.f, (T - 0.75f) / 0.25f));
		}
		return;
	}
	const FVector2D Hint = Ref(1860.f, 1040.f);
	Text(Shown < GM->StoryPanels.Num() ? TEXT("点击继续 >") : TEXT("点击进入关卡 >"), Hint.X, Hint.Y, 16, Ink, 1.f);
}

void AClayHUD::DrawIntro(AClayGameMode* GM)
{
	if (GM->IntroTimer < 0.f)
	{
		return;
	}
	const float T = GM->IntroTimer;
	UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
	const FGreyArt Art = Sub ? Sub->FindArt(GM->IntroArt) : FGreyArt();
	const FVector2D Size = (Art.Texture ? Art.Size : FVector2D(455.0, 330.0)) * 1.9;
	// 弹出：0.3 秒从 60% 放大；缩小：飞进右上角的 Mission 面板
	const float Pop = FMath::InterpEaseOut(0.6f, 1.f, FMath::Clamp(T / 0.3f, 0.f, 1.f), 3.f);
	const float Shrink = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((T - GM->IntroDuration) / AClayGameMode::IntroShrinkTime, 0.f, 1.f), 2.f);
	const FBox2D Big(FVector2D(960.0, 520.0) - Size * 0.5 * Pop, FVector2D(960.0, 520.0) + Size * 0.5 * Pop);
	const FBox2D Mission = FClayUILayout::Get().MissionPanel.bIsValid ? FClayUILayout::Get().MissionPanel : FBox2D(FVector2D(1500.0, 40.0), FVector2D(1900.0, 260.0));
	const FBox2D R(FMath::Lerp(Big.Min, Mission.Min, (double)Shrink), FMath::Lerp(Big.Max, Mission.Max, (double)Shrink));
	const float Alpha = 1.f - Shrink * 0.8f;
	if (!DrawArt(GM->IntroArt, R, FLinearColor(1.f, 1.f, 1.f, Alpha)))
	{
		DrawNoteBook(R);
	}
	if (Shrink < 0.2f)
	{
		const float TextA = (1.f - Shrink * 5.f) * FMath::Clamp((T - 0.15f) / 0.25f, 0.f, 1.f);
		TArray<FString> Lines;
		GM->IntroText.ParseIntoArray(Lines, TEXT("\n"), false);
		const float LineH = RefTextSize(TEXT("国"), 32).Y * 1.25f;
		RefLines(GM->IntroText, R.GetCenter().X, R.GetCenter().Y - LineH * Lines.Num() * 0.5f, 32, FLinearColor(Ink.R, Ink.G, Ink.B, TextA), 1.25f);
		if (T > 1.f && Shrink <= 0.f)
		{
			const FVector2D Skip = Ref(R.GetCenter().X, R.Max.Y - R.GetSize().Y * 0.2f);
			Text(TEXT("点击跳过 >"), Skip.X, Skip.Y, 16, FLinearColor(Ink.R, Ink.G, Ink.B, 0.5f), 0.5f);
		}
	}
}

void AClayHUD::DrawStory(AClayGameMode* GM)
{
	if (GM->StoryPanels.Num() > 0)
	{
		DrawStoryArt(GM);
		return;
	}
	// 灰盒：深色底 + 下方主角坐在窗边 + 上方 4 个气泡从左往右依次出现（设计文档「引导关」的剧情草图）
	Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, FLinearColor(0.10f, 0.11f, 0.20f, 1.f));
	const FLinearColor Line(0.86f, 0.80f, 0.92f, 1.f);
	auto RefRect = [this](const FBox2D& R, const FLinearColor& Fill, const FLinearColor& Edge)
	{
		const FBox2D S = RefBox(R);
		Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Fill);
		Frame(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Edge, 3.f);
	};
	// 窗户 + 窗台 + 主角
	RefRect(FBox2D(FVector2D(700.f, 640.f), FVector2D(1220.f, 1000.f)), FLinearColor(0.16f, 0.18f, 0.32f, 1.f), Line);
	RefRect(FBox2D(FVector2D(640.f, 1000.f), FVector2D(1280.f, 1030.f)), FLinearColor(0.30f, 0.27f, 0.40f, 1.f), Line);
	RefRect(FBox2D(FVector2D(905.f, 820.f), FVector2D(1015.f, 1000.f)), FLinearColor(0.40f, 0.62f, 0.86f, 1.f), Line);
	RefLines(GM->StoryFigure.IsEmpty() ? FString(TEXT("主角坐在窗边")) : GM->StoryFigure, 960.f, 690.f, 20, Line);
	// 想象的小圆点
	for (int32 i = 0; i < 3; ++i)
	{
		const FVector2D P = Ref(900.f - i * 50.f, 600.f - i * 50.f);
		const float R = (6.f + i * 3.f) * UIScale;
		Box(P.X - R, P.Y - R, R * 2.f, R * 2.f, Line);
	}
	// 气泡
	static const FBox2D Bubbles[4] = {
		FBox2D(FVector2D(80.f, 80.f), FVector2D(520.f, 440.f)),
		FBox2D(FVector2D(560.f, 60.f), FVector2D(1000.f, 440.f)),
		FBox2D(FVector2D(1040.f, 60.f), FVector2D(1480.f, 440.f)),
		FBox2D(FVector2D(1520.f, 80.f), FVector2D(1860.f, 640.f)) };
	const int32 Shown = FMath::Min(GM->StoryStage, GM->StoryBubbles.Num());
	for (int32 i = 0; i < Shown && i < 4; ++i)
	{
		RefRect(Bubbles[i], FLinearColor(0.96f, 0.93f, 0.86f, 1.f), Ink);
		const FVector2D N = Ref(Bubbles[i].Min.X + 36.f, Bubbles[i].Min.Y + 30.f);
		Text(FString::FromInt(i + 1), N.X, N.Y, 28, Accent);
		RefLines(GM->StoryBubbles[i], Bubbles[i].GetCenter().X, Bubbles[i].Min.Y + 110.f, 20, Ink);
		const FVector2D G = Ref(Bubbles[i].GetCenter().X, Bubbles[i].Max.Y - 60.f);
		Text(TEXT("（剧情插画，待美术）"), G.X, G.Y, 14, FLinearColor(Ink.R, Ink.G, Ink.B, 0.45f), 0.5f);
	}
	const FVector2D Hint = Ref(1860.f, 1040.f);
	Text(Shown < GM->StoryBubbles.Num() ? TEXT("点击继续 >") : TEXT("点击进入关卡 >"), Hint.X, Hint.Y, 16, Line, 1.f);
}

void AClayHUD::DrawIris(AClayGameMode* GM, AClayPlayer* Player)
{
	if (GM->IrisRadius >= 0.999f)
	{
		return;
	}
	const FLinearColor Black(0.f, 0.f, 0.f, 1.f);
	FVector2D C(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	if (GM->bIrisOnPlayer && Player)
	{
		C = WorldToScreen(Player->GetActorLocation());
	}
	// 半径 1 = 圆心到最远的角，整屏都看得见
	const float Far = FMath::Max(FMath::Max(C.Size(), FVector2D(Canvas->ClipX - C.X, C.Y).Size()),
		FMath::Max(FVector2D(C.X, Canvas->ClipY - C.Y).Size(), FVector2D(Canvas->ClipX - C.X, Canvas->ClipY - C.Y).Size()));
	const float R = GM->IrisRadius * Far;
	if (R < 1.f)
	{
		Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, Black);
		return;
	}
	// 中间一张「黑底透明圆洞」的图，四周补黑块
	UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
	UTexture2D* Hole = Sub ? Sub->GetOrPaint(TEXT("ui_iris_hole"), 256.f, 256.f, 1.f, [](FArtCanvas& Cv)
	{
		Cv.Paint([](const FVector2f& P)
		{
			const float D = (P - FVector2f(128.f, 128.f)).Size();
			return FLinearColor(0.f, 0.f, 0.f, FMath::Clamp((D - 126.f) / 2.f, 0.f, 1.f));
		});
	}) : nullptr;
	if (Hole)
	{
		FCanvasTileItem Tile(C - FVector2D(R, R), Hole->GetResource(), FVector2D(R * 2.f, R * 2.f), FLinearColor::White);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
	}
	Box(0.f, 0.f, Canvas->ClipX, FMath::Max(C.Y - R, 0.f), Black);
	Box(0.f, C.Y + R, Canvas->ClipX, FMath::Max(Canvas->ClipY - C.Y - R, 0.f), Black);
	Box(0.f, C.Y - R, FMath::Max(C.X - R, 0.f), R * 2.f, Black);
	Box(C.X + R, C.Y - R, FMath::Max(Canvas->ClipX - C.X - R, 0.f), R * 2.f, Black);
}

// ============================================================================
// DrawHUD
// ============================================================================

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
	UIScale = FMath::Max((Ref(100.f, 0.f).X - Ref(0.f, 0.f).X) / 100.f, 0.1f);
	HitRects.Reset();

	// ---- 物件名称标签（F1，调试用） ----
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

	if (GM->IsStoryActive())
	{
		// 剧情漫画盖住整个画面（暂停菜单仍可打开）
		DrawStory(GM);
		DrawIris(GM, Player);
		if (PC && PC->IsMenuOpen())
		{
			DrawPauseMenu(PC);
		}
		if (PC)
		{
			PC->SetUIRects(MoveTemp(HitRects));
		}
		return;
	}
	DrawFrameDecor(GM, Player);
	DrawIris(GM, Player);
	DrawTopBar(GM, PC, Player);
	DrawMission(GM, Player);
	DrawDialog(GM);
	DrawIntro(GM);

	// ---- 放置状态 ----
	if (PC && PC->IsPlacing())
	{
		FString Hint;
		FLinearColor Col;
		switch (PC->GetPreviewState())
		{
		case AClayPreview::EState::Green: Hint = TEXT("有效放置支点：放下后稳定存在"); Col = CheckGreen; break;
		case AClayPreview::EState::Yellow: Hint = TEXT("无效放置支点：松手后会立刻下落"); Col = FLinearColor(0.62f, 0.48f, 0.08f, 1.f); break;
		default: Hint = TEXT("和物体重叠，不能放在这里"); Col = FLinearColor(0.72f, 0.18f, 0.18f, 1.f); break;
		}
		DrawNotice(Hint, 960.f, 190.f, Col);
	}

	// ---- 交互提示（按 E），显示在物件上方 ----
	FString Prompt;
	FVector PromptAnchor;
	if (GM->GetInteractPrompt(Prompt, PromptAnchor) && !GM->bComplete)
	{
		const FVector2D P = WorldToScreen(PromptAnchor);
		Text(Prompt, P.X, P.Y, 18, Ink, 0.5f, true);
		// 关卡2 稿的「E Enter」按键图：画在提示文字下面
		const FClayUILayout& UL = FClayUILayout::Get();
		UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
		const FGreyArt KeyArt = Sub ? Sub->FindArt(TEXT("UI.EnterKey")) : FGreyArt();
		if (KeyArt.Texture && UL.EnterKey.bIsValid)
		{
			const FVector2D Size = UL.EnterKey.GetSize() * UIScale;
			FCanvasTileItem Tile(FVector2D(P.X - Size.X * 0.5f, P.Y + 30.f * UIScale), KeyArt.Texture->GetResource(), Size, FLinearColor::White);
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	}

	// ---- 消息 ----
	if (GM->MessageTimer > 0.f && !GM->Message.IsEmpty())
	{
		DrawNotice(GM->Message, 960.f, PC && PC->IsPlacing() ? 290.f : 190.f, Ink);
	}

	if (GM->bComplete)
	{
		DrawComplete(GM);
	}
	if (PC && PC->IsMenuOpen())
	{
		DrawPauseMenu(PC);
	}
	if (PC)
	{
		PC->SetUIRects(MoveTemp(HitRects));
	}
}
