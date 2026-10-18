// Builds /Game/Materials/M_ItemOutline: a post-process material that draws a breathing warm-white
// glow (hard or soft-edged) around every primitive rendering Custom Depth. URoomItemGlowSubsystem decides which items do.

#include "AssetRegistry/AssetRegistryModule.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionDivide.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMin.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionScreenPosition.h"
#include "Materials/MaterialExpressionSine.h"
#include "Materials/MaterialExpressionStaticSwitchParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "MaterialShared.h"
#include "MaterialDomain.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomItemOutline, Log, All);

namespace
{
    // Custom Depth is far-plane where nothing was drawn; anything nearer than this counts as an item.
    constexpr float ItemDepthThreshold = 100000.f;

    struct FGraph
    {
        UMaterial* Material;

        template <class T> T* Add(int32 X, int32 Y)
        {
            T* Expression = NewObject<T>(Material);
            Expression->Material = Material;
            Expression->MaterialExpressionEditorX = X;
            Expression->MaterialExpressionEditorY = Y;
            Material->GetExpressionCollection().AddExpression(Expression);
            return Expression;
        }

        UMaterialExpressionComponentMask* Mask(UMaterialExpression* Source, int32 Output, bool R, bool G, bool B, int32 X, int32 Y)
        {
            auto* M = Add<UMaterialExpressionComponentMask>(X, Y);
            M->Input.Connect(Output, Source);
            M->R = R; M->G = G; M->B = B; M->A = false;
            return M;
        }

        UMaterialExpressionScalarParameter* Scalar(const TCHAR* Name, float Value, int32 X, int32 Y)
        {
            auto* P = Add<UMaterialExpressionScalarParameter>(X, Y);
            P->ParameterName = Name;
            P->DefaultValue = Value;
            return P;
        }

        UMaterialExpressionSceneTexture* CustomDepth(UMaterialExpression* UV, int32 X, int32 Y)
        {
            auto* T = Add<UMaterialExpressionSceneTexture>(X, Y);
            T->SceneTextureId = PPI_CustomDepth;
            if (UV) T->Coordinates.Connect(0, UV);
            return T;
        }
    };
}

int32 BuildRoomItemOutlineMaterial()
{
    const FString PackageName = TEXT("/Game/Materials/M_ItemOutline");
    UPackage* Package = CreatePackage(*PackageName);
    UMaterial* Material = FindObject<UMaterial>(Package, TEXT("M_ItemOutline"));
    if (!Material) Material = LoadObject<UMaterial>(nullptr, *(PackageName + TEXT(".M_ItemOutline")));
    const bool bNew = !Material;
    if (bNew) Material = NewObject<UMaterial>(Package, TEXT("M_ItemOutline"), RF_Public | RF_Standalone);
    Material->PreEditChange(nullptr);
    // Rebuild from scratch so re-running the tool always yields the documented graph.
    Material->GetExpressionCollection().Empty();
    Material->MaterialDomain = MD_PostProcess;
    Material->BlendableLocation = BL_SceneColorBeforeBloom;  // the glow also feeds bloom

    FGraph G{ Material };

    // Center sample: is this pixel on an item?
    UMaterialExpressionSceneTexture* Center = G.CustomDepth(nullptr, -1400, -200);
    UMaterialExpression* CenterDepth = G.Mask(Center, 0, true, false, false, -1150, -200);
    UMaterialExpressionScreenPosition* Screen = G.Add<UMaterialExpressionScreenPosition>(-1900, 100);
    UMaterialExpressionScalarParameter* Width = G.Scalar(TEXT("OutlineWidth"), 3.f, -1900, 250);

    auto InsideMask = [&G](UMaterialExpression* Depth, int32 X, int32 Y)
    {
        auto* Diff = G.Add<UMaterialExpressionSubtract>(X, Y);
        Diff->ConstA = ItemDepthThreshold;
        Diff->B.Connect(0, Depth);
        auto* Sat = G.Add<UMaterialExpressionSaturate>(X + 150, Y);
        Sat->Input.Connect(0, Diff);
        return Sat;
    };
    UMaterialExpression* Inside = InsideMask(CenterDepth, -650, -200);

    // Three rings at 1/3, 2/3 and the full OutlineWidth. A pixel next to the silhouette is reached by
    // all three, one at the outer edge only by the widest, so the glow fades out instead of ending hard.
    const FVector2D Directions[] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.7071, 0.7071}, {-0.7071, 0.7071}, {0.7071, -0.7071}, {-0.7071, -0.7071} };
    constexpr int32 RingCount = 3;
    const float RingWeights[RingCount] = { 1.f / 2.f, 0.667f / 2.f, 0.333f / 2.f };  // inner rings weigh more; sum 1
    UMaterialExpression* Soft = nullptr;
    UMaterialExpression* HardRing = nullptr;  // full-width ring alone: the original hard outline
    for (int32 R = 0; R < RingCount; ++R)
    {
        const float Scale = float(R + 1) / RingCount;
        UMaterialExpression* Nearest = nullptr;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Directions); ++I)
        {
            const int32 Y = 400 + (R * UE_ARRAY_COUNT(Directions) + I) * 160;
            auto* Dir = G.Add<UMaterialExpressionConstant2Vector>(-1900, Y);
            Dir->R = Directions[I].X * Scale;
            Dir->G = Directions[I].Y * Scale;
            auto* Pixels = G.Add<UMaterialExpressionMultiply>(-1700, Y);
            Pixels->A.Connect(0, Dir);
            Pixels->B.Connect(0, Width);
            auto* UVOffset = G.Add<UMaterialExpressionMultiply>(-1550, Y);
            UVOffset->A.Connect(0, Pixels);
            UVOffset->B.Connect(2, Center);  // InvSize
            auto* UV = G.Add<UMaterialExpressionAdd>(-1400, Y);
            UV->A.Connect(0, Screen);        // ViewportUV
            UV->B.Connect(0, UVOffset);
            UMaterialExpression* Depth = G.Mask(G.CustomDepth(UV, -1250, Y), 0, true, false, false, -1050, Y);
            if (!Nearest) { Nearest = Depth; continue; }
            auto* Min = G.Add<UMaterialExpressionMin>(-850, Y);
            Min->A.Connect(0, Nearest);
            Min->B.Connect(0, Depth);
            Nearest = Min;
        }
        const int32 RingY = 400 + (R * UE_ARRAY_COUNT(Directions) + 7) * 160;
        UMaterialExpression* Dilated = InsideMask(Nearest, -650, RingY);
        auto* RingDiff = G.Add<UMaterialExpressionSubtract>(-400, RingY);
        RingDiff->A.Connect(0, Dilated);
        RingDiff->B.Connect(0, Inside);
        auto* RingMask = G.Add<UMaterialExpressionSaturate>(-250, RingY);
        RingMask->Input.Connect(0, RingDiff);
        HardRing = RingMask;
        auto* Weighted = G.Add<UMaterialExpressionMultiply>(-100, RingY);
        Weighted->A.Connect(0, RingMask);
        Weighted->ConstB = RingWeights[R];
        if (!Soft) { Soft = Weighted; continue; }
        auto* Sum = G.Add<UMaterialExpressionAdd>(50, RingY);
        Sum->A.Connect(0, Soft);
        Sum->B.Connect(0, Weighted);
        Soft = Sum;
    }

    // SoftEdge off (default) = hard outline, on = fades out across OutlineWidth. A static switch, so the
    // unused branch is compiled out: the hard outline costs 8 depth samples per pixel instead of 24.
    auto* Shape = G.Add<UMaterialExpressionStaticSwitchParameter>(350, 200);
    Shape->ParameterName = TEXT("SoftEdge");
    Shape->DefaultValue = false;
    Shape->A.Connect(0, Soft);       // true
    Shape->B.Connect(0, HardRing);   // false

    // Slow breathing: MinGlow..1 over BreathPeriod seconds.
    auto* Time = G.Add<UMaterialExpressionTime>(-1150, -700);
    auto* Period = G.Scalar(TEXT("BreathPeriod"), 1.6f, -1150, -600);
    auto* Phase = G.Add<UMaterialExpressionDivide>(-950, -650);
    Phase->A.Connect(0, Time);
    Phase->B.Connect(0, Period);
    auto* Sine = G.Add<UMaterialExpressionSine>(-800, -650);
    Sine->Period = 1.f;
    Sine->Input.Connect(0, Phase);
    auto* Half = G.Add<UMaterialExpressionMultiply>(-650, -650);
    Half->A.Connect(0, Sine);
    Half->ConstB = 0.5f;
    auto* Wave = G.Add<UMaterialExpressionAdd>(-500, -650);
    Wave->A.Connect(0, Half);
    Wave->ConstB = 0.5f;
    auto* MinGlow = G.Scalar(TEXT("MinGlow"), 0.1f, -500, -550);
    auto* Pulse = G.Add<UMaterialExpressionLinearInterpolate>(-300, -600);
    Pulse->A.Connect(0, MinGlow);
    Pulse->ConstB = 1.f;
    Pulse->Alpha.Connect(0, Wave);

    // Warm white, #F7F2E9 in sRGB.
    auto* Color = G.Add<UMaterialExpressionVectorParameter>(-300, -400);
    Color->ParameterName = TEXT("GlowColor");
    // Alpha is the glow's opacity: 0 invisible, 1 full strength.
    Color->DefaultValue = FLinearColor(0.930f, 0.888f, 0.815f, 1.f);
    auto* Intensity = G.Scalar(TEXT("GlowIntensity"), 1.5f, -300, -250);
    auto* Opacity = G.Add<UMaterialExpressionMultiply>(-150, -250);
    Opacity->A.Connect(0, Intensity);
    Opacity->B.Connect(4, Color);  // A

    auto* RingPulse = G.Add<UMaterialExpressionMultiply>(-50, 100);
    RingPulse->A.Connect(0, Shape);
    RingPulse->B.Connect(0, Pulse);
    auto* Strength = G.Add<UMaterialExpressionMultiply>(-50, -250);
    Strength->A.Connect(0, Opacity);
    Strength->B.Connect(0, RingPulse);
    auto* Glow = G.Add<UMaterialExpressionMultiply>(150, -300);
    Glow->A.Connect(0, Color);  // RGB
    Glow->B.Connect(0, Strength);

    auto* SceneColor = G.Add<UMaterialExpressionSceneTexture>(-50, -550);
    SceneColor->SceneTextureId = PPI_PostProcessInput0;
    UMaterialExpression* SceneRGB = G.Mask(SceneColor, 0, true, true, true, 150, -550);
    auto* Result = G.Add<UMaterialExpressionAdd>(350, -400);
    Result->A.Connect(0, SceneRGB);
    Result->B.Connect(0, Glow);
    Material->GetEditorOnlyData()->EmissiveColor.Connect(0, Result);

    Material->PostEditChange();

    // Surface shader errors instead of failing silently at runtime.
    // Compile now and wait, so shader errors are caught here rather than in the game.
    Material->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Synchronous);
    if (GShaderCompilingManager) GShaderCompilingManager->FinishAllCompilation();
    if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
    {
        for (const FString& Error : Resource->GetCompileErrors())
            UE_LOG(LogRoomItemOutline, Error, TEXT("Shader: %s"), *Error);
        if (!Resource->GetCompileErrors().IsEmpty()) return 1;
    }

    if (bNew) FAssetRegistryModule::AssetCreated(Material);
    Package->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Material, *Filename, Args))
    {
        UE_LOG(LogRoomItemOutline, Error, TEXT("Failed to save %s"), *Filename);
        return 1;
    }
    UE_LOG(LogRoomItemOutline, Display, TEXT("Saved %s"), *PackageName);
    return 0;
}
