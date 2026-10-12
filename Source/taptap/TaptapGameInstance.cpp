#include "TaptapGameInstance.h"
#include "Top/TopGameMode.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

TSubclassOf<AGameModeBase> UTaptapGameInstance::OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const
{
	int32 LevelIndex = 1;
	FParse::Value(FCommandLine::Get(), TEXT("GreyboxLevel="), LevelIndex);
	if (LevelIndex == 3)
	{
		return ATopGameMode::StaticClass();
	}
	return Super::OverrideGameModeClass(GameModeClass, MapName, Options, Portal);
}
