#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RoomAspectLock.generated.h"

/**
 * Keeps the 3D view at 16:9 like the UI (every page sits on the fixed 1920x1080 canvas): whatever camera the
 * player looks through is aspect-constrained, so a window of another shape gets black bars instead of extra
 * scene around the UI. Cameras that already constrain their aspect (the 2D levels) are left as they are.
 */
UCLASS()
class ROOMHOLDRESET_API URoomAspectLockSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(URoomAspectLockSubsystem, STATGROUP_Tickables); }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
};
