#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RoomSound.generated.h"

class UAudioComponent;
class UCameraComponent;
class UButton;
class USoundBase;

/** Room sounds (assets /Game/Audio/Room/<name>, imported with -run=RoomComicImport -ImportRoomSounds=<folder>). */
enum class ERoomSound : uint8
{
	MenuZoom,            // camera between the computer and the room
	InteractTransition,  // hold E on an item completes
	Discover,            // a new item is targeted
	DialogueOpen,        // item dialogue / ending window appears
	Boot,                // boot animation (Windows XP) starts
	CameraEdge,          // dragging against the view limit
	CameraMove,          // left-drag view movement, with a short minimum play time and quiet tail
	CameraZoom,          // wheel FOV movement, with a short minimum play time and quiet tail
	TaskDone,            // test level progress submitted
	Hover,               // button hovered / menu selection moved
	Click,               // ordinary button
	Confirm,             // confirming button (menu choice, level choice, ending choice)
	PauseOpen,           // collection / settings window opens
	PauseClose,          // ... closes
	CircleShrink,        // back in the room from a level
	CircleExpand,        // entering a level
	InteractTransitionQuick, // hold E completes on an item that will not play its comic (no white transition) - taptap 10-19
	Count
};

/**
 * Plays the room's sounds: one-shot UI / transition sounds on request, the looping room ambience, and the
 * sounds that follow the room viewer (targeting a new item, dragging, hitting the view limit, zooming).
 */
UCLASS()
class ROOMHOLDRESET_API URoomSoundSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	/** bAcrossTravel: keeps playing while the map changes (entering / leaving a level). */
	static void Play(const UObject* WorldContext, ERoomSound Sound, bool bAcrossTravel = false);
	/** Starts the looping room ambience (once per room map). */
	static void StartAmbient(const UObject* WorldContext);
	/** Keyboard typing loop while the ending / credits text is being typed (taptap 10-19). Call every frame or on change. */
	static void SetTyping(const UObject* WorldContext, bool bTyping);
	/** Hover sound on the button, plus Click or Confirm when it is pressed. */
	static void BindButton(UButton* Button, bool bConfirm = false);
	/** Apply the shared volume sliders to already playing room loops. */
	static void ApplySettingsVolume(const UObject* WorldContext);

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(URoomSoundSubsystem, STATGROUP_Tickables); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	UFUNCTION() void OnButtonHovered();
	UFUNCTION() void OnButtonClicked();
	UFUNCTION() void OnButtonConfirmed();

	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Ambient;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> Typing;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> CameraMoveAudio;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> CameraZoomAudio;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundBase>> Sounds;
	TWeakObjectPtr<UCameraComponent> BrightnessCamera;
	float BaseExposureBias = 0.f;

	// Room viewer state from the previous frame.
	TWeakObjectPtr<UObject> LastTarget;
	float LastYaw = 0.f, LastPitch = 0.f, LastFOV = 0.f;
	bool bHaveLast = false, bEdgeLatched = false;
	float MoveQuiet = 0.f, ZoomQuiet = 0.f;
	float MovePlayTime = 0.f, ZoomPlayTime = 0.f;

	USoundBase* Get(ERoomSound Sound);
};
