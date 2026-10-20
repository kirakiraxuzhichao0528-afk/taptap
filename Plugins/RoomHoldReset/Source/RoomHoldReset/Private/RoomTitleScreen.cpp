#include "RoomTitleScreen.h"

#include "Blueprint/UserWidget.h"
#include "RoomSound.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"
#include "Algo/Find.h"
#include "Components/TextBlock.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "Rendering/SlateRenderer.h"
#include "Components/VerticalBox.h"
#include "Kismet/KismetStringLibrary.h"
#include "RoomLevelProgress.h"

namespace
{
	// WBP_TitleScreen widget names.
	const TCHAR* RootName = TEXT("Ovl_Root");
	// Btn_Ending only appears in the computer's menu once the ending has played.
	const TCHAR* MenuNames[] = { TEXT("Btn_Start"), TEXT("Btn_Continue"), TEXT("Btn_Settings"), TEXT("Btn_Quit"), TEXT("Btn_Ending") };
	const TCHAR* MenuLabels[] = { TEXT("新游戏"), TEXT("继续游戏"), TEXT("设置"), TEXT("退出游戏"), TEXT("进入结局") };
	// Inside each WBP_Button.
	const TCHAR* ButtonName = TEXT("Button");
	const TCHAR* SelectedName = TEXT("Img_Selected");
	const TCHAR* LabelName = TEXT("Txt_Label");
	const TCHAR* PictureNames[] = { TEXT("Img_TV1Flicker"), TEXT("Img_TV2Flicker"), TEXT("Img_TV3Flicker") };
	// Platform, and what stands on it.
	const TCHAR* PlatformNames[][2] = {
		{ TEXT("Img_Platform1"), TEXT("Img_Character") },
		{ TEXT("Img_Platform2"), nullptr },
		{ TEXT("Img_Platform3"), TEXT("Img_PlatformStar") },
	};
	const TCHAR* StarsName = TEXT("Ovl_BGStars");      // every child twinkles
	// Credits page: the title pieces that build up like the menu's "rest", and the backdrop.
	const TCHAR* CreditsTitleNames[] = { TEXT("Img_TitleHui"), TEXT("Img_TitleYi"), TEXT("Img_TitleBlock"), TEXT("Grid_Flicker"), TEXT("Ovl_BGStars") };
	const TCHAR* BackdropName = TEXT("bg");
	constexpr float BackdropFade = 1.5f;         // credits backdrop fades in over the room
	constexpr float PrintInterval = 0.06f;       // per character
	constexpr float PrintGap = 0.2f;             // between two texts
	constexpr float CreditsButtonsDelay = 0.5f;  // after the last text (renamed: clashed with RoomEnding.cpp in unity builds)
	constexpr float ArrowStep = 0.3f;            // arrows light one after another
	// When Ovl_BGStars is empty it gets the collection page's star layers (1920x1080 canvases), scaled to
	// cover the screen (cropped at the sides, never stretched).
	const TCHAR* StarTexturePath = TEXT("/Game/UI/Room/UIAssets/Colletcion/Stars/");
	constexpr int32 StarTextureCount = 7;
	// Star layers left out on the title (Stars/6 sits on the menu's "退出游戏").
	const int32 SkippedStarTextures[] = { 6 };
	const TCHAR* ExtraStarNames[] = { TEXT("Img_PlatformStar") };
	const TCHAR* NeonNames[] = { TEXT("Img_TitleYi") };
	const TCHAR* GridName = TEXT("Grid_Flicker");      // every cell blinks
	// Maker logo shown first (fades in and out), on top of everything.
	const TCHAR* LogoNames[] = { TEXT("LOGO1"), TEXT("LOGO2") };
	// Opening; everything else under the root is "the rest".
	const TCHAR* SubtitleName = TEXT("Img_SubtitleBG");
	const TCHAR* OnceName = TEXT("Img_Once");
	const TCHAR* YesterdayName = TEXT("Txt_Yesterday");
	const TCHAR* MoreName = TEXT("Txt_More");

	// Unselected menu text (the designer colour is the selected one, dark on the highlight).
	const FLinearColor NormalTextColor(0.807f, 0.753f, 0.61f);
	// Continue without a started save: still shown, dimmed, and cannot be selected or clicked.
	const FLinearColor DisabledTextColor(0.807f, 0.753f, 0.61f, 0.35f);

	// Motion, in page pixels (the page is 783x643) and seconds.
	constexpr float PlatformAmplitude = 20.f;
	// TV pictures (the windows themselves stay still): steady for a random while, then a brief flicker.
	constexpr float PictureSteadyMin = 4.f, PictureSteadyMax = 9.f;
	constexpr float PictureFlickerMin = 0.15f, PictureFlickerMax = 0.3f;
	// Neon sign: every NeonPeriod seconds three quick irregular blinks (off/on durations).
	constexpr float NeonPeriod = 4.f;
	constexpr float NeonOffOpacity = 0.15f;
	const float NeonPattern[] = { 0.07f, 0.09f, 0.05f, 0.14f, 0.09f, 0.08f };
	// Grid cells: lit for a random while, then off for a moment.
	constexpr float CellOnMin = 0.8f, CellOnMax = 4.f;
	constexpr float CellOffMin = 0.08f, CellOffMax = 0.35f;
	constexpr float CursorBlinkPeriod = 1.f;
	// Slow star twinkle: each star on its own period (StarPeriod + StarPeriodStep * index).
	constexpr float StarPeriod = 2.6f, StarPeriodStep = 0.35f;
	// Opening.
	constexpr float LogoFadeIn = 0.8f, LogoHold = 1.8f, LogoFadeOut = 0.8f;
	constexpr float IntroBlack = 0.5f;          // dark screen before the menu's entrance
	constexpr float IntroSubtitleHold = 0.5f;   // empty subtitle bar before typing
	constexpr float IntroTypeInterval = 0.11f;  // per letter
	constexpr float IntroCursorHold = 0.6f;     // cursor blinking after "Yesterday", before ONCE
	constexpr float IntroOnceHold = 2.f;        // after "More", before the rest appears

	float Wave(float Time, float Period, float Phase) { return FMath::Sin(Time * 2.f * PI / Period + Phase); }

	float NeonOpacity(float Time)
	{
		float T = FMath::Fmod(Time, NeonPeriod);
		for (int32 I = 0; I < UE_ARRAY_COUNT(NeonPattern); ++I)
		{
			if (T < NeonPattern[I]) return I % 2 == 0 ? NeonOffOpacity : 1.f;
			T -= NeonPattern[I];
		}
		return 1.f;
	}

	// Offsets snap to whole pixels so the pixel art stays crisp.
	void Offset(UWidget* Widget, const FWidgetTransform& Base, FVector2D Delta)
	{
		FWidgetTransform Transform = Base;
		Transform.Translation += FVector2D(FMath::RoundToFloat(Delta.X), FMath::RoundToFloat(Delta.Y));
		Widget->SetRenderTransform(Transform);
	}

	UWidget* Find(UUserWidget* Widget, const TCHAR* Name) { return Name ? Widget->GetWidgetFromName(Name) : nullptr; }

	UTextBlock* FindText(UWidget* Widget)
	{
		if (UTextBlock* Text = Cast<UTextBlock>(Widget)) return Text;
		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
			for (UWidget* Child : Panel->GetAllChildren())
				if (UTextBlock* Text = FindText(Child)) return Text;
		return nullptr;
	}
}

class FRoomTitleKeys : public IInputProcessor
{
public:
	TWeakObjectPtr<URoomTitleScreen> Owner;
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		URoomTitleScreen* Title = Owner.Get();
		return Title && !InKeyEvent.IsRepeat() && Title->HandleKey(InKeyEvent.GetKey());
	}
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		URoomTitleScreen* Title = Owner.Get();
		return Title && Title->HandleClick();
	}
	virtual const TCHAR* GetDebugName() const override { return TEXT("RoomTitleKeys"); }
};

void URoomTitleScreen::BindItem(int32 Index, const TCHAR* Name, const TCHAR* Label)
{
	UUserWidget* Item = Cast<UUserWidget>(Find(GetUserWidget(), Name));
	Items[Index] = Item;
	if (!Item) return;
	ItemSelected[Index] = Item->GetWidgetFromName(SelectedName);
	UTextBlock* Text = Cast<UTextBlock>(Item->GetWidgetFromName(LabelName));
	ItemLabels[Index] = Text;
	if (Text)
	{
		Text->SetText(FText::FromString(Label));
		SelectedText = Text->GetColorAndOpacity();
	}
	if (UButton* Button = Cast<UButton>(Item->GetWidgetFromName(ButtonName)))
		switch (Index)
		{
		case NewGame: Button->OnHovered.AddDynamic(this, &URoomTitleScreen::HoverNewGame); Button->OnClicked.AddDynamic(this, &URoomTitleScreen::ClickNewGame); break;
		case Continue: Button->OnHovered.AddDynamic(this, &URoomTitleScreen::HoverContinue); Button->OnClicked.AddDynamic(this, &URoomTitleScreen::ClickContinue); break;
		case Settings: Button->OnHovered.AddDynamic(this, &URoomTitleScreen::HoverSettings); Button->OnClicked.AddDynamic(this, &URoomTitleScreen::ClickSettings); break;
		case Quit: Button->OnHovered.AddDynamic(this, &URoomTitleScreen::HoverQuit); Button->OnClicked.AddDynamic(this, &URoomTitleScreen::ClickQuit); break;
		case EnterEnding: Button->OnHovered.AddDynamic(this, &URoomTitleScreen::HoverEnding); Button->OnClicked.AddDynamic(this, &URoomTitleScreen::ClickEnding); break;
		default: break;
		}
}

void URoomTitleScreen::Setup()
{
	UUserWidget* Widget = GetUserWidget();
	if (bSetUp || !Widget || !Widget->WidgetTree) return;
	bSetUp = true;
	Random.GenerateNewSeed();

	Items.SetNum(ItemCount);
	ItemSelected.SetNum(ItemCount);
	ItemLabels.SetNum(ItemCount);
	for (int32 I = 0; I < ItemCount; ++I) BindItem(I, MenuNames[I], MenuLabels[I]);
	// Continue needs a save that has started.
	const URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(Widget);
	if (Items[Continue].IsValid() && !(Progress && Progress->HasStartedGame()))
	{
		ItemDisabled[Continue] = true;
	}
	if (Items[EnterEnding].IsValid())
	{
		ItemDisabled[EnterEnding] = true;
		Items[EnterEnding]->SetVisibility(ESlateVisibility::Collapsed);
	}

	for (const auto& Pair : PlatformNames)
		if (UWidget* W = Find(Widget, Pair[0]))
		{
			FMoving& Platform = Platforms.Add_GetRef({ W, W->GetRenderTransform() });
			if (UWidget* Rider = Find(Widget, Pair[1])) Platform.Riders.Add({ Rider, Rider->GetRenderTransform() });
		}
	for (const TCHAR* Name : PictureNames)
		if (UWidget* W = Find(Widget, Name)) Pictures.Add({ W, float(Random.FRandRange(PictureSteadyMin, PictureSteadyMax)) });
	CollectStars(Widget, Stars);
	for (const TCHAR* Name : ExtraStarNames)
		if (UWidget* W = Find(Widget, Name)) Stars.Add(W);
	for (const TCHAR* Name : NeonNames)
		if (UWidget* W = Find(Widget, Name)) Neons.Add(W);
	// Random start times, so the cells do not all blink together at first.
	if (UPanelWidget* Grid = Cast<UPanelWidget>(Find(Widget, GridName)))
		for (UWidget* Child : Grid->GetAllChildren()) Cells.Add({ Child, float(Random.FRandRange(0.f, CellOnMax)) });

	UOverlay* Root = Cast<UOverlay>(Find(Widget, RootName));
	if (!Root) Root = Cast<UOverlay>(Widget->WidgetTree->RootWidget);
	SetupOpening(Root);
	Select(NewGame);
}

void URoomTitleScreen::CollectStars(UUserWidget* Widget, TArray<TWeakObjectPtr<UWidget>>& OutStars)
{
	if (UPanelWidget* Panel = Cast<UPanelWidget>(Find(Widget, StarsName)))
	{
		if (Panel->GetChildrenCount() == 0)
		{
			UScaleBox* Cover = Widget->WidgetTree->ConstructWidget<UScaleBox>();
			Cover->SetStretch(EStretch::ScaleToFill);
			USizeBox* Canvas = Widget->WidgetTree->ConstructWidget<USizeBox>();
			Canvas->SetWidthOverride(1920.f);
			Canvas->SetHeightOverride(1080.f);
			UOverlay* Layers = Widget->WidgetTree->ConstructWidget<UOverlay>();
			Canvas->SetContent(Layers);
			Cover->SetContent(Canvas);
			for (int32 I = 1; I <= StarTextureCount; ++I)
			{
				if (Algo::Find(SkippedStarTextures, I)) continue;
				const FString Package = FString::Printf(TEXT("%s%d"), StarTexturePath, I);
				if (!FPackageName::DoesPackageExist(Package)) continue;
				UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)));
				if (!Texture) continue;
				UImage* Star = Widget->WidgetTree->ConstructWidget<UImage>();
				Star->SetBrushFromTexture(Texture);
				UOverlaySlot* StarSlot = Layers->AddChildToOverlay(Star);
				StarSlot->SetHorizontalAlignment(HAlign_Fill);
				StarSlot->SetVerticalAlignment(VAlign_Fill);
			}
			Panel->AddChild(Cover);
			if (UOverlaySlot* CoverSlot = Cast<UOverlaySlot>(Cover->Slot))
			{
				CoverSlot->SetHorizontalAlignment(HAlign_Fill);
				CoverSlot->SetVerticalAlignment(VAlign_Fill);
			}
			Panel->SetClipping(EWidgetClipping::ClipToBounds);
			Panel = Layers;
		}
		for (UWidget* Child : Panel->GetAllChildren()) OutStars.Add(Child);
	}
}

float URoomTitleScreen::StarOpacity(float Time, int32 Index)
{
	return FMath::Lerp(0.15f, 1.f, 0.5f + 0.5f * Wave(Time, StarPeriod + StarPeriodStep * Index, 1.7f * Index));
}

void URoomTitleScreen::LockTextWidth(UTextBlock* Text)
{
	if (!Text || !FSlateApplication::IsInitialized()) return;
	const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
	Text->SetMinDesiredWidth(Measure->Measure(Text->GetText().ToString(), Text->GetFont()).X + 1.f);
	Text->SetJustification(ETextJustify::Left);
}

void URoomTitleScreen::SetupOpening(UOverlay* Root)
{
	UUserWidget* Widget = GetUserWidget();
	if (!Root || Widget->GetCachedWidget().IsValid()) return;
	TSet<FName> OpeningNames = { SubtitleName, OnceName, YesterdayName, MoreName };
	for (const TCHAR* Name : LogoNames) OpeningNames.Add(Name);
	// Credits: only the title pieces form the rest; the backdrop and the texts / buttons stay where they are.
	TSet<FName> CreditsRest;
	if (bCredits)
		for (const TCHAR* Name : CreditsTitleNames) CreditsRest.Add(Name);
	// Everything that is not part of the opening moves into one overlay ("the rest"), keeping its slot
	// settings, so it can mosaic in as a whole. The opening widgets go back on top of it.
	UOverlay* RestPanel = Widget->WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RoomRuntimeTitleRest"));
	RestPanel->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	struct FMove { UWidget* Child; FMargin Padding; EHorizontalAlignment H; EVerticalAlignment V; bool bRest; };
	TArray<FMove> Moves;
	for (UWidget* Child : Root->GetAllChildren())
	{
		const UOverlaySlot* ChildSlot = Cast<UOverlaySlot>(Child->Slot);
		const bool bRestChild = bCredits ? CreditsRest.Contains(Child->GetFName()) : !OpeningNames.Contains(Child->GetFName());
		Moves.Add({ Child, ChildSlot ? ChildSlot->GetPadding() : FMargin(), ChildSlot ? ChildSlot->GetHorizontalAlignment() : HAlign_Fill,
			ChildSlot ? ChildSlot->GetVerticalAlignment() : VAlign_Fill, bRestChild });
	}
	Root->ClearChildren();
	auto Place = [](UOverlay* Panel, const FMove& Move)
	{
		UOverlaySlot* NewSlot = Panel->AddChildToOverlay(Move.Child);
		NewSlot->SetPadding(Move.Padding);
		NewSlot->SetHorizontalAlignment(Move.H);
		NewSlot->SetVerticalAlignment(Move.V);
	};
	// Keep the designer's stacking order: the rest group takes the place of its first member.
	bool bRestPlaced = false;
	for (const FMove& Move : Moves)
	{
		if (!Move.bRest) { Place(Root, Move); continue; }
		if (!bRestPlaced)
		{
			UOverlaySlot* RestSlot = Root->AddChildToOverlay(RestPanel);
			RestSlot->SetHorizontalAlignment(HAlign_Fill);
			RestSlot->SetVerticalAlignment(VAlign_Fill);
			bRestPlaced = true;
		}
		Place(RestPanel, Move);
	}
	if (bCredits)
	{
		TSet<FName> Keep = CreditsRest.Union(OpeningNames);
		Keep.Add(BackdropName);
		SetupCreditsParts(Root, Keep);
	}

	Rest.Wrap(Widget, RestPanel);
	if (UWidget* OnceWidget = Find(Widget, OnceName)) Once.Wrap(Widget, OnceWidget);
	SubtitleBG = Find(Widget, SubtitleName);
	Yesterday = Cast<UTextBlock>(Find(Widget, YesterdayName));
	More = Cast<UTextBlock>(Find(Widget, MoreName));
	if (Yesterday.IsValid()) YesterdayText = Yesterday->GetText();
	if (More.IsValid()) MoreText = More->GetText();

	// Dark until StartOpening.
	Rest.Hide();
	Once.Hide();
	if (SubtitleBG.IsValid()) SubtitleBG->SetRenderOpacity(0.f);
	for (const TCHAR* Name : LogoNames)
		if (UWidget* Logo = Find(Widget, Name)) Logos.Add(Logo);
	SetLogoOpacity(0.f);
	Typed = 0;
	if (Yesterday.IsValid()) Yesterday->SetText(FText::GetEmpty());
	if (More.IsValid()) More->SetText(FText::GetEmpty());
	Intro = EIntro::Waiting;
}

void URoomTitleScreen::StartOpening()
{
	if (Intro != EIntro::Waiting) return;
	if (bCredits) SetIntro(EIntro::Backdrop);
	else SetIntro(Logos.IsEmpty() ? EIntro::Black : EIntro::Logo);
}

void URoomTitleScreen::SetupCreditsParts(UOverlay* Root, const TSet<FName>& Keep)
{
	UUserWidget* Widget = GetUserWidget();
	Backdrop = Find(Widget, BackdropName);
	if (Backdrop.IsValid()) Backdrop->SetRenderOpacity(0.f);
	TArray<FString> ButtonLabels;
	TArray<UTextBlock*> Loose;
	for (UWidget* Child : Root->GetAllChildren())
	{
		if (Keep.Contains(Child->GetFName()) || Child->GetFName() == TEXT("RoomRuntimeTitleRest")) continue;
		if (UButton* Button = Cast<UButton>(Child))
		{
			if (UTextBlock* Label = FindText(Button->GetContent())) ButtonLabels.Add(Label->GetText().ToString());
			Button->OnClicked.AddUniqueDynamic(this, &URoomTitleScreen::ClickEnd);
			URoomSoundSubsystem::BindButton(Button, true);
			FRoomWidgetMosaic& Mosaic = EndButtons.AddDefaulted_GetRef();
			Mosaic.Wrap(Widget, Button);
			Mosaic.Hide();
		}
		else if (UVerticalBox* Box = Cast<UVerticalBox>(Child))
		{
			TArray<TWeakObjectPtr<UTextBlock>>& Column = Columns.AddDefaulted_GetRef();
			for (UWidget* Line : Box->GetAllChildren())
				if (UTextBlock* Text = Cast<UTextBlock>(Line)) Column.Add(Text);
		}
		else if (UTextBlock* Text = Cast<UTextBlock>(Child)) Loose.Add(Text);
	}
	for (UTextBlock* Text : Loose)
	{
		const FString Content = Text->GetText().ToString();
		if (ButtonLabels.Contains(Content)) { EndLabels.Add(Text); Text->SetRenderOpacity(0.f); continue; }
		bool bArrows = !Content.IsEmpty();
		for (TCHAR C : Content) bArrows &= (C == TEXT('→') || C == TEXT(' '));
		if (bArrows) { Arrows = Text; ArrowsText = Content; }
		LooseTexts.Add(Text);
	}
	// Everything typed later starts empty, at its final width.
	auto Clear = [](UTextBlock* Text)
	{
		LockTextWidth(Text);
		Text->SetText(FText::GetEmpty());
	};
	for (const TWeakObjectPtr<UTextBlock>& Text : LooseTexts)
	{
		PrintStrings.Add(Text->GetText().ToString());
		Clear(Text.Get());
	}
	for (TArray<TWeakObjectPtr<UTextBlock>>& Column : Columns)
		for (const TWeakObjectPtr<UTextBlock>& Text : Column)
		{
			Text->SetToolTipText(Text->GetText());  // keeps the full text until printing starts
			Clear(Text.Get());
		}
}

void URoomTitleScreen::StartPrinting()
{
	// Loose texts top to bottom, then each column (left to right) with all its lines at once.
	auto Y = [](const UWidget* W) { return W ? W->GetCachedGeometry().GetAccumulatedLayoutTransform().GetTranslation().Y : 0.f; };
	auto X = [](const UWidget* W) { return W ? W->GetCachedGeometry().GetAccumulatedLayoutTransform().GetTranslation().X : 0.f; };
	TArray<TPair<TWeakObjectPtr<UTextBlock>, FString>> Loose;
	for (int32 I = 0; I < LooseTexts.Num(); ++I) Loose.Add({ LooseTexts[I], PrintStrings[I] });
	Loose.Sort([&Y](const auto& A, const auto& B) { return Y(A.Key.Get()) < Y(B.Key.Get()); });
	Columns.Sort([&X](const auto& A, const auto& B) { return X(A.Num() ? A[0].Get() : nullptr) < X(B.Num() ? B[0].Get() : nullptr); });
	PrintUnits.Reset();
	for (const auto& Pair : Loose) PrintUnits.AddDefaulted_GetRef().Add(Pair);
	for (const auto& Column : Columns)
	{
		auto& Unit = PrintUnits.AddDefaulted_GetRef();
		for (const TWeakObjectPtr<UTextBlock>& Text : Column)
			if (Text.IsValid())
			{
				Unit.Add({ Text, Text->GetToolTipText().ToString() });
				Text->SetToolTipText(FText::GetEmpty());
			}
	}
	PrintIndex = 0;
	PrintTyped = 0;
	PrintTimer = 0.f;
	CreditsStage = ECredits::Printing;
}

void URoomTitleScreen::TickCredits(float Delta)
{
	if (Arrows.IsValid() && ArrowsTime >= 0.f)
	{
		// Arrows light one after another, then all go dark, in a loop.
		ArrowsTime += Delta;
		const int32 Lit = FMath::FloorToInt(ArrowsTime / ArrowStep) % (ArrowsText.Len() + 1);
		Arrows->SetText(FText::FromString(ArrowsText.Left(Lit)));
	}
	if (CreditsStage == ECredits::Idle && Intro == EIntro::Off) StartPrinting();
	if (CreditsStage == ECredits::Printing)
	{
		PrintTimer += Delta;
		URoomSoundSubsystem::SetTyping(GetUserWidget(), true);  // keyboard while the credits are typed (taptap 10-19)
		while (PrintIndex < PrintUnits.Num())
		{
			const auto& Unit = PrintUnits[PrintIndex];
			if (Unit.Num() == 1 && Unit[0].Key.Get() == Arrows.Get())
			{
				ArrowsTime = 0.f;  // the arrows start their loop instead of being typed
				++PrintIndex;
				continue;
			}
			int32 Longest = 0;
			for (const auto& Line : Unit) Longest = FMath::Max(Longest, Line.Value.Len());
			while (PrintTimer >= PrintInterval && PrintTyped < Longest)
			{
				PrintTimer -= PrintInterval;
				++PrintTyped;
			}
			for (const auto& Line : Unit)
				if (UTextBlock* Text = Line.Key.Get()) Text->SetText(FText::FromString(Line.Value.Left(PrintTyped)));
			if (PrintTyped < Longest) return;
			++PrintIndex;
			PrintTyped = 0;
			PrintTimer -= PrintGap;  // short pause before the next unit
		}
		CreditsStage = ECredits::Buttons;
		PrintTimer = 0.f;
		URoomSoundSubsystem::SetTyping(GetUserWidget(), false);
	}
	if (CreditsStage == ECredits::Buttons)
	{
		PrintTimer += Delta;
		if (PrintTimer < CreditsButtonsDelay) return;
		for (FRoomWidgetMosaic& Button : EndButtons) Button.PlayIn();
		for (const TWeakObjectPtr<UWidget>& Label : EndLabels) if (Label.IsValid()) Label->SetRenderOpacity(1.f);
		CreditsStage = ECredits::Ready;
	}
	for (FRoomWidgetMosaic& Button : EndButtons) Button.Tick(Delta);
}

void URoomTitleScreen::ClickEnd()
{
	if (CreditsStage != ECredits::Ready || bLocked) return;
	bLocked = true;
	if (OnChoose) OnChoose(Quit);
}

void URoomTitleScreen::ContinueAfterBoot()
{
	if (Intro == EIntro::Boot) SetIntro(EIntro::Black);
}

void URoomTitleScreen::SetLogoOpacity(float Opacity)
{
	for (const TWeakObjectPtr<UWidget>& Logo : Logos)
		if (Logo.IsValid())
		{
			Logo->SetRenderOpacity(Opacity);
			Logo->SetVisibility(Opacity > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		}
}

void URoomTitleScreen::Construct()
{
	Super::Construct();
	Setup();
	if (!Keys.IsValid() && FSlateApplication::IsInitialized())
	{
		Keys = MakeShared<FRoomTitleKeys>();
		Keys->Owner = this;
		FSlateApplication::Get().RegisterInputPreProcessor(Keys);
	}
}

void URoomTitleScreen::Destruct()
{
	if (Keys.IsValid())
	{
		Keys->Owner.Reset();
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Keys);
		Keys.Reset();
	}
	Super::Destruct();
}

bool URoomTitleScreen::IsUsable(int32 Index) const
{
	return Items.IsValidIndex(Index) && Items[Index].IsValid() && !ItemDisabled[Index];
}

void URoomTitleScreen::Select(int32 Index)
{
	if (bLocked || Index == Selected || !IsUsable(Index)) return;
	if (Selected != INDEX_NONE) URoomSoundSubsystem::Play(GetUserWidget(), ERoomSound::Hover);
	Selected = Index;
	for (int32 I = 0; I < ItemCount; ++I)
	{
		if (ItemSelected[I].IsValid())
			ItemSelected[I]->SetVisibility(I == Selected ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		if (ItemLabels[I].IsValid())
			ItemLabels[I]->SetColorAndOpacity(I == Selected ? SelectedText : FSlateColor(ItemDisabled[I] ? DisabledTextColor : NormalTextColor));
	}
}

void URoomTitleScreen::Step(int32 Direction)
{
	for (int32 Tries = 1; Tries <= ItemCount; ++Tries)
	{
		const int32 Index = (FMath::Max(Selected, 0) + Direction * Tries + ItemCount * ItemCount) % ItemCount;
		if (IsUsable(Index)) { Select(Index); return; }
	}
}

bool URoomTitleScreen::HandleKey(const FKey& Key)
{
	UUserWidget* Widget = GetUserWidget();
	if (!Widget || !Widget->IsVisible() || bSuspended) return false;
	const bool bUp = Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up;
	const bool bDown = Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down;
	const bool bAccept = Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom;
	if (!bUp && !bDown && !bAccept) return false;
	if (Intro != EIntro::Off) return true;  // the opening always plays in full; no input until the menu is up
	if (bLocked) return true;
	if (bUp) Step(-1);
	else if (bDown) Step(1);
	else Activate(Selected);
	return true;
}

bool URoomTitleScreen::HandleClick()
{
	// Clicks are swallowed until the opening (and on the credits the printing) has finished.
	UUserWidget* Widget = GetUserWidget();
	return Widget && Widget->IsVisible() && !bSuspended && (Intro != EIntro::Off || (bCredits && CreditsStage != ECredits::Ready));
}

void URoomTitleScreen::HoverNewGame() { if (Intro == EIntro::Off) Select(NewGame); }
void URoomTitleScreen::HoverContinue() { if (Intro == EIntro::Off) Select(Continue); }
void URoomTitleScreen::HoverSettings() { if (Intro == EIntro::Off) Select(Settings); }
void URoomTitleScreen::HoverQuit() { if (Intro == EIntro::Off) Select(Quit); }
void URoomTitleScreen::ClickNewGame() { Activate(NewGame); }
void URoomTitleScreen::ClickContinue() { Activate(Continue); }
void URoomTitleScreen::ClickSettings() { Activate(Settings); }
void URoomTitleScreen::ClickQuit() { Activate(Quit); }

void URoomTitleScreen::HoverEnding() { if (Intro == EIntro::Off) Select(EnterEnding); }
void URoomTitleScreen::ClickEnding() { Activate(EnterEnding); }

void URoomTitleScreen::ShowMenuNow(bool bWithEnding)
{
	if (Items[EnterEnding].IsValid())
	{
		ItemDisabled[EnterEnding] = !bWithEnding;
		Items[EnterEnding]->SetVisibility(bWithEnding ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (Intro == EIntro::Waiting) SetIntro(EIntro::Off);
	Selected = INDEX_NONE;
	Select(IsUsable(Continue) ? Continue : NewGame);
}

void URoomTitleScreen::Activate(int32 Index)
{
	if (bLocked || bSuspended || Intro != EIntro::Off || !IsUsable(Index)) return;
	Select(Index);
	URoomSoundSubsystem::Play(GetUserWidget(), ERoomSound::Confirm);
	if (Index == Settings) OnSettings.Broadcast();
	if (OnChoose) OnChoose(Index);
}

void URoomTitleScreen::ShowTyped(bool bCursor)
{
	// Letters typed so far across "Yesterday" then "More"; the cursor follows the newest letter.
	const FString First = YesterdayText.ToString(), Second = MoreText.ToString();
	const int32 InFirst = FMath::Min(Typed, First.Len());
	const int32 InSecond = FMath::Clamp(Typed - First.Len(), 0, Second.Len());
	const bool bCursorInFirst = Typed <= First.Len();
	const FString Bar = bCursor ? TEXT("|") : TEXT("");
	if (Yesterday.IsValid()) Yesterday->SetText(FText::FromString(First.Left(InFirst) + (bCursorInFirst ? Bar : FString())));
	if (More.IsValid()) More->SetText(FText::FromString(Second.Left(InSecond) + (bCursorInFirst ? FString() : Bar)));
}

void URoomTitleScreen::SetIntro(EIntro Next)
{
	Intro = Next;
	IntroTimer = 0.f;
	switch (Next)
	{
	case EIntro::Subtitle:
		if (SubtitleBG.IsValid()) SubtitleBG->SetRenderOpacity(1.f);
		break;
	case EIntro::Typing:
		Typed = 0;
		ShowTyped(true);
		break;
	case EIntro::Once:
		Once.PlayIn();
		break;
	case EIntro::Rest:
		Rest.PlayIn();
		ShowTyped(false);  // the cursor goes as the rest of the page appears
		break;
	case EIntro::Black:
		SetLogoOpacity(0.f);
		break;
	case EIntro::Off:
		// End (or skip): everything shown, logo gone.
		SetLogoOpacity(0.f);
		Rest.Finish();
		Once.Finish();
		if (SubtitleBG.IsValid()) SubtitleBG->SetRenderOpacity(1.f);
		Typed = YesterdayText.ToString().Len() + MoreText.ToString().Len();
		ShowTyped(false);
		break;
	default: break;
	}
}

void URoomTitleScreen::TickIntro(float Delta)
{
	if (Intro == EIntro::Waiting || Intro == EIntro::Off) return;
	IntroTimer += Delta;
	const int32 Total = YesterdayText.ToString().Len() + MoreText.ToString().Len();
	switch (Intro)
	{
	case EIntro::Backdrop:
		if (Backdrop.IsValid()) Backdrop->SetRenderOpacity(FMath::Clamp(IntroTimer / BackdropFade, 0.f, 1.f));
		if (IntroTimer >= BackdropFade) SetIntro(EIntro::Black);
		break;
	case EIntro::Logo:
	{
		const float Opacity = IntroTimer < LogoFadeIn ? IntroTimer / LogoFadeIn
			: IntroTimer < LogoFadeIn + LogoHold ? 1.f
			: 1.f - (IntroTimer - LogoFadeIn - LogoHold) / LogoFadeOut;
		SetLogoOpacity(FMath::Clamp(Opacity, 0.f, 1.f));
		if (IntroTimer >= LogoFadeIn + LogoHold + LogoFadeOut)
		{
			if (!OnLogoDone) { SetIntro(EIntro::Black); break; }
			SetLogoOpacity(0.f);
			SetIntro(EIntro::Boot);
			OnLogoDone();
		}
		break;
	}
	case EIntro::Black:
		if (IntroTimer >= IntroBlack) SetIntro(EIntro::Subtitle);
		break;
	case EIntro::Subtitle:
		if (IntroTimer >= IntroSubtitleHold) SetIntro(EIntro::Typing);
		break;
	case EIntro::Typing:
	case EIntro::TypingMore:
	{
		// "Yesterday" first; "More" after ONCE has appeared.
		const int32 Stop = Intro == EIntro::Typing ? YesterdayText.ToString().Len() : Total;
		while (IntroTimer >= IntroTypeInterval && Typed < Stop)
		{
			IntroTimer -= IntroTypeInterval;
			++Typed;
			ShowTyped(true);
		}
		if (Typed >= Stop) SetIntro(Intro == EIntro::Typing ? EIntro::CursorHold : EIntro::Hold);
		break;
	}
	case EIntro::CursorHold:
		if (IntroTimer >= IntroCursorHold) SetIntro(EIntro::Once);
		break;
	case EIntro::Once:
		if (!Once.IsPlaying() || Once.Tick(Delta)) SetIntro(EIntro::TypingMore);
		break;
	case EIntro::Hold:
		if (IntroTimer >= IntroOnceHold) SetIntro(EIntro::Rest);
		break;
	case EIntro::Rest:
		if (!Rest.IsPlaying() || Rest.Tick(Delta)) Intro = EIntro::Off;
		break;
	default: break;
	}
}

void URoomTitleScreen::Tick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::Tick(MyGeometry, InDeltaTime);
	const float Delta = FMath::Min(InDeltaTime, 0.1f);
	Time += Delta;
	TickIntro(Delta);
	// The cursor is solid while typing and blinks while typing pauses; it is gone once the page is complete.
	if (Intro == EIntro::CursorHold || Intro == EIntro::Once || Intro == EIntro::Hold)
		ShowTyped(FMath::Fmod(Time, CursorBlinkPeriod) < CursorBlinkPeriod * 0.5f);

	for (int32 I = 0; I < Platforms.Num(); ++I)
	{
		const FVector2D Shift(PlatformAmplitude * Wave(Time, 4.5f + 1.2f * I, 2.3f * I), 0.f);
		if (UWidget* W = Platforms[I].Widget.Get()) Offset(W, Platforms[I].Base, Shift);
		for (const auto& Rider : Platforms[I].Riders)
			if (UWidget* R = Rider.Key.Get()) Offset(R, Rider.Value, Shift);
	}

	// TV pictures: steady, then a short flicker of random brightness (changes every 1/20 s).
	for (int32 I = 0; I < Pictures.Num(); ++I)
	{
		FBlinker& Picture = Pictures[I];
		UWidget* W = Picture.Widget.Get();
		if (!W) continue;
		Picture.Timer -= Delta;
		if (Picture.Timer <= 0.f)
		{
			Picture.bOn = !Picture.bOn;
			Picture.Timer = Picture.bOn ? Random.FRandRange(PictureSteadyMin, PictureSteadyMax) : Random.FRandRange(PictureFlickerMin, PictureFlickerMax);
		}
		float Opacity = 1.f;
		if (!Picture.bOn)
		{
			const float Noise = FMath::Frac(FMath::Sin(FMath::FloorToFloat(Time * 20.f) * 12.9898f + I * 78.233f) * 43758.5453f);
			Opacity = FMath::Lerp(0.2f, 1.f, Noise);
		}
		W->SetRenderOpacity(Opacity);
	}

	const float Neon = NeonOpacity(Time);
	for (const TWeakObjectPtr<UWidget>& W : Neons)
		if (W.IsValid()) W->SetRenderOpacity(Neon);

	for (FBlinker& Cell : Cells)
	{
		UWidget* W = Cell.Widget.Get();
		if (!W) continue;
		Cell.Timer -= Delta;
		if (Cell.Timer > 0.f) continue;
		Cell.bOn = !Cell.bOn;
		Cell.Timer = Cell.bOn ? Random.FRandRange(CellOnMin, CellOnMax) : Random.FRandRange(CellOffMin, CellOffMax);
		W->SetRenderOpacity(Cell.bOn ? 1.f : 0.f);
	}

	// Endless slow twinkle, each star on its own period and phase.
	for (int32 I = 0; I < Stars.Num(); ++I)
		if (UWidget* W = Stars[I].Get()) W->SetRenderOpacity(StarOpacity(Time, I));
	if (bCredits) TickCredits(Delta);
}
