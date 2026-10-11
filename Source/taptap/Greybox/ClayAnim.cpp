#include "Greybox/ClayAnim.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	FClayAnimSet GAnimSet;
	bool GLoaded = false;

	TSharedPtr<FJsonObject> LoadJson(const FString& RelPath)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		const FString Path = FPaths::ProjectContentDir() / RelPath;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root))
		{
			UE_LOG(LogTemp, Warning, TEXT("[Anim] 读取 %s 失败"), *Path);
			return nullptr;
		}
		return Root;
	}

	FIntPoint ReadRange(const FJsonObject& Obj, const TCHAR* Key, FIntPoint Default)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Obj.TryGetArrayField(Key, Arr) && Arr->Num() == 2)
		{
			return FIntPoint((int32)(*Arr)[0]->AsNumber(), (int32)(*Arr)[1]->AsNumber());
		}
		return Default;
	}
}

const FClayAnimSet& FClayAnimSet::Get()
{
	if (!GLoaded)
	{
		Reload();
	}
	return GAnimSet;
}

void FClayAnimSet::Reload()
{
	GLoaded = true;
	GAnimSet = FClayAnimSet();
	FClayAnimSet& S = GAnimSet;

	if (const TSharedPtr<FJsonObject> Layout = LoadJson(TEXT("Art/AnimLayout.json")))
	{
		const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
		if (Layout->TryGetArrayField(TEXT("frameSize"), Size) && Size->Num() == 2)
		{
			S.FrameSize = FVector2D((*Size)[0]->AsNumber(), (*Size)[1]->AsNumber());
		}
		const TSharedPtr<FJsonObject>* Clips = nullptr;
		if (Layout->TryGetObjectField(TEXT("clips"), Clips))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Clips)->Values)
			{
				const TSharedPtr<FJsonObject>* ClipJson = nullptr;
				if (Pair.Value->TryGetObject(ClipJson))
				{
					FClayAnimClip Clip;
					(*ClipJson)->TryGetStringField(TEXT("key"), Clip.Key);
					(*ClipJson)->TryGetNumberField(TEXT("frames"), Clip.Frames);
					if (!Clip.Key.IsEmpty() && Clip.Frames > 0)
					{
						S.Clips.Add(Pair.Key, Clip);
					}
				}
			}
		}
	}

	if (const TSharedPtr<FJsonObject> Config = LoadJson(TEXT("Art/AnimConfig.json")))
	{
		const TSharedPtr<FJsonObject>* Fps = nullptr;
		if (Config->TryGetObjectField(TEXT("fps"), Fps))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Fps)->Values)
			{
				S.Fps.Add(Pair.Key, (float)Pair.Value->AsNumber());
			}
		}
		const TSharedPtr<FJsonObject>* Jump = nullptr;
		if (Config->TryGetObjectField(TEXT("jumpPhases"), Jump))
		{
			S.JumpTakeoff = ReadRange(**Jump, TEXT("takeoff"), S.JumpTakeoff);
			S.JumpFall = ReadRange(**Jump, TEXT("fall"), S.JumpFall);
			S.JumpLand = ReadRange(**Jump, TEXT("land"), S.JumpLand);
			(*Jump)->TryGetNumberField(TEXT("rise"), S.JumpRise);
			(*Jump)->TryGetNumberField(TEXT("apex"), S.JumpApex);
		}
		double V;
		if (Config->TryGetNumberField(TEXT("riseSpeed"), V)) { S.RiseSpeed = V; }
		if (Config->TryGetNumberField(TEXT("feetOffset"), V)) { S.FeetOffset = V; }
		if (Config->TryGetNumberField(TEXT("scale"), V)) { S.Scale = V; }
	}
	S.bValid = S.Clips.Num() > 0;
}

const FClayAnimClip* FClayAnimSet::Find(int32 State, const TCHAR* Action) const
{
	return Clips.Find(FString::Printf(TEXT("S%d.%s"), State, Action));
}

float FClayAnimSet::GetFps(const TCHAR* Name, float Default) const
{
	const float* V = Fps.Find(Name);
	return V && *V > 0.f ? *V : Default;
}

int32 FClayAnimSet::MapJumpFrame(int32 TemplateIndex, int32 Frames)
{
	if (Frames <= 1)
	{
		return 0;
	}
	return FMath::Clamp(FMath::RoundToInt(TemplateIndex * (Frames - 1) / 11.f), 0, Frames - 1);
}
