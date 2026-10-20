#include "RoomCameraReturnLibrary.h"
#include "RoomItemDialogue.h"
#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "LatentActions.h"

namespace
{
    class FRoomCameraReturnAction final : public FPendingLatentAction
    {
        TWeakObjectPtr<UUserWidget> Widget;
        TWeakObjectPtr<UCameraComponent> Camera;
        FRotator StartRotation;
        FRotator SavedRotation;
        float StartFOV = 90.f;
        float SavedFOV;
        float Duration;
        float Elapsed = 0.f;
        FName ExecutionFunction;
        int32 OutputLink;
        FWeakObjectPtr CallbackTarget;

        void CloseUI()
        {
            if (UUserWidget* UI = Widget.Get())
            {
                if (URoomItemDialogueLibrary::GetItemDialogue(UI))
                    URoomItemDialogueLibrary::CloseItemDialogue(UI);
                else UI->RemoveFromParent();
            }
            Widget.Reset();
        }

    public:
        FRoomCameraReturnAction(UUserWidget* InWidget, UCameraComponent* InCamera,
            FRotator InRotation, float InFOV, float InDuration, const FLatentActionInfo& Info)
            : Widget(InWidget), Camera(InCamera), SavedRotation(InRotation), SavedFOV(InFOV),
              Duration(FMath::IsFinite(InDuration) ? FMath::Max(0.f, InDuration) : 0.f),
              ExecutionFunction(Info.ExecutionFunction), OutputLink(Info.Linkage), CallbackTarget(Info.CallbackTarget)
        {
            if (Camera.IsValid())
            {
                StartRotation = Camera->GetRelativeRotation();
                StartFOV = Camera->FieldOfView;
                if (SavedRotation.ContainsNaN()) SavedRotation = StartRotation;
                if (!FMath::IsFinite(SavedFOV) || SavedFOV <= 0.f || SavedFOV >= 180.f) SavedFOV = StartFOV;
            }
            // Keep the dialogue's UI-only input ownership until the return finishes.
            if (Widget.IsValid()) Widget->SetVisibility(ESlateVisibility::Collapsed);
        }

        virtual void UpdateOperation(FLatentResponse& Response) override
        {
            const float Delta = Response.ElapsedTime();
            if (FMath::IsFinite(Delta)) Elapsed += FMath::Max(0.f, Delta);
            const float Alpha = Duration > 0.f ? FMath::Clamp(Elapsed / Duration, 0.f, 1.f) : 1.f;
            const bool Done = !Camera.IsValid() || Alpha >= 1.f;
            if (UCameraComponent* Cam = Camera.Get())
            {
                const float Smooth = Alpha * Alpha * (3.f - 2.f * Alpha);
                Cam->SetRelativeRotation(Done ? SavedRotation : FQuat::Slerp(
                    StartRotation.Quaternion(), SavedRotation.Quaternion(), Smooth).Rotator());
                Cam->SetFieldOfView(Done ? SavedFOV : FMath::Lerp(StartFOV, SavedFOV, Smooth));
            }
            if (Done) CloseUI();
            Response.FinishAndTriggerIf(Done, ExecutionFunction, OutputLink, CallbackTarget);
        }

        virtual void NotifyActionAborted() override { CloseUI(); }
        virtual void NotifyObjectDestroyed() override { CloseUI(); }
    };
}

void URoomCameraReturnLibrary::ReturnToRoom(UObject* WorldContextObject, FLatentActionInfo LatentInfo,
    UUserWidget* FocusUI, UCameraComponent* Camera, FRotator SavedRotation, float SavedFOV, float Duration)
{
    UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull);
    if (!World || !IsValid(LatentInfo.CallbackTarget)) return;
    FLatentActionManager& Manager = World->GetLatentActionManager();
    if (!Manager.FindExistingAction<FRoomCameraReturnAction>(LatentInfo.CallbackTarget, LatentInfo.UUID))
        Manager.AddNewAction(LatentInfo.CallbackTarget, LatentInfo.UUID,
            new FRoomCameraReturnAction(FocusUI, Camera, SavedRotation, SavedFOV, Duration, LatentInfo));
}
