#pragma once
#include "Blueprint/UserWidget.h"
#include "GameFramework/Actor.h"
#include "RoomItemDialogue.h"
#include "RoomDialogueTestWidgets.generated.h"

UCLASS(Transient, NotBlueprintable)
class URoomDialogueTestChoice : public UUserWidget
{
    GENERATED_BODY()
public:
    virtual bool Initialize() override;
};

UCLASS(Transient, NotBlueprintable)
class URoomDialogueTestFocus : public UUserWidget
{
    GENERATED_BODY()
public:
    UPROPERTY() TSubclassOf<UUserWidget> ChoiceButtonClass;
    virtual bool Initialize() override;
};

UCLASS(Transient, NotBlueprintable)
class ARoomDialogueTestItem : public AActor
{
    GENERATED_BODY()
public:
    UPROPERTY() TArray<FText> DialogueLines;
    UPROPERTY() TArray<FText> RepeatDialogueLines;
    UPROPERTY() FName EntranceId;
    UPROPERTY() TObjectPtr<URoomComicSequence> ComicSequence;
    UPROPERTY() TArray<FRoomItemDialogueOption> FirstDialogueOptions;
    UPROPERTY() TArray<FRoomItemDialogueOption> RepeatDialogueOptions;
    UPROPERTY() bool HasTriggeredBefore = false;
    int32 ReturnCompletionCount = 0;
    UFUNCTION(CallInEditor) void OnReturnFinished(int32 Linkage) { ++ReturnCompletionCount; }
};
