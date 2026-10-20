#include "MainHUDTips.h"

#include "Blueprint/UserWidget.h"
#include "RoomSound.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Button.h"
#include "Components/Widget.h"
#include "Components/WidgetComponent.h"
#include "EngineUtils.h"
#include "Engine/GameInstance.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "UObject/UnrealType.h"
#include "RoomItemDialogue.h"
#include "RoomMosaicTransition.h"
#include "RoomCollectionPage.h"
#include "RoomSettingsPage.h"
#include "RoomIntro.h"

namespace
{
	constexpr int32 HUDZOrder = 5;     // below the item dialogue (10)
	constexpr int32 PanelZOrder = 20;  // above everything the room shows
	constexpr int32 TitlePanelZOrder = 50;  // from a title menu: above the monitor screen (39-41)


	// Leaving the screen is quick; arriving is a little slower and settles in.
	constexpr float TipsInTime = 0.4f;
	constexpr float TipsOutTime = 0.2f;
	constexpr float ButtonInTime = 0.3f;
	constexpr float ButtonOutTime = 0.15f;
	constexpr float TopInTime = 0.4f;     // settings + collection drop in, same pace as the tips
	constexpr float HUDHideTime = 0.08f;  // everything leaves when an item dialogue opens
	constexpr float OffscreenMargin = 40.f;

	// Applied to the slide value, so arrivals decelerate and departures accelerate.
	float EaseOutCubic(float X) { X = 1.f - X; return 1.f - X * X * X; }
}

/** Sees keys before Slate routes them, so ESC / C work in both game and UI input modes. */
class FMainHUDHotkeys : public IInputProcessor
{
public:
	TWeakObjectPtr<UMainHUDTipsController> Owner;

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		if (InKeyEvent.IsRepeat()) return false;
		UMainHUDTipsController* Controller = Owner.Get();
		return Controller && Controller->HandleHotkey(InKeyEvent.GetKey());
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("MainHUDHotkeys"); }
};

bool UMainHUDTipsController::SetupTipsController(bool bStartExpanded, TSubclassOf<UUserWidget> InSettingsClass, TSubclassOf<UUserWidget> InCollectionClass)
{
	UUserWidget* Widget = GetUserWidget();
	if (!Widget) return false;

	TipsContainer = Widget->GetWidgetFromName(TEXT("HorizontalBox_Tips"));
	ShowButton = Cast<UButton>(Widget->GetWidgetFromName(TEXT("Button_TipsShow")));
	HideButton = Cast<UButton>(Widget->GetWidgetFromName(TEXT("Button_TipsHide")));
	SettingsButton = Cast<UButton>(Widget->GetWidgetFromName(TEXT("Button_Settings")));
	CollectionButton = Cast<UButton>(Widget->GetWidgetFromName(TEXT("Button_Collection")));
	SettingsClass = InSettingsClass;
	CollectionClass = InCollectionClass;
	if (!CollectionClass)
		CollectionClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/Room/WBP_Collection.WBP_Collection_C"));

	if (!TipsContainer || !ShowButton || !HideButton)
	{
		UE_LOG(LogTemp, Error, TEXT("Main HUD tips: %s must contain HorizontalBox_Tips, Button_TipsShow, and Button_TipsHide (Buttons)."), *GetNameSafe(Widget));
		return false;
	}

	ShowButton->OnClicked.RemoveDynamic(this, &ThisClass::ShowTips);
	HideButton->OnClicked.RemoveDynamic(this, &ThisClass::HideTips);
	ShowButton->OnClicked.AddDynamic(this, &ThisClass::ShowTips);
	HideButton->OnClicked.AddDynamic(this, &ThisClass::HideTips);
	URoomSoundSubsystem::BindButton(ShowButton);
	URoomSoundSubsystem::BindButton(HideButton);
	if (SettingsButton) URoomSoundSubsystem::BindButton(SettingsButton);
	if (CollectionButton) URoomSoundSubsystem::BindButton(CollectionButton);

	if (SettingsButton)
	{
		SettingsButton->OnClicked.RemoveDynamic(this, &ThisClass::ToggleSettings);
		SettingsButton->OnClicked.AddDynamic(this, &ThisClass::ToggleSettings);
	}
	if (CollectionButton)
	{
		CollectionButton->OnClicked.RemoveDynamic(this, &ThisClass::ToggleCollection);
		CollectionButton->OnClicked.AddDynamic(this, &ThisClass::ToggleCollection);
	}

	RegisterHotkeys();

	if (!bSetUp)
	{
		TipsBase = TipsContainer->GetRenderTransform();
		ShowBase = ShowButton->GetRenderTransform();
		HideBase = HideButton->GetRenderTransform();
		if (SettingsButton) SettingsBase = SettingsButton->GetRenderTransform();
		if (CollectionButton) CollectionBase = CollectionButton->GetRenderTransform();
		RootVisibility = Widget->GetVisibility();
		bSetUp = true;
	}

	// No slide on first setup.
	bTipsOpen = bStartExpanded;
	TipsSlide = bTipsOpen ? 1.f : 0.f;
	ButtonSlide = bTipsOpen ? 0.f : 1.f;
	TopSlide = 1.f;
	ApplySlides();
	return true;
}

void UMainHUDTipsController::PlayIntro(float Delay)
{
	if (!bSetUp) return;
	// Everything waits off screen, then arrives together.
	bIntroPending = true;
	IntroTime = 0.f;
	IntroDelay = FMath::Max(0.f, Delay);
	TopSlide = TipsSlide = ButtonSlide = 0.f;
	ApplySlides();
}

void UMainHUDTipsController::Tick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::Tick(MyGeometry, InDeltaTime);
	UUserWidget* Self = GetUserWidget();
	if (!bSetUp || !Self) return;
	const float Delta = FMath::Min(InDeltaTime, 0.1f);
	// The room keeps updating its prompts; keep them hidden while the collection window is open.
	if (bPanelOwnsInput || bHoldingForRoomIntro) HideRoomPrompts();

	// Main HUD and WBP_ItemFocus never show together. The root goes HitTestInvisible
	// (not Collapsed) so nothing is clickable mid-slide and the HUD keeps ticking.
	const bool bDialogueNow = IsDialogueOpen();
	if (bDialogueNow != bDialogueOpen)
	{
		bDialogueOpen = bDialogueNow;
		if (bDialogueOpen)
		{
			CloseAllPanels();
			Self->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Self->SetVisibility(RootVisibility);
			// Dialogue release leaves Game Only input; restore exploration input so the HUD is clickable.
			UMainHUDTipsLibrary::ApplyRoomExploreInput(Self->GetOwningPlayer());
		}
	}

	if (bIntroPending)
	{
		IntroTime += Delta;
		if (IntroTime >= IntroDelay) bIntroPending = false;
	}

	UpdateSlides(Delta, !bIntroPending && !bDialogueOpen);
	ApplySlides();
}

void UMainHUDTipsController::UpdateSlides(float Delta, bool bShowHUD)
{
	if (!bShowHUD)
	{
		// Leave quickly: tips (or the show button) to the left, top buttons upward.
		TopSlide = FMath::Max(0.f, TopSlide - Delta / HUDHideTime);
		TipsSlide = FMath::Max(0.f, TipsSlide - Delta / HUDHideTime);
		ButtonSlide = FMath::Max(0.f, ButtonSlide - Delta / HUDHideTime);
		return;
	}

	TopSlide = FMath::Min(1.f, TopSlide + Delta / TopInTime);
	// Relay: whichever element is leaving must be fully off screen before the other enters.
	if (bTipsOpen)
	{
		if (ButtonSlide > 0.f) ButtonSlide = FMath::Max(0.f, ButtonSlide - Delta / ButtonOutTime);
		else TipsSlide = FMath::Min(1.f, TipsSlide + Delta / TipsInTime);
	}
	else
	{
		if (TipsSlide > 0.f) TipsSlide = FMath::Max(0.f, TipsSlide - Delta / TipsOutTime);
		else ButtonSlide = FMath::Min(1.f, ButtonSlide + Delta / ButtonInTime);
	}
}

bool UMainHUDTipsController::MeasureRest(const UWidget* Widget, const FWidgetTransform& Base, FVector2D& OutPos) const
{
	const FGeometry& Root = GetUserWidget()->GetCachedGeometry();
	const FGeometry& Geo = Widget->GetCachedGeometry();
	if (Root.GetLocalSize().X <= 0.f || Geo.GetLocalSize().X <= 0.f) return false;
	// Distance from the screen's left/top edge, in the widget's own layout units (the design page may be
	// scaled), so slides always leave the screen exactly.
	OutPos = (Geo.GetAbsolutePosition() - Root.GetAbsolutePosition()) / Geo.Scale - Base.Translation;
	return true;
}

float UMainHUDTipsController::OffscreenX(const UWidget* Widget, float Left) const
{
	// Far enough left that the widget's right edge clears the screen.
	float Width = Widget->GetDesiredSize().X;
	if (Width <= 1.f)
	{
		// Never laid out yet (it started collapsed): fall back to half the HUD width.
		const float RootWidth = GetUserWidget()->GetCachedGeometry().GetLocalSize().X;
		Width = RootWidth > 0.f ? RootWidth * 0.5f : 1000.f;
	}
	return -(Left + Width + OffscreenMargin);
}

float UMainHUDTipsController::OffscreenY(const UWidget* Widget, float Top) const
{
	// Far enough up that the widget's bottom edge clears the screen.
	const float Height = Widget->GetDesiredSize().Y;
	return -(Top + (Height > 1.f ? Height : 200.f) + OffscreenMargin);
}

void UMainHUDTipsController::ApplyTopButton(UButton* Button, const FWidgetTransform& Base, float& Top)
{
	if (!Button) return;
	FVector2D Rest;
	if (TopSlide >= 1.f && MeasureRest(Button, Base, Rest)) Top = Rest.Y;
	// Hidden, not Collapsed, so the other top button keeps its layout slot.
	const ESlateVisibility Vis = TopSlide > 0.f ? ESlateVisibility::Visible : ESlateVisibility::Hidden;
	if (Button->GetVisibility() != Vis) Button->SetVisibility(Vis);
	FWidgetTransform T = Base;
	T.Translation.Y += OffscreenY(Button, Top) * (1.f - EaseOutCubic(TopSlide));
	Button->SetRenderTransform(T);
	Button->SetRenderOpacity(1.f);
}

void UMainHUDTipsController::ApplySlides()
{
	// Resting offsets are zero, so unchanged slide values mean the widgets are already correct.
	// Re-setting transforms every frame would invalidate the HUD each frame for nothing.
	if (TopSlide == AppliedTop && TipsSlide == AppliedTips && ButtonSlide == AppliedButton) return;
	AppliedTop = TopSlide; AppliedTips = TipsSlide; AppliedButton = ButtonSlide;
	ApplyTopButton(SettingsButton, SettingsBase, SettingsTop);
	ApplyTopButton(CollectionButton, CollectionBase, CollectionTop);
	if (!TipsContainer || !ShowButton || !HideButton) return;

	// Re-measure while resting so later slides travel exactly off screen.
	FVector2D Rest;
	if (TipsSlide >= 1.f && MeasureRest(TipsContainer, TipsBase, Rest)) TipsLeft = Rest.X;
	if (ButtonSlide >= 1.f && MeasureRest(ShowButton, ShowBase, Rest)) ShowLeft = Rest.X;

	const bool bTipsVisible = TipsSlide > 0.f;
	const bool bButtonVisible = ButtonSlide > 0.f;
	const ESlateVisibility TipsVis = bTipsVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	const ESlateVisibility ButtonVis = bButtonVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	const ESlateVisibility HideVis = bTipsVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (TipsContainer->GetVisibility() != TipsVis) TipsContainer->SetVisibility(TipsVis);
	if (ShowButton->GetVisibility() != ButtonVis) ShowButton->SetVisibility(ButtonVis);
	if (HideButton->GetVisibility() != HideVis) HideButton->SetVisibility(HideVis);

	const float TipsOffset = OffscreenX(TipsContainer, TipsLeft) * (1.f - EaseOutCubic(TipsSlide));
	FWidgetTransform T = TipsBase;
	T.Translation.X += TipsOffset;
	TipsContainer->SetRenderTransform(T);
	TipsContainer->SetRenderOpacity(1.f);

	// The collapse button rides along with the tips, unless it already lives inside them.
	T = HideBase;
	if (!HideButton->IsChildOf(TipsContainer)) T.Translation.X += TipsOffset;
	HideButton->SetRenderTransform(T);
	HideButton->SetRenderOpacity(1.f);

	T = ShowBase;
	T.Translation.X += OffscreenX(ShowButton, ShowLeft) * (1.f - EaseOutCubic(ButtonSlide));
	ShowButton->SetRenderTransform(T);
	ShowButton->SetRenderOpacity(1.f);
}

void UMainHUDTipsController::Construct()
{
	Super::Construct();
	RegisterHotkeys();
}

void UMainHUDTipsController::Destruct()
{
	UnregisterHotkeys();
	CloseAllPanels();
	Super::Destruct();
}

void UMainHUDTipsController::RegisterHotkeys()
{
	if (Hotkeys.IsValid() || !FSlateApplication::IsInitialized()) return;
	Hotkeys = MakeShared<FMainHUDHotkeys>();
	Hotkeys->Owner = this;
	FSlateApplication::Get().RegisterInputPreProcessor(Hotkeys);
}

void UMainHUDTipsController::UnregisterHotkeys()
{
	if (!Hotkeys.IsValid()) return;
	Hotkeys->Owner.Reset();
	if (FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Hotkeys);
	Hotkeys.Reset();
}

bool UMainHUDTipsController::IsPanelOpen(const UUserWidget* Panel) const
{
	// A panel still playing its mosaic-out counts as closed.
	const URoomMosaicTransition* Transition = Panel ? Panel->GetExtension<URoomMosaicTransition>() : nullptr;
	return Panel && Panel->IsInViewport() && !(Transition && Transition->IsPlayingOut());
}

bool UMainHUDTipsController::IsDialogueOpen() const
{
	const UUserWidget* Self = GetUserWidget();
	return Self && URoomItemDialogue::IsAnyDialogueActive(Self->GetWorld());
}

bool UMainHUDTipsController::HandleHotkey(const FKey& Key)
{
	UUserWidget* Self = GetUserWidget();
	if (!Self || !Self->IsInViewport()) return false;
	if (Key != EKeys::Escape && Key != EKeys::C) return false;
	// Nothing to open while the room intro plays.
	if (bHoldingForRoomIntro) return false;

	// An open item dialogue owns input; let it keep ESC/C.
	if (IsDialogueOpen()) return false;

	if (Key == EKeys::Escape)
	{
		if (IsPanelOpen(SettingsPanel) || IsPanelOpen(CollectionPanel)) CloseAllPanels();
		else ToggleSettings();
		return true;
	}

	ToggleCollection();
	return true;
}

void UMainHUDTipsController::TogglePanel(TSubclassOf<UUserWidget> Class, TObjectPtr<UUserWidget>& Panel, TObjectPtr<UUserWidget>& OtherPanel)
{
	if (IsPanelOpen(Panel))
	{
		Panel->RemoveFromParent();
		return;
	}
	if (IsPanelOpen(OtherPanel)) OtherPanel->RemoveFromParent();
	if (!Class) return;

	if (!Panel)
	{
		APlayerController* PC = GetUserWidget() ? GetUserWidget()->GetOwningPlayer() : nullptr;
		if (!PC) return;
		Panel = CreateWidget<UUserWidget>(PC, Class);
	}
	if (Panel) Panel->AddToViewport(PanelZOrder);
}

void UMainHUDTipsController::ToggleSettings()
{
	if (IsPanelOpen(CollectionPanel)) ToggleSettingsTab();
	else OpenCollectionWindow(2);
	OnSettingsToggled.Broadcast();
}

void UMainHUDTipsController::ToggleCollection()
{
	if (IsDialogueOpen()) return;
	if (IsPanelOpen(CollectionPanel)) ToggleCollectionTab();
	else OpenCollectionWindow(1);
	OnCollectionToggled.Broadcast();
}

bool UMainHUDTipsController::BindCollectionControls()
{
	if (!CollectionPanel) return false;
	UButton* CollectionTabButton = Cast<UButton>(CollectionPanel->GetWidgetFromName(TEXT("BTN_TabCollection")));
	UButton* SettingsTabButton = Cast<UButton>(CollectionPanel->GetWidgetFromName(TEXT("BTN_TabSettings")));
	UButton* CloseContent = Cast<UButton>(CollectionPanel->GetWidgetFromName(TEXT("BTN_CloseCollection")));
	UButton* CloseWindow = Cast<UButton>(CollectionPanel->GetWidgetFromName(TEXT("BTN_CloseWindow")));
	if (!CollectionTabButton || !SettingsTabButton || !CloseContent || !CloseWindow)
	{
		UE_LOG(LogTemp, Error, TEXT("Collection requires BTN_TabCollection, BTN_TabSettings, BTN_CloseCollection and BTN_CloseWindow."));
		return false;
	}
	CollectionTabButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleCollectionTab);
	SettingsTabButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ToggleSettingsTab);
	CloseContent->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseCollectionContent);
	CloseWindow->OnClicked.AddUniqueDynamic(this, &ThisClass::CloseAllPanels);
	for (UButton* Button : { CollectionTabButton, SettingsTabButton, CloseContent, CloseWindow }) URoomSoundSubsystem::BindButton(Button);
	return true;
}

void UMainHUDTipsController::SelectCollectionTab(int32 Tab)
{
	if (!CollectionPanel) return;
	CollectionTab = Tab;
	// FrameDecoration is the inner Frame2 background, not the outer window frame.
	// Only IMG_Frame and the tabs stay visible when no tab is selected.
	for (const TCHAR* Name : {TEXT("IMG_FrameDecoration"), TEXT("Overlay_Decration"), TEXT("Overlay_Decoration"), TEXT("Overlay_Stickers"),
		TEXT("VB_Categories"), TEXT("Overlay_Details"), TEXT("Overlay_Stars"), TEXT("BTN_CloseCollection")})
	{
		if (UWidget* W = CollectionPanel->GetWidgetFromName(Name))
			W->SetVisibility(Tab == 1 ? (W->IsA<UButton>() ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible) : ESlateVisibility::Hidden);
	}
	// "敬请期待" belongs to the collection tab; the page decides per category whether it shows.
	if (UWidget* W = CollectionPanel->GetWidgetFromName(TEXT("TXT_ComingSoon")))
		W->SetVisibility(ESlateVisibility::Hidden);
	if (Tab == 1)
		if (URoomCollectionPage* Page = CollectionPanel->GetExtension<URoomCollectionPage>()) Page->Refresh();
	if (URoomSettingsPage* Page = URoomSettingsPage::Ensure(CollectionPanel)) Page->SetActive(Tab == 2);
	if (UWidget* W = CollectionPanel->GetWidgetFromName(TEXT("IMG_TabCollectionBG")))
		W->SetVisibility(Tab == 1 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	if (UWidget* W = CollectionPanel->GetWidgetFromName(TEXT("IMG_TabSettingsBG")))
		W->SetVisibility(Tab == 2 ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UMainHUDTipsController::ToggleCollectionTab() { SelectCollectionTab(CollectionTab == 1 ? 0 : 1); }
void UMainHUDTipsController::ToggleSettingsTab() { SelectCollectionTab(CollectionTab == 2 ? 0 : 2); }
void UMainHUDTipsController::CloseCollectionContent() { SelectCollectionTab(0); }

void UMainHUDTipsController::OpenCollectionWindow(int32 Tab)
{
	UUserWidget* HUD = GetUserWidget();
	APlayerController* PC = HUD ? HUD->GetOwningPlayer() : nullptr;
	if (!PC || !CollectionClass || IsDialogueOpen()) return;
	if (IsPanelOpen(SettingsPanel)) SettingsPanel->RemoveFromParent();
	if (!CollectionPanel)
	{
		CollectionPanel = CreateWidget<UUserWidget>(PC, CollectionClass);
		UMainHUDTipsLibrary::WrapInDesignPage(CollectionPanel);  // fixed 16:9 layout
		URoomMosaicTransition::Ensure(CollectionPanel);  // must wrap before the first AddToViewport
	}
	if (!BindCollectionControls()) return;
	const bool bWasOpen = IsPanelOpen(CollectionPanel);
	// Progress may have changed since the last visit (levels played): redraw on every opening.
	if (!bWasOpen)
		if (URoomCollectionPage* Page = URoomCollectionPage::Ensure(CollectionPanel)) Page->Refresh();
	URoomSettingsPage::Ensure(CollectionPanel);
	CollectionPanel->SetIsFocusable(true);
	CollectionPanel->SetVisibility(ESlateVisibility::Visible);
	if (!CollectionPanel->IsInViewport()) CollectionPanel->AddToViewport(TitleSettingsClosed ? TitlePanelZOrder : PanelZOrder);
	if (!bWasOpen) URoomSoundSubsystem::Play(PC, ERoomSound::PauseOpen);
	// Mosaic in when the window opens (or reverse a closing one); switching tabs plays nothing.
	if (!bWasOpen)
		if (URoomMosaicTransition* Transition = CollectionPanel->GetExtension<URoomMosaicTransition>()) Transition->PlayIn();
	SelectCollectionTab(Tab);
	if (!bPanelOwnsInput)
	{
		bPanelSavedCursor = PC->bShowMouseCursor;
		AActor* RoomActor = PC->GetPawn();
		if (!RoomActor || !FindFProperty<FBoolProperty>(RoomActor->GetClass(), TEXT("IsFocusing"))) RoomActor = PC->GetViewTarget();
		if (RoomActor)
			if (FBoolProperty* Flag = FindFProperty<FBoolProperty>(RoomActor->GetClass(), TEXT("IsFocusing")))
			{
				PanelRoomActor = RoomActor;
				bSavedRoomFocusing = Flag->GetPropertyValue_InContainer(RoomActor);
				Flag->SetPropertyValue_InContainer(RoomActor, true);
			}
		PC->SetIgnoreLookInput(true);
		PC->SetIgnoreMoveInput(true);
		bPanelOwnsInput = true;
		// Collect the room's interaction prompts once per opening.
		CollectRoomPrompts();
		HideRoomPrompts();
	}
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(CollectionPanel->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	HUD->SetRenderOpacity(0.f);
	HUD->SetVisibility(ESlateVisibility::HitTestInvisible);
}

void UMainHUDTipsController::OpenSettingsFromTitle(TFunction<void()> OnClosed)
{
	TitleSettingsClosed = MoveTemp(OnClosed);
	OpenCollectionWindow(2);
	if (!IsPanelOpen(CollectionPanel))
	{
		if (TFunction<void()> Done = MoveTemp(TitleSettingsClosed)) Done();
		TitleSettingsClosed = nullptr;
		return;
	}
	if (UWidget* Tab = CollectionPanel->GetWidgetFromName(TEXT("BTN_TabCollection"))) Tab->SetVisibility(ESlateVisibility::Collapsed);
}

void UMainHUDTipsController::CloseAllPanels()
{
	if (IsPanelOpen(SettingsPanel)) SettingsPanel->RemoveFromParent();
	if (IsPanelOpen(CollectionPanel))
	{
		URoomSoundSubsystem::Play(CollectionPanel, ERoomSound::PauseClose);
		// Mosaic out, then remove; reopening meanwhile reverses it (see OpenCollectionWindow).
		if (URoomMosaicTransition* Transition = CollectionPanel->GetExtension<URoomMosaicTransition>())
			Transition->PlayOut([Panel = TWeakObjectPtr<UUserWidget>(CollectionPanel)]() { if (Panel.IsValid()) Panel->RemoveFromParent(); });
		else
			CollectionPanel->RemoveFromParent();
	}
	CollectionTab = 0;
	if (bPanelOwnsInput)
	{
		bPanelOwnsInput = false;
		RestoreRoomPrompts();
		if (AActor* RoomActor = PanelRoomActor.Get())
			if (FBoolProperty* Flag = FindFProperty<FBoolProperty>(RoomActor->GetClass(), TEXT("IsFocusing")))
				Flag->SetPropertyValue_InContainer(RoomActor, bSavedRoomFocusing);
		PanelRoomActor.Reset();
		if (UUserWidget* HUD = GetUserWidget())
		{
			HUD->SetRenderOpacity(1.f);
			HUD->SetVisibility(RootVisibility);
			if (APlayerController* PC = HUD->GetOwningPlayer())
			{
				PC->SetIgnoreLookInput(false);
				PC->SetIgnoreMoveInput(false);
				if (!IsDialogueOpen()) UMainHUDTipsLibrary::ApplyRoomExploreInput(PC);
				PC->SetShowMouseCursor(bPanelSavedCursor);
			}
		}
	}
	if (TitleSettingsClosed)
	{
		if (CollectionPanel)
			if (UWidget* Tab = CollectionPanel->GetWidgetFromName(TEXT("BTN_TabCollection"))) Tab->SetVisibility(ESlateVisibility::Visible);
		TFunction<void()> Done = MoveTemp(TitleSettingsClosed);
		TitleSettingsClosed = nullptr;
		Done();
	}
}

void UMainHUDTipsController::CollectRoomPrompts()
{
	RoomPrompts.Reset();
	const UUserWidget* HUD = GetUserWidget();
	if (!HUD || !HUD->GetWorld()) return;
	for (TActorIterator<AActor> It(HUD->GetWorld()); It; ++It)
	{
		TInlineComponentArray<UWidgetComponent*> Widgets;
		It->GetComponents(Widgets);
		for (UWidgetComponent* Prompt : Widgets)
			if (Prompt && Prompt->GetFName() == TEXT("InteractionPrompt")) RoomPrompts.Add(Prompt);
	}
}

void UMainHUDTipsController::HoldForRoomIntro()
{
	PlayIntro(0.f);
	IntroDelay = TNumericLimits<float>::Max();  // released by the room intro
	bHoldingForRoomIntro = true;
	CollectRoomPrompts();
	HideRoomPrompts();
}

void UMainHUDTipsController::ReleaseRoomIntro(float Delay)
{
	if (!bHoldingForRoomIntro) return;
	bHoldingForRoomIntro = false;
	IntroTime = 0.f;
	IntroDelay = FMath::Max(0.f, Delay);
	RestoreRoomPrompts();
}

void UMainHUDTipsController::HideRoomPrompts()
{
	for (const TWeakObjectPtr<UWidgetComponent>& Weak : RoomPrompts)
	{
		UWidgetComponent* Prompt = Weak.Get();
		if (!Prompt || !Prompt->IsVisible()) continue;
		Prompt->SetVisibility(false);
		HiddenPrompts.AddUnique(Prompt);
	}
}

void UMainHUDTipsController::RestoreRoomPrompts()
{
	// The view is locked while the window is open, so the aimed-at item has not changed.
	for (const TWeakObjectPtr<UWidgetComponent>& Weak : HiddenPrompts)
		if (UWidgetComponent* Prompt = Weak.Get()) Prompt->SetVisibility(true);
	HiddenPrompts.Reset();
	RoomPrompts.Reset();
}

void UMainHUDTipsController::ShowTips()
{
	// Tick slides the show button out, then the tips in.
	bTipsOpen = true;
}

void UMainHUDTipsController::HideTips()
{
	// Tick slides the tips out, then the show button in.
	bTipsOpen = false;
}

UMainHUDTipsController* UMainHUDTipsLibrary::InitializeMainHUDTips(UUserWidget* Widget, bool bStartExpanded,
	TSubclassOf<UUserWidget> SettingsPanelClass, TSubclassOf<UUserWidget> CollectionPanelClass)
{
	if (!Widget) return nullptr;

	UMainHUDTipsController* Controller = Widget->GetExtension<UMainHUDTipsController>();
	if (!Controller) Controller = Widget->AddExtension<UMainHUDTipsController>();
	if (!Controller || !Controller->SetupTipsController(bStartExpanded, SettingsPanelClass, CollectionPanelClass)) return nullptr;
	return Controller;
}

UUserWidget* UMainHUDTipsLibrary::ShowMainHUD(APlayerController* PlayerController, TSubclassOf<UUserWidget> HUDClass,
	TSubclassOf<UUserWidget> SettingsPanelClass, TSubclassOf<UUserWidget> CollectionPanelClass,
	float ScreenFadeDuration, float TipsDelay)
{
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController() || !HUDClass) return nullptr;

	UUserWidget* Widget = CreateWidget<UUserWidget>(PlayerController, HUDClass);
	if (!Widget) return nullptr;
	UMainHUDTipsLibrary::WrapInDesignPage(Widget);  // fixed 16:9 layout
	Widget->AddToViewport(HUDZOrder);
	UMainHUDTipsController* Controller = InitializeMainHUDTips(Widget, true, SettingsPanelClass, CollectionPanelClass);
	if (!Controller)
	{
		Widget->RemoveFromParent();
		return nullptr;
	}

	URoomSoundSubsystem::StartAmbient(PlayerController);
	if (ScreenFadeDuration > 0.f && PlayerController->PlayerCameraManager)
		PlayerController->PlayerCameraManager->StartCameraFade(1.f, 0.f, ScreenFadeDuration, FLinearColor::Black);
	// Only the first room entry of a session waits; later entries (back from a level) slide in at once.
	UMainHUDSessionState* Session = PlayerController->GetGameInstance()
		? PlayerController->GetGameInstance()->GetSubsystem<UMainHUDSessionState>() : nullptr;
	const bool bFirstEntrance = !Session || !Session->bFirstEntrancePlayed;
	if (Session) Session->bFirstEntrancePlayed = true;
	// A brand-new save plays the room intro first; it releases the HUD when the camera has arrived.
	if (!URoomIntroOverlay::TryStart(PlayerController, Controller, ScreenFadeDuration, bFirstEntrance))
		Controller->PlayIntro(bFirstEntrance ? TipsDelay : 0.f);
	return Widget;
}

void UMainHUDTipsLibrary::WrapInDesignPage(UUserWidget* Widget)
{
	if (!Widget || !Widget->WidgetTree || Widget->GetCachedWidget().IsValid()) return;
	UWidget* Root = Widget->WidgetTree->RootWidget;
	if (!Root || Root->IsA<UScaleBox>()) return;
	UScaleBox* Fit = Widget->WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("RoomRuntimeDesignFit"));
	Fit->SetStretch(EStretch::ScaleToFit);
	USizeBox* Page = Widget->WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("RoomRuntimeDesignPage"));
	Page->SetWidthOverride(1920.f);
	Page->SetHeightOverride(1080.f);
	Widget->WidgetTree->RootWidget = Fit;
	Fit->SetContent(Page);
	Page->SetContent(Root);
}

void UMainHUDTipsLibrary::ApplyRoomExploreInput(APlayerController* PlayerController)
{
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController()) return;
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	Mode.SetHideCursorDuringCapture(false);
	PlayerController->SetInputMode(Mode);
	PlayerController->SetShowMouseCursor(true);
}
