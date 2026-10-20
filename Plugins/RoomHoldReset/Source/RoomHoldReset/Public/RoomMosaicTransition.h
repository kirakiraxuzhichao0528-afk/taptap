#pragma once

#include "CoreMinimal.h"
#include "Extensions/UserWidgetExtension.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RoomMosaicTransition.generated.h"

class URetainerBox;
class UUserWidget;
class UWidget;
class UPanelWidget;

/** Puts NewChild into OldChild's panel slot (keeps padding / alignment / size). UPanelWidget::ReplaceChild(At) only
 *  exists in editor builds; this does the same for packaged games. Only before the widget is constructed. (taptap 10-19) */
ROOMHOLDRESET_API bool RoomReplaceChildKeepSlot(UPanelWidget* Parent, UWidget* OldChild, UWidget* NewChild);

/**
 * The same mosaic appear for one widget inside a page. Wrap() must run before the page is first shown:
 * the widget is moved into a retainer box that takes over its slot.
 */
struct ROOMHOLDRESET_API FRoomWidgetMosaic
{
	bool Wrap(UUserWidget* Owner, UWidget* Target);
	/** Invisible until PlayIn. */
	void Hide();
	void PlayIn();
	/** Shown at once, no effect. */
	void Finish();
	/** Returns true on the frame the appear finishes. */
	bool Tick(float DeltaTime);
	bool IsValid() const { return Retainer.IsValid(); }
	bool IsPlaying() const { return bPlaying; }

private:
	TWeakObjectPtr<URetainerBox> Retainer;
	TWeakObjectPtr<UUserWidget> Owner;
	float Progress = 1.f;
	float Seed = 0.f;
	bool bPlaying = false;
	void Apply();
	void EndEffect();
};

DECLARE_DYNAMIC_DELEGATE(FRoomMosaicHidden);

/**
 * Mosaic appear / disappear for a whole widget (the comic-layer look: random blocks + coarse-to-fine).
 * Ensure() must first run before the widget is shown, so its root can be wrapped in a retainer box;
 * the retainer only renders through M_ComicMosaic while a transition plays.
 */
UCLASS()
class ROOMHOLDRESET_API URoomMosaicTransition : public UUserWidgetExtension
{
	GENERATED_BODY()
public:
	/** Adds the extension and wraps the root; returns null if the widget was already shown unwrapped. */
	static URoomMosaicTransition* Ensure(UUserWidget* Widget);

	/** Mosaic in from the current progress (reverses a running PlayOut). */
	void PlayIn();
	/** Mosaic out, then OnHidden runs (e.g. RemoveFromParent). */
	void PlayOut(TFunction<void()> OnHidden);
	bool IsPlayingOut() const { return Direction < 0; }

	virtual bool RequiresTick() const override { return true; }
	virtual void Tick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient) TObjectPtr<URetainerBox> Retainer;
	float Progress = 1.f;   // 0 = invisible, 1 = fully shown
	int32 Direction = 0;    // +1 in, -1 out, 0 idle
	float Seed = 0.f;
	TFunction<void()> OnHiddenCallback;

	bool WrapRoot();
	void BeginEffect();
	void EndEffect();
	void ApplyProgress();
};

/** Blueprint access to the mosaic transition, e.g. for a level's opening screen or comic. */
UCLASS()
class ROOMHOLDRESET_API URoomMosaicTransitionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/**
	 * Adds the widget to the viewport (if it is not there yet) and mosaics it in.
	 * Pass the widget straight from Create Widget: one that was already shown appears without the effect.
	 */
	UFUNCTION(BlueprintCallable, Category="Room|Mosaic", meta=(DisplayName="Show Widget With Mosaic"))
	static void ShowWidgetWithMosaic(UUserWidget* Widget, int32 ZOrder = 0);

	/** Mosaics the widget out, removes it from its parent when bRemove, then calls OnHidden. */
	UFUNCTION(BlueprintCallable, Category="Room|Mosaic", meta=(DisplayName="Hide Widget With Mosaic", AutoCreateRefTerm="OnHidden"))
	static void HideWidgetWithMosaic(UUserWidget* Widget, const FRoomMosaicHidden& OnHidden, bool bRemove = true);
};
