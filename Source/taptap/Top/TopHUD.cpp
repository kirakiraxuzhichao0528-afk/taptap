#include "Top/TopHUD.h"
#include "Top/TopActor.h"
#include "Top/TopArt.h"
#include "Top/TopGameMode.h"
#include "Top/TopParts.h"
#include "Top/TopPlayerController.h"
#include "Top/TopTuning.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/GreyboxArt.h"
#include "Greybox/GreyboxPauseMenu.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Engine/World.h"
#include "CanvasItem.h"
#include "Greybox/ClayAudio.h"

namespace
{
	// 颜色取自 UI 稿（同 2D 关卡）
	const FLinearColor Ink(0.22f, 0.17f, 0.15f, 1.f);         // 深棕：正文
	const FLinearColor InkSoft(0.42f, 0.36f, 0.32f, 1.f);     // 浅一点的棕：说明
	const FLinearColor Paper(0.95f, 0.91f, 0.84f, 0.97f);     // 米白：纸张底
	const FLinearColor Accent(0.69f, 0.34f, 0.49f, 1.f);      // 粉紫：强调
	const FLinearColor CheckGreen(0.38f, 0.52f, 0.24f, 1.f);  // 勾选
	const FLinearColor Cream(0.96f, 0.92f, 0.82f, 1.f);       // 深色底上的字
	const FLinearColor Gold(1.f, 0.8f, 0.3f, 1.f);
	const FLinearColor Warn(0.95f, 0.42f, 0.35f, 1.f);
	const FLinearColor Blue(0.32f, 0.55f, 0.85f, 1.f);
	const FLinearColor Panel(0.16f, 0.12f, 0.11f, 0.72f);  // 深色半透明（调试面板、Boss 条）
	const FLinearColor Dim(0.72f, 0.68f, 0.6f, 1.f);
	/** 完成稿 Win-win.exe 窗口的纸色（从切图里取的） */
	const FLinearColor WindowPaper = FLinearColor::FromSRGBColor(FColor(234, 227, 214));
	const FLinearColor ButtonPaper = FLinearColor::FromSRGBColor(FColor(245, 238, 225));

	FString Stars(int32 N, int32 Max = FTopLoadout::MaxStar)
	{
		FString S;
		for (int32 i = 0; i < Max; ++i)
		{
			S += i < N ? TEXT("★") : TEXT("☆");
		}
		return S;
	}

	FLinearColor SpinColor(float Frac, float Low)
	{
		return Frac > 0.5f ? FLinearColor(0.42f, 0.7f, 0.36f, 1.f) : Frac > Low ? FLinearColor(0.9f, 0.68f, 0.2f, 1.f) : FLinearColor(0.85f, 0.3f, 0.24f, 1.f);
	}
}

// ============================================================================
// 参考坐标（1920x1080）下的绘制：全部走基类 AGreyboxHUD 的 Ref（16:9 等比缩放、居中）
// ============================================================================

void ATopHUD::RText(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX)
{
	const FVector2D P = Ref(X, Y);
	Text(Str, P.X, P.Y, Size, Color, AlignX);
}

void ATopHUD::RBox(float X, float Y, float W, float H, const FLinearColor& Color)
{
	const FBox2D S = RefBox(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)));
	Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Color);
}

void ATopHUD::RFrame(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness)
{
	const FBox2D S = RefBox(FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H)));
	Frame(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Color, Thickness * UIScale);
}

void ATopHUD::RIcon(UTexture2D* Texture, float X, float Y, float Size, const FLinearColor& Tint)
{
	if (!Texture || !Texture->GetResource())
	{
		return;
	}
	const FBox2D S = RefBox(FBox2D(FVector2D(X, Y), FVector2D(X + Size, Y + Size)));
	FCanvasTileItem Tile(S.Min, Texture->GetResource(), S.GetSize(), Tint);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
}

TArray<FString> ATopHUD::Wrap(const FString& Str, int32 Size, float MaxWidth) const
{
	TArray<FString> Lines;
	const int32 Px = FMath::Max(6, FMath::RoundToInt(Size * UIScale));
	const float Max = MaxWidth * UIScale;
	FString Line;
	for (const TCHAR Ch : Str)
	{
		const FString Try = Line + Ch;
		if (!Line.IsEmpty() && TextSize(Try, Px).X > Max)
		{
			// 数字、英文、百分号连在一起的一段不拆开（「-10%」整体换到下一行）
			auto IsWordChar = [](TCHAR C) { return FChar::IsAlnum(C) || C == TEXT('%') || C == TEXT('.') || C == TEXT('-') || C == TEXT('+'); };
			int32 Cut = Line.Len();
			if (IsWordChar(Ch))
			{
				while (Cut > 0 && IsWordChar(Line[Cut - 1]) && Line[Cut - 1] < 0x80)
				{
					--Cut;
				}
				if (Cut == 0)
				{
					Cut = Line.Len();
				}
			}
			Lines.Add(Line.Left(Cut));
			Line = Line.Mid(Cut) + Ch;
		}
		else
		{
			Line = Try;
		}
	}
	if (!Line.IsEmpty())
	{
		Lines.Add(Line);
	}
	return Lines;
}

// ============================================================================

void ATopHUD::DrawHUD()
{
	Super::DrawHUD();
	bMissionNotice = true; // 陀螺关的提示框用任务栏样式（决策 T30）
	ATopGameMode* GM = ATopGameMode::Get(this);
	ATopPlayerController* PC = Cast<ATopPlayerController>(PlayerOwner);
	if (!GM || !Canvas || !HudFont)
	{
		return;
	}
	BeginFrame();
	const ATop* P = GM->GetPlayerTop();

	if (GM->IsDueling())
	{
		// 咬合有自己的整套界面（G-5），平时的面板藏起来
		DrawDuel(*GM);
	}
	else
	{
		if (P && !GM->IsTutorial())
		{
			DrawTopBar(*GM, *P, PC);
			DrawMission(*GM, *P);
			DrawPartsNote(*GM, *P);
		}
		if (const ATop* B = GM->GetBoss())
		{
			if (B->IsAlive())
			{
				DrawBossField(*GM, *B);
			}
		}
		if (GM->MessageTimer > 0.f && !GM->Message.IsEmpty() && !GM->IsChoosing() && !GM->IsTutorial() && !GM->IsIntro())
		{
			DrawNotice(GM->Message, 960.f, 168.f, Ink);
		}
		if (GM->bShowDebug && P)
		{
			DrawDebug(*GM, *P);
		}
		if (GM->IsChoosing())
		{
			DrawCards(*GM);
		}
		if (GM->IsResultScreen())
		{
			DrawEndWindow(*GM, true);
		}
		if (GM->IsFailScreen())
		{
			DrawEndWindow(*GM, false);
		}
		if (GM->IsIntro())
		{
			DrawIntro(*GM);
		}
		if (GM->IsTutorial())
		{
			DrawTutorial(*GM);
		}
	}
	if (PC)
	{
		if (PC->IsMenuOpen())
		{
			DrawPauseMenu(PC->GetPauseMenu());
		}
		PC->SetUIRects(MoveTemp(HitRects));
	}
}

// ============================================================================
// 顶部栏 / Mission / 配件栏（套关卡2 全屏稿，决策 G32）
// ============================================================================

void ATopHUD::DrawTopBar(const ATopGameMode& GM, const ATop& P, ATopPlayerController* PC)
{
	const FClayUILayout& L = FClayUILayout::Get();
	const FTopTuning& T = FTopTuning::Get();
	if (!DrawArt(TEXT("UI.TopBar"), L.TopBar))
	{
		RBox(0.f, 0.f, 1590.f, 70.f, Paper);
	}

	// 菜单按钮：悬停高亮，点击由控制器处理（和按 Esc 一样）
	if (PC && L.MenuButton.bIsValid)
	{
		const FBox2D Btn = RefBox(L.MenuButton);
		PC->SetMenuButtonRect(Btn);
		float MouseX = 0.f, MouseY = 0.f;
		if (PC->GetMousePosition(MouseX, MouseY) && Btn.IsInside(FVector2D(MouseX, MouseY)))
		{
			Box(Btn.Min.X - 4.f * UIScale, Btn.Min.Y - 2.f * UIScale, Btn.GetSize().X + 8.f * UIScale, Btn.GetSize().Y + 4.f * UIScale, FLinearColor(1.f, 1.f, 1.f, 0.35f));
		}
		if (!DrawArt(TEXT("UI.MenuButton"), L.MenuButton))
		{
			RText(TEXT("菜单 Esc"), L.MenuButton.Min.X, L.MenuButton.Min.Y + 10.f, 20, Ink);
		}
	}
	// 按键提示：2D 关卡的键位图不适用，写文字
	const float HintY = L.KeyHints.bIsValid ? L.KeyHints.GetCenter().Y - 12.f : 22.f;
	RText(TEXT("WASD 移动  空格 冲刺  Shift 稳住  H 教学"), L.KeyHints.bIsValid ? L.KeyHints.Min.X : 270.f, HintY + 1.f, 18, Ink);

	// 等级 + 经验
	const bool bMax = P.Level >= T.MaxLevel;
	// （经验数字不写：等级进度在 Mission 面板里有）
	RText(FString::Printf(TEXT("Lv %d"), P.Level), 790.f, HintY - 2.f, 24, Ink);
	const float XpFrac = bMax ? 1.f : FMath::Clamp(P.Xp / FMath::Max(GM.XpToNext(P.Level), 1.f), 0.f, 1.f);
	RBox(900.f, HintY + 6.f, 168.f, 14.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.2f));
	RBox(900.f, HintY + 6.f, 168.f * XpFrac, 14.f, Accent);
	RFrame(900.f, HintY + 6.f, 168.f, 14.f, Ink, 1.5f); // 从 900 开始：「Lv 10」两位数不被挡住

	// 转速：放在稿子里「身体碎片」的位置（吞噬超出上限的部分画成金色）
	const float LabelX = L.BodyLabel.bIsValid ? L.BodyLabel.Min.X : 1126.f;
	const float BarX = L.BodyIcon.bIsValid ? L.BodyIcon.Min.X : 1232.f;
	const float BarR = L.CountBox.bIsValid ? L.CountBox.Min.X - 10.f : 1450.f;
	RText(TEXT("转速"), LabelX, HintY - 2.f, 22, Ink);
	const float Raw = FMath::Max(P.Spin, 0.f) / FMath::Max(P.MaxSpin, 1.f);
	const float Frac = FMath::Min(Raw, 1.f);
	const float BarW = BarR - BarX;
	RBox(BarX, HintY + 1.f, BarW, 22.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.2f));
	RBox(BarX, HintY + 1.f, BarW * Frac, 22.f, SpinColor(Frac, T.LowSpinFrac));
	if (Raw > 1.f)
	{
		RBox(BarX, HintY + 1.f, BarW * FMath::Min(Raw - 1.f, 1.f), 7.f, Gold);
	}
	RFrame(BarX, HintY + 1.f, BarW, 22.f, Ink, 2.f);
	if (L.CountBox.bIsValid)
	{
		DrawArt(TEXT("UI.CountBox"), L.CountBox);
		RText(FString::Printf(TEXT("%.0f"), FMath::Max(P.Spin, 0.f)), L.CountBox.GetCenter().X, L.CountBox.GetCenter().Y - 11.f, 18, Cream, 0.5f);
	}

	// 时间 + 难度：顶部栏下方中间的小纸条（决策 G21）
	const int32 Sec = FMath::FloorToInt(GM.GetPlayTime());
	const FString Clock = GM.IsFreePlay()
		? FString::Printf(TEXT("自由模式   难度 %d   Enter 结束"), GM.GetTier())
		: FString::Printf(TEXT("%02d:%02d   难度 %d"), Sec / 60, Sec % 60, GM.GetTier());
	const float CW = FMath::Max(240.f, (float)RefTextSize(Clock, 20).X + 40.f);
	RBox(800.f - CW * 0.5f, 74.f, CW, 34.f, Paper);
	RFrame(800.f - CW * 0.5f, 74.f, CW, 34.f, Ink, 1.5f);
	RText(Clock, 800.f, 79.f, 20, GM.GetTier() >= 6 ? FLinearColor(0.75f, 0.2f, 0.15f, 1.f) : Ink, 0.5f);
}

void ATopHUD::DrawMission(const ATopGameMode& GM, const ATop& P)
{
	const FClayUILayout& L = FClayUILayout::Get();
	if (!DrawArt(TEXT("UI.MissionPanel"), L.MissionPanel) && L.MissionPanel.bIsValid)
	{
		RBox(L.MissionPanel.Min.X, L.MissionPanel.Min.Y, L.MissionPanel.GetSize().X, L.MissionPanel.GetSize().Y, Paper);
	}
	DrawArt(TEXT("UI.MissionIcons"), L.MissionIcons);
	DrawArt(TEXT("UI.MissionTitle"), L.MissionTitle);
	auto TextAt = [&](const TCHAR* Slot, const FString& Str, const FLinearColor& Color)
	{
		if (const FBox2D* R = L.MissionText.Find(Slot))
		{
			// 字比稿子里的文字框宽时自动缩小（同 2D 关卡）
			int32 Size = 16;
			const float Room = R->GetSize().X + 8.f;
			const float Width = RefTextSize(Str, Size).X;
			if (Width > Room)
			{
				Size = FMath::Max(11, FMath::FloorToInt(Size * Room / Width));
			}
			RText(Str, R->Min.X, R->Min.Y - 1.f, Size, Color);
		}
	};
	const int32 MaxLevel = FTopTuning::Get().MaxLevel;
	const bool bLevelDone = P.Level >= MaxLevel;
	const bool bBossDone = GM.ClearTime > 0.f;
	TextAt(TEXT("title"), TEXT("本关：陀螺对决"), Ink);
	TextAt(TEXT("item1Line1"), TEXT("长到 10 级"), bLevelDone ? CheckGreen : Ink);
	TextAt(TEXT("item1Line2"), FString::Printf(TEXT("（Lv %d/%d）"), P.Level, MaxLevel), bLevelDone ? CheckGreen : Ink);
	TextAt(TEXT("item2Line1"), TEXT("打败 Boss"), bBossDone ? CheckGreen : Ink);
	TextAt(TEXT("footer"), TEXT("撞小的，躲大的(^o^)/"), Ink);
	const bool Done[2] = { bLevelDone, bBossDone };
	for (int32 i = 0; i < 2 && i < L.MissionChecks.Num(); ++i)
	{
		const FBox2D& C = L.MissionChecks[i];
		RFrame(C.Min.X, C.Min.Y, C.GetSize().X, C.GetSize().Y, Ink, 2.f);
		if (Done[i])
		{
			const FBox2D S = RefBox(C);
			const FVector2D A = S.Min + S.GetSize() * FVector2D(0.18, 0.5);
			const FVector2D B = S.Min + S.GetSize() * FVector2D(0.42, 0.78);
			const FVector2D Cc = S.Min + S.GetSize() * FVector2D(0.88, 0.12);
			FCanvasLineItem L1(A, B), L2(B, Cc);
			L1.LineThickness = L2.LineThickness = 3.f * UIScale;
			L1.SetColor(CheckGreen);
			L2.SetColor(CheckGreen);
			Canvas->DrawItem(L1);
			Canvas->DrawItem(L2);
		}
	}
}

void ATopHUD::DrawPartsNote(const ATopGameMode& GM, const ATop& P)
{
	// 左上 NoteBook：4 个配件槽（图标 + 星级）+ 冲刺 / 状态
	const FTopTuning& T = FTopTuning::Get();
	// G-8：标签件数 ≥ 1 的列成一排小标签，≥ 2 件的另起一行写已经生效的效果
	TArray<ETopTag> Have, Active;
	for (int32 g = 0; g < (int32)ETopTag::Count; ++g)
	{
		const int32 N = P.Loadout.TagCount((ETopTag)g);
		if (N > 0) { Have.Add((ETopTag)g); }
		if (N >= 2) { Active.Add((ETopTag)g); }
	}
	const float Bottom = 300.f + (Have.Num() > 0 ? 40.f : 0.f) + Active.Num() * 28.f;
	DrawPaperWindow(FBox2D(FVector2D(16.0, 84.0), FVector2D(500.0, Bottom)), TEXT("配件"));
	{
		float X = 36.f;
		for (const ETopTag G : Have)
		{
			const int32 N = P.Loadout.TagCount(G);
			const FString S = FString::Printf(TEXT("%s %d"), TopParts::TagName(G), N);
			const FLinearColor Col = TopParts::TagColor(G);
			RBox(X, 302.f, 70.f, 28.f, FLinearColor(Col.R, Col.G, Col.B, N >= 2 ? 0.9f : 0.35f));
			RText(S, X + 35.f, 304.f, 16, N >= 2 ? FLinearColor::White : Ink, 0.5f);
			X += 76.f;
		}
		float Y = 340.f;
		for (const ETopTag G : Active)
		{
			const int32 N = P.Loadout.TagCount(G);
			RText(FString::Printf(TEXT("%s×%d  %s"), TopParts::TagName(G), N, TopParts::TagEffect(G, FMath::Min(N, 4))), 36.f, Y, 15, TopParts::TagColor(G));
			Y += 28.f;
		}
	}
	for (int32 i = 0; i < (int32)ETopSlot::Count; ++i)
	{
		const float X = 34.f + i * 112.f, Y = 128.f;
		const int8 Part = P.Loadout.Part[i];
		RText(TopParts::SlotName((ETopSlot)i), X + 44.f, Y, 15, InkSoft, 0.5f);
		if (Part < 0)
		{
			RFrame(X + 14.f, Y + 26.f, 60.f, 60.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.35f), 2.f);
			continue;
		}
		const int32 Star = P.Loadout.Star[i];
		RIcon(TopArt::PartIcon(this, (ETopPart)Part).Texture, X + 10.f, Y + 22.f, 68.f);
		RText(Stars(Star), X + 44.f, Y + 94.f, 13, Star >= FTopLoadout::MaxStar ? FLinearColor(0.8f, 0.5f, 0.1f, 1.f) : Ink, 0.5f);
	}
	// 冲刺冷却 + 状态（连闪「再冲！」/ 稳住中 / 护盾）
	const float Cd = T.DashCooldown * TopParts::DashCooldownMul(P.Star(ETopPart::Dash));
	const float Ready = Cd > 0.f ? 1.f - P.DashCooldownLeft / Cd : 1.f;
	RText(TEXT("冲刺"), 36.f, 262.f, 17, Ink);
	RBox(90.f, 268.f, 150.f, 12.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.2f));
	RBox(90.f, 268.f, 150.f * Ready, 12.f, Ready >= 1.f ? Blue : InkSoft);
	RFrame(90.f, 268.f, 150.f, 12.f, Ink, 1.5f);
	FString Flags;
	if (P.SecondDashLeft > 0.f) { Flags += TEXT("再冲！ "); }
	if (P.bBrake && P.IsAlive()) { Flags += TEXT("稳住中 "); }
	if (P.bShield) { Flags += TEXT("护盾"); }
	if (!Flags.IsEmpty())
	{
		RText(Flags, 256.f, 262.f, 17, Blue);
	}
}

void ATopHUD::DrawPaperWindow(const FBox2D& Rect, const FString& Title)
{
	// UI 稿的纸张窗口：米白底 + 深棕边框 + 灰棕标题条（NoteBook 贴图中间有装饰，拉大了会压住内容，所以自己画）
	const FVector2D Size = Rect.GetSize();
	RBox(Rect.Min.X + 6.f, Rect.Min.Y + 6.f, Size.X, Size.Y, FLinearColor(0.f, 0.f, 0.f, 0.18f));
	RBox(Rect.Min.X, Rect.Min.Y, Size.X, Size.Y, Paper);
	RBox(Rect.Min.X, Rect.Min.Y, Size.X, 30.f, FLinearColor::FromSRGBColor(FColor(196, 182, 160)));
	RBox(Rect.Min.X, Rect.Min.Y + 30.f, Size.X, 2.f, Ink);
	RFrame(Rect.Min.X, Rect.Min.Y, Size.X, Size.Y, Ink, 2.f);
	RText(Title, Rect.Min.X + 14.f, Rect.Min.Y + 5.f, 17, Ink);
	// 右上两个小方框（同稿子）
	for (int32 i = 0; i < 2; ++i)
	{
		RFrame(Rect.Max.X - 54.f + i * 24.f, Rect.Min.Y + 7.f, 16.f, 16.f, Ink, 1.5f);
	}
}

void ATopHUD::DrawMissionWindow(const FBox2D& Rect, const FString& Title)
{
	const FVector2D Size = Rect.GetSize();
	RBox(Rect.Min.X + 6.f, Rect.Min.Y + 6.f, Size.X, Size.Y, FLinearColor(0.f, 0.f, 0.f, 0.18f));
	DrawMissionBox(Rect);
	RText(Title, Rect.Min.X + 22.f, Rect.Min.Y + 7.f, 18, FLinearColor::White);
}

// ============================================================================
// 结算（完成稿：任务完成 + Win-win.exe，决策 G34）
// ============================================================================

void ATopHUD::DrawEndWindow(const ATopGameMode& GM, bool bWin)
{
	const FClayUILayout& L = FClayUILayout::Get();
	const ATop* P = GM.GetPlayerTop();
	DrawPlayMask(L.CompleteMask);
	UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
	const FGreyArt Art = Sub && !L.CompleteArt.IsEmpty() ? Sub->FindArt(L.CompleteArt) : FGreyArt();
	const FBox2D Win = L.Complete.bIsValid ? L.Complete : FBox2D(FVector2D(449.0, 330.0), FVector2D(1492.0, 659.0));
	const FVector2D O = Win.Min;
	// 稿子坐标（切图 1043x329）里：「任务完成！」标题在 y < 75，窗口在下面，中间 (240,145)～(820,315) 是关卡2 的字和按钮
	const float HeadCut = 75.f;
	if (Art.Texture)
	{
		const float CutV = bWin ? 0.f : HeadCut / FMath::Max(Art.Size.Y, 1.0);
		const FBox2D Dst(FVector2D(O.X, O.Y + (bWin ? 0.f : HeadCut)), Win.Max);
		const FBox2D S = RefBox(Dst);
		FCanvasTileItem Tile(S.Min, Art.Texture->GetResource(), S.GetSize(), FVector2D(0.0, CutV), FVector2D(1.0, 1.0), FLinearColor::White);
		Tile.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Tile);
		RBox(O.X + 240.f, O.Y + 140.f, 580.f, 176.f, WindowPaper);
	}
	else
	{
		DrawNoteBook(FBox2D(FVector2D(O.X + 90.0, O.Y + 85.0), FVector2D(O.X + 940.0, O.Y + 320.0)), TEXT("Win-win.exe"));
	}
	if (!bWin)
	{
		// 失败：标题换成自己的字（深色描边）
		for (int32 k = 0; k < 4; ++k)
		{
			const float Dx = (k % 2 ? 3.f : -3.f), Dy = (k < 2 ? 3.f : -3.f);
			RText(TEXT("陀螺停下了……"), O.X + 10.f + Dx, O.Y + 4.f + Dy, 56, Ink);
		}
		RText(TEXT("陀螺停下了……"), O.X + 10.f, O.Y + 4.f, 56, Cream);
	}

	const float CX = O.X + 512.f;
	RText(bWin ? TEXT("陀螺对决胜利！") : TEXT("这一局结束了"), CX, O.Y + 146.f, 26, Ink, 0.5f);
	const int32 Sec = FMath::FloorToInt(bWin ? GM.ClearTime : GM.GetPlayTime());
	RText(FString::Printf(TEXT("%s %02d:%02d    撞倒 %d 只    Lv %d"), bWin ? TEXT("用时") : TEXT("坚持"), Sec / 60, Sec % 60, GM.Kills, P ? P->Level : 0),
		CX, O.Y + 184.f, 18, InkSoft, 0.5f);
	if (P)
	{
		for (int32 i = 0; i < (int32)ETopSlot::Count; ++i)
		{
			const float IX = CX - 230.f + i * 120.f;
			const int8 Part = P->Loadout.Part[i];
			if (Part >= 0)
			{
				RIcon(TopArt::PartIcon(this, (ETopPart)Part).Texture, IX + 20.f, O.Y + 210.f, 44.f);
				RText(Stars(P->Loadout.Star[i]), IX + 42.f, O.Y + 254.f, 11, Ink, 0.5f);
			}
			else
			{
				RFrame(IX + 24.f, O.Y + 214.f, 36.f, 36.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.35f), 1.5f);
			}
		}
	}
	// 两个按钮（同稿子「确认」按钮的样式）
	float MouseX = -1.f, MouseY = -1.f;
	if (PlayerOwner)
	{
		PlayerOwner->GetMousePosition(MouseX, MouseY);
	}
	const TCHAR* Labels[2] = { bWin ? TEXT("返回房间（Enter）") : TEXT("重来（R）"), bWin ? TEXT("继续玩（C）") : TEXT("返回房间（Enter）") };
	const FName Names[2] = { TEXT("resultA"), TEXT("resultB") };
	for (int32 i = 0; i < 2; ++i)
	{
		const FBox2D Btn(FVector2D(CX - 250.0 + i * 270.0, O.Y + 274.0), FVector2D(CX - 20.0 + i * 270.0, O.Y + 308.0));
		RBox(Btn.Min.X, Btn.Min.Y, Btn.GetSize().X, Btn.GetSize().Y, ButtonPaper);
		RFrame(Btn.Min.X, Btn.Min.Y, Btn.GetSize().X, Btn.GetSize().Y, Ink, 2.f);
		RText(Labels[i], Btn.GetCenter().X, Btn.Min.Y + 6.f, 18, Ink, 0.5f);
		AddHit(Names[i], Btn);
		if (RefBox(Btn).IsInside(FVector2D(MouseX, MouseY)))
		{
			Highlight(Btn, true);
		}
	}
}

// ============================================================================
// 开场水泡、操作教学（决策 G33）
// ============================================================================

void ATopHUD::DrawIntro(const ATopGameMode& GM)
{
	const FClayUILayout& L = FClayUILayout::Get();
	const float Tm = GM.GetIntroTimer();
	const float K = FMath::Clamp((Tm - ATopGameMode::IntroHold) / ATopGameMode::IntroShrink, 0.f, 1.f);
	const float Ease = K * K * (3.f - 2.f * K);
	DrawPlayMask(FLinearColor(0.f, 0.f, 0.f, 0.35f * (1.f - Ease)));
	// 从屏幕中间缩到 Mission 面板
	const FBox2D From(FVector2D(640.0, 310.0), FVector2D(1280.0, 560.0));
	const FBox2D To = L.MissionPanel.bIsValid ? L.MissionPanel : FBox2D(FVector2D(1592.0, 3.0), FVector2D(1913.0, 309.0));
	const FBox2D Cur(FMath::Lerp(From.Min, To.Min, (double)Ease), FMath::Lerp(From.Max, To.Max, (double)Ease));
	if (K >= 1.f)
	{
		return;
	}
	DrawMissionWindow(Cur, TEXT("Mission"));
	if (K < 0.25f)
	{
		// 进场时轻轻弹一下
		const float Pop = FMath::Clamp(Tm / 0.25f, 0.f, 1.f);
		const int32 TitleSize = FMath::RoundToInt(FMath::Lerp(40.f, 60.f, Pop));
		RText(TEXT("陀螺"), 960.f, 368.f, TitleSize, Accent, 0.5f);
		RText(TEXT("目标：长到 10 级，打败 Boss"), 960.f, 450.f, 26, Ink, 0.5f);
		RText(TEXT("撞小的，躲大的；升级时三选一装配件"), 960.f, 498.f, 19, InkSoft, 0.5f);
	}
}

void ATopHUD::DrawTutorial(const ATopGameMode& GM)
{
	const int32 Page = GM.GetTutorialPage();
	DrawPlayMask(FLinearColor(0.f, 0.f, 0.f, 0.6f));
	const FBox2D Win(FVector2D(500.0, 210.0), FVector2D(1420.0, 820.0));
	DrawMissionWindow(Win, FString::Printf(TEXT("操作教学  %d / %d"), Page + 1, ATopGameMode::TutorialPages));
	AddHit(TEXT("tutorialNext"), Win);
	// 右上「跳过」
	const FBox2D Skip(FVector2D(1290.0, 250.0), FVector2D(1395.0, 288.0));
	RBox(Skip.Min.X, Skip.Min.Y, Skip.GetSize().X, Skip.GetSize().Y, ButtonPaper);
	RFrame(Skip.Min.X, Skip.Min.Y, Skip.GetSize().X, Skip.GetSize().Y, Ink, 1.5f);
	RText(TEXT("跳过 Esc"), Skip.GetCenter().X, Skip.Min.Y + 8.f, 16, Ink, 0.5f);
	AddHit(TEXT("tutorialSkip"), Skip);

	const FLinearColor PlayerC(0.32f, 0.58f, 0.92f, 1.f);
	UTexture2D* PlayerTex = TopArt::Body(this, 60.f, PlayerC).Texture;
	auto Top = [&](float CX, float CY, float Size, UTexture2D* Tex, const FLinearColor& Ring = FLinearColor::Transparent)
	{
		RIcon(Tex, CX - Size * 0.5f, CY - Size * 0.5f, Size);
		if (Ring.A > 0.f)
		{
			RIcon(TopArt::Outline(this, 60.f).Texture, CX - Size * 0.58f, CY - Size * 0.58f, Size * 1.16f, Ring);
		}
	};
	FString Title, Body;
	const float CY = 450.f;
	switch (Page)
	{
	case 0:
		Title = TEXT("移动");
		Body = TEXT("WASD（或方向键）推动陀螺。它有惯性，松手还会滑一段；往反方向推可以更快地掉头。");
		Top(960.f, CY, 130.f, PlayerTex);
		RText(TEXT("W"), 960.f, CY - 140.f, 34, Ink, 0.5f);
		RText(TEXT("S"), 960.f, CY + 100.f, 34, Ink, 0.5f);
		RText(TEXT("A"), 820.f, CY - 20.f, 34, Ink, 0.5f);
		RText(TEXT("D"), 1100.f, CY - 20.f, 34, Ink, 0.5f);
		for (int32 i = 1; i <= 4; ++i)
		{
			RBox(960.f - 80.f - i * 34.f, CY - 4.f, 18.f, 8.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.5f - i * 0.1f));
		}
		break;
	case 1:
		Title = TEXT("冲刺 / 稳住");
		Body = TEXT("空格：朝推的方向猛冲，会花一点转速。按住 Shift：稳住刹车，不容易被撞飞，但转速掉得快一些。");
		Top(800.f, CY, 110.f, PlayerTex);
		for (int32 i = 1; i <= 3; ++i)
		{
			RBox(800.f - 60.f - i * 40.f, CY - 30.f + i * 15.f, 30.f, 6.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.6f));
		}
		RText(TEXT("空格"), 800.f, CY + 76.f, 26, Accent, 0.5f);
		Top(1120.f, CY, 110.f, PlayerTex, FLinearColor(0.5f, 0.75f, 1.f, 0.9f));
		RText(TEXT("Shift"), 1120.f, CY + 76.f, 26, Accent, 0.5f);
		break;
	case 2:
		Title = TEXT("大鱼吃小鱼");
		Body = TEXT("转速就是血量。绿圈的比你小，撞上去它掉得多、你几乎不掉；红圈的比你大，要躲。撞倒的陀螺掉金色碎片，靠近会自动吸过来，攒够就升级、变大。");
		Top(960.f, CY, 110.f, PlayerTex);
		Top(760.f, CY + 10.f, 64.f, TopArt::Body(this, 30.f, FLinearColor(0.56f, 0.69f, 0.48f, 1.f)).Texture, FLinearColor(0.35f, 0.75f, 0.35f, 1.f));
		RText(TEXT("撞！"), 760.f, CY + 56.f, 24, CheckGreen, 0.5f);
		Top(1190.f, CY - 10.f, 190.f, TopArt::Body(this, 90.f, FLinearColor(0.42f, 0.29f, 0.23f, 1.f)).Texture, FLinearColor(0.9f, 0.3f, 0.25f, 1.f));
		RText(TEXT("躲！"), 1190.f, CY + 96.f, 24, FLinearColor(0.75f, 0.2f, 0.15f, 1.f), 0.5f);
		for (int32 i = 0; i < 4; ++i)
		{
			RIcon(TopArt::Shard(this).Texture, 830.f + i * 22.f, CY - 70.f + (i % 2) * 18.f, 22.f);
		}
		break;
	case 3:
	{
		Title = TEXT("配件");
		Body = TEXT("升级时从三张卡里选一个配件：攻击环、配重盘、轴尖、核心四个槽。选到装过的就升星，最多 5 星；满 5 星会有特别的质变效果。");
		const ETopPart Show[4] = { ETopPart::Saw, ETopPart::Heavy, ETopPart::Sharp, ETopPart::Shield };
		for (int32 i = 0; i < 4; ++i)
		{
			const float X = 720.f + i * 130.f;
			RIcon(TopArt::PartIcon(this, Show[i]).Texture, X, CY - 70.f, 100.f);
			RText(TopParts::Name(Show[i]), X + 50.f, CY + 38.f, 20, Ink, 0.5f);
			RText(Stars(i + 2), X + 50.f, CY + 68.f, 14, i == 3 ? FLinearColor(0.8f, 0.5f, 0.1f, 1.f) : Ink, 0.5f);
		}
		break;
	}
	default:
		Title = TEXT("Boss 与咬合");
		Body = TEXT("长到 10 级，Boss 会出现。碰到它就会咬在一起比转速：配件轮流发动，连打空格可以少掉一点转速。先吃碎片把转速回满再去碰它！");
		Top(1040.f, CY, 200.f, TopArt::Body(this, 100.f, FLinearColor(0.66f, 0.14f, 0.23f, 1.f)).Texture);
		Top(880.f, CY, 110.f, PlayerTex);
		RText(TEXT("连打 空格！"), 960.f, CY + 100.f, 28, Accent, 0.5f);
		break;
	}
	RText(Title, 960.f, 262.f, 36, Accent, 0.5f);
	float LineY = 620.f;
	for (const FString& Line : Wrap(Body, 22, 820.f))
	{
		RText(Line, 960.f, LineY, 22, Ink, 0.5f);
		LineY += 34.f;
	}
	RText(Page + 1 < ATopGameMode::TutorialPages ? TEXT("Enter / 空格 / 点击 —— 下一张") : TEXT("Enter / 空格 / 点击 —— 开始！"), 960.f, 770.f, 18, InkSoft, 0.5f);
}

// ============================================================================
// Boss / 咬合 / 三选一 / 调试（G-2、G-5 的界面）
// ============================================================================

void ATopHUD::DrawBossField(const ATopGameMode& GM, const ATop& B)
{
	// 上方：Boss 转速条（咬合前最低剩 25%）
	const float Frac = FMath::Clamp(B.Spin / FMath::Max(B.MaxSpin, 1.f), 0.f, 1.f);
	RBox(960.f - 320.f, 118.f, 640.f, 44.f, Panel);
	RText(TEXT("BOSS"), 960.f - 300.f, 124.f, 24, Warn);
	RBox(960.f - 190.f, 132.f, 490.f, 16.f, FLinearColor(0.f, 0.f, 0.f, 0.5f));
	RBox(960.f - 190.f, 132.f, 490.f * Frac, 16.f, FLinearColor(0.85f, 0.2f, 0.25f, 1.f));

	// 画面外：屏幕边缘的红色箭头指向 Boss
	const FVector Screen = Project(Clay2D::To3D(B.Pos), false);
	const float SX = (Screen.X - RefOffset.X) / UIScale, SY = (Screen.Y - RefOffset.Y) / UIScale;
	const float Margin = 70.f;
	if (SX < 0.f || SX > 1920.f || SY < 0.f || SY > 1080.f)
	{
		const FVector2D C(960.f, 540.f);
		FVector2D D(SX - C.X, SY - C.Y);
		const float Kx = FMath::Abs(D.X) > 1.f ? (960.f - Margin) / FMath::Abs(D.X) : 1e6f;
		const float Ky = FMath::Abs(D.Y) > 1.f ? (540.f - Margin) / FMath::Abs(D.Y) : 1e6f;
		const FVector2D At = C + D * FMath::Min(Kx, Ky);
		const float Pulse = 0.7f + 0.3f * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.f);
		RBox(At.X - 50.f, At.Y - 22.f, 100.f, 44.f, FLinearColor(0.75f, 0.12f, 0.15f, 0.85f * Pulse));
		const FVector2D N = D.GetSafeNormal();
		const TCHAR* Arrow = FMath::Abs(N.X) > FMath::Abs(N.Y) ? (N.X > 0.f ? TEXT("BOSS ▶") : TEXT("◀ BOSS")) : (N.Y > 0.f ? TEXT("BOSS ▼") : TEXT("BOSS ▲"));
		RText(Arrow, At.X, At.Y - 16.f, 22, Cream, 0.5f);
	}
}

void ATopHUD::DrawDuel(const ATopGameMode& GM)
{
	const FTopDuelState& D = GM.GetDuel();
	const float Clock = GM.GetDuelClock();
	// 一开始从上方滑进来
	const float In = FMath::Clamp(Clock / 0.4f, 0.f, 1.f);
	const float Y0 = FMath::Lerp(-80.f, 140.f, 1.f - FMath::Square(1.f - In));

	// ---- 两条转速条对拼：左蓝（你）右红（Boss），交界处闪光 ----
	const float PS = FMath::Max(D.PlayerSpin, 0.f), BS = FMath::Max(D.BossSpin, 0.f);
	const float Share = PS + BS > 0.f ? PS / (PS + BS) : 0.5f;
	const float W = 1400.f, H = 46.f, X0 = 960.f - W * 0.5f;
	RBox(X0 - 8.f, Y0 - 8.f, W + 16.f, H + 16.f, FLinearColor(0.08f, 0.06f, 0.05f, 0.85f));
	RBox(X0, Y0, W * Share, H, FLinearColor(0.32f, 0.58f, 0.95f, 1.f));
	RBox(X0 + W * Share, Y0, W * (1.f - Share), H, FLinearColor(0.85f, 0.2f, 0.25f, 1.f));
	const float Flash = 0.6f + 0.4f * FMath::Sin(Clock * 30.f);
	RBox(X0 + W * Share - 6.f, Y0 - 10.f, 12.f, H + 20.f, FLinearColor(1.f, 0.95f, 0.7f, Flash));
	// 两端数字跳动
	const float Jx = FMath::FRandRange(-2.f, 2.f), Jy = FMath::FRandRange(-2.f, 2.f);
	RText(FString::Printf(TEXT("你  %.0f"), PS), X0 + 4.f + Jx, Y0 - 52.f + Jy, 34, Cream);
	RText(FString::Printf(TEXT("%.0f  BOSS"), BS), X0 + W - 4.f - Jx, Y0 - 52.f - Jy, 34, Cream, 1.f);
	RText(FString::Printf(TEXT("咬合 %.1f 秒"), D.Time), 960.f, Y0 + H + 14.f, 24, Gold, 0.5f);

	// ---- 配件发动 / Boss 猛击：左右两侧弹出，往上飘、淡出 ----
	int32 LeftN = 0, RightN = 0;
	const TArray<ATopGameMode::FPopup>& Pops = GM.GetPopups();
	for (int32 i = Pops.Num() - 1; i >= 0; --i)
	{
		const ATopGameMode::FPopup& Pp = Pops[i];
		const float K = FMath::Clamp(Pp.Life / 1.8f, 0.f, 1.f);
		const float Rise = (1.f - K) * 60.f;
		const FLinearColor C(1.f, 1.f, 1.f, FMath::Clamp(K * 2.f, 0.f, 1.f));
		if (Pp.bPlayerSide)
		{
			const float Y = 520.f + LeftN++ * 74.f - Rise;
			RBox(60.f, Y, 560.f, 64.f, FLinearColor(0.12f, 0.2f, 0.35f, 0.75f * C.A));
			if (Pp.Part >= 0)
			{
				RIcon(TopArt::PartIcon(this, (ETopPart)Pp.Part).Texture, 66.f, Y + 2.f, 60.f, C);
			}
			RText(Pp.Text, 136.f, Y + 14.f, 28, FLinearColor(Cream.R, Cream.G, Cream.B, C.A));
		}
		else
		{
			const float Y = 520.f + RightN++ * 74.f - Rise;
			RBox(1920.f - 60.f - 460.f, Y, 460.f, 64.f, FLinearColor(0.4f, 0.08f, 0.1f, 0.75f * C.A));
			RText(Pp.Text, 1920.f - 80.f, Y + 14.f, 28, FLinearColor(1.f, 0.8f, 0.75f, C.A), 1.f);
		}
		if (LeftN > 4 || RightN > 4)
		{
			break;
		}
	}

	// ---- 连打提示 ----
	if (!D.IsOver())
	{
		const float Mash = GM.GetMash();
		const float Bounce = 1.f + 0.08f * FMath::Abs(FMath::Sin(Clock * 12.f));
		RText(TEXT("连打 空格！"), 960.f, 820.f, FMath::RoundToInt(44 * Bounce), Gold, 0.5f);
		RBox(960.f - 260.f, 884.f, 520.f, 22.f, FLinearColor(0.f, 0.f, 0.f, 0.55f));
		RBox(960.f - 260.f, 884.f, 520.f * Mash, 22.f, FLinearColor(1.f, 0.8f, 0.3f, 1.f));
		RText(FString::Printf(TEXT("转速流失 ×%.2f"), TopDuel::MashMul(Mash)), 960.f, 912.f, 22, Cream, 0.5f);
	}
	else
	{
		const bool bWon = D.PlayerWon();
		RText(bWon ? FString(TEXT("胜利！")) : FString(TEXT("被咬停了……")), 960.f, 470.f, 96, bWon ? Gold : Warn, 0.5f);
	}
}

void ATopHUD::DrawCards(ATopGameMode& GM)
{
	const ATop* P = GM.GetPlayerTop();
	const TArray<FTopOffer>& Offers = GM.GetOffers();
	DrawPlayMask(FLinearColor(0.f, 0.f, 0.f, 0.55f));
	RText(FString::Printf(TEXT("升级！Lv %d → %d    选一个配件（1 / 2 / 3 或鼠标）"), P ? P->Level : 0, P ? P->Level + 1 : 0), 1000.f, 215.f, 30, Gold, 0.5f);

	float MouseX = -1.f, MouseY = -1.f;
	if (PlayerOwner)
	{
		PlayerOwner->GetMousePosition(MouseX, MouseY);
	}
	const float W = 440.f, H = 600.f, Top = 280.f;
	GM.CardRects.SetNum(Offers.Num());
	int32 HoverCard = INDEX_NONE;
	for (int32 i = 0; i < Offers.Num(); ++i)
	{
		const FTopOffer& O = Offers[i];
		const float X = 960.f + (i - (Offers.Num() - 1) * 0.5f) * 490.f - W * 0.5f;
		const FBox2D Rect = RefBox(FBox2D(FVector2D(X, Top), FVector2D(X + W, Top + H)));
		GM.CardRects[i] = Rect;
		const bool bHover = Rect.IsInside(FVector2D(MouseX, MouseY));
		HoverCard = bHover ? i : HoverCard;
		const int32 NewStar = O.FromStar + 1;
		const bool bStar5 = NewStar >= FTopLoadout::MaxStar;

		// 卡片底用任务栏（Mission 面板）的样式（决策 T29）；悬停 / 5 星时外面加一圈框
		DrawMissionBox(FBox2D(FVector2D(X, Top), FVector2D(X + W, Top + H)));
		if (bHover || bStar5)
		{
			RFrame(X - 4.f, Top - 4.f, W + 8.f, H + 8.f, bHover ? Accent : FLinearColor(0.85f, 0.55f, 0.15f, 1.f), bHover ? 4.f : 3.f);
		}
		RText(FString::Printf(TEXT("%d"), i + 1), X + 22.f, Top + 8.f, 30, FLinearColor::White);
		RIcon(TopArt::PartIcon(this, O.Part).Texture, X + W * 0.5f - 64.f, Top + 52.f, 128.f);
		RText(TopParts::Name(O.Part), X + W * 0.5f, Top + 188.f, 36, Ink, 0.5f);
		const FString Sub = O.FromStar > 0
			? FString::Printf(TEXT("%s    升星 ★%d → ★%d"), TopParts::SlotName(TopParts::SlotOf(O.Part)), O.FromStar, NewStar)
			: FString::Printf(TEXT("%s    新配件 ★1"), TopParts::SlotName(TopParts::SlotOf(O.Part)));
		RText(Sub, X + W * 0.5f, Top + 250.f, 22, InkSoft, 0.5f);

		// G-8 标签：小标签写「现在件数 → 选了以后」，凑到 2 / 3 / 4 件时写出新解锁的效果
		float LineY = Top + 292.f;
		{
			FTopLoadout After = P ? P->Loadout : FTopLoadout();
			After.Apply(O.Part);
			const int32 TagN = FMath::CountBits(TopParts::Tags(O.Part));
			float ChipX = X + W * 0.5f - (TagN * 138.f - 8.f) * 0.5f;
			TArray<FString> Unlocks;
			TArray<FLinearColor> UnlockCols;
			for (int32 g = 0; g < (int32)ETopTag::Count; ++g)
			{
				const ETopTag G = (ETopTag)g;
				if (!TopParts::HasTag(O.Part, G))
				{
					continue;
				}
				const int32 Now = P ? P->Loadout.TagCount(G) : 0;
				const int32 Next = After.TagCount(G);
				const FLinearColor Col = TopParts::TagColor(G);
				RBox(ChipX, LineY, 130.f, 30.f, Col);
				RText(FString::Printf(TEXT("%s %d→%d"), TopParts::TagName(G), Now, Next), ChipX + 65.f, LineY + 2.f, 17, FLinearColor::White, 0.5f);
				ChipX += 138.f;
				if (Next > Now && Next >= 2)
				{
					Unlocks.Add(FString::Printf(TEXT("%s %d 件：%s"), TopParts::TagName(G), Next, TopParts::TagEffect(G, FMath::Min(Next, 4))));
					UnlockCols.Add(Col);
				}
			}
			LineY += 40.f;
			for (int32 u = 0; u < Unlocks.Num(); ++u)
			{
				for (const FString& L : Wrap(Unlocks[u], 18, W - 100.f))
				{
					RText(L, X + 68.f, LineY, 18, UnlockCols[u]);
					LineY += 26.f;
				}
			}
			LineY += 6.f;
		}
		if (bStar5)
		{
			RText(FString::Printf(TEXT("质变「%s」"), TopParts::Star5Name(O.Part)), X + W * 0.5f, LineY, 28, FLinearColor(0.75f, 0.42f, 0.08f, 1.f), 0.5f);
			LineY += 44.f;
		}
		// 任务栏样式的卡片左边有一列圆孔：文字从圆孔右边开始
		for (const FString& L : Wrap(TopParts::Describe(O.Part, NewStar), 24, W - 100.f))
		{
			RText(L, X + 68.f, LineY, 24, Ink);
			LineY += 34.f;
		}
		if (O.bReplace)
		{
			RText(FString::Printf(TEXT("会替换：%s ★%d"), TopParts::Name(O.Old), O.OldStar), X + W * 0.5f, Top + H - 52.f, 24, FLinearColor(0.75f, 0.2f, 0.15f, 1.f), 0.5f);
		}
	}
	// 鼠标移到另一张卡上：「选择技能鼠标悬停」（决策 A2）
	if (HoverCard != GM.SfxHoverCard)
	{
		if (HoverCard != INDEX_NONE)
		{
			ClayAudio::Play(this, TEXT("Top.CardHover"));
		}
		GM.SfxHoverCard = HoverCard;
	}
}

void ATopHUD::DrawDebug(const ATopGameMode& GM, const ATop& P)
{
	const FTopHitInfo& H = GM.LastHit;
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("位置 (%.0f, %.0f)  速度 %.0f"), P.Pos.X, P.Pos.Y, P.Vel.Size()));
	Lines.Add(FString::Printf(TEXT("半径 %.0f  质量 %.2f%s"), P.Radius, P.Mass, P.bBrake ? TEXT("（稳住 ×抗撞)") : TEXT("")));
	Lines.Add(FString::Printf(TEXT("拾取圈 %.0f  地上碎片 %d  撞倒 %d"), GM.PickupRange(), GM.GetShardCount(), GM.Kills));
	if (H.Time >= 0.0)
	{
		Lines.Add(FString::Printf(TEXT("上次撞击：接近 %.0f，我掉 %.1f，对方掉 %.1f%s"), H.Closing, H.DamageToPlayer, H.DamageToOther, H.bCrit ? TEXT(" 暴击") : TEXT("")));
		Lines.Add(H.OtherRadius > 0.f ? FString::Printf(TEXT("对方半径 %.0f（%.2f 倍）"), H.OtherRadius, H.OtherRadius / P.Radius) : FString(TEXT("撞的是墙 / 柱")));
	}
	Lines.Add(FString::Printf(TEXT("陀螺 %d 只（活着的敌人 %d）  时间 %.0f 秒  难度 %d"), GM.GetTops().Num(), GM.GetEnemyCount(), GM.GetPlayTime(), GM.GetTier()));
	const float X = 1920.f - 24.f - 600.f;
	RBox(X, 24.f, 600.f, 20.f + Lines.Num() * 30.f, Panel);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		RText(Lines[i], X + 18.f, 34.f + i * 30.f, 20, Cream);
	}
}
