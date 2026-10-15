#include "TaptapGameInstance.h"
#include "Top/TopGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

UTaptapGameInstance* UTaptapGameInstance::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? Cast<UTaptapGameInstance>(World->GetGameInstance()) : nullptr;
}

bool UTaptapGameInstance::ReturnToBedroom(const FGreyboxLevelResult& Result)
{
	UE_LOG(LogTemp, Display, TEXT("[Flow] 返回卧室：关卡 %d，完成目标 %d / %d（%.0f%%）"), Result.LevelIndex, Result.GoalsDone, Result.GoalsTotal, Result.Percent());
	const bool bHandled = OnReturnToBedroom.IsBound();
	OnReturnToBedroom.Broadcast(Result);
	return bHandled;
}

int32 UTaptapGameInstance::ResolveLevelIndex(const FString& Options, int32 Default)
{
	if (UGameplayStatics::HasOption(Options, TEXT("GreyboxLevel")))
	{
		return UGameplayStatics::GetIntOption(Options, TEXT("GreyboxLevel"), Default);
	}
	int32 LevelIndex = Default;
	FParse::Value(FCommandLine::Get(), TEXT("GreyboxLevel="), LevelIndex);
	return LevelIndex;
}

void UTaptapGameInstance::OpenGreyboxLevel(const UObject* WorldContext, int32 Level)
{
	// 所有关卡都在同一张空场景里由代码生成；带上选项重新打开它，GameMode 会按关卡号重新选
	UGameplayStatics::OpenLevel(WorldContext, FName(TEXT("/Engine/Maps/Entry")), true, FString::Printf(TEXT("GreyboxLevel=%d"), Level));
}

TSubclassOf<AGameModeBase> UTaptapGameInstance::OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const
{
	if (ResolveLevelIndex(Options, 1) == TopLevelIndex)
	{
		return ATopGameMode::StaticClass();
	}
	return Super::OverrideGameModeClass(GameModeClass, MapName, Options, Portal);
}
