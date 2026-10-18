#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "Extensions/UserWidgetExtension.h"
#include "RoomCollectionPage.generated.h"

class UButton;
class UImage;
class UOverlay;
class UTextBlock;
class UVerticalBox;
class UTexture2D;
class UUserWidget;

/**
 * Collection page data (WBP_Collection): four category buttons, the category sticker with its unlock
 * masks, the detail panel, and the twinkling stars. Window and tab handling stay in UMainHUDTipsController.
 *
 * Sticker rule per category (all levels of its entrance): no objective done -> every mask shown;
 * some done -> the first half of the masks (rounded) removed in file order; all done -> no masks.
 * The detail panel lists every level of the category with its unlock state and real completion.
 */
UCLASS()
class ROOMHOLDRESET_API URoomCollectionPage : public UUserWidgetExtension
{
	GENERATED_BODY()
public:
	static URoomCollectionPage* Ensure(UUserWidget* Widget);

	/** Re-reads progress and redraws the selected category (call whenever the window opens). */
	void Refresh();
	void SelectCategory(int32 Index);

	virtual bool RequiresTick() const override { return true; }
	virtual void Tick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UFUNCTION() void OnDoll();
	UFUNCTION() void OnRing();
	UFUNCTION() void OnMusic();
	UFUNCTION() void OnTop();

	UPROPERTY(Transient) TArray<TObjectPtr<UButton>> CategoryButtons;
	UPROPERTY(Transient) TObjectPtr<UOverlay> Stickers;
	UPROPERTY(Transient) TObjectPtr<UOverlay> Stars;
	UPROPERTY(Transient) TObjectPtr<UImage> DetailImage;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DetailName;
	// One WBP_CollectLevel row per level of the category: TXT_LevelName, TXT_UnlockValue, TXT_ProgressValue.
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> LevelList;
	UPROPERTY(Transient) TSubclassOf<UUserWidget> LevelRowClass;
	void ShowLevelRows(FName Entrance);
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> StarImages;

	int32 Category = 0;
	float StarTime = 0.f;
	bool bBound = false;

	bool Bind();
	void BuildStars();
	void ShowSticker(int32 StickerIndex, int32 Completed, int32 Total);
};
