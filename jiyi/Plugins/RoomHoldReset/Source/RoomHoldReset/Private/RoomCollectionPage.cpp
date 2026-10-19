#include "RoomCollectionPage.h"

#include "Blueprint/UserWidget.h"
#include "RoomSound.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "MainHUDTips.h"
#include "Misc/PackageName.h"
#include "RoomLevelProgress.h"

namespace
{
	const TCHAR* AssetRoot = TEXT("/Game/UI/Room/UIAssets/Colletcion/");

	struct FCategory
	{
		const TCHAR* Key;        // asset name prefix and button suffix: Doll -> BTN_CategoryDoll, Doll_Selected, Tab_Doll
		const TCHAR* Entrance;   // EntranceId in DA_RoomLevels
		int32 Sticker;           // Sticks/<n> plus masks Sticks/<n>-1, -2 ...; INDEX_NONE = no sticker yet
	};
	const FCategory Categories[] = {
		{ TEXT("Doll"),  TEXT("Doll"),  0 },
		{ TEXT("Ring"),  TEXT("Ring"),  1 },
		{ TEXT("Music"), TEXT("Music"), 2 },
		{ TEXT("Top"),   TEXT("Top"),   INDEX_NONE },
	};
	constexpr int32 StarCount = 7;

	UTexture2D* LoadTexture(const FString& Name)
	{
		const FString Package = FString(AssetRoot) + Name;
		if (!FPackageName::DoesPackageExist(Package)) return nullptr;
		return LoadObject<UTexture2D>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)));
	}

	// Sticker and star textures are full 1920x1080 canvases with the art already in place: stretch them
	// over the whole overlay (which spans the 1920x1080 window).
	UImage* AddFullImage(UUserWidget* Owner, UOverlay* Overlay, UTexture2D* Texture)
	{
		UImage* Image = Owner->WidgetTree->ConstructWidget<UImage>();
		Image->SetBrushFromTexture(Texture);
		Image->SetVisibility(ESlateVisibility::HitTestInvisible);
		UOverlaySlot* Slot = Overlay->AddChildToOverlay(Image);
		Slot->SetHorizontalAlignment(HAlign_Fill);
		Slot->SetVerticalAlignment(VAlign_Fill);
		return Image;
	}
}

URoomCollectionPage* URoomCollectionPage::Ensure(UUserWidget* Widget)
{
	if (!IsValid(Widget)) return nullptr;
	URoomCollectionPage* Page = Widget->GetExtension<URoomCollectionPage>();
	if (!Page) Page = Widget->AddExtension<URoomCollectionPage>();
	return Page && Page->Bind() ? Page : nullptr;
}

bool URoomCollectionPage::Bind()
{
	if (bBound) return true;
	UUserWidget* Widget = GetUserWidget();
	CategoryButtons.Reset();
	for (const FCategory& C : Categories)
		CategoryButtons.Add(Cast<UButton>(Widget->GetWidgetFromName(*FString::Printf(TEXT("BTN_Category%s"), C.Key))));
	Stickers = Cast<UOverlay>(Widget->GetWidgetFromName(TEXT("Overlay_Stickers")));
	Stars = Cast<UOverlay>(Widget->GetWidgetFromName(TEXT("Overlay_Stars")));
	DetailImage = Cast<UImage>(Widget->GetWidgetFromName(TEXT("IMG_SelectedSticker")));
	DetailName = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("TXT_SelectedName")));
	LevelList = Cast<UVerticalBox>(Widget->GetWidgetFromName(TEXT("VB_LevelProgress")));
	if (CategoryButtons.Contains(nullptr) || !Stickers || !DetailImage || !DetailName)
	{
		UE_LOG(LogTemp, Error, TEXT("WBP_Collection needs BTN_CategoryDoll/Ring/Music/Top, Overlay_Stickers (Overlay), IMG_SelectedSticker and TXT_SelectedName."));
		return false;
	}
	if (!LevelList) UE_LOG(LogTemp, Warning, TEXT("WBP_Collection: name the level list VerticalBox VB_LevelProgress to show per-level progress."));
	// Row template: the class of a preview row placed in the designer, else WBP_CollectLevel.
	if (LevelList && LevelList->GetChildrenCount() > 0)
		if (UUserWidget* Preview = Cast<UUserWidget>(LevelList->GetChildAt(0))) LevelRowClass = Preview->GetClass();
	if (!LevelRowClass) LevelRowClass = LoadClass<UUserWidget>(nullptr, TEXT("/Game/UI/Room/WBP_CollectLevel.WBP_CollectLevel_C"));
	CategoryButtons[0]->OnClicked.AddUniqueDynamic(this, &ThisClass::OnDoll);
	CategoryButtons[1]->OnClicked.AddUniqueDynamic(this, &ThisClass::OnRing);
	CategoryButtons[2]->OnClicked.AddUniqueDynamic(this, &ThisClass::OnMusic);
	CategoryButtons[3]->OnClicked.AddUniqueDynamic(this, &ThisClass::OnTop);
	for (UButton* Button : CategoryButtons) URoomSoundSubsystem::BindButton(Button);
	BuildStars();
	// Remember the category within this play session only.
	if (UGameInstance* GI = Widget->GetGameInstance())
		if (UMainHUDSessionState* Session = GI->GetSubsystem<UMainHUDSessionState>())
			Category = FMath::Clamp(Session->CollectionCategory, 0, UE_ARRAY_COUNT(Categories) - 1);
	bBound = true;
	return true;
}

void URoomCollectionPage::BuildStars()
{
	if (!Stars) return;
	Stars->ClearChildren();
	StarImages.Reset();
	for (int32 I = 1; I <= StarCount; ++I)
		if (UTexture2D* Texture = LoadTexture(FString::Printf(TEXT("Stars/%d"), I)))
			StarImages.Add(AddFullImage(GetUserWidget(), Stars, Texture));
}

void URoomCollectionPage::OnDoll() { SelectCategory(0); }
void URoomCollectionPage::OnRing() { SelectCategory(1); }
void URoomCollectionPage::OnMusic() { SelectCategory(2); }
void URoomCollectionPage::OnTop() { SelectCategory(3); }

void URoomCollectionPage::SelectCategory(int32 Index)
{
	Category = FMath::Clamp(Index, 0, UE_ARRAY_COUNT(Categories) - 1);
	if (UGameInstance* GI = GetUserWidget()->GetGameInstance())
		if (UMainHUDSessionState* Session = GI->GetSubsystem<UMainHUDSessionState>()) Session->CollectionCategory = Category;
	Refresh();
}

void URoomCollectionPage::Refresh()
{
	if (!bBound) return;
	const FCategory& Selected = Categories[Category];

	// Selected / unselected art on the category buttons (the image inside each button).
	for (int32 I = 0; I < UE_ARRAY_COUNT(Categories); ++I)
		if (UImage* Icon = Cast<UImage>(CategoryButtons[I]->GetContent()))
			if (UTexture2D* Texture = LoadTexture(FString::Printf(TEXT("%s_%s"), Categories[I].Key, I == Category ? TEXT("Selected") : TEXT("UnSelected"))))
				Icon->SetBrushFromTexture(Texture);

	const URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(GetUserWidget());
	int32 Completed = 0, Total = 0;
	if (Progress) Progress->GetEntranceObjectives(Selected.Entrance, Completed, Total);
	ShowSticker(Selected.Sticker, Completed, Total);

	if (UTexture2D* Texture = LoadTexture(FString::Printf(TEXT("Tab_%s"), Selected.Key))) DetailImage->SetBrushFromTexture(Texture);
	FText Name = FText::FromString(Selected.Key);
	if (Progress && Progress->GetCatalog())
		for (const FRoomEntranceDefinition& Entrance : Progress->GetCatalog()->Entrances)
			if (Entrance.EntranceId == Selected.Entrance && !Entrance.DisplayName.IsEmpty()) Name = Entrance.DisplayName;
	DetailName->SetText(Name);
	ShowLevelRows(Selected.Entrance);
}

void URoomCollectionPage::ShowLevelRows(FName Entrance)
{
	if (!LevelList) return;
	LevelList->ClearChildren();  // drops the designer's preview rows too
	const URoomLevelProgress* Progress = URoomLevelProgressLibrary::GetRoomLevelProgress(GetUserWidget());
	if (!LevelRowClass || !Progress || !Progress->GetCatalog()) return;
	for (const FRoomLevelDefinition& Level : Progress->GetCatalog()->Levels)
	{
		if (Level.EntranceId != Entrance) continue;
		UUserWidget* Row = CreateWidget<UUserWidget>(GetUserWidget(), LevelRowClass);
		if (!Row) continue;
		auto SetText = [Row](const TCHAR* Name, const FText& Text)
		{
			if (UTextBlock* Block = Cast<UTextBlock>(Row->GetWidgetFromName(Name))) Block->SetText(Text);
		};
		SetText(TEXT("TXT_LevelName"), Level.Label);
		SetText(TEXT("TXT_UnlockValue"), FText::FromString(Progress->IsLevelUnlocked(Level.LevelId) ? TEXT("已解锁") : TEXT("未解锁")));
		SetText(TEXT("TXT_ProgressValue"), FText::FromString(FString::Printf(TEXT("%d%%"), Progress->GetCompletion(Level.LevelId))));
		if (UVerticalBoxSlot* RowSlot = LevelList->AddChildToVerticalBox(Row)) RowSlot->SetHorizontalAlignment(HAlign_Fill);
	}
}

void URoomCollectionPage::ShowSticker(int32 StickerIndex, int32 Completed, int32 Total)
{
	Stickers->ClearChildren();
	UTexture2D* Base = StickerIndex == INDEX_NONE ? nullptr : LoadTexture(FString::Printf(TEXT("Sticks/%d"), StickerIndex));
	// Categories without sticker art show the designer's "敬请期待" text instead.
	if (UWidget* ComingSoon = GetUserWidget()->GetWidgetFromName(TEXT("TXT_ComingSoon")))
		ComingSoon->SetVisibility(Base ? ESlateVisibility::Hidden : ESlateVisibility::HitTestInvisible);
	if (!Base) return;  // no art for this category yet
	AddFullImage(GetUserWidget(), Stickers, Base);

	TArray<UTexture2D*> Masks;
	for (int32 I = 1;; ++I)
	{
		UTexture2D* Mask = LoadTexture(FString::Printf(TEXT("Sticks/%d-%d"), StickerIndex, I));
		if (!Mask) break;
		Masks.Add(Mask);
	}
	// Three states only: nothing done -> all masks; partly done -> first half removed; all done -> none.
	int32 Removed = 0;
	if (Total > 0 && Completed >= Total) Removed = Masks.Num();
	else if (Completed > 0) Removed = FMath::RoundToInt(Masks.Num() * 0.5f);
	for (int32 I = Removed; I < Masks.Num(); ++I) AddFullImage(GetUserWidget(), Stickers, Masks[I]);
}

void URoomCollectionPage::Tick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::Tick(MyGeometry, InDeltaTime);
	if (StarImages.IsEmpty()) return;
	StarTime += FMath::Min(InDeltaTime, 0.1f);
	// Endless twinkle: each star on its own quick period (1.2-2.6 s) and phase, so they never pulse together.
	for (int32 I = 0; I < StarImages.Num(); ++I)
	{
		const float Period = 1.2f + 0.23f * I;
		const float Phase = 1.7f * I;
		const float Wave = 0.5f + 0.5f * FMath::Sin(StarTime * 2.f * PI / Period + Phase);
		if (StarImages[I]) StarImages[I]->SetRenderOpacity(FMath::Lerp(0.15f, 1.f, Wave));
	}
}
