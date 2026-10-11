#include "Greybox/ClayUILayout.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	FClayUILayout GLayout;
	bool GLoaded = false;

	bool ReadRect(const TArray<TSharedPtr<FJsonValue>>& Arr, FBox2D& Out)
	{
		if (Arr.Num() != 4)
		{
			return false;
		}
		Out = FBox2D(FVector2D(Arr[0]->AsNumber(), Arr[1]->AsNumber()), FVector2D(Arr[2]->AsNumber(), Arr[3]->AsNumber()));
		return true;
	}

	bool ReadRect(const FJsonObject& Obj, const TCHAR* Key, FBox2D& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		return Obj.TryGetArrayField(Key, Arr) && ReadRect(*Arr, Out);
	}

	FVector4f ReadVec4(const TArray<TSharedPtr<FJsonValue>>& Arr)
	{
		return Arr.Num() == 4 ? FVector4f(Arr[0]->AsNumber(), Arr[1]->AsNumber(), Arr[2]->AsNumber(), Arr[3]->AsNumber()) : FVector4f(0.f);
	}
}

const FClayUILayout& FClayUILayout::Get()
{
	if (!GLoaded)
	{
		Reload();
	}
	return GLayout;
}

void FClayUILayout::Reload()
{
	GLoaded = true;
	GLayout = FClayUILayout();

	FString Text;
	const FString Path = FPaths::ProjectContentDir() / TEXT("Art/UILayout.json");
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[UI] 读取 %s 失败，HUD 使用灰盒样式"), *Path);
		return;
	}
	FClayUILayout& L = GLayout;

	ReadRect(*Root, TEXT("topBar"), L.TopBar);
	ReadRect(*Root, TEXT("menuButton"), L.MenuButton);
	ReadRect(*Root, TEXT("keyHints"), L.KeyHints);
	ReadRect(*Root, TEXT("bodyLabel"), L.BodyLabel);
	ReadRect(*Root, TEXT("bodyIcon"), L.BodyIcon);
	ReadRect(*Root, TEXT("countBox"), L.CountBox);
	ReadRect(*Root, TEXT("missionPanel"), L.MissionPanel);
	ReadRect(*Root, TEXT("missionIcons"), L.MissionIcons);
	ReadRect(*Root, TEXT("missionTitle"), L.MissionTitle);

	const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
	if (Root->TryGetArrayField(TEXT("cellSlots"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			FBox2D Box;
			if (ReadRect(V->AsArray(), Box))
			{
				L.CellSlots.Add(Box);
			}
		}
	}
	if (Root->TryGetArrayField(TEXT("missionChecks"), Arr))
	{
		for (const TSharedPtr<FJsonValue>& V : *Arr)
		{
			FBox2D Box;
			if (ReadRect(V->AsArray(), Box))
			{
				L.MissionChecks.Add(Box);
			}
		}
	}
	const TSharedPtr<FJsonObject>* Obj = nullptr;
	if (Root->TryGetObjectField(TEXT("missionText"), Obj))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Obj)->Values)
		{
			FBox2D Box;
			if (ReadRect(Pair.Value->AsArray(), Box))
			{
				L.MissionText.Add(Pair.Key, Box);
			}
		}
	}
	if (Root->TryGetObjectField(TEXT("wheel"), Obj))
	{
		const TArray<TSharedPtr<FJsonValue>>* Normal = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Selected = nullptr;
		if ((*Obj)->TryGetArrayField(TEXT("normal"), Normal) && (*Obj)->TryGetArrayField(TEXT("selected"), Selected))
		{
			for (int32 i = 0; i < FMath::Min(Normal->Num(), Selected->Num()); ++i)
			{
				FWheelCell Cell;
				Cell.Normal = ReadVec4((*Normal)[i]->AsArray());
				Cell.Selected = ReadVec4((*Selected)[i]->AsArray());
				L.Wheel.Add(Cell);
			}
		}
	}
	if (Root->TryGetObjectField(TEXT("noteBook"), Obj))
	{
		if ((*Obj)->TryGetArrayField(TEXT("slice"), Arr))
		{
			L.NoteBookSlice = ReadVec4(*Arr);
		}
		if ((*Obj)->TryGetArrayField(TEXT("titleOffset"), Arr) && Arr->Num() == 2)
		{
			L.NoteBookTitleOffset = FVector2D((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber());
		}
	}
	L.bValid = L.CellSlots.Num() > 0;
}
