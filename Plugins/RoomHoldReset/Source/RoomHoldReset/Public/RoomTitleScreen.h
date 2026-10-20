#pragma once

#include "CoreMinimal.h"
#include "Extensions/UserWidgetExtension.h"
#include "InputCoreTypes.h"
#include "Slate/WidgetTransform.h"
#include "Styling/SlateColor.h"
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
 *
 * Credits mode (WBP_Credits, SetupCredits): `bg` fades in, the title builds up exactly like the menu's
 * (only the title pieces form "the rest"), then every other text is typed: the loose texts top to bottom,
 * then each staff column with all its lines typed at once; a text made only of arrows lights them one
 * after another in a loop.
 * Finally the button(s) mosaic in; clicking one calls OnChoose(Quit).
 */
UCLASS()
class ROOMHOLDRESET_API URoomTitleScreen : public UUserWidgetExtension
{
	GENERATED_BODY()
public:
	enum EItem { NewGame, Continue, Settings, Quit, EnterEnding, ItemCount };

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
	/** Setup for WBP_Credits (see above). */
	void SetupCredits() { bCredits = true; Setup(); }

	/** Ovl_BGStars of any page: the collection star layers when it is empty, else its own children. */
	static void CollectStars(UUserWidget* Widget, TArray<TWeakObjectPtr<UWidget>>& OutStars);
	/** Slow endless twinkle shared by the title, ending and credits pages. */
	static float StarOpacity(float Time, int32 Index);
	/** Fixes a text's width to its full content (left aligned), so typing it does not move it. */
	static void LockTextWidth(UTextBlock* Text);
	/** Starts the opening (the page stays dark until then). */
	void StartOpening();
	/** The computer's menu: the finished page at once (no opening); Btn_Ending only when bWithEnding. */
	void ShowMenuNow(bool bWithEnding);
	/** Ignore the menu from now on (the page is leaving). */
	void Lock() { bLocked = true; }
	/** Keys and clicks pass the menu by while another window (the settings) covers it. */
	void SetSuspended(bool bInSuspended) { bSuspended = bInSuspended; }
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
	UFUNCTION() void ClickEnd();
	UFUNCTION() void HoverEnding();
	UFUNCTION() void ClickEnding();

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
	bool bSuspended = false;

	// Effects
	TArray<FMoving> Platforms;
	TArray<FBlinker> Cells, Pictures;
	TArray<TWeakObjectPtr<UWidget>> Stars, Neons;
	FRandomStream Random;
	float Time = 0.f;
	bool bSetUp = false;
	TSharedPtr<FRoomTitleKeys> Keys;

	// Opening
	enum class EIntro : uint8 { Waiting, Backdrop, Logo, Boot, Black, Subtitle, Typing, CursorHold, Once, TypingMore, Hold, Rest, Off };
	EIntro Intro = EIntro::Off;
	float IntroTimer = 0.f;
	FRoomWidgetMosaic Rest, Once;
	TWeakObjectPtr<UWidget> SubtitleBG;
	TArray<TWeakObjectPtr<UWidget>> Logos;
	void SetLogoOpacity(float Opacity);
	TWeakObjectPtr<UTextBlock> Yesterday, More;
	FText YesterdayText, MoreText;
	int32 Typed = 0;

	// Credits
	bool bCredits = false;
	TWeakObjectPtr<UWidget> Backdrop;
	TArray<TWeakObjectPtr<UTextBlock>> LooseTexts;            // root-level texts
	TArray<TArray<TWeakObjectPtr<UTextBlock>>> Columns;     // one per vertical box
	TArray<FString> PrintStrings;                            // loose texts' full content
	// What is typed in turn; all texts of one unit are typed together (a staff column is one unit).
	TArray<TArray<TPair<TWeakObjectPtr<UTextBlock>, FString>>> PrintUnits;
	TArray<TWeakObjectPtr<UWidget>> EndLabels;               // loose texts that repeat a button's label
	TArray<FRoomWidgetMosaic> EndButtons;
	TWeakObjectPtr<UTextBlock> Arrows;
	FString ArrowsText;
	float ArrowsTime = -1.f;
	enum class ECredits : uint8 { Idle, Printing, Buttons, Ready };
	ECredits CreditsStage = ECredits::Idle;
	int32 PrintIndex = 0, PrintTyped = 0;
	float PrintTimer = 0.f;
	void SetupCreditsParts(class UOverlay* Root, const TSet<FName>& Keep);
	void StartPrinting();
	void TickCredits(float Delta);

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
