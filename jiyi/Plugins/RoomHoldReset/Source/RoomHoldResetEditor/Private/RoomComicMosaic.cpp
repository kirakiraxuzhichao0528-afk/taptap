// Builds /Game/UI/Room/Comic/M_ComicMosaic: a UI material that plays one comic layer's mosaic entrance.
// URoomItemDialogue drives Progress (0..1) and PixelSize (snapped steps) per layer; see
// tools/comic_mosaic_preview.html for the look these parameters reproduce.

#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Texture2D.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "MaterialShared.h"
#include "MaterialDomain.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomComicMosaic, Log, All);

namespace
{
    // Blocks of Block texels appear in a per-layer random order (Seed) across the first Spread of the
    // animation, each fading in over Fade; meanwhile the whole layer is sampled at PixelSize texels.
    const TCHAR* MosaicCode = TEXT(R"(
float2 Res = float2(TexWidth, TexHeight);
float2 Px = UV * Res;
float2 Cell = floor(Px / Block);
float Rnd = frac(sin(dot(Cell, float2(12.9898, 78.233)) + Seed) * 43758.5453);
float Start = Rnd * Spread * (1.0 - Fade);
float Shown = Fade > 0.0 ? saturate((Progress - Start) / Fade) : (Progress >= Start ? 1.0 : 0.0);
float2 SampleUV = PixelSize > 1.0 ? (floor(Px / PixelSize) + 0.5) * PixelSize / Res : UV;
float4 C = Texture2DSampleLevel(Tex, TexSampler, SampleUV, 0);
return float4(C.rgb, C.a * Shown);
)");
}

int32 BuildRoomComicMosaicMaterial()
{
    const FString PackageName = TEXT("/Game/UI/Room/Comic/M_ComicMosaic");
    UPackage* Package = CreatePackage(*PackageName);
    UMaterial* Material = FindObject<UMaterial>(Package, TEXT("M_ComicMosaic"));
    if (!Material) Material = LoadObject<UMaterial>(nullptr, *(PackageName + TEXT(".M_ComicMosaic")));
    const bool bNew = !Material;
    if (bNew) Material = NewObject<UMaterial>(Package, TEXT("M_ComicMosaic"), RF_Public | RF_Standalone);
    Material->PreEditChange(nullptr);
    Material->GetExpressionCollection().Empty();
    Material->MaterialDomain = MD_UI;
    Material->BlendMode = BLEND_Translucent;

    auto Add = [Material](auto* Expression, int32 X, int32 Y)
    {
        Expression->Material = Material;
        Expression->MaterialExpressionEditorX = X;
        Expression->MaterialExpressionEditorY = Y;
        Material->GetExpressionCollection().AddExpression(Expression);
        return Expression;
    };
    auto Scalar = [&](const TCHAR* Name, float Value, int32 Y)
    {
        auto* P = Add(NewObject<UMaterialExpressionScalarParameter>(Material), -700, Y);
        P->ParameterName = Name;
        P->DefaultValue = Value;
        return P;
    };

    auto* Tex = Add(NewObject<UMaterialExpressionTextureObjectParameter>(Material), -700, -300);
    Tex->ParameterName = TEXT("Tex");
    Tex->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
    Tex->SamplerType = SAMPLERTYPE_Color;
    auto* UV = Add(NewObject<UMaterialExpressionTextureCoordinate>(Material), -700, -150);

    auto* Mosaic = Add(NewObject<UMaterialExpressionCustom>(Material), -350, 0);
    Mosaic->Description = TEXT("Comic mosaic entrance");
    Mosaic->OutputType = CMOT_Float4;
    Mosaic->Code = MosaicCode;
    Mosaic->Inputs.Reset();
    auto Input = [Mosaic](const TCHAR* Name, UMaterialExpression* Source)
    {
        FCustomInput& In = Mosaic->Inputs.AddDefaulted_GetRef();
        In.InputName = Name;
        In.Input.Connect(0, Source);
    };
    Input(TEXT("Tex"), Tex);
    Input(TEXT("UV"), UV);
    // Defaults show the finished, sharp layer.
    Input(TEXT("TexWidth"), Scalar(TEXT("TexWidth"), 1920.f, 0));
    Input(TEXT("TexHeight"), Scalar(TEXT("TexHeight"), 1080.f, 100));
    Input(TEXT("Block"), Scalar(TEXT("Block"), 48.f, 200));
    Input(TEXT("PixelSize"), Scalar(TEXT("PixelSize"), 1.f, 300));
    Input(TEXT("Progress"), Scalar(TEXT("Progress"), 1.f, 400));
    Input(TEXT("Spread"), Scalar(TEXT("Spread"), 0.6f, 500));
    Input(TEXT("Fade"), Scalar(TEXT("Fade"), 0.12f, 600));
    Input(TEXT("Seed"), Scalar(TEXT("Seed"), 0.f, 700));

    auto* RGB = Add(NewObject<UMaterialExpressionComponentMask>(Material), -100, -50);
    RGB->Input.Connect(0, Mosaic);
    RGB->R = RGB->G = RGB->B = true; RGB->A = false;
    auto* Alpha = Add(NewObject<UMaterialExpressionComponentMask>(Material), -100, 100);
    Alpha->Input.Connect(0, Mosaic);
    Alpha->R = Alpha->G = Alpha->B = false; Alpha->A = true;
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, RGB);  // "Final Color" for UI materials
    Material->GetEditorOnlyData()->Opacity.Connect(0, Alpha);

    Material->PostEditChange();

    // Compile now and wait, so shader errors are caught here rather than in the game.
    Material->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Synchronous);
    if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
    if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
    {
        for (const FString& Error : Resource->GetCompileErrors())
            UE_LOG(LogRoomComicMosaic, Error, TEXT("Shader: %s"), *Error);
        if (!Resource->GetCompileErrors().IsEmpty()) return 1;
    }

    if (bNew) FAssetRegistryModule::AssetCreated(Material);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Material, *Filename, Args))
    {
        UE_LOG(LogRoomComicMosaic, Error, TEXT("Failed to save %s"), *Filename);
        return 1;
    }
    UE_LOG(LogRoomComicMosaic, Display, TEXT("Saved %s"), *PackageName);
    return 0;
}
