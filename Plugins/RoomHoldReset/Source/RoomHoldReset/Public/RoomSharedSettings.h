#pragma once

#include "CoreMinimal.h"

/** Settings shared by the room, title screen and every playable level. */
struct ROOMHOLDRESET_API FRoomSharedSettings
{
	float MasterVolume = 1.f;
	float MusicVolume = 1.f;
	float SfxVolume = 1.f;
	float InteractVolume = 1.f;
	float Brightness = 0.5f;

	static FRoomSharedSettings& Get();
	void Load();
	void Save() const;
	void ResetToDefaults();
	float GetSlider(int32 Index) const;
	void SetSlider(int32 Index, float Value);
	float BrightnessExposure() const { return (Brightness - 0.5f) * 2.f; }
	static int32 GetQuality();
	static void SetQuality(int32 Quality);
	static const TCHAR* QualityName(int32 Quality);
	static bool IsFullscreen();
	static void SetFullscreen(bool bFullscreen);
};
