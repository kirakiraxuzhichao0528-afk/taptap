#include "RoomAspectLock.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace
{
	constexpr float DesignAspect = 1920.f / 1080.f;
}

void URoomAspectLockSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!PC) return;
	// Views without a camera component (and blends) use the camera manager's defaults.
	if (APlayerCameraManager* Manager = PC->PlayerCameraManager)
	{
		Manager->bDefaultConstrainAspectRatio = true;
		Manager->DefaultAspectRatio = DesignAspect;
	}
	// The camera currently looked through (room viewer, CAM_RoomIntro, ...).
	if (AActor* Target = PC->GetViewTarget())
	{
		TInlineComponentArray<UCameraComponent*> Cameras;
		Target->GetComponents(Cameras);
		for (UCameraComponent* Camera : Cameras)
			if (Camera && Camera->IsActive() && !Camera->bConstrainAspectRatio)
			{
				Camera->SetAspectRatio(DesignAspect);
				Camera->SetConstraintAspectRatio(true);
			}
	}
}
