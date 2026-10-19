#include "RoomItemGlow.h"

#include "Components/PrimitiveComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/TextBlock.h"
#include "Blueprint/UserWidget.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "RoomItemDialogue.h"
#include "RoomLevelProgress.h"
#include "RoomEnding.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

namespace
{
	TAutoConsoleVariable<int32> CVarRoomItemOutline(
		TEXT("room.ItemOutline"), 0,
		TEXT("Entrance item outlines: 0 disables outline post-processing, Custom Depth and item scans (default); 1 enables them."),
		ECVF_Default);
	const TCHAR* OutlineMaterialPath = TEXT("/Game/Materials/M_ItemOutline.M_ItemOutline");
	constexpr float RescanInterval = 2.f;

	FName ReadEntranceId(const AActor* Actor)
	{
		const FNameProperty* Property = FindFProperty<FNameProperty>(Actor->GetClass(), TEXT("EntranceId"));
		return Property ? Property->GetPropertyValue_InContainer(Actor) : NAME_None;
	}

	void SetActorGlow(AActor* Actor, bool bGlow)
	{
		TInlineComponentArray<UPrimitiveComponent*> Primitives;
		Actor->GetComponents(Primitives);
		for (UPrimitiveComponent* Primitive : Primitives)
		{
			// The "E" prompt is a widget component; outlining it would frame the prompt card.
			if (!Primitive || Primitive->IsA<UWidgetComponent>()) continue;
			if (Primitive->bRenderCustomDepth != bGlow) Primitive->SetRenderCustomDepth(bGlow);
		}
	}

	void SetGlow(AActor* Item, bool bGlow)
	{
		SetActorGlow(Item, bGlow);
		// BP_InteractableItem has no mesh of its own: the visible model is the level actor in ItemActor.
		if (const FObjectPropertyBase* Property = FindFProperty<FObjectPropertyBase>(Item->GetClass(), TEXT("ItemActor")))
			if (AActor* Model = Cast<AActor>(Property->GetObjectPropertyValue_InContainer(Item)))
				if (Model != Item) SetActorGlow(Model, bGlow);
		TArray<AActor*> Attached;
		Item->GetAttachedActors(Attached, true, true);
		for (AActor* Child : Attached) if (Child) SetActorGlow(Child, bGlow);
	}
}

void URoomItemGlowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PostTickHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &URoomItemGlowSubsystem::KeepComputerPrompt);
}

void URoomItemGlowSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldPostActorTick.Remove(PostTickHandle);
	Super::Deinitialize();
}

void URoomItemGlowSubsystem::KeepComputerPrompt(UWorld* World, ELevelTick, float DeltaTime)
{
	// After every actor tick (BP_RoomViewer has just hidden the prompts it does not aim at).
	if (World != GetWorld() || !World->HasBegunPlay()) return;
	ComputerScanTimer -= DeltaTime;
	if (ComputerScanTimer <= 0.f)
	{
		ComputerScanTimer = RescanInterval;
		Computers.Reset();
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			// Every item's prompt card shows the item's own Interaction Text (the card's TXT_Action is a fixed default).
			if (const FTextProperty* TextProperty = FindFProperty<FTextProperty>(It->GetClass(), TEXT("InteractionText")))
			{
				const FText& Action = TextProperty->GetPropertyValue_InContainer(*It);
				TInlineComponentArray<UWidgetComponent*> Prompts;
				It->GetComponents(Prompts);
				for (UWidgetComponent* Prompt : Prompts)
					if (UUserWidget* Card = Prompt ? Prompt->GetUserWidgetObject() : nullptr)
						if (UTextBlock* Label = Cast<UTextBlock>(Card->GetWidgetFromName(TEXT("TXT_Action"))))
							if (!Action.IsEmpty() && !Label->GetText().EqualTo(Action)) Label->SetText(Action);
			}
			if (ReadEntranceId(*It) == URoomEndingOverlay::ComputerEntranceId)
			{
				Computers.Add(*It);
				// No aim limits set on the computer (all 0): usable from any view, so the menu is always reachable.
				const TCHAR* Limits[][2] = { { TEXT("MinPitch"), TEXT("-90") }, { TEXT("MaxPitch"), TEXT("90") },
					{ TEXT("MinYaw"), TEXT("-180") }, { TEXT("MaxYaw"), TEXT("180") }, { TEXT("MaxInteractFOV"), TEXT("180") } };
				bool bAllZero = true;
				for (const auto& Limit : Limits)
					if (const FNumericProperty* P = FindFProperty<FNumericProperty>(It->GetClass(), Limit[0]))
						bAllZero &= P->GetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(*It)) == 0.0;
				if (bAllZero)
					for (const auto& Limit : Limits)
						if (const FNumericProperty* P = FindFProperty<FNumericProperty>(It->GetClass(), Limit[0]))
							P->SetFloatingPointPropertyValue(P->ContainerPtrToValuePtr<void>(*It), FCString::Atod(Limit[1]));
			}
		}
	}
	if (Computers.IsEmpty()) return;
	// Only while exploring: focusing (item dialogue, collection, opening, ending, computer menu) hides it.
	const APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Viewer = PC ? PC->GetPawn() : nullptr;
	const FBoolProperty* Focusing = Viewer ? FindFProperty<FBoolProperty>(Viewer->GetClass(), TEXT("IsFocusing")) : nullptr;
	const bool bExploring = Viewer && !(Focusing && Focusing->GetPropertyValue_InContainer(Viewer));
	if (!bExploring) return;
	for (const TWeakObjectPtr<AActor>& Computer : Computers)
	{
		if (!Computer.IsValid()) continue;
		TInlineComponentArray<UWidgetComponent*> Prompts;
		Computer->GetComponents(Prompts);
		for (UWidgetComponent* Prompt : Prompts)
			if (Prompt && Prompt->GetFName() == TEXT("InteractionPrompt") && !Prompt->IsVisible()) Prompt->SetVisibility(true);
	}
}

void URoomItemGlowSubsystem::Rescan()
{
	Items.Reset();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		if (!ReadEntranceId(*It).IsNone()) Items.Add(*It);
}

void URoomItemGlowSubsystem::EnsureVolume()
{
	if (IsValid(Volume)) return;
	UMaterialInterface* Outline = LoadObject<UMaterialInterface>(nullptr, OutlineMaterialPath);
	if (!Outline)
	{
		if (!bWarnedMissingMaterial)
			UE_LOG(LogTemp, Warning, TEXT("Item glow: %s not found. Run Tools > 生成物品描边材质 once."), OutlineMaterialPath);
		bWarnedMissingMaterial = true;
		return;
	}
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Volume = GetWorld()->SpawnActor<APostProcessVolume>(Params);
	if (!Volume) return;
	Volume->bUnbound = true;
	Volume->Settings.AddBlendable(Outline, 1.f);
}

void URoomItemGlowSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (!World || !World->HasBegunPlay()) return;
	if (CVarRoomItemOutline.GetValueOnGameThread() == 0)
	{
		if (bWasEnabled)
		{
			for (const TWeakObjectPtr<AActor>& Item : Items)
				if (Item.IsValid()) SetGlow(Item.Get(), false);
			Items.Reset();
			if (IsValid(Volume))
			{
				Volume->bEnabled = false;
				Volume->Destroy();
			}
			Volume = nullptr;
			RescanTimer = 0.f;
			bWasEnabled = false;
		}
		return;
	}
	bWasEnabled = true;

	RescanTimer -= DeltaTime;
	if (RescanTimer <= 0.f)
	{
		RescanTimer = RescanInterval;
		Rescan();
	}
	if (Items.IsEmpty())
	{
		if (IsValid(Volume)) Volume->bEnabled = false;
		return;
	}
	EnsureVolume();

	const URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(World);
	// The focused item fills the screen during its dialogue; no outline there.
	const bool bDialogueOpen = URoomItemDialogue::IsAnyDialogueActive(World);
	bool bAnyGlow = false;
	for (const TWeakObjectPtr<AActor>& Weak : Items)
	{
		AActor* Item = Weak.Get();
		if (!Item) continue;
		const bool bGlow = Progress && !bDialogueOpen && Progress->HasNewLevel(ReadEntranceId(Item));
		SetGlow(Item, bGlow);
		bAnyGlow |= bGlow;
	}
	// The outline is a full-screen pass; skip it entirely while no item glows.
	if (IsValid(Volume) && Volume->bEnabled != bAnyGlow) Volume->bEnabled = bAnyGlow;
}
