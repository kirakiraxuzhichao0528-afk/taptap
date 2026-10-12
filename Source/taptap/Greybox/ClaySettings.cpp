#include "Greybox/ClaySettings.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Misc/ConfigCacheIni.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SWindow.h"

namespace
{
	const TCHAR* Section = TEXT("ClaySettings");
	const TCHAR* SliderKeys[5] = { TEXT("MasterVolume"), TEXT("MusicVolume"), TEXT("SfxVolume"), TEXT("InteractVolume"), TEXT("Brightness") };

	UGameUserSettings* UserSettings()
	{
		return GEngine ? GEngine->GetGameUserSettings() : nullptr;
	}
}

FClaySettings& FClaySettings::Get()
{
	static FClaySettings Instance;
	static bool bLoaded = false;
	if (!bLoaded)
	{
		bLoaded = true;
		Instance.Load();
	}
	return Instance;
}

void FClaySettings::Load()
{
	if (!GConfig)
	{
		return;
	}
	for (int32 i = 0; i < 5; ++i)
	{
		float V = GetSlider(i);
		if (GConfig->GetFloat(Section, SliderKeys[i], V, GGameUserSettingsIni))
		{
			SetSlider(i, V);
		}
	}
}

void FClaySettings::Save() const
{
	if (!GConfig)
	{
		return;
	}
	for (int32 i = 0; i < 5; ++i)
	{
		GConfig->SetFloat(Section, SliderKeys[i], GetSlider(i), GGameUserSettingsIni);
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}

void FClaySettings::ResetToDefaults()
{
	*this = FClaySettings();
	Save();
	SetQuality(1);
	SetFullscreen(false);
}

float FClaySettings::GetSlider(int32 Index) const
{
	switch (Index)
	{
	case 0: return MasterVolume;
	case 1: return MusicVolume;
	case 2: return SfxVolume;
	case 3: return InteractVolume;
	default: return Brightness;
	}
}

void FClaySettings::SetSlider(int32 Index, float Value)
{
	Value = FMath::Clamp(Value, 0.f, 1.f);
	switch (Index)
	{
	case 0: MasterVolume = Value; break;
	case 1: MusicVolume = Value; break;
	case 2: SfxVolume = Value; break;
	case 3: InteractVolume = Value; break;
	default: Brightness = Value; break;
	}
}

int32 FClaySettings::GetQuality()
{
	const UGameUserSettings* S = UserSettings();
	const int32 Level = S ? S->GetOverallScalabilityLevel() : 3;
	// 自定义（-1）或最高（3 以上）都算「高」
	return Level < 0 ? 2 : FMath::Clamp(Level - 1, 0, 2);
}

void FClaySettings::SetQuality(int32 Quality)
{
	if (UGameUserSettings* S = UserSettings())
	{
		S->SetOverallScalabilityLevel(FMath::Clamp(Quality, 0, 2) + 1);
		S->ApplySettings(false);
		S->SaveSettings();
	}
}

const TCHAR* FClaySettings::QualityName(int32 Quality)
{
	static const TCHAR* Names[3] = { TEXT("低"), TEXT("中"), TEXT("高") };
	return Names[FMath::Clamp(Quality, 0, 2)];
}

bool FClaySettings::IsFullscreen()
{
	// 以实际窗口为准（命令行 -windowed 等会让保存的设置和实际不一致）
	if (GEngine && GEngine->GameViewport)
	{
		if (const TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow())
		{
			return Window->GetWindowMode() != EWindowMode::Windowed;
		}
	}
	const UGameUserSettings* S = UserSettings();
	return S && S->GetFullscreenMode() != EWindowMode::Windowed;
}

void FClaySettings::SetFullscreen(bool bFullscreen)
{
	if (UGameUserSettings* S = UserSettings())
	{
		S->SetFullscreenMode(bFullscreen ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		S->ApplySettings(false);
		S->SaveSettings();
	}
}
