#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "Extensions/UserWidgetExtension.h"
#include "InputCoreTypes.h"
#include "Slate/WidgetTransform.h"
#include "Components/SlateWrapperTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MainHUDTips.generated.h"

class UButton;
class UWidget;
class UUserWidget;
class APlayerController;
class FMainHUDHotkeys;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FMainHUDPanelToggled);

/** Remembers, per game session, that the Main HUD has already played its delayed first entrance. */
UCLASS()
class ROOMHOLDRESET_API UMainHUDSessionState : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	bool bFirstEntrancePlayed = false;
	int32 CollectionCategory = 0;  // last category picked on the collection page this session
};

/**
 * Controls WBP_MainHUD: the Tips expand/collapse slide, the settings (ESC) and
 * collection (C) buttons/hotkeys, and hiding the HUD while an item dialogue is open.
 */
UCLASS(BlueprintType)
class ROOMHOLDRESET_API UMainHUDTipsController : public UUserWidgetExtension
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable, Category="Main HUD|Tips")
	void ShowTips();

	UFUNCTION(BlueprintCallable, Category="Main HUD|Tips")
	void HideTips();

	UFUNCTION(BlueprintCallable, Category="Main HUD|Panels")
	void ToggleSettings();

	UFUNCTION(BlueprintCallable, Category="Main HUD|Panels")
	void ToggleCollection();

	UFUNCTION(BlueprintCallable, Category="Main HUD|Panels")
	void CloseAllPanels();

	/** Title screen "Settings" (taptap 10-19): the collection window on its settings tab with the collection tab hidden;
	 *  OnClosed runs after the window is closed so the title can take the input back. */
	void OpenSettingsFromTitle(TFunction<void()> OnClosed);
	UFUNCTION() void ToggleCollectionTab();
	UFUNCTION() void ToggleSettingsTab();
	UFUNCTION() void CloseCollectionContent();
	/** 0: neither tab, 1: collection, 2: settings placeholder. */
	void SelectCollectionTab(int32 Tab);
	bool BindCollectionControls();

	/** Keeps the HUD off screen, then after Delay seconds the top buttons drop in and the tips slide in. */
	UFUNCTION(BlueprintCallable, Category="Main HUD|Intro")
	void PlayIntro(float Delay = 1.5f);

	/** New-game room intro: keep the HUD off screen and room prompts hidden until ReleaseRoomIntro. */
	void HoldForRoomIntro();
	/** The HUD enters (its usual intro) after Delay seconds; prompts come back. */
	void ReleaseRoomIntro(float Delay);
	UUserWidget* GetHUDWidget() const { return GetUserWidget(); }

	/** Fired after the settings page is requested (Button_Settings or ESC). */
	UPROPERTY(BlueprintAssignable, Category="Main HUD|Panels")
	FMainHUDPanelToggled OnSettingsToggled;

	/** Fired after the collection page is requested (Button_Collection or C). */
	UPROPERTY(BlueprintAssignable, Category="Main HUD|Panels")
	FMainHUDPanelToggled OnCollectionToggled;

	bool SetupTipsController(bool bStartExpanded, TSubclassOf<UUserWidget> InSettingsClass, TSubclassOf<UUserWidget> InCollectionClass);

	virtual void Construct() override;
	virtual void Destruct() override;
	virtual bool RequiresTick() const override { return true; }
	virtual void Tick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Returns true when the key was consumed. */
	bool HandleHotkey(const FKey& Key);


private:
	friend class FRoomCollectionTabsTest;
	UPROPERTY(Transient) TObjectPtr<UWidget> TipsContainer;
	UPROPERTY(Transient) TObjectPtr<UButton> ShowButton;
	UPROPERTY(Transient) TObjectPtr<UButton> HideButton;
	UPROPERTY(Transient) TObjectPtr<UButton> SettingsButton;
	UPROPERTY(Transient) TObjectPtr<UButton> CollectionButton;
	UPROPERTY(Transient) TSubclassOf<UUserWidget> SettingsClass;
	UPROPERTY(Transient) TSubclassOf<UUserWidget> CollectionClass;
	UPROPERTY(Transient) TObjectPtr<UUserWidget> SettingsPanel;
	UPROPERTY(Transient) TObjectPtr<UUserWidget> CollectionPanel;
	int32 CollectionTab = 0;
	bool bPanelOwnsInput = false;
	bool bPanelSavedCursor = true;
	// Room "E" prompts hidden while the collection window is open, restored on close.
	TArray<TWeakObjectPtr<class UWidgetComponent>> RoomPrompts;
	TArray<TWeakObjectPtr<class UWidgetComponent>> HiddenPrompts;
	void CollectRoomPrompts();
	void HideRoomPrompts();
	bool bHoldingForRoomIntro = false;
	void RestoreRoomPrompts();
	UPROPERTY(Transient) TWeakObjectPtr<AActor> PanelRoomActor;
	bool bSavedRoomFocusing = false;
	void OpenCollectionWindow(int32 Tab);
	TFunction<void()> TitleSettingsClosed;

	TSharedPtr<FMainHUDHotkeys> Hotkeys;

	// Designer render transforms; the slide offset is added on top.
	FWidgetTransform TipsBase, ShowBase, HideBase, SettingsBase, CollectionBase;
	bool bSetUp = false;
	// Every slide value: 0 = fully off screen, 1 = resting in place.
	// Tips relay: closing = tips out to the left, then show-button in; opening = the reverse.
	bool bTipsOpen = true;
	float TipsSlide = 1.f;
	float ButtonSlide = 0.f;
	// Settings + collection, off screen above.
	float TopSlide = 1.f;
	// Rest position in HUD space, measured while resting on screen.
	float TipsLeft = 40.f;
	float ShowLeft = 40.f;
	// Last values pushed to the widgets; at rest nothing changes, so nothing is re-applied.
	float AppliedTop = -1.f, AppliedTips = -1.f, AppliedButton = -1.f;
	float SettingsTop = 40.f;
	float CollectionTop = 40.f;
	// The HUD stays off screen until the intro delay passes and while an item dialogue is open.
	bool bIntroPending = false;
	float IntroTime = 0.f;
	float IntroDelay = 0.f;
	bool bDialogueOpen = false;
	ESlateVisibility RootVisibility = ESlateVisibility::SelfHitTestInvisible;

	void RegisterHotkeys();
	void UnregisterHotkeys();
	bool IsPanelOpen(const UUserWidget* Panel) const;
	void TogglePanel(TSubclassOf<UUserWidget> Class, TObjectPtr<UUserWidget>& Panel, TObjectPtr<UUserWidget>& OtherPanel);
	bool IsDialogueOpen() const;
	void UpdateSlides(float Delta, bool bShowHUD);
	void ApplySlides();
	void ApplyTopButton(UButton* Button, const FWidgetTransform& Base, float& Top);
	float OffscreenX(const UWidget* Widget, float Left) const;
	float OffscreenY(const UWidget* Widget, float Top) const;
	bool MeasureRest(const UWidget* Widget, const FWidgetTransform& Base, FVector2D& OutPos) const;
};

UCLASS()
class ROOMHOLDRESET_API UMainHUDTipsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/**
	 * Call once from WBP_MainHUD's Event Construct (or let ShowMainHUD do it).
	 * Panel classes are optional; without them the buttons/hotkeys only fire the On*Toggled events.
	 */
	UFUNCTION(BlueprintCallable, Category="Main HUD|Tips", meta=(DisplayName="Initialize Main HUD Tips"))
	static UMainHUDTipsController* InitializeMainHUDTips(UUserWidget* Widget, bool bStartExpanded = true,
		TSubclassOf<UUserWidget> SettingsPanelClass = nullptr, TSubclassOf<UUserWidget> CollectionPanelClass = nullptr);

	/**
	 * Creates WBP_MainHUD, adds it to the viewport and wires it. One call from BP_RoomViewer's BeginPlay.
	 * ScreenFadeDuration > 0 fades the whole view in from black. The top buttons drop in from above and
	 * the tips slide in from the left: after TipsDelay on the session's first room entry, immediately
	 * afterwards (e.g. returning from a level).
	 */
	UFUNCTION(BlueprintCallable, Category="Main HUD", meta=(DisplayName="Show Main HUD"))
	static UUserWidget* ShowMainHUD(APlayerController* PlayerController, TSubclassOf<UUserWidget> HUDClass,
		TSubclassOf<UUserWidget> SettingsPanelClass = nullptr, TSubclassOf<UUserWidget> CollectionPanelClass = nullptr,
		float ScreenFadeDuration = 3.f, float TipsDelay = 1.5f);

	/** Free-exploration input, matching BP_RoomViewer.BeginPlay: Game And UI, mouse locked, cursor shown. */
	UFUNCTION(BlueprintCallable, Category="Main HUD")
	static void ApplyRoomExploreInput(APlayerController* PlayerController);

	/**
	 * Lays a widget out on the fixed 1920x1080 design page and scales the page to fit the window
	 * (letterboxed), so mixed anchors cannot drift apart on wider or narrower windows.
	 * Must run before the widget is first shown; does nothing otherwise.
	 */
	static void WrapInDesignPage(UUserWidget* Widget);
};
