#include "RoomMosaicTransition.h"
#include "Components/PanelSlot.h"
#include "Components/PanelWidget.h"

#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/RetainerBox.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace
{
	// Same look as the WBP_ItemFocus entrance (see RoomItemDialogue.cpp).
	const TCHAR* MosaicPath = TEXT("/Game/UI/Room/Comic/M_ComicMosaic.M_ComicMosaic");
	constexpr float Duration = 0.7f;
	constexpr float Block = 24.f;    // at 1920 wide; scaled with the viewport
	constexpr int32 Steps = 5;
	constexpr float Spread = 0.6f;
	constexpr float Fade = 0.12f;

	// Snapped pixel size, each step held equally long: Block^(1 - step/Steps), then sharp.
	float PixelSizeAt(float T)
	{
		const int32 Step = FMath::Min(Steps, FMath::FloorToInt(T * (Steps + 1)));
		return Step >= Steps ? 1.f : FMath::Max(1.f, FMath::RoundToFloat(FMath::Pow(Block, 1.f - float(Step) / Steps)));
	}

	FVector2D ViewportSize(const UUserWidget* Widget)
	{
		FVector2D Size(1920.f, 1080.f);
		if (UWorld* World = Widget ? Widget->GetWorld() : nullptr)
			if (UGameViewportClient* Client = World->GetGameViewport()) Client->GetViewportSize(Size);
		return Size;
	}
}

bool RoomReplaceChildKeepSlot(UPanelWidget* Parent, UWidget* OldChild, UWidget* NewChild)
{
	UPanelSlot* PanelSlot = OldChild ? OldChild->Slot : nullptr;
	if (!Parent || !NewChild || !PanelSlot || PanelSlot->Parent != Parent) return false;
	PanelSlot->Content = NewChild;
	NewChild->Slot = PanelSlot;
	OldChild->Slot = nullptr;
	PanelSlot->SynchronizeProperties();
	return true;
}

bool FRoomWidgetMosaic::Wrap(UUserWidget* InOwner, UWidget* Target)
{
	if (!InOwner || !InOwner->WidgetTree || !Target || InOwner->GetCachedWidget().IsValid()) return false;
	UPanelWidget* Parent = Target->GetParent();
	URetainerBox* Box = InOwner->WidgetTree->ConstructWidget<URetainerBox>(URetainerBox::StaticClass(),
		*(Target->GetName() + TEXT("_MosaicRetainer")));
	if (Parent) { if (!RoomReplaceChildKeepSlot(Parent, Target, Box)) return false; }
	else if (InOwner->WidgetTree->RootWidget == Target) InOwner->WidgetTree->RootWidget = Box;
	else return false;
	Box->SetContent(Target);
	Box->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Box->SetTextureParameter(TEXT("Tex"));
	Box->SetRetainRendering(false);
	Retainer = Box;
	Owner = InOwner;
	return true;
}

void FRoomWidgetMosaic::Hide()
{
	if (URetainerBox* Box = Retainer.Get()) Box->SetRenderOpacity(0.f);
	bPlaying = false;
}

void FRoomWidgetMosaic::PlayIn()
{
	URetainerBox* Box = Retainer.Get();
	if (!Box) return;
	Box->SetRenderOpacity(1.f);
	UMaterialInterface* Mosaic = LoadObject<UMaterialInterface>(nullptr, MosaicPath);
	if (!Mosaic) { Finish(); return; }
	Box->SetRetainRendering(true);
	Box->SetEffectMaterial(Mosaic);
	Seed = FMath::FRandRange(0.f, 100.f);
	if (UMaterialInstanceDynamic* Material = Box->GetEffectMaterial())
	{
		Material->SetScalarParameterValue(TEXT("Spread"), Spread);
		Material->SetScalarParameterValue(TEXT("Fade"), Fade);
		Material->SetScalarParameterValue(TEXT("Seed"), Seed);
	}
	Progress = 0.f;
	bPlaying = true;
	Apply();
}

void FRoomWidgetMosaic::Finish()
{
	if (URetainerBox* Box = Retainer.Get()) Box->SetRenderOpacity(1.f);
	bPlaying = false;
	Progress = 1.f;
	EndEffect();
}

void FRoomWidgetMosaic::EndEffect()
{
	if (URetainerBox* Box = Retainer.Get())
	{
		Box->SetEffectMaterial(nullptr);
		Box->SetRetainRendering(false);
	}
}

void FRoomWidgetMosaic::Apply()
{
	URetainerBox* Box = Retainer.Get();
	UMaterialInstanceDynamic* Material = Box ? Box->GetEffectMaterial() : nullptr;
	if (!Material) return;
	FVector2D Size = Box->GetCachedGeometry().GetAbsoluteSize();
	const FVector2D Viewport = ViewportSize(Owner.Get());
	if (Size.X <= 1.f || Size.Y <= 1.f) Size = Viewport;
	const float Scale = FMath::Max(0.25f, Viewport.X / 1920.f);
	Material->SetScalarParameterValue(TEXT("TexWidth"), Size.X);
	Material->SetScalarParameterValue(TEXT("TexHeight"), Size.Y);
	Material->SetScalarParameterValue(TEXT("Block"), Block * Scale);
	Material->SetScalarParameterValue(TEXT("Progress"), Progress);
	Material->SetScalarParameterValue(TEXT("PixelSize"), FMath::Max(1.f, PixelSizeAt(Progress) * Scale));
}

bool FRoomWidgetMosaic::Tick(float DeltaTime)
{
	if (!bPlaying) return false;
	Progress = FMath::Min(1.f, Progress + FMath::Min(DeltaTime, 0.1f) / Duration);
	Apply();
	if (Progress < 1.f) return false;
	bPlaying = false;
	EndEffect();
	return true;
}

URoomMosaicTransition* URoomMosaicTransition::Ensure(UUserWidget* Widget)
{
	if (!IsValid(Widget)) return nullptr;
	URoomMosaicTransition* Transition = Widget->GetExtension<URoomMosaicTransition>();
	if (!Transition) Transition = Widget->AddExtension<URoomMosaicTransition>();
	return Transition && Transition->WrapRoot() ? Transition : nullptr;
}

bool URoomMosaicTransition::WrapRoot()
{
	if (Retainer) return true;
	UUserWidget* Widget = GetUserWidget();
	if (URetainerBox* Existing = Cast<URetainerBox>(Widget->WidgetTree->RootWidget))
	{
		Retainer = Existing;
		return true;
	}
	// The tree can only be re-rooted before its Slate widget exists.
	UWidget* Root = Widget->WidgetTree->RootWidget;
	if (!Root || Widget->GetCachedWidget().IsValid()) return false;
	Retainer = Widget->WidgetTree->ConstructWidget<URetainerBox>(URetainerBox::StaticClass(), TEXT("RoomRuntimeMosaicRetainer"));
	Widget->WidgetTree->RootWidget = Retainer;
	Retainer->SetContent(Root);
	Retainer->SetTextureParameter(TEXT("Tex"));
	Retainer->SetRetainRendering(false);  // only while a transition plays
	return true;
}

void URoomMosaicTransition::BeginEffect()
{
	if (!Retainer || Retainer->GetEffectMaterial()) return;
	UMaterialInterface* Mosaic = LoadObject<UMaterialInterface>(nullptr, MosaicPath);
	if (!Mosaic) return;
	Retainer->SetRetainRendering(true);
	Retainer->SetEffectMaterial(Mosaic);
	Seed = FMath::FRandRange(0.f, 100.f);
	if (UMaterialInstanceDynamic* Material = Retainer->GetEffectMaterial())
	{
		Material->SetScalarParameterValue(TEXT("Spread"), Spread);
		Material->SetScalarParameterValue(TEXT("Fade"), Fade);
		Material->SetScalarParameterValue(TEXT("Seed"), Seed);
	}
}

void URoomMosaicTransition::EndEffect()
{
	if (!Retainer) return;
	Retainer->SetEffectMaterial(nullptr);
	Retainer->SetRetainRendering(false);
}

void URoomMosaicTransition::ApplyProgress()
{
	UMaterialInstanceDynamic* Material = Retainer ? Retainer->GetEffectMaterial() : nullptr;
	if (!Material) return;
	// The render target matches the widget's on-screen pixel size; before layout use the viewport.
	FVector2D Size = Retainer->GetCachedGeometry().GetAbsoluteSize();
	const FVector2D Viewport = ViewportSize(GetUserWidget());
	if (Size.X <= 1.f || Size.Y <= 1.f) Size = Viewport;
	const float Scale = FMath::Max(0.25f, Viewport.X / 1920.f);
	Material->SetScalarParameterValue(TEXT("TexWidth"), Size.X);
	Material->SetScalarParameterValue(TEXT("TexHeight"), Size.Y);
	Material->SetScalarParameterValue(TEXT("Block"), Block * Scale);
	Material->SetScalarParameterValue(TEXT("Progress"), Progress);
	Material->SetScalarParameterValue(TEXT("PixelSize"), FMath::Max(1.f, PixelSizeAt(Progress) * Scale));
}

void URoomMosaicTransition::PlayIn()
{
	if (!Retainer) return;
	OnHiddenCallback = nullptr;  // reopening cancels a pending removal
	if (Direction == 0) Progress = 0.f;
	Direction = 1;
	BeginEffect();
	ApplyProgress();
}

void URoomMosaicTransition::PlayOut(TFunction<void()> OnHidden)
{
	if (!Retainer || !LoadObject<UMaterialInterface>(nullptr, MosaicPath))
	{
		if (OnHidden) OnHidden();  // no effect available: hide at once
		return;
	}
	OnHiddenCallback = MoveTemp(OnHidden);
	if (Direction == 0) Progress = 1.f;
	Direction = -1;
	BeginEffect();
	ApplyProgress();
}

void URoomMosaicTransitionLibrary::ShowWidgetWithMosaic(UUserWidget* Widget, int32 ZOrder)
{
	if (!IsValid(Widget)) return;
	URoomMosaicTransition* Transition = URoomMosaicTransition::Ensure(Widget);
	Widget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (!Widget->IsInViewport() && !Widget->GetParent()) Widget->AddToViewport(ZOrder);
	if (Transition) Transition->PlayIn();
}

void URoomMosaicTransitionLibrary::HideWidgetWithMosaic(UUserWidget* Widget, const FRoomMosaicHidden& OnHidden, bool bRemove)
{
	TWeakObjectPtr<UUserWidget> Weak = Widget;
	auto Finish = [Weak, OnHidden, bRemove]()
	{
		if (bRemove && Weak.IsValid()) Weak->RemoveFromParent();
		OnHidden.ExecuteIfBound();
	};
	URoomMosaicTransition* Transition = IsValid(Widget) ? Widget->GetExtension<URoomMosaicTransition>() : nullptr;
	if (!Transition) Transition = URoomMosaicTransition::Ensure(Widget);
	if (Transition) Transition->PlayOut(Finish);
	else
	{
		if (IsValid(Widget)) Widget->SetVisibility(ESlateVisibility::Hidden);
		Finish();
	}
}

void URoomMosaicTransition::Tick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::Tick(MyGeometry, InDeltaTime);
	if (Direction == 0) return;
	Progress = FMath::Clamp(Progress + Direction * FMath::Min(InDeltaTime, 0.1f) / Duration, 0.f, 1.f);
	ApplyProgress();
	const bool bDone = Direction > 0 ? Progress >= 1.f : Progress <= 0.f;
	if (!bDone) return;
	const bool bHidden = Direction < 0;
	Direction = 0;
	if (bHidden)
	{
		// Hide before switching the effect off: removal only takes effect next frame, and an unfiltered
		// frame in between would flash the full panel.
		if (UUserWidget* Widget = GetUserWidget()) Widget->SetVisibility(ESlateVisibility::Hidden);
		if (OnHiddenCallback)
		{
			TFunction<void()> Callback = MoveTemp(OnHiddenCallback);
			OnHiddenCallback = nullptr;
			Callback();
		}
	}
	EndEffect();
}
