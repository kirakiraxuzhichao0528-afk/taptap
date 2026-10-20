#pragma once

#include "CoreMinimal.h"
#include "Extensions/UserWidgetExtension.h"
#include "RoomSettingsPage.generated.h"

class UButton;
class UCanvasPanel;
class UFont;
class UImage;
class USlider;
class UTextBlock;
class UUserWidget;

/**
 * Adds the shared game settings to WBP_Collection's settings tab, drawn like the levels' settings window
 * (same art and the same 1920x1080 layout as Content/Art/UILayout.json "settings").
 */
UCLASS()
class ROOMHOLDRESET_API URoomSettingsPage : public UUserWidgetExtension
{
	GENERATED_BODY()
public:
	static URoomSettingsPage* Ensure(UUserWidget* Widget);
	void SetActive(bool bActive);
	void Refresh();
private:
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> Content;
	UPROPERTY(Transient) TObjectPtr<UFont> PixelFont;
	UPROPERTY(Transient) TArray<TObjectPtr<USlider>> Sliders;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> SliderEmpty;
	UPROPERTY(Transient) TArray<TObjectPtr<UImage>> SliderKnobs;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> QualityValue;
	UPROPERTY(Transient) TObjectPtr<UImage> RadioYes;
	UPROPERTY(Transient) TObjectPtr<UImage> RadioNo;
	bool bRefreshing = false;
	void PlaceSlider(int32 Index, float Value);
	void ChangeSlider(int32 Index, float Value);
	UFUNCTION() void OnMaster(float V);
	UFUNCTION() void OnMusic(float V);
	UFUNCTION() void OnSfx(float V);
	UFUNCTION() void OnInteract(float V);
	UFUNCTION() void OnBrightness(float V);
	UFUNCTION() void OnQualityPrev();
	UFUNCTION() void OnQualityNext();
	UFUNCTION() void OnFullscreenYes();
	UFUNCTION() void OnFullscreenNo();
	UFUNCTION() void OnReset();
	UFUNCTION() void OnBack();
};
