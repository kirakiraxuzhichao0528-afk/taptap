#include "RoomIntro.h"

#include "Blueprint/WidgetTree.h"
#include "RoomSound.h"
#include "Camera/CameraActor.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/PanelWidget.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "MainHUDTips.h"
#include "RoomLevelProgress.h"
#include "RoomMosaicTransition.h"
#include "RoomTitleScreen.h"
#include "Misc/PackageName.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/UnrealType.h"

namespace
{
	// Everything below is laid out on the 1920x1080 page and scaled to fit the window like the camera.
	const FVector2D PageSize(1920.f, 1080.f);
	const FVector2D ScreenPosition(580.f, 216.f);   // monitor area: left, top
	const FVector2D ScreenSize(783.f, 643.f);       // width, height
	const FVector2D HintPosition(60.f, 1040.f);     // bottom-left anchor of the continue hint
	const TCHAR* PlaceholderPath = TEXT("/Game/UI/Room/UIAssets/seat.seat");
	const TCHAR* TitlePath = TEXT("/Game/UI/Title/WBP_TitleScreen.WBP_TitleScreen_C");
	// CRT glass over the title (vignette, scanlines, reflection, glow onto the bezel); covers the screen
	// plus GlassMargin on every side. Built by -run=RoomComicImport -BuildScreenGlass.
	const TCHAR* GlassPath = TEXT("/Game/UI/Title/M_ScreenGlass.M_ScreenGlass");
	constexpr float GlassMargin = 80.f;       // must match the material's Margin
	constexpr float GlassLitTime = 0.7f;      // screen glow fades in with the page
	// Boot picture (later a video) shown at startup between the maker logo and the menu.
	// Boot animation: frames Boot_00, Boot_01 ... (imported with -run=RoomComicImport -ImportBootFrames=<folder>),
	// spread evenly over BootHold; without them the single placeholder picture is shown.
	const TCHAR* BootFramePath = TEXT("/Game/UI/Room/UIAssets/MainMenu/Boot/Boot_");
	const TCHAR* BootPath = TEXT("/Game/UI/Room/UIAssets/MainMenu/开机页占位图.开机页占位图");
	constexpr float BootDelay = 2.f;          // black pause after the logo, before power-on
	constexpr float BootOnLine = 0.15f;       // power-on: a bright line grows from the centre
	constexpr float BootOnOpen = 0.2f;        // the line opens up into the picture, the glare fading
	constexpr float BootHold = 2.f;           // fully shown before the CRT switches off
	constexpr float BootCollapse = 0.12f;     // picture squashes to a bright horizontal line
	constexpr float BootLine = 0.15f;         // the line shrinks to nothing
	constexpr float BootLineHeight = 0.015f;  // of the picture height
	constexpr float BootFade = 0.4f;          // leaving: the black screen fades away before the camera moves
	constexpr float GlassOffTime = 0.15f;     // glow goes out with the power-off
	const TCHAR* HintPath = TEXT("/Game/UI/Room/UIAssets/anywhere.anywhere");
	const FName IntroCameraTag(TEXT("RoomIntro"));

	// Timings (seconds); tune here.
	constexpr float ScreenHold = 4.f;        // placeholder fully shown before it mosaics out
	constexpr float MosaicTime = 0.7f;       // URoomMosaicTransition duration
	constexpr float CameraMoveTime = 2.5f;   // intro camera -> room camera, ease in/out
	constexpr float HUDDelay = 2.f;          // after the camera arrives

	// Same slow fade loop as IMG_AdvanceInstruction in WBP_ItemFocus.
	float HintOpacity(float Time)
	{
		constexpr float Fade = 1.6f / 1.5f, Hold = 2.f, Period = Fade * 2.f + Hold;
		const float T = FMath::Fmod(Time, Period);
		if (T < Fade) return 0.5f - 0.5f * FMath::Cos(T * PI / Fade);
		if (T < Fade + Hold) return 1.f;
		return 0.5f + 0.5f * FMath::Cos((T - Fade - Hold) * PI / Fade);
	}

	// ScaleBox(fit) -> 1920x1080 SizeBox -> Canvas: the page every intro widget is placed on.
	UCanvasPanel* BuildPage(UWidgetTree* Tree)
	{
		UScaleBox* Fit = Tree->ConstructWidget<UScaleBox>();
		Fit->SetStretch(EStretch::ScaleToFit);
		USizeBox* Page = Tree->ConstructWidget<USizeBox>();
		Page->SetWidthOverride(PageSize.X);
		Page->SetHeightOverride(PageSize.Y);
		UCanvasPanel* Canvas = Tree->ConstructWidget<UCanvasPanel>();
		Page->SetContent(Canvas);
		Fit->SetContent(Page);
		Tree->RootWidget = Fit;
		return Canvas;
	}
}

bool URoomIntroScreen::Initialize()
{
	if (!Super::Initialize()) return false;
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
	Canvas = BuildPage(WidgetTree);
	return true;
}

bool URoomIntroScreen::HasTitleClass()
{
	return LoadClass<UUserWidget>(nullptr, TitlePath) != nullptr;
}

void URoomIntroScreen::BuildScreen(UUserWidget* TitleWidget, bool bWithBoot)
{
	// Everything shown on the monitor sits in one group, so the CRT power-on / power-off can scale it:
	// the title, the boot picture (kept in proportion, letterboxed on black) and a white glare on top.
	UOverlay* Group = WidgetTree->ConstructWidget<UOverlay>(UOverlay::StaticClass(), TEXT("RoomRuntimeMonitor"));
	Group->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	auto Fill = [Group](UWidget* Child)
	{
		UOverlaySlot* ChildSlot = Group->AddChildToOverlay(Child);
		ChildSlot->SetHorizontalAlignment(HAlign_Fill);
		ChildSlot->SetVerticalAlignment(VAlign_Fill);
	};
	Fill(TitleWidget);
	if (bWithBoot)
		for (int32 I = 0; I < 200; ++I)
		{
			const FString Package = FString(BootFramePath) + FString::Printf(TEXT("%02d"), I);
			if (!FPackageName::DoesPackageExist(Package)) break;
			if (UTexture2D* Frame = LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)))) BootFrames.Add(Frame);
		}
	UTexture2D* Picture = !BootFrames.IsEmpty() ? BootFrames[0].Get() : bWithBoot ? LoadObject<UTexture2D>(nullptr, BootPath) : nullptr;
	if (Picture)
	{
		UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
		Fit->SetStretch(EStretch::ScaleToFit);
		UImage* Image = WidgetTree->ConstructWidget<UImage>();
		Image->SetBrushFromTexture(Picture, true);
		Fit->SetContent(Image);
		Fit->SetVisibility(ESlateVisibility::Hidden);
		Fill(Fit);
		Boot = Fit;
		BootImage = Image;
	}
	Flash = WidgetTree->ConstructWidget<UImage>();
	Flash->SetColorAndOpacity(FLinearColor(1.f, 0.98f, 0.92f));
	Flash->SetRenderOpacity(0.f);
	Flash->SetVisibility(ESlateVisibility::HitTestInvisible);
	Fill(Flash);
	UCanvasPanelSlot* GroupSlot = Canvas->AddChildToCanvas(Group);
	GroupSlot->SetPosition(ScreenPosition);
	GroupSlot->SetSize(ScreenSize);
	Monitor = Group;
}

void URoomIntroScreen::PlayBoot(TFunction<void()> OnDone)
{
	OnCrtDone = MoveTemp(OnDone);
	bLeaving = false;
	bPowerOnOnly = false;
	if (!Boot)
	{
		FinishCrt();
		return;
	}
	WaitTime = BootDelay;
	CrtStage = ECrt::Wait;
	CrtTime = 0.f;
}

void URoomIntroScreen::PowerOn(float Delay, TFunction<void()> OnDone)
{
	OnCrtDone = MoveTemp(OnDone);
	bLeaving = false;
	bPowerOnOnly = true;
	bScreenOff = false;
	WaitTime = FMath::Max(0.f, Delay);
	CrtStage = ECrt::Wait;
	CrtTime = 0.f;
}

void URoomIntroScreen::PowerOff(TFunction<void()> OnDone, float Slowness)
{
	OnCrtDone = MoveTemp(OnDone);
	bLeaving = true;
	bScreenOff = true;
	bContentOn = false;
	CrtSlow = FMath::Max(0.1f, Slowness);
	if (Flash) Flash->SetRenderOpacity(0.f);
	CrtStage = ECrt::Collapse;
	CrtTime = 0.f;
}

void URoomIntroScreen::FinishCrt()
{
	CrtStage = ECrt::None;
	if (!OnCrtDone) return;
	TFunction<void()> Done = MoveTemp(OnCrtDone);
	OnCrtDone = nullptr;
	Done();
}

void URoomIntroScreen::TickCrt(float Delta)
{
	if (CrtStage == ECrt::None || !Monitor) return;
	CrtTime += Delta;
	auto Next = [this](ECrt Stage) { CrtStage = Stage; CrtTime = 0.f; };
	auto Scale = [this](float X, float Y)
	{
		FWidgetTransform Transform;
		Transform.Scale = FVector2D(FMath::Max(X, 0.f), FMath::Max(Y, 0.f));
		Monitor->SetRenderTransform(Transform);
	};
	switch (CrtStage)
	{
	case ECrt::Wait:
		// Black pause after the logo, then the CRT switches on with the boot picture.
		if (CrtTime >= WaitTime)
		{
			Monitor->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			Scale(0.f, BootLineHeight);
			if (Flash) Flash->SetRenderOpacity(1.f);
			if (Boot && !bPowerOnOnly)
			{
				Boot->SetVisibility(ESlateVisibility::HitTestInvisible);
				URoomSoundSubsystem::Play(this, ERoomSound::Boot);
			}
			Next(ECrt::OnLine);
		}
		break;
	case ECrt::OnLine:
	{
		// Power-on: a bright line grows out from the centre...
		const float A = FMath::Clamp(CrtTime / BootOnLine, 0.f, 1.f);
		Scale(1.f - (1.f - A) * (1.f - A), BootLineHeight);
		if (A >= 1.f) Next(ECrt::OnOpen);
		break;
	}
	case ECrt::OnOpen:
	{
		// ...then opens up into the picture while the glare fades.
		const float A = FMath::Clamp(CrtTime / BootOnOpen, 0.f, 1.f);
		Scale(1.f, FMath::Lerp(BootLineHeight, 1.f, 1.f - (1.f - A) * (1.f - A)));
		if (Flash) Flash->SetRenderOpacity(1.f - A);
		if (A < 1.f) break;
		if (!bPowerOnOnly) { Next(ECrt::Hold); break; }
		bPowerOnOnly = false;
		bContentOn = true;
		FinishCrt();
		break;
	}
	case ECrt::Hold:
		// Frame sequence spread evenly over the hold (the last frame stays for the power-off).
		if (BootImage && BootFrames.Num() > 1)
		{
			const int32 Frame = FMath::Min(BootFrames.Num() - 1, FMath::FloorToInt(CrtTime / BootHold * BootFrames.Num()));
			if (BootImage->GetBrush().GetResourceObject() != BootFrames[Frame]) BootImage->SetBrushFromTexture(BootFrames[Frame], false);
		}
		if (CrtTime >= BootHold) { Next(ECrt::Collapse); bScreenOff = true; }
		break;
	case ECrt::Collapse:
	{
		// Power-off: the picture squashes into a bright horizontal line...
		const float A = FMath::Clamp(CrtTime / (BootCollapse * CrtSlow), 0.f, 1.f);
		Scale(1.f, FMath::Lerp(1.f, BootLineHeight, A * A));
		if (Flash) Flash->SetRenderOpacity(A);
		if (A >= 1.f) Next(ECrt::Line);
		break;
	}
	case ECrt::Line:
	{
		// ...which shrinks to nothing.
		const float A = FMath::Clamp(CrtTime / (BootLine * CrtSlow), 0.f, 1.f);
		Scale(1.f - A * A, BootLineHeight);
		if (A < 1.f) break;
		if (bLeaving)
		{
			Monitor->SetVisibility(ESlateVisibility::Hidden);
			Next(ECrt::Fade);
			break;
		}
		// Boot finished: the screen is dark again and ready for the menu's own entrance.
		Scale(1.f, 1.f);
		if (Flash) Flash->SetRenderOpacity(0.f);
		if (Boot) Boot->SetVisibility(ESlateVisibility::Hidden);
		bScreenOff = false;
		FinishCrt();
		break;
	}
	case ECrt::Fade:
	{
		// Leaving: the black screen goes, so the camera leaves the monitor model as it is.
		const float A = FMath::Clamp(CrtTime / BootFade, 0.f, 1.f);
		SetRenderOpacity(1.f - A);
		if (A >= 1.f) FinishCrt();
		break;
	}
	default: break;
	}
}

void URoomIntroScreen::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TickCrt(FMath::Min(InDeltaTime, 0.1f));
	if (!Glass) return;
	// The glass glows while something is on screen: the boot picture, or the menu once it is lit.
	const URoomTitleScreen* TitleScreen = GetTitle();
	const bool bBootOn = CrtStage == ECrt::OnLine || CrtStage == ECrt::OnOpen || CrtStage == ECrt::Hold;
	const bool bOn = !bScreenOff && (bBootOn || bContentOn || (CrtStage == ECrt::None && TitleScreen && TitleScreen->IsLit()));
	const float Target = bOn ? 1.f : 0.f;
	const float Next = FMath::FInterpConstantTo(Lit, Target, FMath::Min(InDeltaTime, 0.1f), 1.f / (bScreenOff ? GlassOffTime * CrtSlow : GlassLitTime));
	if (Next == Lit) return;
	Lit = Next;
	Glass->SetScalarParameterValue(TEXT("Lit"), Lit);
}

URoomTitleScreen* URoomIntroScreen::GetTitle() const
{
	return Title ? Title->GetExtension<URoomTitleScreen>() : nullptr;
}

void URoomIntroScreen::BuildGlass()
{
	if (UMaterialInterface* GlassMaterial = LoadObject<UMaterialInterface>(nullptr, GlassPath))
	{
		UImage* GlassImage = WidgetTree->ConstructWidget<UImage>();
		GlassImage->SetBrushFromMaterial(GlassMaterial);
		GlassImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		Glass = GlassImage->GetDynamicMaterial();
		if (Glass)
		{
			Glass->SetScalarParameterValue(TEXT("Width"), ScreenSize.X);
			Glass->SetScalarParameterValue(TEXT("Height"), ScreenSize.Y);
			Glass->SetScalarParameterValue(TEXT("Margin"), GlassMargin);
			Glass->SetScalarParameterValue(TEXT("Lit"), 0.f);
		}
		UCanvasPanelSlot* GlassSlot = Canvas->AddChildToCanvas(GlassImage);
		GlassSlot->SetPosition(ScreenPosition - FVector2D(GlassMargin));
		GlassSlot->SetSize(ScreenSize + FVector2D(GlassMargin * 2.f));
	}
}

void URoomIntroScreen::SwapContent(UUserWidget* NewContent)
{
	// ReplaceChild does not rebuild a live overlay, so the old page is removed and the new one added (with the
	// glare re-added on top of it).
	UOverlay* Group = Cast<UOverlay>(Monitor);
	if (!Group || !NewContent || !ContentWidget) return;
	Group->RemoveChild(ContentWidget);
	if (Flash) Group->RemoveChild(Flash);
	for (UWidget* Child : { static_cast<UWidget*>(NewContent), static_cast<UWidget*>(Flash.Get()) })
		if (Child)
		{
			UOverlaySlot* ChildSlot = Group->AddChildToOverlay(Child);
			ChildSlot->SetHorizontalAlignment(HAlign_Fill);
			ChildSlot->SetVerticalAlignment(VAlign_Fill);
		}
	ContentWidget = NewContent;
}

void URoomIntroScreen::BuildContent(UUserWidget* Content)
{
	if (bHasContent || !Canvas || !Content) return;
	ContentWidget = Content;
	UImage* Black = WidgetTree->ConstructWidget<UImage>();
	Black->SetColorAndOpacity(FLinearColor::Black);
	UCanvasPanelSlot* BlackSlot = Canvas->AddChildToCanvas(Black);
	BlackSlot->SetPosition(ScreenPosition);
	BlackSlot->SetSize(ScreenSize);
	BuildScreen(Content, false);
	Monitor->SetVisibility(ESlateVisibility::Hidden);  // dark until PowerOn
	BuildGlass();
	bHasContent = true;
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void URoomIntroScreen::Build(bool bWithTitle)
{
	if (bHasContent || !Canvas) return;
	if (bWithTitle)
		if (UClass* TitleClass = LoadClass<UUserWidget>(nullptr, TitlePath))
		{
			// The monitor shows black until the title's opening has built it up.
			UImage* Black = WidgetTree->ConstructWidget<UImage>();
			Black->SetColorAndOpacity(FLinearColor::Black);
			UCanvasPanelSlot* BlackSlot = Canvas->AddChildToCanvas(Black);
			BlackSlot->SetPosition(ScreenPosition);
			BlackSlot->SetSize(ScreenSize);
			// WBP_TitleScreen is designed at the monitor size (783x643).
			Title = CreateWidget<UUserWidget>(this, TitleClass);
			URoomTitleScreen* TitleScreen = Title->AddExtension<URoomTitleScreen>();
			TitleScreen->Setup();
			BuildScreen(Title, true);
			// After the maker logo the boot picture plays; the menu's entrance continues after it.
			TWeakObjectPtr<URoomIntroScreen> Self(this);
			TitleScreen->OnLogoDone = [Self]()
			{
				if (URoomIntroScreen* Screen = Self.Get())
					Screen->PlayBoot([Self]() { if (Self.IsValid() && Self->GetTitle()) Self->GetTitle()->ContinueAfterBoot(); });
			};
			BuildGlass();
			bHasContent = true;
			SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			return;
		}
	UTexture2D* Placeholder = LoadObject<UTexture2D>(nullptr, PlaceholderPath);
	bHasContent = Placeholder != nullptr;
	if (!Placeholder) return;
	// Keep the art's own proportions inside the monitor area (letterboxed, never stretched).
	UScaleBox* Fit = WidgetTree->ConstructWidget<UScaleBox>();
	Fit->SetStretch(EStretch::ScaleToFit);
	UImage* Image = WidgetTree->ConstructWidget<UImage>();
	Image->SetBrushFromTexture(Placeholder, true);
	Fit->SetContent(Image);
	UCanvasPanelSlot* AreaSlot = Canvas->AddChildToCanvas(Fit);
	AreaSlot->SetPosition(ScreenPosition);
	AreaSlot->SetSize(ScreenSize);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

bool URoomIntroOverlay::Initialize()
{
	if (!Super::Initialize()) return false;
	if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
	UCanvasPanel* Canvas = BuildPage(WidgetTree);
	if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, HintPath))
	{
		Hint = WidgetTree->ConstructWidget<UImage>();
		Hint->SetBrushFromTexture(Texture, true);
		Hint->SetVisibility(ESlateVisibility::Hidden);
		UCanvasPanelSlot* HintSlot = Canvas->AddChildToCanvas(Hint);
		HintSlot->SetAutoSize(true);
		HintSlot->SetAlignment(FVector2D(0.f, 1.f));
		HintSlot->SetPosition(HintPosition);
	}
	// The whole page catches "click anywhere"; the clicks are ignored until the hint shows.
	SetVisibility(ESlateVisibility::Visible);
	SetIsFocusable(true);
	return true;
}

bool URoomIntroOverlay::TryStart(APlayerController* PlayerController, UMainHUDTipsController* InHUD, float InFadeDuration, bool bFirstEntrance)
{
	if (!IsValid(PlayerController) || !PlayerController->IsLocalController() || !InHUD) return false;
	const URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(PlayerController);
	if (!Progress) return false;
	// The title screen opens every session's first room entry; the old placeholder intro only a new save.
	const bool bWithTitle = bFirstEntrance && !Progress->IsReturningFromLevel() && URoomIntroScreen::HasTitleClass();
	if (!bWithTitle && !Progress->ShouldPlayRoomIntro()) return false;
	ACameraActor* Camera = FindTaggedCamera(PlayerController->GetWorld(), IntroCameraTag);
	if (!Camera)
	{
		UE_LOG(LogTemp, Warning, TEXT("Room intro skipped: no CameraActor tagged \"RoomIntro\" (actor or component tag) in this map."));
		return false;
	}
	URoomIntroOverlay* Overlay = CreateWidget<URoomIntroOverlay>(PlayerController, URoomIntroOverlay::StaticClass());
	if (!Overlay) return false;
	Overlay->IntroCamera = Camera;
	Overlay->HUD = InHUD;
	Overlay->FadeDuration = FMath::Max(0.f, InFadeDuration);
	Overlay->bWithTitle = bWithTitle;
	Overlay->Begin();
	return true;
}

ACameraActor* URoomIntroOverlay::FindTaggedCamera(UWorld* World, FName Tag)
{
	if (!World) return nullptr;
	for (TActorIterator<ACameraActor> It(World); It; ++It)
	{
		// The tag may sit on the actor or on one of its components (e.g. its CameraComponent).
		if (It->ActorHasTag(Tag)) return *It;
		TInlineComponentArray<UActorComponent*> Components;
		It->GetComponents(Components);
		for (const UActorComponent* Component : Components)
			if (Component && Component->ComponentHasTag(Tag)) return *It;
	}
	return nullptr;
}

void URoomIntroOverlay::Begin()
{
	APlayerController* PC = GetOwningPlayer();
	RoomViewer = PC->GetPawn();
	HUD->HoldForRoomIntro();
	SetRoomLocked(true);
	// First frame already looks through the intro camera; the screen fade (Show Main HUD) reveals it.
	PC->SetViewTargetWithBlend(IntroCamera, 0.f);
	AddToViewport(40);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PC->SetInputMode(Mode);
	PC->SetShowMouseCursor(true);
	Stage = EStage::Fading;
	StageTime = 0.f;
	if (!bWithTitle) return;
	// The title is on the monitor from the first frame (black), so the room fades in around it.
	SetVisibility(ESlateVisibility::HitTestInvisible);  // clicks reach the title's buttons
	Screen = CreateWidget<URoomIntroScreen>(PC, URoomIntroScreen::StaticClass());
	Screen->Build(true);
	Screen->AddToViewport(39);
	if (URoomTitleScreen* Title = Screen->GetTitle())
	{
		TWeakObjectPtr<URoomIntroOverlay> Self(this);
		Title->OnChoose = [Self](int32 Item) { if (Self.IsValid()) Self->ChooseFromTitle(Item); };
	}
}

void URoomIntroOverlay::ChooseFromTitle(int32 Item)
{
	if (Stage != EStage::Title) return;
	if (Item == URoomTitleScreen::Settings)
	{
		// taptap 10-19: the same settings page as in the room; closing it gives the input back to the title.
		if (!HUD) return;
		TWeakObjectPtr<URoomIntroOverlay> Self(this);
		if (URoomTitleScreen* Title = Screen ? Screen->GetTitle() : nullptr) Title->SetSuspended(true);
		HUD->OpenSettingsFromTitle([Self]()
		{
			URoomIntroOverlay* Overlay = Self.Get();
			if (URoomTitleScreen* Title = Overlay && Overlay->Screen ? Overlay->Screen->GetTitle() : nullptr) Title->SetSuspended(false);
			APlayerController* PC = Overlay ? Overlay->GetOwningPlayer() : nullptr;
			if (!PC || Overlay->Stage != EStage::Title) return;
			Overlay->SetRoomLocked(true);
			FInputModeUIOnly Mode;
			Mode.SetWidgetToFocus(Overlay->TakeWidget());
			Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
			PC->SetInputMode(Mode);
			PC->SetShowMouseCursor(true);
		});
		return;
	}
	if (URoomTitleScreen* Title = Screen ? Screen->GetTitle() : nullptr) Title->Lock();
	if (Item == URoomTitleScreen::NewGame)
		if (URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(this))
			if (!Progress->ResetTestProgress()) UE_LOG(LogTemp, Error, TEXT("New game: could not clear the save."));
	Stage = EStage::Hiding;
	StageTime = 0.f;
	// The CRT switches off at once, then the camera moves into the room (or the game quits).
	const bool bQuit = Item == URoomTitleScreen::Quit;
	TWeakObjectPtr<URoomIntroOverlay> Self(this);
	TWeakObjectPtr<URoomIntroScreen> Shown(Screen);
	auto Then = [Self, Shown, bQuit]()
	{
		if (Shown.IsValid()) Shown->RemoveFromParent();
		URoomIntroOverlay* Overlay = Self.Get();
		if (!Overlay) return;
		if (bQuit) UKismetSystemLibrary::QuitGame(Overlay, Overlay->GetOwningPlayer(), EQuitPreference::Quit, false);
		else Overlay->MoveCamera();
	};
	if (Screen) Screen->PowerOff(Then);
	else Then();
}

void URoomIntroOverlay::SetRoomLocked(bool bLocked)
{
	APlayerController* PC = GetOwningPlayer();
	if (!RoomViewer || !PC) return;
	// Same lock the collection window uses: IsFocusing stops dragging, zoom and item interaction in BP.
	if (FBoolProperty* Flag = FindFProperty<FBoolProperty>(RoomViewer->GetClass(), TEXT("IsFocusing")))
	{
		if (bLocked) bSavedFocusing = Flag->GetPropertyValue_InContainer(RoomViewer);
		Flag->SetPropertyValue_InContainer(RoomViewer, bLocked ? true : bSavedFocusing);
	}
	if (bLocked) RoomViewer->DisableInput(PC);
	else RoomViewer->EnableInput(PC);
}

void URoomIntroOverlay::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	const float Delta = FMath::Min(InDeltaTime, 0.1f);
	StageTime += Delta;
	APlayerController* PC = GetOwningPlayer();
	// Keep looking through the intro camera even if something resets the view target meanwhile.
	if (PC && Stage != EStage::Moving && PC->GetViewTarget() != IntroCamera) PC->SetViewTargetWithBlend(IntroCamera, 0.f);

	switch (Stage)
	{
	case EStage::Fading:
		if (StageTime < FadeDuration) break;
		if (bWithTitle)
		{
			if (URoomTitleScreen* Title = Screen ? Screen->GetTitle() : nullptr) Title->StartOpening();
			Stage = EStage::Title;
			StageTime = 0.f;
			break;
		}
		Screen = CreateWidget<URoomIntroScreen>(PC, URoomIntroScreen::StaticClass());
		Screen->Build(false);
		if (!Screen || !Screen->HasContent()) { ShowHint(); break; }
		URoomMosaicTransition::Ensure(Screen);  // must wrap before it is shown
		Screen->AddToViewport(39);
		if (URoomMosaicTransition* Transition = Screen->GetExtension<URoomMosaicTransition>()) Transition->PlayIn();
		Stage = EStage::Showing;
		StageTime = 0.f;
		break;
	case EStage::Title:
		break;
	case EStage::Showing:
		if (StageTime < MosaicTime + ScreenHold) break;
		Stage = EStage::Hiding;
		StageTime = 0.f;
		if (URoomMosaicTransition* Transition = Screen->GetExtension<URoomMosaicTransition>())
		{
			TWeakObjectPtr<URoomIntroOverlay> Self(this);
			TWeakObjectPtr<URoomIntroScreen> Shown(Screen);
			Transition->PlayOut([Self, Shown]()
			{
				if (Shown.IsValid()) Shown->RemoveFromParent();
				if (Self.IsValid()) Self->ShowHint();
			});
		}
		else
		{
			Screen->RemoveFromParent();
			ShowHint();
		}
		break;
	case EStage::WaitInput:
		HintTime += Delta;
		if (Hint) Hint->SetRenderOpacity(HintOpacity(HintTime));
		break;
	case EStage::Moving:
		if (StageTime >= CameraMoveTime + HUDDelay) Finish();
		break;
	default:
		break;
	}
}

void URoomIntroOverlay::ShowHint()
{
	Stage = EStage::WaitInput;
	StageTime = 0.f;
	HintTime = 0.f;
	if (Hint)
	{
		Hint->SetRenderOpacity(0.f);
		Hint->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (APlayerController* PC = GetOwningPlayer()) SetUserFocus(PC);
}

FReply URoomIntroOverlay::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Continue();
	return FReply::Handled();
}

FReply URoomIntroOverlay::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::SpaceBar && !InKeyEvent.IsRepeat())
	{
		Continue();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void URoomIntroOverlay::Continue()
{
	if (Stage != EStage::WaitInput) return;
	if (Hint) Hint->SetVisibility(ESlateVisibility::Hidden);
	MoveCamera();
}

void URoomIntroOverlay::MoveCamera()
{
	URoomSoundSubsystem::Play(this, ERoomSound::MenuZoom);
	Stage = EStage::Moving;
	StageTime = 0.f;
	// Position, rotation and FOV all blend to the room viewer's camera.
	if (APlayerController* PC = GetOwningPlayer())
		if (RoomViewer) PC->SetViewTargetWithBlend(RoomViewer, CameraMoveTime, VTBlend_EaseInOut, 2.f);
}

void URoomIntroOverlay::Finish()
{
	APlayerController* PC = GetOwningPlayer();
	SetRoomLocked(false);
	if (PC) UMainHUDTipsLibrary::ApplyRoomExploreInput(PC);
	if (HUD) HUD->ReleaseRoomIntro(0.f);
	if (URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(this)) Progress->MarkRoomIntroPlayed();
	RemoveFromParent();
}
