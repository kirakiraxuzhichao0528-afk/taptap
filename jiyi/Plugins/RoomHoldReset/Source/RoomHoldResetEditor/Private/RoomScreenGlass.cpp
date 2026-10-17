// Builds /Game/UI/Title/M_ScreenGlass: a UI material laid over the title screen on the room's monitor so it
// reads as a lit CRT rather than a flat picture: dark rounded corners and edges, faint scanlines, a soft
// glass reflection, and a warm glow spilling onto the bezel. The widget covers the screen plus Margin on
// every side; URoomIntroScreen drives Lit (0 = screen off, 1 = on).

#include "AssetRegistry/AssetRegistryModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "MaterialShared.h"
#include "MaterialDomain.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomScreenGlass, Log, All);

namespace
{
    const TCHAR* GlassCode = TEXT(R"(
float2 Size = float2(Width, Height);
float2 P = UV * (Size + 2.0 * Margin) - Margin;          // screen pixels, 0..Size inside
float2 Half = Size * 0.5;
float2 Q = abs(P - Half) - (Half - Radius);
float D = length(max(Q, 0.0)) + min(max(Q.x, Q.y), 0.0) - Radius;   // < 0 inside the rounded screen
if (D >= 0.0)
{
    // Outside: light from the screen spilling onto the bezel.
    return float4(GlowColor.rgb, GlowStrength * Lit * exp(-D / max(GlowRadius, 1.0)));
}
float Inside = -D;
// Darkening: an inner shadow along the edge plus a radial vignette towards the corners.
float EdgeTerm = EdgeStrength * pow(saturate(1.0 - Inside / max(EdgeWidth, 1.0)), 2.0);
float2 N = (P - Half) / Half;
float RadialTerm = VignetteStrength * pow(saturate(dot(N, N) * 0.5), VignettePower);
float Scan = ScanStrength * Lit * (0.5 + 0.5 * sin(P.y * 6.2831853 / max(ScanPeriod, 1.0)));
float Dark = 1.0 - (1.0 - EdgeTerm) * (1.0 - RadialTerm) * (1.0 - Scan);
// Glass reflection: a soft highlight from the top left.
float2 R = P / Size;
float Reflect = ReflectStrength * Lit * pow(saturate(1.0 - (R.x * 0.8 + R.y)), 3.0);
float Alpha = Dark + Reflect * (1.0 - Dark);
float3 Color = Alpha > 0.0 ? float3(1.0, 0.97, 0.9) * (Reflect * (1.0 - Dark)) / Alpha : float3(0.0, 0.0, 0.0);
return float4(Color, Alpha);
)");
}

int32 BuildRoomScreenGlassMaterial()
{
    const FString PackageName = TEXT("/Game/UI/Title/M_ScreenGlass");
    UPackage* Package = CreatePackage(*PackageName);
    UMaterial* Material = FindObject<UMaterial>(Package, TEXT("M_ScreenGlass"));
    if (!Material) Material = LoadObject<UMaterial>(nullptr, *(PackageName + TEXT(".M_ScreenGlass")));
    const bool bNew = !Material;
    if (bNew) Material = NewObject<UMaterial>(Package, TEXT("M_ScreenGlass"), RF_Public | RF_Standalone);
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
    int32 Row = 0;
    auto Scalar = [&](const TCHAR* Name, float Value)
    {
        auto* P = Add(NewObject<UMaterialExpressionScalarParameter>(Material), -700, Row);
        Row += 100;
        P->ParameterName = Name;
        P->DefaultValue = Value;
        return P;
    };

    auto* UV = Add(NewObject<UMaterialExpressionTextureCoordinate>(Material), -700, -200);
    auto* Glass = Add(NewObject<UMaterialExpressionCustom>(Material), -350, 0);
    Glass->Description = TEXT("CRT screen glass");
    Glass->OutputType = CMOT_Float4;
    Glass->Code = GlassCode;
    Glass->Inputs.Reset();
    auto Input = [Glass](const TCHAR* Name, UMaterialExpression* Source)
    {
        FCustomInput& In = Glass->Inputs.AddDefaulted_GetRef();
        In.InputName = Name;
        In.Input.Connect(0, Source);
    };
    Input(TEXT("UV"), UV);
    // Sizes in title-page pixels (the screen is 783x643).
    Input(TEXT("Width"), Scalar(TEXT("Width"), 783.f));
    Input(TEXT("Height"), Scalar(TEXT("Height"), 643.f));
    Input(TEXT("Margin"), Scalar(TEXT("Margin"), 80.f));
    Input(TEXT("Radius"), Scalar(TEXT("Radius"), 18.f));
    Input(TEXT("EdgeWidth"), Scalar(TEXT("EdgeWidth"), 45.f));
    Input(TEXT("EdgeStrength"), Scalar(TEXT("EdgeStrength"), 0.55f));
    Input(TEXT("VignetteStrength"), Scalar(TEXT("VignetteStrength"), 0.5f));
    Input(TEXT("VignettePower"), Scalar(TEXT("VignettePower"), 1.6f));
    Input(TEXT("ScanStrength"), Scalar(TEXT("ScanStrength"), 0.07f));
    Input(TEXT("ScanPeriod"), Scalar(TEXT("ScanPeriod"), 4.f));
    Input(TEXT("ReflectStrength"), Scalar(TEXT("ReflectStrength"), 0.08f));
    Input(TEXT("GlowStrength"), Scalar(TEXT("GlowStrength"), 0.22f));
    Input(TEXT("GlowRadius"), Scalar(TEXT("GlowRadius"), 22.f));
    Input(TEXT("Lit"), Scalar(TEXT("Lit"), 1.f));
    auto* GlowColor = Add(NewObject<UMaterialExpressionVectorParameter>(Material), -700, Row);
    GlowColor->ParameterName = TEXT("GlowColor");
    GlowColor->DefaultValue = FLinearColor(1.f, 0.82f, 0.55f, 1.f);
    Input(TEXT("GlowColor"), GlowColor);

    auto* RGB = Add(NewObject<UMaterialExpressionComponentMask>(Material), -100, -50);
    RGB->Input.Connect(0, Glass);
    RGB->R = RGB->G = RGB->B = true; RGB->A = false;
    auto* Alpha = Add(NewObject<UMaterialExpressionComponentMask>(Material), -100, 100);
    Alpha->Input.Connect(0, Glass);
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
            UE_LOG(LogRoomScreenGlass, Error, TEXT("Shader: %s"), *Error);
        if (!Resource->GetCompileErrors().IsEmpty()) return 1;
    }

    if (bNew) FAssetRegistryModule::AssetCreated(Material);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Material, *Filename, Args))
    {
        UE_LOG(LogRoomScreenGlass, Error, TEXT("Failed to save %s"), *Filename);
        return 1;
    }
    UE_LOG(LogRoomScreenGlass, Display, TEXT("Saved %s"), *PackageName);
    return 0;
}
