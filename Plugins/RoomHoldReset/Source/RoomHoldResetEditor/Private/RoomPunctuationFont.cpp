#include "Engine/Font.h"
#include "Engine/FontFace.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogRoomPunctuationFont, Log, All);

int32 BuildRoomPunctuationFont()
{
    UFont* Original = LoadObject<UFont>(nullptr,
        TEXT("/Game/UI/Room/Fonts/IPix中文像素字体_Font.IPix中文像素字体_Font"));
    if (!Original || Original->GetInternalCompositeFont().DefaultTypeface.Fonts.IsEmpty()) return 1;

    const FString FontPath = FPaths::Combine(FPlatformMisc::GetEnvironmentVariable(TEXT("SystemRoot")), TEXT("Fonts/simhei.ttf"));
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *FontPath))
    {
        UE_LOG(LogRoomPunctuationFont, Error, TEXT("Cannot read SimHei font: %s"), *FontPath);
        return 1;
    }
    const FString FaceName = TEXT("SimHei_Punctuation");
    UPackage* FacePackage = CreatePackage(*(TEXT("/Game/UI/Room/Fonts/") + FaceName));
    UFontFace* Face = NewObject<UFontFace>(FacePackage, *FaceName, RF_Public | RF_Standalone);
    Face->SourceFilename = FontPath;
    Face->LoadingPolicy = EFontLoadingPolicy::Inline;
    Face->FontFaceData = FFontFaceData::MakeFontFaceData(MoveTemp(Bytes));
    Face->CacheSubFaces();
    FAssetRegistryModule::AssetCreated(Face);

    const FString FontName = TEXT("IPix_HeiPunctuation_Font");
    UPackage* FontPackage = CreatePackage(*(TEXT("/Game/UI/Room/Fonts/") + FontName));
    UFont* Mixed = DuplicateObject<UFont>(Original, FontPackage, *FontName);
    Mixed->SetFlags(RF_Public | RF_Standalone);
    FCompositeSubFont Punctuation;
    Punctuation.EditorName = TEXT("SimHei punctuation only");
    for (const FTypefaceEntry& Entry : Original->GetInternalCompositeFont().DefaultTypeface.Fonts)
    {
        FTypefaceEntry& Replacement = Punctuation.Typeface.Fonts.AddDefaulted_GetRef();
        Replacement.Name = Entry.Name;
        Replacement.Font = FFontData(Face);
    }
    // Single-character ranges prevent changing letters, numbers, spaces or Chinese ideographs.
    const FString Marks = TEXT("，。？！；：、…—–·“”‘’（）【】《》〈〉「」『』〔〕［］｛｝～﹏﹐﹑﹒﹔﹕﹖﹗﹙﹚﹛﹜﹝﹞");
    TSet<int32> Codepoints;
    for (TCHAR Mark : Marks) Codepoints.Add(static_cast<int32>(Mark));
    for (const auto& Bounds : { TPair<int32, int32>(0x21, 0x2F), {0x3A, 0x40}, {0x5B, 0x60}, {0x7B, 0x7E} })
        for (int32 Code = Bounds.Key; Code <= Bounds.Value; ++Code) Codepoints.Add(Code);
    // Fullwidth equivalents of ASCII punctuation, while excluding fullwidth letters and digits.
    TArray<int32> Sorted = Codepoints.Array();
    for (int32 Code : Sorted)
        if (Code >= 0x21 && Code <= 0x7E) Codepoints.Add(Code + 0xFEE0);
    Sorted = Codepoints.Array();
    Sorted.Sort();
    for (int32 Code : Sorted) Punctuation.CharacterRanges.Add(FInt32Range::Inclusive(Code, Code));
    Mixed->GetMutableInternalCompositeFont().SubTypefaces.Insert(Punctuation, 0);
    Mixed->GetMutableInternalCompositeFont().MakeDirty();
    FAssetRegistryModule::AssetCreated(Mixed);

    // Confirm default typeface entries were preserved and ordinary text never selects SimHei.
    const auto& Default = Mixed->GetInternalCompositeFont().DefaultTypeface.Fonts;
    const auto& Before = Original->GetInternalCompositeFont().DefaultTypeface.Fonts;
    for (int32 I = 0; I < Before.Num(); ++I)
        if (Default[I].Name != Before[I].Name || Default[I].Font.GetFontFaceAsset() != Before[I].Font.GetFontFaceAsset()) return 1;
    for (int32 Code : { 0x4F60, 0x6211, 0x41, 0x61, 0x30, 0x20 })
        if (Codepoints.Contains(Code)) return 1;
    for (int32 Code : { 0x3002, 0xFF1F, 0xFF01, 0xFF0C, 0x2026 })
        if (!Codepoints.Contains(Code)) return 1;

    for (UObject* Asset : { static_cast<UObject*>(Face), static_cast<UObject*>(Mixed) })
    {
        UPackage* Package = Asset->GetOutermost();
        Package->MarkPackageDirty();
        FSavePackageArgs Args;
        Args.TopLevelFlags = RF_Public | RF_Standalone;
        const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
        if (!UPackage::SavePackage(Package, Asset, *Filename, Args)) return 1;
    }
    UE_LOG(LogRoomPunctuationFont, Display,
        TEXT("Built %s: %d punctuation overrides, %d original typeface entries preserved. SimHei embedded; no system font dependency at runtime. Original assets unchanged."),
        *Mixed->GetPathName(), Codepoints.Num(), Default.Num());
    return 0;
}
