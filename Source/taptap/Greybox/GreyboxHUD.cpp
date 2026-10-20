#include "Greybox/GreyboxHUD.h"
#include "Greybox/GreyboxPauseMenu.h"
#include "Greybox/ClayUILayout.h"
#include "Greybox/ClaySettings.h"
#include "Greybox/GreyboxArt.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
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
	const FLinearColor Paper(0.95f, 0.91f, 0.84f, 0.95f);    // 灰盒底板
	const FLinearColor CheckGreen(0.38f, 0.52f, 0.24f, 1.f); // 勾选

	const TCHAR* FontFacePath = TEXT("/Game/Art/UI/FF_IPix.FF_IPix");
}

// ============================================================================
// 参考坐标（1920x1080 画面像素）→ 屏幕
// ============================================================================

void AGreyboxHUD::BeginFrame()
{
	// 默认：整个画布按 16:9 等比缩放、居中（多出来的边是黑边）
	if (Canvas)
	{
		UIScale = FMath::Max(FMath::Min(Canvas->ClipX / 1920.f, Canvas->ClipY / 1080.f), 0.1f);
		RefOffset = FVector2D((Canvas->ClipX - 1920.f * UIScale) * 0.5f, (Canvas->ClipY - 1080.f * UIScale) * 0.5f);
	}
	HitRects.Reset();
}

FVector2D AGreyboxHUD::Ref(float Px, float Py) const
{
	return RefOffset + FVector2D(Px, Py) * UIScale;
}

void AGreyboxHUD::DrawPlayMask(const FLinearColor& Color)
{
	// 默认盖住整个画布（全屏关卡）
	if (Canvas)
	{
		Box(0.f, 0.f, Canvas->ClipX, Canvas->ClipY, Color);
	}
}

// ============================================================================
// 基础绘制 / NoteBook / 提示框 / 暂停菜单（两边共用，原来在 AClayHUD 里）
// ============================================================================

void AGreyboxHUD::BeginPlay()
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

FSlateFontInfo AGreyboxHUD::Font(int32 Size) const
{
	return FSlateFontInfo(HudFont.Get(), (float)FMath::Max(Size, 6), TEXT("Regular"));
}

FVector2D AGreyboxHUD::TextSize(const FString& Str, int32 Size) const
{
	if (HudFont && FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		return FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Str, Font(Size));
	}
	return FVector2D(Str.Len() * Size * 0.9f, Size * 1.3f);
}

void AGreyboxHUD::Text(const FString& Str, float X, float Y, int32 Size, const FLinearColor& Color, float AlignX, bool bBackground)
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

void AGreyboxHUD::Box(float X, float Y, float W, float H, const FLinearColor& Color)
{
	FCanvasTileItem Tile(FVector2D(X, Y), FVector2D(W, H), Color);
	Tile.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Tile);
}

void AGreyboxHUD::Frame(float X, float Y, float W, float H, const FLinearColor& Color, float Thickness)
{
	FCanvasBoxItem Item(FVector2D(X, Y), FVector2D(W, H));
	Item.LineThickness = Thickness;
	Item.SetColor(Color);
	Canvas->DrawItem(Item);
}

FVector2D AGreyboxHUD::WorldToScreen(const FVector& World) const
{
	const FVector S = Project(World, false);
	return FVector2D(S.X, S.Y);
}

FBox2D AGreyboxHUD::RefBox(const FBox2D& R) const
{
	return FBox2D(Ref(R.Min.X, R.Min.Y), Ref(R.Max.X, R.Max.Y));
}

FVector2D AGreyboxHUD::RefTextSize(const FString& Str, int32 Size) const
{
	return TextSize(Str, FMath::RoundToInt(Size * UIScale)) / UIScale;
}

bool AGreyboxHUD::DrawArt(const FString& Key, const FBox2D& RefRect, const FLinearColor& Tint)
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

void AGreyboxHUD::DrawNoteBook(const FBox2D& RefRect, const FString& Title)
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

void AGreyboxHUD::DrawNotice(const FString& Str, float CenterX, float Top, const FLinearColor& Color)
{
	const FVector2D Sz = RefTextSize(Str, 18);
	const FVector2D WinSize(FMath::Max(Sz.X + 120.f, 260.f), Sz.Y + 70.f);
	const FBox2D Win(FVector2D(CenterX - WinSize.X * 0.5f, Top), FVector2D(CenterX + WinSize.X * 0.5f, Top + WinSize.Y));
	if (bMissionNotice)
	{
		// 任务栏样式：文字写在紫色顶条下面的第一行纸上
		const FBox2D Box(Win.Min, Win.Max + FVector2D(0.0, 30.0));
		DrawMissionBox(Box);
		const FVector2D P = Ref(CenterX + 18.f, Top + 58.f);
		Text(Str, P.X, P.Y, 18, Color, 0.5f);
		return;
	}
	DrawNoteBook(Win);
	const FVector2D P = Ref(CenterX, Top + 46.f);
	Text(Str, P.X, P.Y, 18, Color, 0.5f);
}

void AGreyboxHUD::DrawMissionBox(const FBox2D& RefRect, float Opacity)
{
	UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(this);
	const FGreyArt Art = Sub ? Sub->FindArt(TEXT("UI.MissionPanel")) : FGreyArt();
	if (!Art.Texture)
	{
		const FBox2D S = RefBox(RefRect);
		Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, FLinearColor(Paper.R, Paper.G, Paper.B, Paper.A * Opacity));
		Frame(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, Ink, 2.f);
		return;
	}
	// 图 314 x 299（量自 art/UI切图/MissionPanel.png）：上 0～82（紫条 + 第一行），中间一行 82～121（横线 + 圆孔），
	// 下 201～299（两行 + 折角 + 底边）；左 0～56（边框 + 圆孔那一列），右 250～314（折角 + 右边框）
	const float TexW = (float)Art.Size.X, TexH = (float)Art.Size.Y;
	const float Xs[4] = { 0.f, 56.f, 250.f, TexW };
	const float RowTop[2] = { 0.f, 82.f };
	const float RowMid[2] = { 82.f, 121.f };
	const float RowBot[2] = { 201.f, TexH };
	const FVector2D Size = RefRect.GetSize();
	const float Dx[4] = { 0.f, Xs[1], (float)Size.X - (TexW - Xs[2]), (float)Size.X };
	auto Strip = [&](float DestY, float DestH, float SrcY0, float SrcY1)
	{
		for (int32 c = 0; c < 3; ++c)
		{
			if (Dx[c + 1] <= Dx[c] || DestH <= 0.f)
			{
				continue;
			}
			const FBox2D Piece(RefRect.Min + FVector2D(Dx[c], DestY), RefRect.Min + FVector2D(Dx[c + 1], DestY + DestH));
			const FBox2D S = RefBox(Piece);
			FCanvasTileItem Tile(S.Min, Art.Texture->GetResource(), S.GetSize(),
				FVector2D(Xs[c] / TexW, SrcY0 / TexH), FVector2D(Xs[c + 1] / TexW, SrcY1 / TexH), FLinearColor(1.f, 1.f, 1.f, Opacity));
			Tile.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tile);
		}
	};
	const float TopH = RowTop[1] - RowTop[0];
	const float BotH = RowBot[1] - RowBot[0];
	const float MidH = RowMid[1] - RowMid[0];
	// 很矮的框：上下各压一半
	if (Size.Y < TopH + BotH)
	{
		const float K = (float)Size.Y / (TopH + BotH);
		Strip(0.f, TopH * K, RowTop[0], RowTop[0] + TopH * K);
		Strip(TopH * K, BotH * K, RowBot[1] - BotH * K, RowBot[1]);
		return;
	}
	Strip(0.f, TopH, RowTop[0], RowTop[1]);
	float Y = TopH;
	const float BodyEnd = (float)Size.Y - BotH;
	while (Y < BodyEnd - 0.5f)
	{
		const float H = FMath::Min(MidH, BodyEnd - Y);
		Strip(Y, H, RowMid[0], RowMid[0] + H);
		Y += H;
	}
	Strip(BodyEnd, BotH, RowBot[0], RowBot[1]);
}

void AGreyboxHUD::Highlight(const FBox2D& RefRect, bool bStrong)
{
	const FBox2D S = RefBox(RefRect);
	Box(S.Min.X, S.Min.Y, S.GetSize().X, S.GetSize().Y, bStrong ? FLinearColor(0.42f, 0.33f, 0.18f, 0.28f) : FLinearColor(0.42f, 0.33f, 0.18f, 0.14f));
}

void AGreyboxHUD::AddHit(const FName& Name, const FBox2D& RefRect)
{
	if (RefRect.bIsValid)
	{
		HitRects.Add(Name, RefBox(RefRect));
	}
}

void AGreyboxHUD::DrawPauseMenu(const FGreyboxPauseMenu& Menu)
{
	using EPage = FGreyboxPauseMenu::EPage;
	const FClayUILayout& L = FClayUILayout::Get();
	const EPage Page = Menu.GetPage();
	const int32 Sel = Menu.GetIndex();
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
			Text(TEXT("是否要返回房间？"), P.X, P.Y, 16, Ink, 0.5f);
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
