#include "RoomEnding.h"

#include "Blueprint/WidgetTree.h"
#include "RoomSound.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "MainHUDTips.h"
#include "RoomIntro.h"
#include "RoomItemDialogue.h"
#include "RoomLevelProgress.h"
#include "RoomTitleScreen.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomEnding, Log, All);

const FName URoomEndingOverlay::ComputerEntranceId(TEXT("Ending"));

namespace
{
	const TCHAR* EndingPath = TEXT("/Game/UI/Room/WBP_Ending.WBP_Ending_C");
	const TCHAR* CreditsPath = TEXT("/Game/UI/Room/WBP_Credits.WBP_Credits_C");
	const FName ComputerCameraTag(TEXT("RoomIntro"));    // CAM_RoomIntro, the same view as the title screen
	const FName OverviewCameraTag(TEXT("RoomEnding"));   // optional room overview for "back to the present"

	// Timings (seconds); tune here.
	constexpr float CameraToComputer = 2.f;
	constexpr float PowerOnDelay = 0.1f;      // after the camera has stopped
	constexpr float TypeInterval = 0.07f;     // per character
	constexpr float LineGap = 0.2f;           // between the two lines
	constexpr float ButtonsDelay = 0.5f;      // after typing, before the buttons
	constexpr float CameraBack = 2.f;         // stay: back to the room viewer
	constexpr float SlowPowerOff = 3.f;       // return: the CRT goes out this many times slower
	constexpr float CameraToOverview = 3.f;
	constexpr float OverviewHold = 1.f;       // before the credits fade in

	ACameraActor* FindCamera(UWorld* World, FName Tag)
	{
		return URoomIntroOverlay::FindTaggedCamera(World, Tag);
	}
}

// ---- Window ---------------------------------------------------------------------------------------

void URoomEndingWindow::Setup(bool bInInstant)
{
	UUserWidget* Widget = GetUserWidget();
	if (!Widget) return;
	bInstant = bInInstant;
	if (UWidget* FrameWidget = Widget->GetWidgetFromName(TEXT("Img_WindowFrame"))) Frame.Wrap(Widget, FrameWidget);
	if (UWidget* ButtonPanel = Widget->GetWidgetFromName(TEXT("Panel_Buttons"))) Buttons.Wrap(Widget, ButtonPanel);
	const TCHAR* Names[] = { TEXT("Txt_Progress"), TEXT("Txt_Restored") };
	for (int32 I = 0; I < 2; ++I)
		if (UTextBlock* Text = Cast<UTextBlock>(Widget->GetWidgetFromName(Names[I])))
		{
			Lines[I] = Text;
			Full[I] = Text->GetText().ToString();
			URoomTitleScreen::LockTextWidth(Text);
			Text->SetText(FText::GetEmpty());
		}
	if (UButton* Stay = Cast<UButton>(Widget->GetWidgetFromName(TEXT("Btn_Stay"))))
	{
		Stay->OnClicked.AddUniqueDynamic(this, &URoomEndingWindow::ClickStay);
		URoomSoundSubsystem::BindButton(Stay, true);
	}
	if (UButton* Return = Cast<UButton>(Widget->GetWidgetFromName(TEXT("Btn_Return"))))
	{
		Return->OnClicked.AddUniqueDynamic(this, &URoomEndingWindow::ClickReturn);
		URoomSoundSubsystem::BindButton(Return, true);
	}
	URoomTitleScreen::CollectStars(Widget, Stars);
	Frame.Hide();
	Buttons.Hide();
}

void URoomEndingWindow::Play()
{
	if (OnShown) OnShown();
	URoomSoundSubsystem::Play(GetUserWidget(), ERoomSound::DialogueOpen);
	if (bInstant)
	{
		Frame.Finish();
		Buttons.Finish();
		for (int32 I = 0; I < 2; ++I) if (Lines[I].IsValid()) Lines[I]->SetText(FText::FromString(Full[I]));
		Step = EStep::Ready;
		return;
	}
	Frame.PlayIn();
	Step = EStep::Frame;
	Timer = 0.f;
}

void URoomEndingWindow::Tick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::Tick(MyGeometry, InDeltaTime);
	const float Delta = FMath::Min(InDeltaTime, 0.1f);
	Time += Delta;
	for (int32 I = 0; I < Stars.Num(); ++I)
		if (UWidget* W = Stars[I].Get()) W->SetRenderOpacity(URoomTitleScreen::StarOpacity(Time, I));

	switch (Step)
	{
	case EStep::Frame:
		if (!Frame.IsPlaying() || Frame.Tick(Delta)) { Step = EStep::Typing; Line = 0; Typed = 0; Timer = 0.f; }
		break;
	case EStep::Typing:
		Timer += Delta;
		URoomSoundSubsystem::SetTyping(GetUserWidget(), true);  // keyboard while typing (taptap 10-19)
		while (Line < 2)
		{
			while (Timer >= TypeInterval && Typed < Full[Line].Len()) { Timer -= TypeInterval; ++Typed; }
			if (Lines[Line].IsValid()) Lines[Line]->SetText(FText::FromString(Full[Line].Left(Typed)));
			if (Typed < Full[Line].Len()) return;
			++Line;
			Typed = 0;
			Timer -= LineGap;  // short pause before the next line
		}
		Step = EStep::Pause;
		Timer = 0.f;
		URoomSoundSubsystem::SetTyping(GetUserWidget(), false);
		break;
	case EStep::Pause:
		Timer += Delta;
		if (Timer >= ButtonsDelay) { Buttons.PlayIn(); Step = EStep::Buttons; }
		break;
	case EStep::Buttons:
		if (!Buttons.IsPlaying() || Buttons.Tick(Delta)) Step = EStep::Ready;
		break;
	default: break;
	}
}

void URoomEndingWindow::ClickStay() { Choose(0); }
void URoomEndingWindow::ClickReturn() { Choose(1); }

void URoomEndingWindow::Choose(int32 Choice)
{
	if (Step != EStep::Ready || bChosen) return;
	bChosen = true;
	if (OnChoose) OnChoose(Choice);
}

// ---- Flow -----------------------------------------------------------------------------------------

URoomEndingOverlay* URoomEndingOverlay::Create(APlayerController* PlayerController)
{
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController()) return nullptr;
	ACameraActor* Camera = FindCamera(PlayerController->GetWorld(), ComputerCameraTag);
	if (!Camera)
	{
		UE_LOG(LogRoomEnding, Warning, TEXT("Computer view skipped: no CameraActor tagged RoomIntro."));
		return nullptr;
	}
	URoomEndingOverlay* Overlay = CreateWidget<URoomEndingOverlay>(PlayerController, URoomEndingOverlay::StaticClass());
	if (!Overlay) return nullptr;
	Overlay->ComputerCamera = Camera;
	Overlay->OverviewCamera = FindCamera(PlayerController->GetWorld(), OverviewCameraTag);
	Overlay->Screen = CreateWidget<URoomIntroScreen>(PlayerController, URoomIntroScreen::StaticClass());
	return Overlay;
}

UUserWidget* URoomEndingOverlay::CreateEndingPage(bool bInstant)
{
	UClass* WindowClass = LoadClass<UUserWidget>(nullptr, EndingPath);
	if (!WindowClass)
	{
		UE_LOG(LogRoomEnding, Warning, TEXT("WBP_Ending missing."));
		return nullptr;
	}
	UUserWidget* Window = CreateWidget<UUserWidget>(GetOwningPlayer(), WindowClass);
	URoomEndingWindow* Controller = Window->AddExtension<URoomEndingWindow>();
	Controller->Setup(bInstant);
	TWeakObjectPtr<URoomEndingOverlay> Self(this);
	Controller->OnShown = [Self]()
	{
		if (URoomLevelProgress* Progress = Self.IsValid() ? URoomLevelProgressLibrary::GetRoomLevelProgress(Self.Get()) : nullptr)
			if (!Progress->MarkEndingPlayed()) UE_LOG(LogRoomEnding, Error, TEXT("Could not save ending_played."));
	};
	Controller->OnChoose = [Self](int32 Choice) { if (Self.IsValid()) Self->Choose(Choice); };
	return Window;
}

bool URoomEndingOverlay::StartEnding(APlayerController* PlayerController)
{
	URoomEndingOverlay* Overlay = Create(PlayerController);
	UUserWidget* Page = Overlay ? Overlay->CreateEndingPage(false) : nullptr;
	if (!Page) return false;
	Overlay->Begin(Page);
	return true;
}

bool URoomEndingOverlay::OpenComputerMenu(APlayerController* PlayerController, URoomItemDialogue* InProxy)
{
	URoomEndingOverlay* Overlay = Create(PlayerController);
	if (!Overlay) return false;
	UClass* MenuClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/Title/WBP_TitleScreen.WBP_TitleScreen_C"));
	if (!MenuClass) return false;
	Overlay->Proxy = InProxy;
	// The title menu as it looks after its opening; Btn_Ending once the ending has been seen.
	Overlay->Menu = CreateWidget<UUserWidget>(PlayerController, MenuClass);
	URoomTitleScreen* Title = Overlay->Menu->AddExtension<URoomTitleScreen>();
	Title->Setup();
	const URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(PlayerController);
	Title->ShowMenuNow(Progress && Progress->HasPlayedEnding());
	TWeakObjectPtr<URoomEndingOverlay> Self(Overlay);
	Title->OnChoose = [Self](int32 Item) { if (Self.IsValid()) Self->ChooseMenu(Item); };
	Overlay->Begin(Overlay->Menu);
	return true;
}

bool URoomEndingOverlay::Initialize()
{
	if (!Super::Initialize()) return false;
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
	SetVisibility(ESlateVisibility::HitTestInvisible);
	return true;
}

void URoomEndingOverlay::Begin(UUserWidget* Page)
{
	Screen->BuildContent(Page);
	APlayerController* PC = GetOwningPlayer();
	RoomViewer = PC->GetPawn();
	for (TObjectIterator<UMainHUDTipsController> It; It; ++It)
		if (UUserWidget* Widget = It->GetHUDWidget())
			if (Widget->GetWorld() == PC->GetWorld() && Widget->IsInViewport()) { HUD = *It; break; }
	if (HUD) HUD->HoldForRoomIntro();
	SetRoomLocked(true);
	AddToViewport(41);  // the monitor itself only appears once the camera has arrived
	FInputModeUIOnly Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	PC->SetViewTargetWithBlend(ComputerCamera, CameraToComputer, VTBlend_EaseInOut, 2.f);
	URoomSoundSubsystem::Play(PC, ERoomSound::MenuZoom);
	SetStage(EStage::MoveIn);
}

void URoomEndingOverlay::SetStage(EStage Next)
{
	Stage = Next;
	StageTime = 0.f;
}

void URoomEndingOverlay::SetRoomLocked(bool bLocked)
{
	APlayerController* PC = GetOwningPlayer();
	if (!RoomViewer || !PC) return;
	// Same lock as the opening: IsFocusing stops dragging, zoom and item interaction in BP.
	if (FBoolProperty* Flag = FindFProperty<FBoolProperty>(RoomViewer->GetClass(), TEXT("IsFocusing")))
	{
		if (bLocked) bSavedFocusing = Flag->GetPropertyValue_InContainer(RoomViewer);
		Flag->SetPropertyValue_InContainer(RoomViewer, bLocked ? true : bSavedFocusing);
	}
	if (bLocked) RoomViewer->DisableInput(PC);
	else RoomViewer->EnableInput(PC);
}

void URoomEndingOverlay::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	StageTime += FMath::Min(InDeltaTime, 0.1f);
	APlayerController* PC = GetOwningPlayer();
	switch (Stage)
	{
	case EStage::MoveIn:
		if (StageTime < CameraToComputer) break;
		SetStage(EStage::Window);
		Screen->AddToViewport(39);
		{
			TWeakObjectPtr<URoomIntroScreen> Shown(Screen);
			Screen->PowerOn(PowerOnDelay, [Shown]()
			{
				if (!Shown.IsValid()) return;
				if (UUserWidget* Content = Shown->GetContentWidget())
						if (URoomEndingWindow* Window = Content->GetExtension<URoomEndingWindow>()) Window->Play();
			});
		}
		break;
	case EStage::MoveOut:
		if (StageTime >= CameraBack) Finish();
		break;
	case EStage::Pan:
		if (StageTime >= CameraToOverview + OverviewHold) StartCredits();
		break;
	default: break;
	}
	// Keep looking through the chosen camera even if something resets the view target meanwhile.
	if (PC && Stage == EStage::Window && PC->GetViewTarget() != ComputerCamera) PC->SetViewTargetWithBlend(ComputerCamera, 0.f);
}

void URoomEndingOverlay::Choose(int32 Choice)
{
	if (Stage != EStage::Window) return;
	SetStage(EStage::Leaving);
	TWeakObjectPtr<URoomEndingOverlay> Self(this);
	if (Choice == 0)
	{
		LeaveToRoom();  // stay a while
		return;
	}
	// Back to the present: the screen goes out slowly, the camera pulls back to the room, then the credits.
	Screen->PowerOff([Self]()
	{
		URoomEndingOverlay* Overlay = Self.Get();
		if (!Overlay) return;
		if (Overlay->Screen) Overlay->Screen->RemoveFromParent();
		// A "RoomEnding" camera if the map has one, else the room viewer's default starting view.
		AActor* Target = Overlay->OverviewCamera ? static_cast<AActor*>(Overlay->OverviewCamera) : Overlay->RoomViewer.Get();
		if (!Overlay->OverviewCamera) Overlay->ResetViewerToDefault();
		if (APlayerController* PC = Overlay->GetOwningPlayer())
			if (Target) PC->SetViewTargetWithBlend(Target, CameraToOverview, VTBlend_EaseInOut, 2.f);
		Overlay->SetStage(EStage::Pan);
	}, SlowPowerOff);
}

void URoomEndingOverlay::LeaveToRoom()
{
	// CRT off, camera back to the room.
	SetStage(EStage::Leaving);
	TWeakObjectPtr<URoomEndingOverlay> Self(this);
	Screen->PowerOff([Self]()
	{
		URoomEndingOverlay* Overlay = Self.Get();
		if (!Overlay) return;
		if (Overlay->Screen) Overlay->Screen->RemoveFromParent();
		if (APlayerController* PC = Overlay->GetOwningPlayer())
			if (Overlay->RoomViewer) PC->SetViewTargetWithBlend(Overlay->RoomViewer, CameraBack, VTBlend_EaseInOut, 2.f);
		URoomSoundSubsystem::Play(Overlay, ERoomSound::MenuZoom);
		Overlay->SetStage(EStage::MoveOut);
	});
}

void URoomEndingOverlay::ChooseMenu(int32 Item)
{
	if (Stage != EStage::Window) return;
	switch (Item)
	{
	case URoomTitleScreen::EnterEnding:
		// Straight to the ending page, complete at once.
		if (UUserWidget* Page = CreateEndingPage(true))
		{
			// The menu stops listening (keys included) before it leaves the screen.
			if (URoomTitleScreen* Title = Menu ? Menu->GetExtension<URoomTitleScreen>() : nullptr) Title->Lock();
			Screen->SwapContent(Page);
			Menu = nullptr;
			if (URoomEndingWindow* Window = Page->GetExtension<URoomEndingWindow>()) Window->Play();
		}
		break;
	case URoomTitleScreen::NewGame:
		if (URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(this))
			if (!Progress->ResetTestProgress()) UE_LOG(LogRoomEnding, Error, TEXT("New game: could not clear the save."));
		LeaveToRoom();
		break;
	case URoomTitleScreen::Continue:
		LeaveToRoom();
		break;
	case URoomTitleScreen::Quit:
	{
		SetStage(EStage::Leaving);
		TWeakObjectPtr<URoomEndingOverlay> Self(this);
		Screen->PowerOff([Self]()
		{
			if (URoomEndingOverlay* Overlay = Self.Get())
				UKismetSystemLibrary::QuitGame(Overlay, Overlay->GetOwningPlayer(), EQuitPreference::Quit, false);
		});
		break;
	}
	case URoomTitleScreen::Settings:
	{
		// WBP_Collection on its settings tab, as from the opening title; closing it gives the input back to the menu.
		URoomTitleScreen* Title = Menu ? Menu->GetExtension<URoomTitleScreen>() : nullptr;
		if (!HUD || !Title) break;
		Title->SetSuspended(true);
		TWeakObjectPtr<URoomEndingOverlay> Self(this);
		TWeakObjectPtr<URoomTitleScreen> WeakTitle(Title);
		HUD->OpenSettingsFromTitle([Self, WeakTitle]()
		{
			if (WeakTitle.IsValid()) WeakTitle->SetSuspended(false);
			URoomEndingOverlay* Overlay = Self.Get();
			APlayerController* PC = Overlay ? Overlay->GetOwningPlayer() : nullptr;
			if (!PC || Overlay->Stage != EStage::Window) return;
			// Closing the window restored the room's explore input; the menu still owns it.
			if (Overlay->RoomViewer) Overlay->RoomViewer->DisableInput(PC);
			FInputModeUIOnly Mode;
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(Mode);
			PC->SetShowMouseCursor(true);
		});
		break;
	}
	default: break;
	}
}

void URoomEndingOverlay::ResetViewerToDefault()
{
	if (!RoomViewer) return;
	// The camera component's own defaults from BP_RoomViewer: the view the room starts with.
	if (UCameraComponent* Camera = RoomViewer->FindComponentByClass<UCameraComponent>())
		if (const UCameraComponent* Defaults = Cast<UCameraComponent>(Camera->GetArchetype()))
		{
			Camera->SetRelativeLocationAndRotation(Defaults->GetRelativeLocation(), Defaults->GetRelativeRotation());
			Camera->SetFieldOfView(Defaults->FieldOfView);
		}
	// Mouse-look angles cached on the viewer go back to their defaults too.
	const UObject* ViewerDefaults = RoomViewer->GetClass()->GetDefaultObject();
	for (const TCHAR* Name : { TEXT("LookYaw"), TEXT("LookPitch") })
		if (FNumericProperty* Angle = FindFProperty<FNumericProperty>(RoomViewer->GetClass(), Name))
			if (Angle->IsFloatingPoint())
				Angle->SetFloatingPointPropertyValue(Angle->ContainerPtrToValuePtr<void>(RoomViewer),
					Angle->GetFloatingPointPropertyValue(Angle->ContainerPtrToValuePtr<void>(ViewerDefaults)));
}

void URoomEndingOverlay::StartCredits()
{
	SetStage(EStage::Credits);
	APlayerController* PC = GetOwningPlayer();
	UClass* CreditsClass = LoadClass<UUserWidget>(nullptr, CreditsPath);
	if (!PC || !CreditsClass)
	{
		UE_LOG(LogRoomEnding, Warning, TEXT("WBP_Credits missing; quitting."));
		UKismetSystemLibrary::QuitGame(this, PC, EQuitPreference::Quit, false);
		return;
	}
	Credits = CreateWidget<UUserWidget>(PC, CreditsClass);
	URoomTitleScreen* Page = Credits->AddExtension<URoomTitleScreen>();
	Page->SetupCredits();
	TWeakObjectPtr<URoomEndingOverlay> Self(this);
	Page->OnChoose = [Self](int32)
	{
		if (URoomEndingOverlay* Overlay = Self.Get())
			UKismetSystemLibrary::QuitGame(Overlay, Overlay->GetOwningPlayer(), EQuitPreference::Quit, false);
	};
	UMainHUDTipsLibrary::WrapInDesignPage(Credits);  // designed at 1920x1080
	Credits->AddToViewport(45);
	Page->StartOpening();
}

void URoomEndingOverlay::Finish()
{
	APlayerController* PC = GetOwningPlayer();
	SetRoomLocked(false);
	if (PC) UMainHUDTipsLibrary::ApplyRoomExploreInput(PC);
	if (HUD) HUD->ReleaseRoomIntro(0.f);
	// Reopened from the computer: hand the room back to BP_RoomViewer's usual return.
	if (URoomItemDialogue* Dialogue = Proxy.Get()) Dialogue->RequestReturnToRoom();
	RemoveFromParent();
}
