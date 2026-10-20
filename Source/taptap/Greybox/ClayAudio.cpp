#include "Greybox/ClayAudio.h"
#include "Greybox/ClaySettings.h"
#include "Components/AudioComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	struct FSoundEntry
	{
		FString Asset;
		float Volume = 1.f;
		bool bLoop = false;
		TStrongObjectPtr<USoundBase> Sound; // 第一次用到时加载，之后一直留着
		bool bTried = false;
		double LastPlay = -100.0;
	};

	TMap<FString, FSoundEntry>& Entries()
	{
		static TMap<FString, FSoundEntry> Map;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			bLoaded = true;
			FString Text;
			TSharedPtr<FJsonObject> Root;
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Greybox/SoundManifest.json")))
				&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid() && Root->TryGetArrayField(TEXT("sounds"), Arr))
			{
				for (const TSharedPtr<FJsonValue>& V : *Arr)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					FString Key;
					if (!O.IsValid() || !O->TryGetStringField(TEXT("key"), Key))
					{
						continue;
					}
					FSoundEntry& E = Map.Add(Key);
					O->TryGetStringField(TEXT("asset"), E.Asset);
					double Vol = 1.0;
					O->TryGetNumberField(TEXT("volume"), Vol);
					E.Volume = (float)Vol;
					O->TryGetBoolField(TEXT("loop"), E.bLoop);
				}
			}
			UE_LOG(LogTemp, Display, TEXT("[Audio] 音效清单：%d 个"), Map.Num());
		}
		return Map;
	}

	FSoundEntry* Find(const TCHAR* Key)
	{
		FSoundEntry* E = Entries().Find(Key);
		if (E && !E->bTried)
		{
			E->bTried = true;
			// 资源路径 /Game/Audio/Sfx/S_X → 对象路径 /Game/Audio/Sfx/S_X.S_X
			FString Name;
			E->Asset.Split(TEXT("/"), nullptr, &Name, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
			E->Sound.Reset(LoadObject<USoundBase>(nullptr, *(E->Asset + TEXT(".") + Name)));
			if (!E->Sound.IsValid())
			{
				UE_LOG(LogTemp, Warning, TEXT("[Audio] 加载不到 %s（%s）"), Key, *E->Asset);
			}
		}
		return E && E->Sound.IsValid() ? E : nullptr;
	}

	UWorld* AudioWorld(const UObject* WorldContext)
	{
		UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
		return World && World->GetAudioDeviceRaw() ? World : nullptr;
	}

	float SfxGain() { const FClaySettings& S = FClaySettings::Get(); return S.MasterVolume * S.SfxVolume; }
	float MusicGain() { const FClaySettings& S = FClaySettings::Get(); return S.MasterVolume * S.MusicVolume; }

	TWeakObjectPtr<UAudioComponent> MusicComp;
	FString MusicKey;

	// 进关时一次性加载全部音效并预读开头：以前第一次播放（比如拿到奖励）才同步加载，会卡住流式播放的背景音乐
	void PreloadAll()
	{
		static bool bDone = false;
		if (bDone)
		{
			return;
		}
		bDone = true;
		TArray<FString> Keys;
		Entries().GetKeys(Keys);
		for (const FString& Key : Keys)
		{
			if (FSoundEntry* E = Find(*Key))
			{
				UGameplayStatics::PrimeSound(E->Sound.Get());
			}
		}
	}
}

bool ClayAudio::Has(const TCHAR* Key)
{
	return Find(Key) != nullptr;
}

void ClayAudio::Play(const UObject* WorldContext, const TCHAR* Key, float Volume, float Pitch, float MinGap)
{
	UWorld* World = AudioWorld(WorldContext);
	FSoundEntry* E = World ? Find(Key) : nullptr;
	if (!E)
	{
		return;
	}
	const double Now = World->GetRealTimeSeconds();
	if (Now >= E->LastPlay && Now - E->LastPlay < MinGap)
	{
		return;
	}
	E->LastPlay = Now;
	const float Gain = FMath::Clamp(Volume, 0.f, 2.f) * E->Volume * SfxGain();
	if (Gain > 0.01f)
	{
		UGameplayStatics::PlaySound2D(World, E->Sound.Get(), Gain, Pitch);
	}
}

void ClayAudio::SetLoop(const UObject* WorldContext, TWeakObjectPtr<UAudioComponent>& Loop, const TCHAR* Key, bool bOn, float Volume, bool bMusic)
{
	UAudioComponent* C = Loop.Get();
	const float Gain = bMusic ? MusicGain() : SfxGain();
	if (!bOn)
	{
		if (C && C->IsPlaying() && !C->bIsFadingOut)
		{
			C->FadeOut(0.25f, 0.f);
		}
		return;
	}
	UWorld* World = AudioWorld(WorldContext);
	FSoundEntry* E = World ? Find(Key) : nullptr;
	if (!E)
	{
		return;
	}
	if (C && C->IsPlaying() && !C->bIsFadingOut)
	{
		C->SetVolumeMultiplier(FMath::Max(Volume * E->Volume * Gain, 0.001f));
		return;
	}
	if (!C)
	{
		// 挂在调用方的物件上（物件销毁时一起停掉，比如重置关卡时的角色）；停了以后下次接着用同一个组件
		if (AActor* Owner = Cast<AActor>(const_cast<UObject*>(WorldContext)))
		{
			C = NewObject<UAudioComponent>(Owner);
			C->bAutoActivate = false;
			C->bAllowSpatialization = false;
			C->bAutoDestroy = false;
			C->SetSound(E->Sound.Get());
			C->RegisterComponent();
		}
		else
		{
			C = UGameplayStatics::CreateSound2D(World, E->Sound.Get(), 1.f, 1.f, 0.f, nullptr, false, false);
		}
		Loop = C;
	}
	if (C)
	{
		C->SetVolumeMultiplier(FMath::Max(Volume * E->Volume * Gain, 0.001f));
		C->FadeIn(bMusic ? 0.6f : 0.15f, 1.f);
	}
}

void ClayAudio::PlayMusic(const UObject* WorldContext, const TCHAR* Key)
{
	PreloadAll();
	const FString NewKey = Key ? Key : TEXT("");
	UAudioComponent* C = MusicComp.Get();
	if (C && C->IsPlaying() && NewKey == MusicKey)
	{
		return;
	}
	if (C)
	{
		C->FadeOut(0.6f, 0.f);
		MusicComp = nullptr;
	}
	MusicKey = NewKey;
	UWorld* World = AudioWorld(WorldContext);
	FSoundEntry* E = (World && !NewKey.IsEmpty()) ? Find(*NewKey) : nullptr;
	if (!E)
	{
		return;
	}
	C = UGameplayStatics::CreateSound2D(World, E->Sound.Get(), 1.f, 1.f, 0.f, nullptr, false, true);
	if (C)
	{
		C->bIsUISound = true; // 打开暂停菜单时音乐不停
		C->bOverridePriority = true; // 音效多的时候也不让背景音乐被挤掉
		C->Priority = 100.f;
		C->SetVolumeMultiplier(FMath::Max(E->Volume * MusicGain(), 0.001f));
		C->FadeIn(1.0f, 1.f);
		MusicComp = C;
		UE_LOG(LogTemp, Display, TEXT("[Audio] 背景音乐 %s"), *NewKey);
	}
}

void ClayAudio::ApplyVolumes()
{
	if (UAudioComponent* C = MusicComp.Get())
	{
		if (FSoundEntry* E = Find(*MusicKey))
		{
			C->SetVolumeMultiplier(FMath::Max(E->Volume * MusicGain(), 0.001f));
		}
	}
}
