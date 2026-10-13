#include "Greybox/ClayHUD.h"
#include "Greybox/ClayGameMode.h"
#include "Greybox/ClayPlayer.h"
#include "Greybox/ClayPlayerController.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/GreyboxActors.h"
#include "Greybox/GreyboxArt.h"
#include "Engine/Canvas.h"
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

	const TCHAR* FontFacePath = TEXT("/Game/Art/UI/FF_IPix.FF_IPix");
}

// ============================================================================
// 基础绘制
// ============================================================================

void AClayHUD::BeginPlay()
{
	Super::BeginPlay();
	// Canvas 文字必须用 UFont：运行时拼一个复合字体，主字体 IPix，缺字时用 DroidSansFallback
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
		UE_LOG(LogTemp, Warning, TEXT("[UI] 找不到 IPix 字体资源 %s，改用 Roboto（运行 Tools/import_art.py 导入字体）"), FontFacePath);
		Composite.DefaultTypeface.AppendFont(TEXT("Regular"), SlateFonts / TEXT("Roboto-Regular.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	}
	Composite.FallbackTypeface.Typeface.AppendFont(TEXT("Regular"), SlateFonts / TEXT("DroidSansFallback.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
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

FVector2D AClayHUD::Ref(float Px, float Py) const
{
	// 画面像素 → 关卡坐标 → 相机投影：自动处理窗口缩放和黑边；横向卷轴时加上相机的滚动距离
	const FVector2D L = FClayTuning::Get().ScreenToLevel(Px, Py);
	const AClayGameMode* GM = AClayGameMode::Get(this);
	return WorldToScreen(FVector(L.X + (GM ? GM->GetScrollX() : 0.f), 0.0, L.Y));
}

FBox2D AClayHUD::RefBox(const FBox2D& R) const
{
	return FBox2D(Ref(R.Min.X, R.Min.Y), Ref(R.Max.X, R.Max.Y));
}

FVector2D AClayHUD::RefTextSize(const FString& Str, int32 Size) const
{
	return TextSize(Str, FMath::RoundToInt(Size * UIScale)) / UIScale;
}

bool AClayHUD::DrawArt(const FString& Key, const FBox2D& RefRect, const FLinearColor& Tint)
{
	UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
	const FGreyArt Art = Sub ? Sub->FindArt(Key) : FGreyArt();
	if (!Art.Texture || !RefRect.bIsValid)
	{
		return false;
	}
	const FBox2D S = RefBox(RefRect);
	FCanvasTileItem Tile(S.Min, Art.Texture->GetResource(), S.GetSize(), Tint);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
	return true;
}

void AClayHUD::DrawNoteBook(const FBox2D& RefRect, const FString& Title)
{
	const FClayUILayout& L = FClayUILayout::Get();
	UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
	const FGreyArt Art = Sub ? Sub->FindArt(TEXT("UI.NoteBook")) : FGreyArt();
	if (!Art.Texture)
	{
		const FBox2D S = RefBox(RefRect);
		Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Paper);
		Frame(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Ink, 2.f);
	}
	else
	{
		// 九宫格：四角按原尺寸，四边和中间拉伸
		const FVector2D Tex = Art.Size;
		const float Xs[4] = { 0.f, L.NoteBookSlice.X, (float)Tex.X - L.NoteBookSlice.Z, (float)Tex.X };
		const float Ys[4] = { 0.f, L.NoteBookSlice.Y, (float)Tex.Y - L.NoteBookSlice.W, (float)Tex.Y };
		const FVector2D Size = RefRect.GetSize();
		const float Dx[4] = { 0.f, L.NoteBookSlice.X, (float)Size.X - L.NoteBookSlice.Z, (float)Size.X };
		const float Dy[4] = { 0.f, L.NoteBookSlice.Y, (float)Size.Y - L.NoteBookSlice.W, (float)Size.Y };
		for (int32 r = 0; r < 3; ++r)
		{
			for (int32 c = 0; c < 3; ++c)
			{
				const FBox2D Piece(RefRect.Min + FVector2D(Dx[c], Dy[r]), RefRect.Min + FVector2D(Dx[c + 1], Dy[r + 1]));
				const FBox2D S = RefBox(Piece);
				FCanvasTileItem Tile(S.Min, Art.Texture->GetResource(), S.GetSize(),
					FVector2D(Xs[c] / Tex.X, Ys[r] / Tex.Y), FVector2D(Xs[c + 1] / Tex.X, Ys[r + 1] / Tex.Y), FLinearColor::White);
				Tile.BlendMode = SE_BLEND_Translucent;
				Canvas->DrawItem(Tile);
			}
		}
	}
	// 标题栏
	const FVector2D TitlePos = RefRect.Min + L.NoteBookTitleOffset;
	if (Title.IsEmpty())
	{
		const FGreyArt TitleArt = Sub ? Sub->FindArt(TEXT("UI.NoteBookTitle")) : FGreyArt();
		if (TitleArt.Texture)
		{
			DrawArt(TEXT("UI.NoteBookTitle"), FBox2D(TitlePos - FVector2D(0.0, TitleArt.Size.Y * 0.5), TitlePos + FVector2D(TitleArt.Size.X, TitleArt.Size.Y * 0.5)));
		}
	}
	else
	{
		const FVector2D P = Ref(TitlePos.X, TitlePos.Y - 10.f);
		Text(Title, P.X, P.Y, 16, Ink);
	}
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

void AClayHUD::DrawMission(AClayGameMode* GM, AClayPlayer* Player)
{
	const FClayUILayout& L = FClayUILayout::Get();
	if (!DrawArt(TEXT("UI.MissionPanel"), L.MissionPanel) && L.MissionPanel.bIsValid)
	{
		const FBox2D S = RefBox(L.MissionPanel);
		Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Paper);
	}
	DrawArt(TEXT("UI.MissionIcons"), L.MissionIcons);
	DrawArt(TEXT("UI.MissionTitle"), L.MissionTitle);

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
			Text(Str, P.X, P.Y, Size, Color);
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
			Frame(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Ink, 2.f * UIScale);
			if (bComplete)
			{
				const FVector2D A = S.Min + S.GetSize() * FVector2D(0.18, 0.5);
				const FVector2D B = S.Min + S.GetSize() * FVector2D(0.42, 0.78);
				const FVector2D C = S.Min + S.GetSize() * FVector2D(0.88, 0.12);
				FCanvasLineItem L1(A, B), L2(B, C);
				L1.LineThickness = L2.LineThickness = 3.f * UIScale;
				L1.SetColor(CheckGreen);
				L2.SetColor(CheckGreen);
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

void AClayHUD::DrawNotice(const FString& Str, float CenterX, float Top, const FLinearColor& Color)
{
	const FVector2D Sz = RefTextSize(Str, 18);
	const FVector2D WinSize(FMath::Max(Sz.X + 120.f, 260.f), Sz.Y + 70.f);
	const FBox2D Win(FVector2D(CenterX - WinSize.X * 0.5f, Top), FVector2D(CenterX + WinSize.X * 0.5f, Top + WinSize.Y));
	DrawNoteBook(Win);
	const FVector2D P = Ref(CenterX, Top + 46.f);
	Text(Str, P.X, P.Y, 18, Color, 0.5f);
}

void AClayHUD::DrawPlayMask(const FLinearColor& Color)
{
	// 蒙版盖住可玩区（关卡1 是掌机屏幕，边框露在外面；关卡2 全屏）
	const FClayTuning& T = FClayTuning::Get();
	const FBox2D S = RefBox(FBox2D(FVector2D(T.PlayLeft, T.PlayTop), FVector2D(T.PlayRight, T.PlayBottom)));
	Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Color);
}

void AClayHUD::Highlight(const FBox2D& RefRect, bool bStrong)
{
	const FBox2D S = RefBox(RefRect);
	Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, bStrong ? FLinearColor(0.42f, 0.33f, 0.18f, 0.28f) : FLinearColor(0.42f, 0.33f, 0.18f, 0.14f));
}

void AClayHUD::AddHit(const FName& Name, const FBox2D& RefRect)
{
	if (RefRect.bIsValid)
	{
		HitRects.Add(Name, RefBox(RefRect));
	}
}

void AClayHUD::DrawPauseMenu(AClayPlayerController* PC)
{
	using EPage = AClayPlayerController::EMenuPage;
	const FClayUILayout& L = FClayUILayout::Get();
	const EPage Page = PC->GetMenuPage();
	const int32 Sel = PC->GetMenuIndex();
	DrawPlayMask(L.PauseMask);

	// ---- 目录（子页面打开时也留着，和稿子一样） ----
	if (!DrawArt(TEXT("UI.Pause.Menu"), L.PauseMenu))
	{
		// 没有美术图：灰盒文字目录
		static const TCHAR* Names[3] = { TEXT("系统设置"), TEXT("重启游戏"), TEXT("关机") };
		for (int32 i = 0; i < 3; ++i)
		{
			const FVector2D P = Ref(200.f, 200.f + i * 40.f);
			Text(Names[i], P.X, P.Y, 20, Page == EPage::Menu && i == Sel ? CheckGreen : Paper, 0.f, true);
		}
	}
	if (Page == EPage::Menu)
	{
		for (int32 i = 0; i < L.PauseRows.Num(); ++i)
		{
			AddHit(*FString::Printf(TEXT("item_%d"), i), L.PauseRows[i]);
			if (i == Sel)
			{
				Highlight(L.PauseRows[i], true);
			}
		}
		return;
	}

	// ---- 警告确认框 ----
	if (Page == EPage::ConfirmRestart || Page == EPage::ConfirmQuit)
	{
		const bool bQuit = Page == EPage::ConfirmQuit;
		DrawArt(bQuit ? TEXT("UI.Pause.ConfirmQuit") : TEXT("UI.Pause.ConfirmRestart"), L.Confirm);
		if (bQuit && L.ConfirmQuestion.bIsValid)
		{
			// 关机警告的稿子没有问句，补一句
			const FVector2D P = Ref(L.ConfirmQuestion.GetCenter().X, L.ConfirmQuestion.Min.Y - 2.f);
			Text(TEXT("是否要返回卧室？"), P.X, P.Y, 16, Ink, 0.5f);
		}
		AddHit(TEXT("item_0"), L.ConfirmOk);
		AddHit(TEXT("item_1"), L.ConfirmCancel);
		Highlight(Sel == 0 ? L.ConfirmOk : L.ConfirmCancel, true);
		return;
	}

	// ---- 系统设置 ----
	const FClaySettings& S = FClaySettings::Get();
	DrawArt(TEXT("UI.Settings.Base"), L.Settings);
	for (int32 i = 0; i < L.SettingsRows.Num(); ++i)
	{
		AddHit(*FString::Printf(TEXT("item_%d"), i), L.SettingsRows[i]);
		if (i == Sel)
		{
			Highlight(L.SettingsRows[i], false);
		}
	}
	UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
	const FGreyArt Track = Sub ? Sub->FindArt(TEXT("UI.Settings.Track")) : FGreyArt();
	const FVector2D TrackPx = Track.Texture ? Track.Size : FVector2D(180.0, 29.0);
	for (int32 k = 0; k < L.Sliders.Num(); ++k)
	{
		const FBox2D& R = L.Sliders[k];
		const FVector2D Scale = R.GetSize() / TrackPx;
		// 滑条图里深色填充区（图内像素）→ 参考坐标
		const FBox2D Fill(R.Min + FVector2D(L.TrackFill.X, L.TrackFill.Y) * Scale, R.Min + FVector2D(L.TrackFill.Z, L.TrackFill.W) * Scale);
		const float V = S.GetSlider(k);
		const float KnobX = Fill.Min.X + Fill.GetSize().X * V;
		DrawArt(TEXT("UI.Settings.Track"), R);
		if (V < 0.999f)
		{
			// 未填满的部分用浅色盖住
			const FBox2D Empty(FVector2D(KnobX, Fill.Min.Y), Fill.Max);
			const FBox2D E = RefBox(Empty);
			Box(E.Min.X, E.Min.Y, E.GetSize().X, E.GetSize().Y, L.TrackEmpty);
		}
		const FVector2D Knob = L.KnobSize * 0.5;
		DrawArt(TEXT("UI.Settings.Knob"), FBox2D(FVector2D(KnobX, R.GetCenter().Y) - Knob, FVector2D(KnobX, R.GetCenter().Y) + Knob));
		AddHit(*FString::Printf(TEXT("slider_%d"), k), R);
		AddHit(*FString::Printf(TEXT("sliderfill_%d"), k), Fill);
	}
	if (L.QualityText.bIsValid)
	{
		const FVector2D P = Ref(L.QualityText.GetCenter().X, L.QualityText.Min.Y - 1.f);
		Text(FClaySettings::QualityName(FClaySettings::GetQuality()), P.X, P.Y, 20, Ink, 0.5f);
	}
	const bool bFull = FClaySettings::IsFullscreen();
	DrawArt(bFull ? TEXT("UI.Settings.RadioOn") : TEXT("UI.Settings.RadioOff"), L.RadioYes);
	DrawArt(bFull ? TEXT("UI.Settings.RadioOff") : TEXT("UI.Settings.RadioOn"), L.RadioNo);
	AddHit(TEXT("qualityL"), L.QualityLeft);
	AddHit(TEXT("qualityR"), L.QualityRight);
	AddHit(TEXT("radioYes"), L.RadioYes);
	AddHit(TEXT("radioNo"), L.RadioNo);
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

void AClayHUD::DrawStory(AClayGameMode* GM)
{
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
	DrawIris(GM, Player);
	DrawTopBar(GM, PC, Player);
	DrawMission(GM, Player);
	DrawDialog(GM);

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
