#include "RoomSound.h"
#include "RoomEnding.h"
#include "RoomSharedSettings.h"

#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/Button.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/UnrealType.h"

namespace
{
	// Asset names in /Game/Audio/Room, in ERoomSound order, and their volumes.
	const TCHAR* SoundNames[] = {
		TEXT("SFX_MenuZoom"), TEXT("SFX_InteractTransition"), TEXT("SFX_Discover"), TEXT("SFX_DialogueOpen"),
		TEXT("SFX_Boot"), TEXT("SFX_CameraEdge"), TEXT("SFX_CameraMove"), TEXT("SFX_CameraZoom"),
		TEXT("UI_TaskDone"), TEXT("UI_Hover"), TEXT("UI_Click"), TEXT("UI_Confirm"),
		TEXT("UI_PauseOpen"), TEXT("UI_PauseClose"), TEXT("UI_CircleShrink"), TEXT("UI_CircleExpand"),
		TEXT("SFX_InteractTransitionQuick"),
	};
	const float SoundVolumes[] = {
		1.f, 1.f, 0.5f, 1.f,
		1.f, 0.8f, 0.9f, 0.9f,
		1.f, 0.6f, 0.9f, 1.f,
		1.f, 1.f, 1.f, 1.f,
		1.f,
	};
	static_assert(UE_ARRAY_COUNT(SoundNames) == int32(ERoomSound::Count), "one name per sound");
	constexpr float MasterVolume = 0.7f;         // room's original mixing level
	const TCHAR* AmbientName = TEXT("AMB_Room");
	constexpr float AmbientVolume = 0.4f;

	constexpr float DragMoveThreshold = 0.05f;   // degrees per frame that count as the view moving
	constexpr float EdgeMouseThreshold = 0.5f;   // mouse movement per frame that counts as pushing
	constexpr float ZoomFOVThreshold = 0.05f;    // degrees per frame that count as zooming
	constexpr float GestureStopDelay = 0.5f;     // stop half a second after the last camera change
	constexpr float GestureMinPlayTime = 0.9f;   // keep a single quick gesture audible

	float ReadFloat(const UObject* Object, const TCHAR* Name)
	{
		if (const FNumericProperty* P = Object ? FindFProperty<FNumericProperty>(Object->GetClass(), Name) : nullptr)
			return float(P->GetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(Object)));
		return 0.f;
	}

	URoomSoundSubsystem* SubsystemOf(const UObject* WorldContext)
	{
		const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		return World ? World->GetSubsystem<URoomSoundSubsystem>() : nullptr;
	}
	float RoomGain(bool bMusic, bool bInteract = false)
	{
		const FRoomSharedSettings& Settings = FRoomSharedSettings::Get();
		return MasterVolume * Settings.MasterVolume *
			(bMusic ? Settings.MusicVolume : Settings.SfxVolume * (bInteract ? Settings.InteractVolume : 1.f));
	}

	// BP_RoomViewer owns the actual room music. Its timeline writes FadeVolumeLevel,
	// so apply the player's music setting on top of that fade each frame.
	void ApplyViewerMusicVolume(APawn* Viewer)
	{
		if (!Viewer || !Viewer->GetClass()->FindPropertyByName(TEXT("IsFocusing"))) return;
		const FNumericProperty* FadeProperty = FindFProperty<FNumericProperty>(Viewer->GetClass(), TEXT("FadeVolumeLevel"));
		const float MusicFade = FadeProperty ? FMath::Clamp(ReadFloat(Viewer, TEXT("FadeVolumeLevel")), 0.f, 1.f) : 1.f;
		const FRoomSharedSettings& Settings = FRoomSharedSettings::Get();
		const float Volume = MusicFade * Settings.MasterVolume * Settings.MusicVolume;
		TArray<UAudioComponent*> AudioComponents;
		Viewer->GetComponents<UAudioComponent>(AudioComponents);
		for (UAudioComponent* Component : AudioComponents)
		{
			if (Component && Component->GetName().StartsWith(TEXT("RoomBGM")) &&
				!FMath::IsNearlyEqual(Component->VolumeMultiplier, Volume))
				Component->SetVolumeMultiplier(Volume);
		}
	}
}

USoundBase* URoomSoundSubsystem::Get(ERoomSound Sound)
{
	if (Sounds.Num() != int32(ERoomSound::Count))
	{
		Sounds.SetNum(int32(ERoomSound::Count));
		for (int32 I = 0; I < int32(ERoomSound::Count); ++I)
			Sounds[I] = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Room/%s.%s"), SoundNames[I], SoundNames[I]));
	}
	return Sounds[int32(Sound)];
}

void URoomSoundSubsystem::Play(const UObject* WorldContext, ERoomSound Sound, bool bAcrossTravel)
{
	URoomSoundSubsystem* Self = SubsystemOf(WorldContext);
	USoundBase* Asset = Self ? Self->Get(Sound) : nullptr;
	if (!Asset) return;
	const bool bInteract = Sound == ERoomSound::InteractTransition || Sound == ERoomSound::InteractTransitionQuick;
	const float Volume = SoundVolumes[int32(Sound)] * RoomGain(false, bInteract);
	if (bAcrossTravel) UGameplayStatics::SpawnSound2D(WorldContext, Asset, Volume, 1.f, 0.f, nullptr, true, true);
	else UGameplayStatics::PlaySound2D(WorldContext, Asset, Volume);
}

void URoomSoundSubsystem::StartAmbient(const UObject* WorldContext)
{
	URoomSoundSubsystem* Self = SubsystemOf(WorldContext);
	if (!Self || (Self->Ambient && Self->Ambient->IsPlaying())) return;
	USoundBase* Asset = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Audio/Room/%s.%s"), AmbientName, AmbientName));
	if (Asset) Self->Ambient = UGameplayStatics::SpawnSound2D(WorldContext, Asset, AmbientVolume * RoomGain(true));
}

void URoomSoundSubsystem::SetTyping(const UObject* WorldContext, bool bTyping)
{
	URoomSoundSubsystem* Self = SubsystemOf(WorldContext);
	if (!Self) return;
	UAudioComponent* C = Self->Typing;
	const bool bPlaying = C && C->IsPlaying() && !C->bIsFadingOut;
	if (bTyping == bPlaying) return;
	if (!bTyping) { C->FadeOut(0.12f, 0.f); return; }
	if (!C)
	{
		USoundBase* Asset = LoadObject<USoundBase>(nullptr, TEXT("/Game/Audio/Room/SFX_Keyboard.SFX_Keyboard"));
		if (!Asset) return;
		// UI sound: the ending pauses nothing, but keep it audible whatever the world state is
		C = UGameplayStatics::CreateSound2D(WorldContext, Asset, RoomGain(false), 1.f, 0.f, nullptr, false, false);
		if (!C) return;
		C->bIsUISound = true;
		Self->Typing = C;
	}
	C->FadeIn(0.05f, RoomGain(false));
}

void URoomSoundSubsystem::BindButton(UButton* Button, bool bConfirm)
{
	URoomSoundSubsystem* Self = SubsystemOf(Button);
	if (!Self) return;
	Button->OnHovered.AddUniqueDynamic(Self, &URoomSoundSubsystem::OnButtonHovered);
	if (bConfirm) Button->OnClicked.AddUniqueDynamic(Self, &URoomSoundSubsystem::OnButtonConfirmed);
	else Button->OnClicked.AddUniqueDynamic(Self, &URoomSoundSubsystem::OnButtonClicked);
}

void URoomSoundSubsystem::ApplySettingsVolume(const UObject* WorldContext)
{
	if (URoomSoundSubsystem* Self = SubsystemOf(WorldContext))
	{
		if (Self->Ambient) Self->Ambient->SetVolumeMultiplier(AmbientVolume * RoomGain(true));
		if (Self->Typing) Self->Typing->SetVolumeMultiplier(RoomGain(false));
		if (Self->CameraMoveAudio) Self->CameraMoveAudio->SetVolumeMultiplier(SoundVolumes[int32(ERoomSound::CameraMove)] * RoomGain(false));
		if (Self->CameraZoomAudio) Self->CameraZoomAudio->SetVolumeMultiplier(SoundVolumes[int32(ERoomSound::CameraZoom)] * RoomGain(false));
		if (UWorld* World = Self->GetWorld())
			if (APlayerController* PC = World->GetFirstPlayerController()) ApplyViewerMusicVolume(PC->GetPawn());
	}
}

void URoomSoundSubsystem::OnButtonHovered() { Play(this, ERoomSound::Hover); }
void URoomSoundSubsystem::OnButtonClicked() { Play(this, ERoomSound::Click); }
void URoomSoundSubsystem::OnButtonConfirmed() { Play(this, ERoomSound::Confirm); }

void URoomSoundSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	// Keep the title camera and the room viewer on the same saved brightness as the levels.
	if (PC && World->GetMapName().EndsWith(TEXT("Untitled")))
	{
		AActor* ViewTarget = PC->GetViewTarget();
		UCameraComponent* ViewCamera = ViewTarget ? ViewTarget->FindComponentByClass<UCameraComponent>() : nullptr;
		if (ViewCamera)
		{
			if (BrightnessCamera.Get() != ViewCamera)
			{
				BrightnessCamera = ViewCamera;
				BaseExposureBias = ViewCamera->PostProcessSettings.AutoExposureBias;
			}
			ViewCamera->PostProcessSettings.bOverride_AutoExposureBias = true;
			ViewCamera->PostProcessSettings.AutoExposureBias = BaseExposureBias + FRoomSharedSettings::Get().BrightnessExposure();
		}
	}
	APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	ApplyViewerMusicVolume(Viewer);
	const FBoolProperty* Focusing = Viewer ? FindFProperty<FBoolProperty>(Viewer->GetClass(), TEXT("IsFocusing")) : nullptr;
	if (!Focusing)
	{
		bHaveLast = false;  // not the room viewer
		if (CameraMoveAudio) CameraMoveAudio->Stop();
		if (CameraZoomAudio) CameraZoomAudio->Stop();
		MoveQuiet = ZoomQuiet = GestureStopDelay;
		MovePlayTime = ZoomPlayTime = 0.f;
		return;
	}
	const UCameraComponent* Camera = Viewer->FindComponentByClass<UCameraComponent>();
	const float Yaw = ReadFloat(Viewer, TEXT("LookYaw"));
	const float Pitch = ReadFloat(Viewer, TEXT("LookPitch"));
	const float FOV = Camera ? Camera->FieldOfView : 0.f;
	const FObjectPropertyBase* TargetProperty = FindFProperty<FObjectPropertyBase>(Viewer->GetClass(), TEXT("CurrentInteractable"));
	UObject* Target = TargetProperty ? TargetProperty->GetObjectPropertyValue_InContainer(Viewer) : nullptr;
	const bool bExploring = !Focusing->GetPropertyValue_InContainer(Viewer);
	bool bMoving = false, bZooming = false;

	if (bExploring && bHaveLast)
	{
		// A new item under the view.
		// (The computer is a target whenever nothing else is, so it does not count.)
		const FNameProperty* Entrance = Target ? FindFProperty<FNameProperty>(Target->GetClass(), TEXT("EntranceId")) : nullptr;
		const bool bComputer = Entrance && Entrance->GetPropertyValue_InContainer(Target) == URoomEndingOverlay::ComputerEntranceId;
		if (Target && Target != LastTarget.Get() && !bComputer) Play(this, ERoomSound::Discover);

		// Dragging: keep the move sound alive while the view changes; the edge sound remains one-shot.
		const bool bMouseDown = PC->IsInputKeyDown(EKeys::LeftMouseButton);
		const bool bMoved = FMath::Abs(Yaw - LastYaw) + FMath::Abs(Pitch - LastPitch) > DragMoveThreshold;
		bMoving = bMouseDown && bMoved;
		float MouseX = 0.f, MouseY = 0.f;
		PC->GetInputMouseDelta(MouseX, MouseY);
		if (!bMouseDown) bEdgeLatched = false;
		else
		{
			if (bMoved) bEdgeLatched = false;
			else if (FMath::Abs(MouseX) + FMath::Abs(MouseY) > EdgeMouseThreshold && !bEdgeLatched)
			{
				Play(this, ERoomSound::CameraEdge);
				bEdgeLatched = true;
			}
		}

		bZooming = FMath::Abs(FOV - LastFOV) > ZoomFOVThreshold && !bMouseDown;
	}
	// Create non-auto-destroying components so the two gestures can stop their own clips.
	// Restart a short clip while the gesture (including its 0.5-second tail) is still active.
	const auto UpdateGesture = [this, DeltaTime](TObjectPtr<UAudioComponent>& Component, float& Quiet,
		float& PlayTime, bool bActive, ERoomSound Sound)
	{
		if (bActive)
		{
			if (Quiet >= GestureStopDelay) PlayTime = 0.f;
			Quiet = 0.f;
			if (!Component)
			{
				if (USoundBase* Asset = Get(Sound))
					Component = UGameplayStatics::CreateSound2D(this, Asset,
						SoundVolumes[int32(Sound)] * RoomGain(false), 1.f, 0.f, nullptr, false, false);
			}
		}
		else Quiet = FMath::Min(GestureStopDelay, Quiet + FMath::Max(0.f, DeltaTime));
		if (!bActive && PlayTime <= 0.f) return;
		if (!Component) return;
		PlayTime = FMath::Min(GestureMinPlayTime, PlayTime + FMath::Max(0.f, DeltaTime));
		if (Quiet >= GestureStopDelay && PlayTime >= GestureMinPlayTime)
		{
			if (Component->IsPlaying()) Component->Stop();
			PlayTime = 0.f;
		}
		else if (!Component->IsPlaying()) Component->Play();
	};
	UpdateGesture(CameraMoveAudio, MoveQuiet, MovePlayTime, bMoving, ERoomSound::CameraMove);
	UpdateGesture(CameraZoomAudio, ZoomQuiet, ZoomPlayTime, bZooming, ERoomSound::CameraZoom);
	LastTarget = Target;
	LastYaw = Yaw;
	LastPitch = Pitch;
	LastFOV = FOV;
	bHaveLast = true;
}
