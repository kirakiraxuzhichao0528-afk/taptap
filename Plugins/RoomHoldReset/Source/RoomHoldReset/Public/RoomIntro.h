#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RoomMosaicTransition.h"
#include "RoomIntro.generated.h"

class ACameraActor;
class APlayerController;
class UImage;
class UMainHUDTipsController;
class URoomTitleScreen;

/**
 * The monitor area of the intro, laid out on the 1920x1080 page: the title screen (WBP_TitleScreen on a
 * black screen) when bWithTitle, otherwise the placeholder image.
 */
UCLASS()
class ROOMHOLDRESET_API URoomIntroScreen : public UUserWidget
{
	GENERATED_BODY()
public:
	virtual bool Initialize() override;
	/** Fills the monitor area; call once before the widget is shown. */
	void Build(bool bWithTitle);
	/** Fills the monitor area with any 783x643 page (e.g. the ending window); it stays dark until PowerOn. */
	void BuildContent(UUserWidget* Content);
	UUserWidget* GetContentWidget() const { return ContentWidget; }
	/** Replaces the page on a switched-on monitor (the new page must not have been shown yet). */
	void SwapContent(UUserWidget* NewContent);
	/** The CRT switches on (after Delay seconds of dark screen) showing the content; OnDone runs once it is open. */
	void PowerOn(float Delay, TFunction<void()> OnDone);
	bool HasContent() const { return bHasContent; }
	URoomTitleScreen* GetTitle() const;
	UUserWidget* GetTitleWidget() const { return Title; }
	static bool HasTitleClass();
	/**
	 * Startup, after the maker logo: a black pause, then the CRT switches on with the boot picture (a
	 * bright line grows, then opens up into the picture), holds, and switches off again (collapses to a
	 * bright line, then nothing). OnDone runs on the dark screen; without a boot picture it runs at once.
	 */
	void PlayBoot(TFunction<void()> OnDone);
	/** The CRT switches off (Slowness > 1 = slower), the black screen fades away, then OnDone runs. */
	void PowerOff(TFunction<void()> OnDone, float Slowness = 1.f);
private:
	UPROPERTY(Transient) TObjectPtr<UUserWidget> Title;
	UPROPERTY(Transient) TObjectPtr<UUserWidget> ContentWidget;
	UPROPERTY(Transient) TObjectPtr<class UCanvasPanel> Canvas;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> Glass;
	UPROPERTY(Transient) TObjectPtr<UWidget> Monitor;     // title + boot picture + glare, scaled by the CRT effects
	UPROPERTY(Transient) TObjectPtr<UWidget> Boot;
	UPROPERTY(Transient) TObjectPtr<UImage> BootImage;
	UPROPERTY(Transient) TArray<TObjectPtr<class UTexture2D>> BootFrames;   // played across BootHold
	UPROPERTY(Transient) TObjectPtr<UImage> Flash;
	enum class ECrt : uint8 { None, Wait, OnLine, OnOpen, Hold, Collapse, Line, Fade };
	ECrt CrtStage = ECrt::None;
	float CrtTime = 0.f;
	bool bLeaving = false;
	bool bPowerOnOnly = false;   // PowerOn: stop once the picture is open
	bool bContentOn = false;     // a BuildContent page is switched on
	float WaitTime = 0.f;
	float CrtSlow = 1.f;
	TFunction<void()> OnCrtDone;
	float Lit = 0.f;
	bool bScreenOff = false;
	bool bHasContent = false;
	void BuildScreen(UUserWidget* TitleWidget, bool bWithBoot);
	void BuildGlass();
	void TickCrt(float Delta);
	void FinishCrt();
protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
};

/**
 * Room opening, started from Show Main HUD on CAM_RoomIntro (Actor tag "RoomIntro").
 * With WBP_TitleScreen (first room entry of each session, not when coming back from a level): on the
 * monitor the maker logo, the CRT boot picture, then the menu; New Game (clears the save) or Continue
 * switches the CRT off, the camera blends to the room viewer, and after a pause the Main HUD enters and
 * room input comes back.
 * Without it (fallback, brand-new save only): placeholder on the monitor -> "click anywhere" -> camera.
 */
UCLASS()
class ROOMHOLDRESET_API URoomIntroOverlay : public UUserWidget
{
	GENERATED_BODY()
public:
	/** Starts the intro if this save needs it; returns false (and does nothing) otherwise. */
	static bool TryStart(APlayerController* PlayerController, UMainHUDTipsController* HUD, float FadeDuration, bool bFirstEntrance);

	virtual bool Initialize() override;

	/** A CameraActor with Tag on the actor or one of its components. */
	static ACameraActor* FindTaggedCamera(UWorld* World, FName Tag);

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

private:
	enum class EStage : uint8 { Fading, Title, Showing, Hiding, WaitInput, Moving };

	UPROPERTY(Transient) TObjectPtr<UImage> Hint;
	UPROPERTY(Transient) TObjectPtr<URoomIntroScreen> Screen;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> IntroCamera;
	UPROPERTY(Transient) TObjectPtr<UMainHUDTipsController> HUD;
	UPROPERTY(Transient) TObjectPtr<AActor> RoomViewer;
	EStage Stage = EStage::Fading;
	float StageTime = 0.f;
	float FadeDuration = 0.f;
	float HintTime = 0.f;
	bool bSavedFocusing = false;
	bool bWithTitle = false;

	void Begin();
	void ShowHint();
	void Continue();
	void MoveCamera();
	void ChooseFromTitle(int32 Item);
	void Finish();
	void SetRoomLocked(bool bLocked);
};
