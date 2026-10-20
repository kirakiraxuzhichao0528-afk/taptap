#include "Greybox/FlatSpriteComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Texture2D.h"
#include "Engine/CollisionProfile.h"

namespace
{
	UMaterialInterface* GetSpriteMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (!Cached.IsValid())
		{
			Cached = LoadObject<UMaterialInterface>(nullptr, TEXT("/Paper2D/TranslucentUnlitSpriteMaterial.TranslucentUnlitSpriteMaterial"));
		}
		return Cached.Get();
	}
}

UFlatSpriteComponent::UFlatSpriteComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
	SetGenerateOverlapEvents(false);
	CastShadow = false;
	bCastDynamicShadow = false;
	SetCanEverAffectNavigation(false);
	bUseAsyncCooking = false;
}

void UFlatSpriteComponent::SetArt(const FGreyArt& Art, FVector2D OverrideSize)
{
	Size = OverrideSize.IsNearlyZero() ? Art.Size : OverrideSize;
	Pivot = Art.Pivot;

	if (!Material)
	{
		if (UMaterialInterface* Parent = GetSpriteMaterial())
		{
			Material = UMaterialInstanceDynamic::Create(Parent, this);
		}
	}
	if (Material && Art.Texture)
	{
		Material->SetTextureParameterValue(TEXT("SpriteTexture"), Art.Texture);
	}
	RebuildQuad();
	SetMaterial(0, Material);
}

void UFlatSpriteComponent::SetSize(FVector2D NewSize)
{
	if (!Size.Equals(NewSize, 0.01))
	{
		Size = NewSize;
		RebuildQuad();
	}
}

void UFlatSpriteComponent::SetTint(const FLinearColor& NewTint)
{
	if (!Tint.Equals(NewTint, 0.002f))
	{
		Tint = NewTint;
		RebuildQuad();
	}
}

void UFlatSpriteComponent::SetOpacity(float Opacity)
{
	FLinearColor NewTint = Tint;
	NewTint.A = FMath::Clamp(Opacity, 0.f, 1.f);
	SetTint(NewTint);
	SetVisibility(NewTint.A > 0.001f);
}

void UFlatSpriteComponent::SetFlipX(bool bFlip)
{
	if (bFlipX != bFlip)
	{
		bFlipX = bFlip;
		RebuildQuad();
	}
}

void UFlatSpriteComponent::SetLayer(int32 SortPriority, float DepthOffset)
{
	SetTranslucentSortPriority(SortPriority);
	if (DepthOffset != 0.f)
	{
		FVector Rel = GetRelativeLocation();
		Rel.Y = DepthOffset;
		SetRelativeLocation(Rel);
	}
}

void UFlatSpriteComponent::SetUVRect(const FVector2D& InMin, const FVector2D& InMax)
{
	if (!UVMin.Equals(InMin, 1e-5) || !UVMax.Equals(InMax, 1e-5))
	{
		UVMin = InMin;
		UVMax = InMax;
		RebuildQuad();
	}
}

void UFlatSpriteComponent::PlaceBottom(float X, float BottomZ, float Y)
{
	SetRelativeLocation(FVector(X, Y, BottomZ + Pivot.Y * Size.Y));
}

void UFlatSpriteComponent::RebuildQuad()
{
	const float L = -Pivot.X * Size.X;
	const float R = (1.0 - Pivot.X) * Size.X;
	const float B = -Pivot.Y * Size.Y;
	const float T = (1.0 - Pivot.Y) * Size.Y;

	const TArray<FVector> Verts = { FVector(L, 0, B), FVector(R, 0, B), FVector(R, 0, T), FVector(L, 0, T) };
	const double U0 = bFlipX ? UVMax.X : UVMin.X;
	const double U1 = bFlipX ? UVMin.X : UVMax.X;
	const TArray<FVector2D> UVs = { FVector2D(U0, UVMax.Y), FVector2D(U1, UVMax.Y), FVector2D(U1, UVMin.Y), FVector2D(U0, UVMin.Y) };
	const TArray<FVector> Normals = { FVector(0, 1, 0), FVector(0, 1, 0), FVector(0, 1, 0), FVector(0, 1, 0) };
	const TArray<FLinearColor> Colors = { Tint, Tint, Tint, Tint };
	const TArray<FProcMeshTangent> Tangents = { FProcMeshTangent(1, 0, 0), FProcMeshTangent(1, 0, 0), FProcMeshTangent(1, 0, 0), FProcMeshTangent(1, 0, 0) };

	if (bHasMesh)
	{
		UpdateMeshSection_LinearColor(0, Verts, Normals, UVs, Colors, Tangents, false);
	}
	else
	{
		// 双面：正反两套三角形
		const TArray<int32> Tris = { 0, 2, 1, 0, 3, 2, 0, 1, 2, 0, 2, 3 };
		CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, Colors, Tangents, false, false);
		bHasMesh = true;
	}
}
