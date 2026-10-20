#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RoomItemGlow.generated.h"

class APostProcessVolume;

/**
 * Breathing white outline on entrance items (actors with an EntranceId) whose entrance is open and
 * still has a NEW level. Items render Custom Depth only while glowing; /Game/Materials/M_ItemOutline
 * draws the outline through an unbound post-process volume spawned here. Hidden while an item dialogue is open.
 *
 * Also keeps the computer's (EntranceId "Ending") InteractionPrompt always shown while the room is free to
 * explore (BP_RoomViewer otherwise hides every prompt but the aimed one).
 */
UCLASS()
class ROOMHOLDRESET_API URoomItemGlowSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(URoomItemGlowSubsystem, STATGROUP_Tickables); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	TArray<TWeakObjectPtr<AActor>> Items;
	UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Volume;
	float RescanTimer = 0.f;
	bool bWarnedMissingMaterial = false;
	bool bWasEnabled = false;

	void Rescan();
	TArray<TWeakObjectPtr<AActor>> Computers;
	float ComputerScanTimer = 0.f;
	FDelegateHandle PostTickHandle;
	void KeepComputerPrompt(UWorld* World, ELevelTick TickType, float DeltaTime);
	void EnsureVolume();
};
