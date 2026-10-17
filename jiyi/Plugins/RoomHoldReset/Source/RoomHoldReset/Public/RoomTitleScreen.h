#pragma once

#include "CoreMinimal.h"
#include "Extensions/UserWidgetExtension.h"
#include "InputCoreTypes.h"
#include "Slate/WidgetTransform.h"
#include "RoomMosaicTransition.h"
#include "RoomTitleScreen.generated.h"

class UImage;
class UTextBlock;
class UWidget;
class UUserWidget;
class FRoomTitleKeys;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FRoomTitleEvent);

/**
 * Controls WBP_TitleScreen (783x643, shown on the room's monitor by URoomIntroOverlay). Widget names are the
 * constants at the top of RoomTitleScreen.cpp; any that are missing are skipped.
 *
 * Opening: StartOpening() -> maker logo (LOGO1, LOGO2) fades in and out -> OnLogoDone (the host plays the
 * boot picture) -> ContinueAfterBoot -> black -> Img_SubtitleBG -> "Yesterday" typed with a cursor -> Img_Once
 * mosaics in -> "More" typed -> hold -> everything else mosaics in. A click or key skips to the end.
 * Then: menu (Btn_Start / Btn_Continue / Btn_Settings / Btn_Quit, mouse or W/S/arrows + Enter/Space),
 * TV pictures that flicker now and then, moving platforms (the character and the platform star ride
 * along), twinkling stars, the neon "忆" and the randomly blinking Grid_Flicker cells.
 */
UCLASS()
class ROOMHOLDRESET_API URoomTitleScreen : public UUserWidgetExtension
{
	GENERATED_BODY()
public:
	enum EItem { NewGame, Continue, Settings, Quit, ItemCount };

	/** Called after the maker logo; the opening waits until ContinueAfterBoot. Unset: it goes straight on. */
	TFunction<void()> OnLogoDone;
	void ContinueAfterBoot();

	/** Called when a menu item is chosen (Settings also fires OnSettings). */
	TFunction<void(int32 Item)> OnChoose;

	/** Fired when Settings is chosen (no settings page yet). */
	UPROPERTY(BlueprintAssignable, Category="Title Screen")
	FRoomTitleEvent OnSettings;

	/** Binds the widgets and prepares the opening; call before the widget is first shown. */
	void Setup();
	/** Starts the opening (the page stays dark until then). */
	void StartOpening();
	/** Ignore the menu from now on (the page is leaving). */
	void Lock() { bLocked = true; }
	/** True once the page has (begun to) appear in full and until it starts to leave: the screen is "on". */
	bool IsLit() const { return !bLocked && (Intro == EIntro::Rest || Intro == EIntro::Off); }

	bool HandleKey(const FKey& Key);
	bool HandleClick();

	virtual void Construct() override;
	virtual void Destruct() override;
	virtual bool RequiresTick() const override { return true; }
	virtual void Tick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UFUNCTION() void HoverNewGame();
	UFUNCTION() void HoverContinue();
	UFUNCTION() void HoverSettings();
	UFUNCTION() void HoverQuit();
	UFUNCTION() void ClickNewGame();
	UFUNCTION() void ClickContinue();
	UFUNCTION() void ClickSettings();
	UFUNCTION() void ClickQuit();

	struct FMoving
	{
		TWeakObjectPtr<UWidget> Widget;
		FWidgetTransform Base;
		TArray<TPair<TWeakObjectPtr<UWidget>, FWidgetTransform>> Riders;  // move with the platform
	};
	struct FBlinker
	{
		TWeakObjectPtr<UWidget> Widget;
		float Timer = 0.f;   // seconds left in the current state
		bool bOn = true;
	};

	// Menu
	TArray<TWeakObjectPtr<UWidget>> Items, ItemSelected;
	TArray<TWeakObjectPtr<UTextBlock>> ItemLabels;
	FSlateColor SelectedText;
	int32 Selected = INDEX_NONE;
	bool ItemDisabled[ItemCount] = {};
	bool bLocked = false;

	// Effects
	TArray<FMoving> Platforms;
	TArray<FBlinker> Cells, Pictures;
	TArray<TWeakObjectPtr<UWidget>> Stars, Neons;
	FRandomStream Random;
	float Time = 0.f;
	bool bSetUp = false;
	TSharedPtr<FRoomTitleKeys> Keys;

	// Opening
	enum class EIntro : uint8 { Waiting, Logo, Boot, Black, Subtitle, Typing, CursorHold, Once, TypingMore, Hold, Rest, Off };
	EIntro Intro = EIntro::Off;
	float IntroTimer = 0.f;
	FRoomWidgetMosaic Rest, Once;
	TWeakObjectPtr<UWidget> SubtitleBG;
	TArray<TWeakObjectPtr<UWidget>> Logos;
	void SetLogoOpacity(float Opacity);
	TWeakObjectPtr<UTextBlock> Yesterday, More;
	FText YesterdayText, MoreText;
	int32 Typed = 0;

	void Select(int32 Index);
	void Step(int32 Direction);
	void Activate(int32 Index);
	bool IsUsable(int32 Index) const;
	void BindItem(int32 Index, const TCHAR* Name, const TCHAR* Label);
	void SetupOpening(class UOverlay* Root);
	void SetIntro(EIntro Next);
	void TickIntro(float Delta);
	void ShowTyped(bool bCursor);
};
