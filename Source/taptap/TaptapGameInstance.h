// 游戏实例：按选关参数换 GameMode。-GreyboxLevel=3 → 陀螺关（ATopGameMode），其余 → 2D 关卡（AClayGameMode）。
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "TaptapGameInstance.generated.h"

UCLASS()
class TAPTAP_API UTaptapGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual TSubclassOf<AGameModeBase> OverrideGameModeClass(TSubclassOf<AGameModeBase> GameModeClass, const FString& MapName, const FString& Options, const FString& Portal) const override;
};
