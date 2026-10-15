#include "Greybox/ClayLevelArt.h"
#include "Greybox/ClayTuning.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	TMap<FString, float> GMetrics;
	bool GLoaded = false;
}

void FClayLevelArt::Reload(const FString& RelPath)
{
	GLoaded = true;
	GMetrics.Reset();

	FString Text;
	const FString Path = FPaths::ProjectContentDir() / RelPath;
	TSharedPtr<FJsonObject> Root;
	const TSharedPtr<FJsonObject>* Metrics = nullptr;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid()
		|| !Root->TryGetObjectField(TEXT("metrics"), Metrics))
	{
		UE_LOG(LogTemp, Warning, TEXT("[LevelArt] 读取 %s 失败，物件使用灰盒尺寸"), *Path);
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Metrics)->Values)
	{
		double V;
		if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(V))
		{
			GMetrics.Add(Pair.Key, (float)V);
		}
	}
}

void FClayLevelArt::Override(const FString& Key, float Value)
{
	if (!GLoaded)
	{
		Reload();
	}
	GMetrics.Add(Key, Value);
}

float FClayLevelArt::GetRaw(const TCHAR* Key, float Default)
{
	if (!GLoaded)
	{
		Reload();
	}
	const float* V = GMetrics.Find(Key);
	return V ? *V : Default;
}

float FClayLevelArt::Get(const TCHAR* Key, float Default)
{
	if (!GLoaded)
	{
		Reload();
	}
	const float* V = GMetrics.Find(Key);
	if (!V)
	{
		return Default;
	}
	const FClayTuning& T = FClayTuning::Get();
	const bool bClay = FCString::Strncmp(Key, TEXT("Clay"), 4) == 0;
	return *V * (bClay ? T.ClayScale : T.ObjectScale);
}

FVector2D FClayLevelArt::Size(const TCHAR* Name, const FVector2D& Default)
{
	return FVector2D(Get(*FString::Printf(TEXT("%s.W"), Name), Default.X), Get(*FString::Printf(TEXT("%s.H"), Name), Default.Y));
}

FVector2D FClayLevelArt::SizeRaw(const TCHAR* Name, const FVector2D& Default)
{
	return FVector2D(GetRaw(*FString::Printf(TEXT("%s.W"), Name), Default.X), GetRaw(*FString::Printf(TEXT("%s.H"), Name), Default.Y));
}
