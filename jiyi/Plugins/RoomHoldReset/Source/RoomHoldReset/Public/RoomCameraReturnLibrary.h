#pragma once
#include "CoreMinimal.h"
#include "Engine/LatentActionManager.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "RoomCameraReturnLibrary.generated.h"

class UCameraComponent;
class UUserWidget;

UCLASS()
class ROOMHOLDRESET_API URoomCameraReturnLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Hide the focus UI, restore the saved relative camera rotation/FOV, then close UI and restore input.
     * Keep IsFocusing true until Completed. Do not also reverse the focus Timeline.
     */
    UFUNCTION(BlueprintCallable, Category="Room Dialogue", meta=(WorldContext="WorldContextObject",
        Latent, LatentInfo="LatentInfo", DisplayName="Return to Room"))
    static void ReturnToRoom(UObject* WorldContextObject, FLatentActionInfo LatentInfo,
        UUserWidget* FocusUI, UCameraComponent* Camera, FRotator SavedRotation,
        float SavedFOV, float Duration = 0.8f);
};
