#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Extensions/UserWidgetExtension.h"
#include "RoomMosaicTransition.h"
#include "RoomEnding.generated.h"

class ACameraActor;
class APlayerController;
class UTextBlock;
class UMainHUDTipsController;
class URoomIntroScreen;
class URoomItemDialogue;

/**
 * WBP_Ending (783x643, on the monitor): Img_WindowFrame mosaics in, Txt_Progress then Txt_Restored are typed,
 * then Panel_Buttons mosaics in (Btn_Stay / Btn_Return). Ovl_BGStars twinkles like on the title screen.
 */
UCLASS()
class ROOMHOLDRESET_API URoomEndingWindow : public UUserWidgetExtension
{
	GENERATED_BODY()
public:
	/** Runs when the window first appears. */
	TFunction<void()> OnShown;
	/** 0 = stay a while, 1 = back to the present. */
	TFunction<void(int32 Choice)> OnChoose;

	/** Before the widget is shown. bInstant: everything appears at once (reopened from the computer). */
	void Setup(bool bInstant);
	void Play();

	virtual bool RequiresTick() const override { return true; }
	virtual void Tick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UFUNCTION() void ClickStay();
	UFUNCTION() void ClickReturn();

	enum class EStep : uint8 { Idle, Frame, Typing, Pause, Buttons, Ready };
	EStep Step = EStep::Idle;
	FRoomWidgetMosaic Frame, Buttons;
	TWeakObjectPtr<UTextBlock> Lines[2];
	FString Full[2];
	TArray<TWeakObjectPtr<UWidget>> Stars;
	float Time = 0.f, Timer = 0.f;
	int32 Line = 0, Typed = 0;
	bool bInstant = false, bChosen = false;
	void Choose(int32 Choice);
};

/**
 * The room's computer (CAM_RoomIntro view, CRT on/off like the title screen):
 * - Ending: plays once automatically when every level is at 100% (right after the camera is back from the
 *   last level) and shows WBP_Ending.
 * - Computer item (EntranceId "Ending", always usable): the title menu at once; New Game / Continue /
 *   Quit as on the title screen, plus Btn_Ending ("进入Ending") once the ending has played, which switches
 *   the monitor to WBP_Ending.
 * WBP_Ending: Stay -> CRT off, camera back, room as before.
 * Return: CRT slowly off -> camera to the room viewer's default view (or a CameraActor tagged "RoomEnding") -> WBP_Credits
 * (full screen) -> its button quits the game.
 */
UCLASS()
class ROOMHOLDRESET_API URoomEndingOverlay : public UUserWidget
{
	GENERATED_BODY()
public:
	static const FName ComputerEntranceId;

	/** The automatic ending (WBP_Ending). */
	static bool StartEnding(APlayerController* PlayerController);
	/** The computer's menu. Proxy: the computer's (hidden) item dialogue, told to return to the room at the end. */
	static bool OpenComputerMenu(APlayerController* PlayerController, URoomItemDialogue* Proxy);

	virtual bool Initialize() override;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	enum class EStage : uint8 { MoveIn, Window, Leaving, MoveOut, Pan, Credits };
	EStage Stage = EStage::MoveIn;
	float StageTime = 0.f;

	UPROPERTY(Transient) TObjectPtr<ACameraActor> ComputerCamera;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> OverviewCamera;
	UPROPERTY(Transient) TObjectPtr<AActor> RoomViewer;
	UPROPERTY(Transient) TObjectPtr<UMainHUDTipsController> HUD;
	UPROPERTY(Transient) TObjectPtr<URoomIntroScreen> Screen;
	UPROPERTY(Transient) TObjectPtr<UUserWidget> Credits;
	UPROPERTY(Transient) TObjectPtr<UUserWidget> Menu;
	TWeakObjectPtr<URoomItemDialogue> Proxy;
	bool bSavedFocusing = false;

	static URoomEndingOverlay* Create(APlayerController* PlayerController);
	UUserWidget* CreateEndingPage(bool bInstant);
	void Begin(UUserWidget* Page);
	void Choose(int32 Choice);
	void ChooseMenu(int32 Item);
	void LeaveToRoom();
	void SetStage(EStage Next);
	void SetRoomLocked(bool bLocked);
	void StartCredits();
	void ResetViewerToDefault();
	void Finish();
};
