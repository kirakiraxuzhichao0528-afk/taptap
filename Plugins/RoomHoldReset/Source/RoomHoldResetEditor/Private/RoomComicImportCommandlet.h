#pragma once
#include "Commandlets/Commandlet.h"
#include "RoomComicImportCommandlet.generated.h"

/** The same import operation as the editor menu, usable without opening the UI. */
UCLASS()
class URoomComicImportCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    URoomComicImportCommandlet();
    virtual int32 Main(const FString& Params) override;
};
