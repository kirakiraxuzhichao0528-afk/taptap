#include "RoomSettingsPage.h"

#include "RoomSharedSettings.h"
#include "RoomSound.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "Engine/Texture2D.h"
#include "Misc/Paths.h"

namespace
{
	// The levels' settings window (taptap Greybox: AGreyboxHUD::DrawPauseMenu), in 1920x1080 pixels,
	// copied from Content/Art/UILayout.json "settings" ([left, top, right, bottom]).
	const FBox2D RspPanel(FVector2D(621, 270), FVector2D(1299, 810));
	const FBox2D RspRows[9] = {  // master, music, sfx, interact, brightness, quality, fullscreen, reset, back
		FBox2D(FVector2D(638, 373), FVector2D(1280, 406)), FBox2D(FVector2D(639, 408), FVector2D(1281, 441)),
		FBox2D(FVector2D(639, 442), FVector2D(1281, 475)), FBox2D(FVector2D(639, 476), FVector2D(1281, 509)),
		FBox2D(FVector2D(640, 548), FVector2D(1282, 581)), FBox2D(FVector2D(641, 583), FVector2D(1283, 616)),
		FBox2D(FVector2D(641, 617), FVector2D(1283, 650)), FBox2D(FVector2D(640, 691), FVector2D(1282, 724)),
		FBox2D(FVector2D(640, 725), FVector2D(1282, 758)),
	};
	const FBox2D RspSliderRects[5] = {
		FBox2D(FVector2D(1071, 371), FVector2D(1251, 400)), FBox2D(FVector2D(1071, 407), FVector2D(1251, 435)),
		FBox2D(FVector2D(1071, 440), FVector2D(1251, 469)), FBox2D(FVector2D(1071, 475), FVector2D(1251, 504)),
		FBox2D(FVector2D(1071, 547), FVector2D(1251, 576)),
	};
	const FVector2D RspTrackPx(180, 29);                                 // SliderTrack.png
	const FBox2D RspTrackFill(FVector2D(13, 10), FVector2D(168, 23));    // dark fill inside the track image
	const FLinearColor RspTrackEmpty(0.933f, 0.91f, 0.855f);
	const FVector2D RspKnobSize(25, 25);
	const FBox2D RspQualityText(FVector2D(1151, 589), FVector2D(1168, 610));
	const FBox2D RspQualityLeft(FVector2D(1101, 586), FVector2D(1129, 612));
	const FBox2D RspQualityRight(FVector2D(1192, 586), FVector2D(1220, 612));
	const FBox2D RspRadioYesRect(FVector2D(1096, 626), FVector2D(1119, 648));
	const FBox2D RspRadioNoRect(FVector2D(1175, 626), FVector2D(1198, 648));
	const FLinearColor RspInk(0.22f, 0.17f, 0.15f, 1.f);
	const FLinearColor RspRowHover(0.42f, 0.33f, 0.18f, 0.14f);
	const FLinearColor RspRowPressed(0.42f, 0.33f, 0.18f, 0.28f);
	const TCHAR* RspFontFacePath = TEXT("/Game/Art/UI/FF_IPix.FF_IPix");
	const TCHAR* RspRadioOnPath = TEXT("/Game/Art/UI/T_UI_RadioOn.T_UI_RadioOn");
	const TCHAR* RspRadioOffPath = TEXT("/Game/Art/UI/T_UI_RadioOff.T_UI_RadioOff");

	FBox2D RspFillOf(int32 Index)
	{
		const FBox2D& R = RspSliderRects[Index];
		const FVector2D Scale = R.GetSize() / RspTrackPx;
		return FBox2D(R.Min + RspTrackFill.Min * Scale, R.Min + RspTrackFill.Max * Scale);
	}

	UCanvasPanelSlot* RspPlace(UCanvasPanel* Canvas, UWidget* Widget, const FBox2D& Rect)
	{
		UCanvasPanelSlot* Slot = Canvas->AddChildToCanvas(Widget);
		Slot->SetPosition(Rect.Min);
		Slot->SetSize(Rect.GetSize());
		return Slot;
	}

	void RspSetTexture(UImage* Image, const TCHAR* Path)
	{
		if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, Path)) Image->SetBrushFromTexture(Texture);
	}

	UImage* RspMakeImage(UWidgetTree* Tree, const TCHAR* Path)
	{
		UImage* Image = Tree->ConstructWidget<UImage>();
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (Path) RspSetTexture(Image, Path);
		return Image;
	}

	/** Invisible button over an area; rows show the levels' highlight while hovered. */
	UButton* RspMakeHitButton(UWidgetTree* Tree, bool bHighlight)
	{
		UButton* Button = Tree->ConstructWidget<UButton>();
		const FSlateNoResource None;
		FButtonStyle Style;
		Style.SetNormal(None).SetDisabled(None)
			.SetHovered(bHighlight ? FSlateBrush(FSlateColorBrush(RspRowHover)) : FSlateBrush(None))
			.SetPressed(bHighlight ? FSlateBrush(FSlateColorBrush(RspRowPressed)) : FSlateBrush(None))
			.SetNormalPadding(FMargin(0.f)).SetPressedPadding(FMargin(0.f));
		Button->SetStyle(Style);
		return Button;
	}

	/** A slider with nothing drawn: the track / knob images under it show the value like in the levels. */
	USlider* RspMakeHitSlider(UWidgetTree* Tree)
	{
		USlider* Slider = Tree->ConstructWidget<USlider>();
		FSlateBrush None = FSlateNoResource();
		None.ImageSize = FVector2D(1.f, 1.f);
		FSliderStyle Style = Slider->GetWidgetStyle();
		Style.SetNormalBarImage(None).SetHoveredBarImage(None).SetDisabledBarImage(None)
			.SetNormalThumbImage(None).SetHoveredThumbImage(None).SetDisabledThumbImage(None).SetBarThickness(0.f);
		Slider->SetWidgetStyle(Style);
		Slider->SetIndentHandle(false);
		Slider->SetStepSize(0.01f);
		return Slider;
	}

	UFont* RspMakePixelFont(UObject* Outer)
	{
		// Same font as the levels' HUD: IPix, with DroidSansFallback for missing characters.
		UFont* Font = NewObject<UFont>(Outer);
		Font->FontCacheType = EFontCacheType::Runtime;
		FCompositeFont& Composite = Font->GetMutableInternalCompositeFont();
		const FString SlateFonts = FPaths::EngineContentDir() / TEXT("Slate/Fonts");
		if (const UFontFace* Face = LoadObject<UFontFace>(nullptr, RspFontFacePath, nullptr, LOAD_NoWarn | LOAD_Quiet))
			Composite.DefaultTypeface.Fonts.Add_GetRef(FTypefaceEntry(TEXT("Regular"))).Font = FFontData(Face);
		else
			Composite.DefaultTypeface.AppendFont(TEXT("Regular"), SlateFonts / TEXT("Roboto-Regular.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		Composite.FallbackTypeface.Typeface.AppendFont(TEXT("Regular"), SlateFonts / TEXT("DroidSansFallback.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		return Font;
	}
}

URoomSettingsPage* URoomSettingsPage::Ensure(UUserWidget* Widget)
{
	if (!Widget) return nullptr;
	URoomSettingsPage* Page = Widget->GetExtension<URoomSettingsPage>();
	if (!Page) Page = Widget->AddExtension<URoomSettingsPage>();
	if (Page->Content) return Page;
	UWidgetTree* Tree = Widget->WidgetTree;
	UOverlay* Root = Cast<UOverlay>(Widget->GetWidgetFromName(TEXT("Overlay_Root")));
	if (!Root) Root = Cast<UOverlay>(Tree ? Tree->RootWidget : nullptr);
	if (!Root) { UE_LOG(LogTemp, Error, TEXT("Room settings: WBP_Collection needs Overlay_Root.")); return nullptr; }

	UCanvasPanel* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Room_SettingsContent"));
	Page->Content = Canvas;
	UOverlaySlot* RootSlot = Root->AddChildToOverlay(Canvas);
	RootSlot->SetHorizontalAlignment(HAlign_Fill);
	RootSlot->SetVerticalAlignment(VAlign_Fill);
	Canvas->SetVisibility(ESlateVisibility::Collapsed);

	// Window art (titles and row names are drawn in it).
	RspPlace(Canvas, RspMakeImage(Tree, TEXT("/Game/Art/UI/T_UI_SettingsBase.T_UI_SettingsBase")), RspPanel);

	// Every row highlights while hovered; only reset / back do something when the row itself is clicked.
	UButton* RowButtons[9];
	for (int32 I = 0; I < 9; ++I)
	{
		RowButtons[I] = RspMakeHitButton(Tree, true);
		RspPlace(Canvas, RowButtons[I], RspRows[I]);
	}
	RowButtons[7]->OnClicked.AddDynamic(Page, &URoomSettingsPage::OnReset);
	RowButtons[8]->OnClicked.AddDynamic(Page, &URoomSettingsPage::OnBack);  // the close button plays its own sound

	for (int32 I = 0; I < 5; ++I)
	{
		RspPlace(Canvas, RspMakeImage(Tree, TEXT("/Game/Art/UI/T_UI_SliderTrack.T_UI_SliderTrack")), RspSliderRects[I]);
		UImage* Empty = RspMakeImage(Tree, nullptr);
		Empty->SetColorAndOpacity(RspTrackEmpty);
		RspPlace(Canvas, Empty, RspFillOf(I));
		Page->SliderEmpty.Add(Empty);
		UImage* Knob = RspMakeImage(Tree, TEXT("/Game/Art/UI/T_UI_SliderKnob.T_UI_SliderKnob"));
		RspPlace(Canvas, Knob, FBox2D(FVector2D::ZeroVector, RspKnobSize));
		Page->SliderKnobs.Add(Knob);
	}
	for (int32 I = 0; I < 5; ++I)
	{
		USlider* Slider = RspMakeHitSlider(Tree);
		const FBox2D Fill = RspFillOf(I);
		RspPlace(Canvas, Slider, FBox2D(FVector2D(Fill.Min.X, RspSliderRects[I].Min.Y), FVector2D(Fill.Max.X, RspSliderRects[I].Max.Y)));
		Page->Sliders.Add(Slider);
	}
	Page->Sliders[0]->OnValueChanged.AddDynamic(Page, &URoomSettingsPage::OnMaster);
	Page->Sliders[1]->OnValueChanged.AddDynamic(Page, &URoomSettingsPage::OnMusic);
	Page->Sliders[2]->OnValueChanged.AddDynamic(Page, &URoomSettingsPage::OnSfx);
	Page->Sliders[3]->OnValueChanged.AddDynamic(Page, &URoomSettingsPage::OnInteract);
	Page->Sliders[4]->OnValueChanged.AddDynamic(Page, &URoomSettingsPage::OnBrightness);

	// Quality: the arrows are in the window art; the value is written between them.
	Page->PixelFont = RspMakePixelFont(Page);
	Page->QualityValue = Tree->ConstructWidget<UTextBlock>();
	Page->QualityValue->SetFont(FSlateFontInfo(Page->PixelFont, 20, TEXT("Regular")));
	Page->QualityValue->SetColorAndOpacity(FSlateColor(RspInk));
	Page->QualityValue->SetVisibility(ESlateVisibility::HitTestInvisible);
	UCanvasPanelSlot* QualitySlot = Canvas->AddChildToCanvas(Page->QualityValue);
	QualitySlot->SetAutoSize(true);
	QualitySlot->SetAlignment(FVector2D(0.5f, 0.f));
	QualitySlot->SetPosition(FVector2D(RspQualityText.GetCenter().X, RspQualityText.Min.Y - 1.f));
	UButton* Prev = RspMakeHitButton(Tree, false);
	RspPlace(Canvas, Prev, RspQualityLeft);
	Prev->OnClicked.AddDynamic(Page, &URoomSettingsPage::OnQualityPrev);
	UButton* Next = RspMakeHitButton(Tree, false);
	RspPlace(Canvas, Next, RspQualityRight);
	Next->OnClicked.AddDynamic(Page, &URoomSettingsPage::OnQualityNext);

	// Fullscreen: 是 / 否 radio buttons.
	Page->RadioYes = RspMakeImage(Tree, RspRadioOffPath);
	RspPlace(Canvas, Page->RadioYes, RspRadioYesRect);
	Page->RadioNo = RspMakeImage(Tree, RspRadioOnPath);
	RspPlace(Canvas, Page->RadioNo, RspRadioNoRect);
	UButton* Yes = RspMakeHitButton(Tree, false);
	RspPlace(Canvas, Yes, RspRadioYesRect);
	Yes->OnClicked.AddDynamic(Page, &URoomSettingsPage::OnFullscreenYes);
	UButton* No = RspMakeHitButton(Tree, false);
	RspPlace(Canvas, No, RspRadioNoRect);
	No->OnClicked.AddDynamic(Page, &URoomSettingsPage::OnFullscreenNo);

	for (UButton* Button : { RowButtons[7], Prev, Next, Yes, No })
		URoomSoundSubsystem::BindButton(Button);
	Page->Refresh();
	return Page;
}

void URoomSettingsPage::SetActive(bool bActive)
{
	if (!Content) return;
	if (bActive) Refresh();
	Content->SetVisibility(bActive ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
}

void URoomSettingsPage::Refresh()
{
	if (!Content) return;
	bRefreshing = true;
	const FRoomSharedSettings& Settings = FRoomSharedSettings::Get();
	for (int32 I = 0; I < Sliders.Num(); ++I)
	{
		const float Value = Settings.GetSlider(I);
		Sliders[I]->SetValue(Value);
		PlaceSlider(I, Value);
	}
	QualityValue->SetText(FText::FromString(FRoomSharedSettings::QualityName(FRoomSharedSettings::GetQuality())));
	const bool bFull = FRoomSharedSettings::IsFullscreen();
	RspSetTexture(RadioYes, bFull ? RspRadioOnPath : RspRadioOffPath);
	RspSetTexture(RadioNo, bFull ? RspRadioOffPath : RspRadioOnPath);
	bRefreshing = false;
}

void URoomSettingsPage::PlaceSlider(int32 Index, float Value)
{
	if (!SliderEmpty.IsValidIndex(Index)) return;
	// Same drawing as the levels: knob on the fill, the part right of it covered in the light colour.
	const FBox2D Fill = RspFillOf(Index);
	const float KnobX = Fill.Min.X + Fill.GetSize().X * FMath::Clamp(Value, 0.f, 1.f);
	if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(SliderEmpty[Index]->Slot))
	{
		Slot->SetPosition(FVector2D(KnobX, Fill.Min.Y));
		Slot->SetSize(FVector2D(Fill.Max.X - KnobX, Fill.GetSize().Y));
	}
	SliderEmpty[Index]->SetVisibility(Value < 0.999f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(SliderKnobs[Index]->Slot))
		Slot->SetPosition(FVector2D(KnobX, RspSliderRects[Index].GetCenter().Y) - RspKnobSize * 0.5f);
}

void URoomSettingsPage::ChangeSlider(int32 Index, float Value)
{
	PlaceSlider(Index, Value);
	if (bRefreshing) return;
	FRoomSharedSettings::Get().SetSlider(Index, Value);
	FRoomSharedSettings::Get().Save();
	if (Index != 4) URoomSoundSubsystem::ApplySettingsVolume(GetUserWidget());
}
void URoomSettingsPage::OnMaster(float V) { ChangeSlider(0, V); }
void URoomSettingsPage::OnMusic(float V) { ChangeSlider(1, V); }
void URoomSettingsPage::OnSfx(float V) { ChangeSlider(2, V); }
void URoomSettingsPage::OnInteract(float V) { ChangeSlider(3, V); }
void URoomSettingsPage::OnBrightness(float V) { ChangeSlider(4, V); }
void URoomSettingsPage::OnQualityPrev() { FRoomSharedSettings::SetQuality((FRoomSharedSettings::GetQuality() + 2) % 3); Refresh(); }
void URoomSettingsPage::OnQualityNext() { FRoomSharedSettings::SetQuality((FRoomSharedSettings::GetQuality() + 1) % 3); Refresh(); }
void URoomSettingsPage::OnFullscreenYes() { if (!FRoomSharedSettings::IsFullscreen()) FRoomSharedSettings::SetFullscreen(true); Refresh(); }
void URoomSettingsPage::OnFullscreenNo() { if (FRoomSharedSettings::IsFullscreen()) FRoomSharedSettings::SetFullscreen(false); Refresh(); }
void URoomSettingsPage::OnReset()
{
	FRoomSharedSettings::Get().ResetToDefaults();
	URoomSoundSubsystem::ApplySettingsVolume(GetUserWidget());
	Refresh();
}
void URoomSettingsPage::OnBack()
{
	// 返回游戏: close the whole window, like the window's own close button.
	if (UUserWidget* Widget = GetUserWidget())
		if (UButton* Close = Cast<UButton>(Widget->GetWidgetFromName(TEXT("BTN_CloseWindow")))) Close->OnClicked.Broadcast();
}
