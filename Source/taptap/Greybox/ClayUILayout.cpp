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

void FClayUILayout::OverrideCompleteArt(const FString& Art)
{
	GLayout.CompleteArt = Art;
}

void FClayUILayout::Reload(const FString& RelPath)
{
	GLoaded = true;
	GLayout = FClayUILayout();

	FString Text;
	const FString Path = FPaths::ProjectContentDir() / RelPath;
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
	ReadRect(*Root, TEXT("enterKey"), L.EnterKey);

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
	auto ReadRects = [](const FJsonObject& O, const TCHAR* Key, TArray<FBox2D>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.TryGetArrayField(Key, A))
		{
			for (const TSharedPtr<FJsonValue>& V : *A)
			{
				FBox2D Box;
				if (ReadRect(V->AsArray(), Box))
				{
					Out.Add(Box);
				}
			}
		}
	};
	auto ReadColor = [](const FJsonObject& O, const TCHAR* Key, FLinearColor& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.TryGetArrayField(Key, A) && A->Num() >= 3)
		{
			Out = FLinearColor((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber(), A->Num() > 3 ? (*A)[3]->AsNumber() : 1.0);
		}
	};
	if (Root->TryGetObjectField(TEXT("pause"), Obj))
	{
		ReadRect(**Obj, TEXT("menu"), L.PauseMenu);
		ReadRects(**Obj, TEXT("menuRows"), L.PauseRows);
		ReadColor(**Obj, TEXT("mask"), L.PauseMask);
		ReadRect(**Obj, TEXT("confirm"), L.Confirm);
		ReadRect(**Obj, TEXT("confirmOk"), L.ConfirmOk);
		ReadRect(**Obj, TEXT("confirmCancel"), L.ConfirmCancel);
		ReadRect(**Obj, TEXT("confirmQuestion"), L.ConfirmQuestion);
	}
	if (Root->TryGetObjectField(TEXT("settings"), Obj))
	{
		ReadRect(**Obj, TEXT("panel"), L.Settings);
		const TSharedPtr<FJsonObject>* Rows = nullptr;
		if ((*Obj)->TryGetObjectField(TEXT("rows"), Rows))
		{
			for (const TCHAR* Name : { TEXT("master"), TEXT("music"), TEXT("sfx"), TEXT("interact"), TEXT("brightness"), TEXT("quality"), TEXT("fullscreen"), TEXT("reset"), TEXT("back") })
			{
				FBox2D Box(ForceInit);
				ReadRect(**Rows, Name, Box);
				L.SettingsRows.Add(Box);
			}
		}
		ReadRects(**Obj, TEXT("sliders"), L.Sliders);
		if ((*Obj)->TryGetArrayField(TEXT("trackFill"), Arr))
		{
			L.TrackFill = ReadVec4(*Arr);
		}
		ReadColor(**Obj, TEXT("trackEmpty"), L.TrackEmpty);
		if ((*Obj)->TryGetArrayField(TEXT("knobSize"), Arr) && Arr->Num() == 2)
		{
			L.KnobSize = FVector2D((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber());
		}
		ReadRect(**Obj, TEXT("qualityText"), L.QualityText);
		ReadRect(**Obj, TEXT("qualityLeft"), L.QualityLeft);
		ReadRect(**Obj, TEXT("qualityRight"), L.QualityRight);
		ReadRect(**Obj, TEXT("radioYes"), L.RadioYes);
		ReadRect(**Obj, TEXT("radioNo"), L.RadioNo);
	}
	if (Root->TryGetObjectField(TEXT("complete"), Obj))
	{
		ReadRect(**Obj, TEXT("panel"), L.Complete);
		ReadRect(**Obj, TEXT("button"), L.CompleteButton);
		ReadColor(**Obj, TEXT("mask"), L.CompleteMask);
		(*Obj)->TryGetStringField(TEXT("art"), L.CompleteArt);
	}
	L.bValid = L.CellSlots.Num() > 0;
}
