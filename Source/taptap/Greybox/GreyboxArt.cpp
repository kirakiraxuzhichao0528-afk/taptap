#include "Greybox/GreyboxArt.h"
#include "Greybox/ClayLevelArt.h"
#include "Engine/Texture2D.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#if WITH_EDITOR
#include "TextureCompiler.h"
#endif
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

// ============================================================================
// FArtCanvas
// ============================================================================

FArtCanvas::FArtCanvas(float InWidth, float InHeight, float InPixelsPerUnit)
	: Width(InWidth)
	, Height(InHeight)
	, PPU(InPixelsPerUnit)
{
	PixelsX = FMath::Clamp(FMath::CeilToInt(Width * PPU), 1, 4096);
	PixelsY = FMath::Clamp(FMath::CeilToInt(Height * PPU), 1, 4096);
	Pixels.SetNumZeroed(PixelsX * PixelsY);
}

FVector2f FArtCanvas::PixelCenter(int32 X, int32 Y) const
{
	return FVector2f((X + 0.5f) / PPU, (PixelsY - Y - 0.5f) / PPU);
}

void FArtCanvas::Blend(int32 Index, const FLinearColor& C, float Coverage)
{
	const float A = FMath::Clamp(C.A * Coverage, 0.f, 1.f);
	if (A <= 0.f)
	{
		return;
	}
	FLinearColor& D = Pixels[Index];
	const float Wd = D.A * (1.f - A);
	const float OutA = A + Wd;
	D.R = (C.R * A + D.R * Wd) / OutA;
	D.G = (C.G * A + D.G * Wd) / OutA;
	D.B = (C.B * A + D.B * Wd) / OutA;
	D.A = OutA;
}

void FArtCanvas::Fill(FSdf Sdf, const FLinearColor& Color)
{
	for (int32 Y = 0; Y < PixelsY; ++Y)
	{
		for (int32 X = 0; X < PixelsX; ++X)
		{
			const float D = Sdf(PixelCenter(X, Y));
			Blend(Y * PixelsX + X, Color, FMath::Clamp(0.5f - D * PPU, 0.f, 1.f));
		}
	}
}

void FArtCanvas::FillFn(FSdf Sdf, FColorFn ColorFn)
{
	for (int32 Y = 0; Y < PixelsY; ++Y)
	{
		for (int32 X = 0; X < PixelsX; ++X)
		{
			const FVector2f P = PixelCenter(X, Y);
			const float Coverage = FMath::Clamp(0.5f - Sdf(P) * PPU, 0.f, 1.f);
			if (Coverage > 0.f)
			{
				Blend(Y * PixelsX + X, ColorFn(P), Coverage);
			}
		}
	}
}

void FArtCanvas::Stroke(FSdf Sdf, const FLinearColor& Color, float LineWidth)
{
	const float HalfW = LineWidth * 0.5f;
	Fill([&](const FVector2f& P) { return FMath::Abs(Sdf(P) + HalfW) - HalfW; }, Color);
}

void FArtCanvas::Shape(FSdf Sdf, const FLinearColor& FillColor, const FLinearColor& LineColor, float LineWidth)
{
	Fill(Sdf, FillColor);
	if (LineWidth > 0.f)
	{
		Stroke(Sdf, LineColor, LineWidth);
	}
}

void FArtCanvas::Paint(FColorFn PixelFn)
{
	for (int32 Y = 0; Y < PixelsY; ++Y)
	{
		for (int32 X = 0; X < PixelsX; ++X)
		{
			Blend(Y * PixelsX + X, PixelFn(PixelCenter(X, Y)), 1.f);
		}
	}
}

TArray<FColor> FArtCanvas::ToColors() const
{
	TArray<FColor> Out;
	Out.SetNumUninitialized(Pixels.Num());
	for (int32 i = 0; i < Pixels.Num(); ++i)
	{
		const FLinearColor& P = Pixels[i];
		// 数值本身就是 sRGB，直接量化
		Out[i] = FColor(
			(uint8)FMath::RoundToInt(FMath::Clamp(P.R, 0.f, 1.f) * 255.f),
			(uint8)FMath::RoundToInt(FMath::Clamp(P.G, 0.f, 1.f) * 255.f),
			(uint8)FMath::RoundToInt(FMath::Clamp(P.B, 0.f, 1.f) * 255.f),
			(uint8)FMath::RoundToInt(FMath::Clamp(P.A, 0.f, 1.f) * 255.f));
	}
	return Out;
}

// ============================================================================
// SDF
// ============================================================================

float ArtSdf::Circle(const FVector2f& P, const FVector2f& C, float R)
{
	return (P - C).Size() - R;
}

float ArtSdf::Box(const FVector2f& P, const FVector2f& C, const FVector2f& Half, float Round)
{
	const FVector2f Q = (P - C).GetAbs() - Half + FVector2f(Round, Round);
	return FVector2f(FMath::Max(Q.X, 0.f), FMath::Max(Q.Y, 0.f)).Size() + FMath::Min(FMath::Max(Q.X, Q.Y), 0.f) - Round;
}

float ArtSdf::Segment(const FVector2f& P, const FVector2f& A, const FVector2f& B, float R)
{
	const FVector2f PA = P - A;
	const FVector2f BA = B - A;
	const float H = FMath::Clamp(FVector2f::DotProduct(PA, BA) / FMath::Max(FVector2f::DotProduct(BA, BA), 1e-6f), 0.f, 1.f);
	return (PA - BA * H).Size() - R;
}

float ArtSdf::Polygon(const FVector2f& P, const TArray<FVector2f>& V)
{
	float D = FVector2f::DotProduct(P - V[0], P - V[0]);
	float S = 1.f;
	for (int32 i = 0, j = V.Num() - 1; i < V.Num(); j = i, ++i)
	{
		const FVector2f E = V[j] - V[i];
		const FVector2f W = P - V[i];
		const FVector2f B = W - E * FMath::Clamp(FVector2f::DotProduct(W, E) / FVector2f::DotProduct(E, E), 0.f, 1.f);
		D = FMath::Min(D, FVector2f::DotProduct(B, B));
		const bool C1 = P.Y >= V[i].Y;
		const bool C2 = P.Y < V[j].Y;
		const bool C3 = E.X * W.Y > E.Y * W.X;
		if ((C1 && C2 && C3) || (!C1 && !C2 && !C3))
		{
			S = -S;
		}
	}
	return S * FMath::Sqrt(D);
}

float ArtSdf::Ellipse(const FVector2f& P, const FVector2f& C, const FVector2f& R)
{
	// 近似椭圆距离
	const FVector2f Q = P - C;
	const float K0 = (Q / R).Size();
	const float K1 = (Q / (R * R)).Size();
	return K1 > 1e-6f ? K0 * (K0 - 1.f) / K1 : -FMath::Min(R.X, R.Y);
}

float ArtSdf::SmoothMin(float A, float B, float K)
{
	const float H = FMath::Clamp(0.5f + 0.5f * (B - A) / K, 0.f, 1.f);
	return FMath::Lerp(B, A, H) - K * H * (1.f - H);
}

TArray<FVector2f> ArtSdf::StarPoints(const FVector2f& C, float ROuter, float RInner, int32 Points, float RotDeg)
{
	TArray<FVector2f> Out;
	for (int32 i = 0; i < Points * 2; ++i)
	{
		const float R = (i % 2 == 0) ? ROuter : RInner;
		const float A = FMath::DegreesToRadians(RotDeg + i * 180.f / Points);
		Out.Add(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * R);
	}
	return Out;
}

// ============================================================================
// Subsystem
// ============================================================================

UGreyboxArtSubsystem* UGreyboxArtSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<UGreyboxArtSubsystem>() : nullptr;
}

UTexture2D* UGreyboxArtSubsystem::GetOrPaint(const FString& Key, float Width, float Height, float PPU, TFunctionRef<void(FArtCanvas&)> Painter)
{
	if (TObjectPtr<UTexture2D>* Found = Textures.Find(Key))
	{
		return *Found;
	}

	FArtCanvas Canvas(Width, Height, PPU);
	Painter(Canvas);

	FPixels& Px = PixelCache.Add(Key);
	Px.W = Canvas.PixelsX;
	Px.H = Canvas.PixelsY;
	Px.Data = Canvas.ToColors();

	const TConstArrayView64<uint8> Bytes(reinterpret_cast<const uint8*>(Px.Data.GetData()), (int64)Px.Data.Num() * sizeof(FColor));
	UTexture2D* Tex = UTexture2D::CreateTransient(Px.W, Px.H, PF_B8G8R8A8, NAME_None, Bytes);
	if (Tex)
	{
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = TA_Clamp;
		Tex->AddressY = TA_Clamp;
		Tex->LODGroup = TEXTUREGROUP_UI;
		Tex->NeverStream = true;
		Tex->UpdateResource();
	}
	Textures.Add(Key, Tex);
	return Tex;
}

int32 UGreyboxArtSubsystem::ExportAll(const FString& Directory) const
{
	IFileManager::Get().MakeDirectory(*Directory, true);
	int32 Count = 0;
	for (const TPair<FString, FPixels>& Pair : PixelCache)
	{
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Pair.Value.W, Pair.Value.H, TArrayView64<const FColor>(Pair.Value.Data.GetData(), Pair.Value.Data.Num()), Png);
		if (FFileHelper::SaveArrayToFile(Png, *(Directory / Pair.Key + TEXT(".png"))))
		{
			++Count;
		}
	}
	return Count;
}

void UGreyboxArtSubsystem::ReloadManifest()
{
	Manifest.Reset();
	LoadedArt.Reset();
	bManifestLoaded = true;

	FString Text;
	const FString Path = FPaths::ProjectContentDir() / TEXT("Art/ArtManifest.json");
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Art] 找不到资源清单 %s，全部使用灰盒图"), *Path);
		return;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogTemp, Error, TEXT("[Art] 资源清单解析失败：%s"), *Path);
		return;
	}
	const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
	if (!Root->TryGetArrayField(TEXT("textures"), Entries))
	{
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Entries)
	{
		const TSharedPtr<FJsonObject>* Obj = nullptr;
		if (!Value->TryGetObject(Obj))
		{
			continue;
		}
		FString Key;
		FManifestEntry Entry;
		if (!(*Obj)->TryGetStringField(TEXT("key"), Key) || !(*Obj)->TryGetStringField(TEXT("asset"), Entry.Asset))
		{
			continue;
		}
		const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
		if ((*Obj)->TryGetArrayField(TEXT("pivot"), Pair) && Pair->Num() == 2)
		{
			Entry.Pivot = FVector2D((*Pair)[0]->AsNumber(), (*Pair)[1]->AsNumber());
		}
		if ((*Obj)->TryGetArrayField(TEXT("size"), Pair) && Pair->Num() == 2)
		{
			Entry.Size = FVector2D((*Pair)[0]->AsNumber(), (*Pair)[1]->AsNumber());
		}
		Manifest.Add(Key, Entry);
	}
}

FGreyArt UGreyboxArtSubsystem::FindArt(const FString& Key)
{
	if (!bManifestLoaded)
	{
		ReloadManifest();
	}
	FGreyArt Art;
	const FManifestEntry* Entry = Manifest.Find(Key);
	if (!Entry)
	{
		return Art;
	}
	UTexture2D* Tex = nullptr;
	if (TObjectPtr<UTexture2D>* Cached = LoadedArt.Find(Key))
	{
		Tex = *Cached;
	}
	else
	{
		// "/Game/Art/Common/T_Frame" → "/Game/Art/Common/T_Frame.T_Frame"
		const FString ObjectPath = Entry->Asset + TEXT(".") + FPaths::GetBaseFilename(Entry->Asset);
		Tex = LoadObject<UTexture2D>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
#if WITH_EDITOR
		// 编辑器里贴图是异步编译的，编译完成前尺寸为 0、显示为默认图；这里等它编译完
		if (Tex)
		{
			FTextureCompilingManager::Get().FinishCompilation({ Tex });
		}
#endif
		LoadedArt.Add(Key, Tex);
		if (!Tex)
		{
			UE_LOG(LogTemp, Display, TEXT("[Art] %s 还没导入（%s），使用灰盒图"), *Key, *Entry->Asset);
		}
	}
	if (Tex)
	{
		Art.Texture = Tex;
		Art.Pivot = Entry->Pivot;
		const FIntPoint Imported = Tex->GetImportedSize(); // 原图尺寸（不受 mipmap / 压缩影响）
		Art.Size = Entry->Size.IsNearlyZero() ? FVector2D(Imported.X, Imported.Y) : Entry->Size;
	}
	return Art;
}

// ============================================================================
// 素材
// ============================================================================

FGreyArt GreyArt::FromManifest(const UObject* Ctx, const FString& Key, TFunctionRef<FGreyArt()> Fallback)
{
	if (UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(Ctx))
	{
		const FGreyArt Art = Sub->FindArt(Key);
		if (Art.Texture)
		{
			return Art;
		}
	}
	return Fallback();
}

bool GreyArt::HasManifestArt(const UObject* Ctx, const FString& Key)
{
	UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(Ctx);
	return Sub && Sub->FindArt(Key).Texture != nullptr;
}

namespace
{
	FLinearColor Hex(uint32 RGB, float A = 1.f)
	{
		return FLinearColor(((RGB >> 16) & 255) / 255.f, ((RGB >> 8) & 255) / 255.f, (RGB & 255) / 255.f, A);
	}

	// 调色板（取自设计文档的灰盒示意图）
	namespace Pal
	{
		const FLinearColor Clay = Hex(0xE8844A);
		const FLinearColor ClayLight = Hex(0xF5AE7C);
		const FLinearColor ClayLine = Hex(0xA9522A);
		const FLinearColor Purple = Hex(0xB494EC);
		const FLinearColor PurpleLight = Hex(0xD3C1F7);
		const FLinearColor PurpleLine = Hex(0x7D5BC6);
		const FLinearColor Ring = Hex(0x7B4ECC);
		const FLinearColor RingLight = Hex(0xA985EC);
		const FLinearColor RingLine = Hex(0x54309C);
		const FLinearColor Stick = Hex(0x7E767B);
		const FLinearColor StickLight = Hex(0x9E969B);
		const FLinearColor Pink = Hex(0xF3C3D5);
		const FLinearColor PinkLine = Hex(0xC76F92);
		const FLinearColor Star = Hex(0xF8CB3A);
		const FLinearColor StarLine = Hex(0xD39A12);
		const FLinearColor Fish = Hex(0x66C184);
		const FLinearColor FishBelly = Hex(0xA4DEB5);
		const FLinearColor FishLine = Hex(0x2F8A50);
		const FLinearColor Jelly = Hex(0xBE95EE);
		const FLinearColor JellyLine = Hex(0x8A5CC8);
		const FLinearColor Seesaw = Hex(0xF2C94C);
		const FLinearColor SeesawLine = Hex(0xC9981F);
		const FLinearColor Grey = Hex(0x7B7378);
		const FLinearColor GreyLine = Hex(0x5A5358);
		const FLinearColor Dark = Hex(0x3B2420);
		const FLinearColor White = FLinearColor(1.f, 1.f, 1.f, 1.f);
	}

	constexpr float DefaultPPU = 1.5f;

	FGreyArt MakeArt(const UObject* Ctx, const FString& Key, float W, float H, float PPU, const FVector2D& Pivot, TFunctionRef<void(FArtCanvas&)> Painter)
	{
		FGreyArt Art;
		Art.Size = FVector2D(W, H);
		Art.Pivot = Pivot;
		if (UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(Ctx))
		{
			Art.Texture = Sub->GetOrPaint(Key, W, H, PPU, Painter);
		}
		return Art;
	}

	FVector2f ClaySizeF(EClayShape Shape)
	{
		const FVector2D S = GreyArt::ClaySize(Shape);
		return FVector2f((float)S.X, (float)S.Y);
	}

	const TCHAR* ClayName(EClayShape Shape)
	{
		switch (Shape)
		{
		case EClayShape::Bar: return TEXT("bar");
		case EClayShape::Triangle: return TEXT("triangle");
		default: return TEXT("block");
		}
	}

	// 粘土形状 SDF（以中心 C 为原点）
	float ClaySdf(EClayShape Shape, const FVector2f& P, const FVector2f& C)
	{
		const FVector2f H = ClaySizeF(Shape) * 0.5f;
		switch (Shape)
		{
		case EClayShape::Bar:
			return ArtSdf::Box(P, C, H, FMath::Min(H.Y * 0.8f, 10.f));
		case EClayShape::Triangle:
		{
			// 轻微圆角：先缩小再外扩
			const TArray<FVector2f> V = { C + FVector2f(0.f, -H.Y + 3.f), C + FVector2f(H.X - 2.5f, H.Y - 2.f), C + FVector2f(-H.X + 2.5f, H.Y - 2.f) };
			return ArtSdf::Polygon(P, V) - 2.f;
		}
		default:
			return ArtSdf::Box(P, C, H, H.X * 0.3f);
		}
	}
}

FVector2D GreyArt::ClaySize(EClayShape Shape)
{
	// 默认值 = 粘土美术图的原尺寸（关卡尺寸文件里没写时也和图一致），再乘本关的 clayScale
	const float Scale = FClayTuning::Get().ClayScale;
	switch (Shape)
	{
	case EClayShape::Bar:
	{
		const FVector2D Art = FClayLevelArt::SizeRaw(TEXT("ClayBar"), FVector2D(12.0, 145.0)) * Scale;
		return FVector2D(Art.Y, Art.X); // 美术是竖图，碰撞横放
	}
	case EClayShape::Triangle: return FClayLevelArt::SizeRaw(TEXT("ClayTriangle"), FVector2D(100.0, 86.0)) * Scale;
	default: return FClayLevelArt::SizeRaw(TEXT("ClayBlock"), FVector2D(90.0, 90.0)) * Scale;
	}
}

FVector2D GreyArt::TriangleTip()
{
	return FVector2D(0.0, -ClaySize(EClayShape::Triangle).Y * 0.5);
}

void GreyArt::ClayOutline(EClayShape Shape, TArray<FVector2D>& Out, float Inflate)
{
	Out.Reset();
	const FVector2D H = ClaySize(Shape) * 0.5;
	switch (Shape)
	{
	case EClayShape::Triangle:
	{
		// 尖端默认朝下的等腰三角形。按内心缩放实现外扩：内切圆半径 r = 底 × 高 / (底 + 两腰)
		const double Base = H.X * 2.0, Height = H.Y * 2.0;
		const double Side = FMath::Sqrt(H.X * H.X + Height * Height);
		const double R = Base * Height / (Base + Side * 2.0);
		const FVector2D Incenter(0.0, H.Y - R);
		const double Scale = (R + Inflate) / R;
		const FVector2D Verts[3] = { FVector2D(0.0, -H.Y), FVector2D(H.X, H.Y), FVector2D(-H.X, H.Y) };
		for (const FVector2D& V : Verts)
		{
			Out.Add(Incenter + (V - Incenter) * Scale);
		}
		break;
	}
	default:
	{
		const double X = H.X + Inflate, Y = H.Y + Inflate;
		Out = { FVector2D(-X, -Y), FVector2D(X, -Y), FVector2D(X, Y), FVector2D(-X, Y) };
		break;
	}
	}
}

FGreyArt GreyArt::ClayArt(const UObject* Ctx, EClayShape Shape, float& OutRotation)
{
	const TCHAR* Key = Shape == EClayShape::Bar ? TEXT("L1.ClayBar") : (Shape == EClayShape::Triangle ? TEXT("L1.ClayTriangle") : TEXT("L1.ClayBlock"));
	if (HasManifestArt(Ctx, Key))
	{
		OutRotation = Shape == EClayShape::Bar ? 90.f : (Shape == EClayShape::Triangle ? 180.f : 0.f);
		return FromManifest(Ctx, Key, [&] { return Clay(Ctx, Shape); });
	}
	OutRotation = 0.f;
	return Clay(Ctx, Shape);
}

FGreyArt GreyArt::Background(const UObject* Ctx)
{
	const FClayTuning& T = FClayTuning::Get();
	const float W = T.LevelLength, H = T.LevelHeight, Line = T.UpperLineZ;
	return MakeArt(Ctx, FString::Printf(TEXT("bg_%dx%d"), (int32)W, (int32)H), W, H, 1.f, FVector2D(0.0, 0.0), [&](FArtCanvas& C)
	{
		const FLinearColor Upper = Hex(0xEDC6D8), Lower = Hex(0xF5E2EA), LowerDeep = Hex(0xEFD3DF);
		const FLinearColor DotUp = Hex(0xE0AFC5), DotLow = Hex(0xE9C9D7);
		C.Paint([&](const FVector2f& P)
		{
			const bool bUp = P.Y > Line;
			FLinearColor Col = bUp ? Upper : FMath::Lerp(LowerDeep, Lower, FMath::Clamp(P.Y / Line, 0.f, 1.f));
			// 圆点底纹：隔行错开
			const float Cell = 44.f;
			const int32 Row = FMath::FloorToInt(P.Y / Cell);
			const float Ox = (Row % 2) ? Cell * 0.5f : 0.f;
			const FVector2f Local(FMath::Fmod(P.X + Ox + Cell * 10.f, Cell) - Cell * 0.5f, FMath::Fmod(P.Y, Cell) - Cell * 0.5f);
			const float Dot = FMath::Clamp(0.5f - (Local.Size() - 2.4f), 0.f, 1.f);
			Col = FMath::Lerp(Col, bUp ? DotUp : DotLow, Dot);
			Col.A = 1.f;
			return Col;
		});
		// 分界虚线
		C.Fill([&](const FVector2f& P)
		{
			const float Dash = FMath::Fmod(P.X, 24.f) < 14.f ? 0.f : 100.f;
			return FMath::Abs(P.Y - Line) - 1.4f + Dash;
		}, Hex(0xC47C9C));
		// 水面高光
		C.Paint([&](const FVector2f& P)
		{
			const float A = FMath::Clamp((P.Y - (H - 30.f)) / 30.f, 0.f, 1.f) * 0.35f;
			return FLinearColor(1.f, 1.f, 1.f, A);
		});
	});
}

FGreyArt GreyArt::Ground(const UObject* Ctx)
{
	const FClayTuning& T = FClayTuning::Get();
	const float W = T.LevelLength, H = 80.f, Top = 40.f;
	return MakeArt(Ctx, FString::Printf(TEXT("ground_%d"), (int32)W), W, H, 1.f, FVector2D(0.0, 0.5), [&](FArtCanvas& C)
	{
		auto Wave = [&](float X) { return Top + 4.f * FMath::Sin(X * 0.018f) + 3.f * FMath::Sin(X * 0.043f + 1.3f) - 2.f; };
		C.FillFn([&](const FVector2f& P) { return P.Y - Wave(P.X); }, [&](const FVector2f& P)
		{
			return FMath::Lerp(Hex(0xC9ACBC), Hex(0xDCC5D1), FMath::Clamp(P.Y / Top, 0.f, 1.f));
		});
		C.Stroke([&](const FVector2f& P) { return P.Y - Wave(P.X); }, Hex(0xBF9CB0), 2.5f);
		// 小石子
		FRandomStream Rng(7);
		for (int32 i = 0; i < 40; ++i)
		{
			const FVector2f Pos(Rng.FRandRange(0.f, W), Rng.FRandRange(6.f, Top - 10.f));
			const FVector2f Rad(Rng.FRandRange(3.f, 7.f), Rng.FRandRange(2.f, 4.f));
			C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, Pos, Rad); }, Hex(0xBFA0B2, 0.8f));
		}
	});
}

FGreyArt GreyArt::Player(const UObject* Ctx)
{
	// 画成 100x130 的标准尺寸，运行时按身体块数缩放
	return MakeArt(Ctx, TEXT("player"), 100.f, 130.f, 2.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f HeadC(52.f, 90.f);
		auto Body = [&](const FVector2f& P)
		{
			const float Head = ArtSdf::Circle(P, HeadC, 34.f);
			const float Torso = ArtSdf::Box(P, FVector2f(50.f, 38.f), FVector2f(38.f, 34.f), 26.f);
			return ArtSdf::SmoothMin(Head, Torso, 12.f);
		};
		C.FillFn(Body, [&](const FVector2f& P)
		{
			return FMath::Lerp(Pal::Clay, Pal::ClayLight, FMath::Clamp((P.Y - 40.f) / 90.f, 0.f, 1.f) * 0.6f);
		});
		C.Stroke(Body, Pal::ClayLine, 3.5f);
		// 高光
		C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, FVector2f(36.f, 108.f), FVector2f(9.f, 5.f)); }, FLinearColor(1.f, 1.f, 1.f, 0.55f));
		// 眼睛（朝右）
		for (float Ex : { 54.f, 72.f })
		{
			C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, FVector2f(Ex, 90.f), FVector2f(4.5f, 7.f)); }, Pal::Dark);
			C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(Ex + 1.5f, 93.f), 1.8f); }, Pal::White);
		}
		// 腮红
		C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, FVector2f(80.f, 78.f), FVector2f(6.f, 3.5f)); }, Hex(0xF07A7A, 0.5f));
		// 手指按痕（粘土质感）
		C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(34.f, 36.f), 7.f); }, FLinearColor(Pal::ClayLine.R, Pal::ClayLine.G, Pal::ClayLine.B, 0.25f), 2.f);
	});
}

FGreyArt GreyArt::Clay(const UObject* Ctx, EClayShape Shape)
{
	const FVector2f S = ClaySizeF(Shape);
	const float Pad = 3.f;
	return MakeArt(Ctx, FString::Printf(TEXT("clay_%s"), ClayName(Shape)), S.X + Pad * 2.f, S.Y + Pad * 2.f, 2.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f Ctr = FVector2f(S.X * 0.5f + Pad, S.Y * 0.5f + Pad);
		auto Sdf = [&](const FVector2f& P) { return ClaySdf(Shape, P, Ctr); };
		C.FillFn(Sdf, [&](const FVector2f& P)
		{
			return FMath::Lerp(Pal::Clay, Pal::ClayLight, FMath::Clamp((P.Y - Ctr.Y) / S.Y + 0.3f, 0.f, 1.f) * 0.5f);
		});
		C.Stroke(Sdf, Pal::ClayLine, 3.f);
		// 指纹纹理
		C.Fill([&](const FVector2f& P)
		{
			const float D = Sdf(P);
			if (D > -6.f) return 100.f;
			const float R = (P - Ctr).Size();
			return FMath::Abs(FMath::Fmod(R + 100.f, 7.f) - 3.5f) - 0.6f;
		}, FLinearColor(Pal::ClayLine.R, Pal::ClayLine.G, Pal::ClayLine.B, 0.12f));
		// 高光
		C.Fill([&](const FVector2f& P)
		{
			return ArtSdf::Ellipse(P, Ctr + FVector2f(-S.X * 0.22f, S.Y * 0.22f), FVector2f(FMath::Min(S.X * 0.12f, 10.f), FMath::Min(S.Y * 0.08f, 4.f)));
		}, FLinearColor(1.f, 1.f, 1.f, 0.5f));
	});
}

FGreyArt GreyArt::ClayGhost(const UObject* Ctx, EClayShape Shape)
{
	const FVector2f S = ClaySizeF(Shape);
	const float Pad = 3.f;
	return MakeArt(Ctx, FString::Printf(TEXT("clay_%s_ghost"), ClayName(Shape)), S.X + Pad * 2.f, S.Y + Pad * 2.f, 2.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f Ctr = FVector2f(S.X * 0.5f + Pad, S.Y * 0.5f + Pad);
		auto Sdf = [&](const FVector2f& P) { return ClaySdf(Shape, P, Ctr); };
		C.Fill(Sdf, FLinearColor(1.f, 1.f, 1.f, 0.45f));
		// 虚线描边
		C.Fill([&](const FVector2f& P)
		{
			const float D = FMath::Abs(Sdf(P) + 1.5f) - 1.5f;
			const float Dash = FMath::Fmod(P.X + P.Y + 400.f, 14.f) < 8.f ? 0.f : 100.f;
			return D + Dash;
		}, FLinearColor(1.f, 1.f, 1.f, 1.f));
	});
}

FGreyArt GreyArt::ClayGlow(const UObject* Ctx, EClayShape Shape)
{
	const FVector2f S = ClaySizeF(Shape);
	const float Pad = 14.f;
	return MakeArt(Ctx, FString::Printf(TEXT("clay_%s_glow"), ClayName(Shape)), S.X + Pad * 2.f, S.Y + Pad * 2.f, 1.5f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f Ctr = FVector2f(S.X * 0.5f + Pad, S.Y * 0.5f + Pad);
		C.Paint([&](const FVector2f& P)
		{
			const float D = ClaySdf(Shape, P, Ctr);
			const float A = D < 0.f ? 0.f : FMath::Pow(FMath::Clamp(1.f - D / 12.f, 0.f, 1.f), 1.5f);
			return FLinearColor(1.f, 1.f, 1.f, A);
		});
	});
}

FGreyArt GreyArt::ArrowDown(const UObject* Ctx)
{
	return MakeArt(Ctx, TEXT("arrow_down"), 40.f, 56.f, 2.f, FVector2D(0.5, 1.0), [&](FArtCanvas& C)
	{
		const TArray<FVector2f> Head = { FVector2f(20.f, 3.f), FVector2f(37.f, 24.f), FVector2f(3.f, 24.f) };
		auto Sdf = [&](const FVector2f& P)
		{
			return FMath::Min(ArtSdf::Polygon(P, Head) - 1.5f, ArtSdf::Box(P, FVector2f(20.f, 38.f), FVector2f(6.f, 16.f), 3.f));
		};
		C.Shape(Sdf, Pal::White, FLinearColor(0.f, 0.f, 0.f, 0.35f), 2.f);
	});
}

FGreyArt GreyArt::RangeRing(const UObject* Ctx, float Radius)
{
	const float Size = Radius * 2.f + 8.f;
	return MakeArt(Ctx, FString::Printf(TEXT("range_%d"), (int32)Radius), Size, Size, 0.75f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f Ctr(Size * 0.5f, Size * 0.5f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, Ctr, Radius); }, FLinearColor(1.f, 1.f, 1.f, 0.10f));
		C.Fill([&](const FVector2f& P)
		{
			const FVector2f D = P - Ctr;
			const float Ang = FMath::Atan2(D.Y, D.X) * Radius; // 弧长
			const float Dash = FMath::Fmod(Ang + 10000.f, 26.f) < 15.f ? 0.f : 100.f;
			return FMath::Abs(D.Size() - Radius + 2.5f) - 2.5f + Dash;
		}, FLinearColor(1.f, 1.f, 1.f, 0.95f));
	});
}

FGreyArt GreyArt::PumpBase(const UObject* Ctx, float W, float H)
{
	return MakeArt(Ctx, FString::Printf(TEXT("pump_%dx%d"), (int32)W, (int32)H), W, H, DefaultPPU, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
	{
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 1.f, H * 0.5f - 1.f), 10.f); };
		C.FillFn(Sdf, [&](const FVector2f& P) { return FMath::Lerp(Hex(0x9E7DE0), Pal::Purple, FMath::Clamp(P.Y / H, 0.f, 1.f)); });
		C.Stroke(Sdf, Pal::PurpleLine, 3.f);
		// 出水格栅
		for (int32 i = -1; i <= 1; ++i)
		{
			const FVector2f Slot(W * 0.5f + i * 14.f, H - 12.f);
			C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, Slot, FVector2f(3.f, 5.f), 2.5f); }, Pal::PurpleLine);
		}
		// 侧面螺丝
		for (float Sx : { 10.f, W - 10.f })
		{
			C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(Sx, H * 0.4f), 3.5f); }, Pal::PurpleLight, Pal::PurpleLine, 1.5f);
		}
	});
}

FGreyArt GreyArt::PumpPad(const UObject* Ctx, float W)
{
	const float H = 12.f;
	return MakeArt(Ctx, FString::Printf(TEXT("pump_pad_%d"), (int32)W), W, H, DefaultPPU, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
	{
		C.Shape([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 1.f, H * 0.5f - 1.f), 5.f); },
			Pal::PurpleLight, Pal::PurpleLine, 2.5f);
	});
}

FGreyArt GreyArt::FlowBeam(const UObject* Ctx)
{
	return MakeArt(Ctx, TEXT("flow_beam"), 64.f, 256.f, 1.f, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
	{
		C.Paint([&](const FVector2f& P)
		{
			const float X = FMath::Abs(P.X / 64.f - 0.5f) * 2.f;
			const float Edge = FMath::Pow(FMath::Clamp(1.f - X, 0.f, 1.f), 0.8f);
			const float Fade = FMath::Clamp((256.f - P.Y) / 60.f, 0.f, 1.f);
			FLinearColor Col = Hex(0xE78BB0);
			Col.A = 0.42f * Edge * Fade;
			return Col;
		});
	});
}

FGreyArt GreyArt::FlowChevron(const UObject* Ctx)
{
	return MakeArt(Ctx, TEXT("flow_chevron"), 44.f, 24.f, 2.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		C.Fill([&](const FVector2f& P)
		{
			return FMath::Min(ArtSdf::Segment(P, FVector2f(5.f, 5.f), FVector2f(22.f, 19.f), 3.f),
				ArtSdf::Segment(P, FVector2f(22.f, 19.f), FVector2f(39.f, 5.f), 3.f));
		}, Hex(0xC8507E, 0.9f));
	});
}

FGreyArt GreyArt::WaterBaby(const UObject* Ctx, float R)
{
	const float Size = R * 2.f + 4.f;
	return MakeArt(Ctx, FString::Printf(TEXT("waterbaby_%d"), (int32)R), Size, Size, DefaultPPU, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f Ctr(Size * 0.5f, Size * 0.5f);
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Circle(P, Ctr, R); };
		C.FillFn(Sdf, [&](const FVector2f& P)
		{
			const float T = FMath::Clamp((P - Ctr).Size() / R, 0.f, 1.f);
			FLinearColor Col = FMath::Lerp(Hex(0xFBE4EC), Pal::Pink, T * T);
			Col.A = FMath::Lerp(0.55f, 0.85f, T * T);
			return Col;
		});
		C.Stroke(Sdf, Pal::PinkLine, 3.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, Ctr + FVector2f(-R * 0.4f, R * 0.45f), FVector2f(R * 0.25f, R * 0.13f)); }, FLinearColor(1.f, 1.f, 1.f, 0.75f));
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, Ctr + FVector2f(R * 0.5f, -R * 0.45f), R * 0.06f); }, FLinearColor(1.f, 1.f, 1.f, 0.6f));
	});
}

FGreyArt GreyArt::Star(const UObject* Ctx)
{
	return MakeArt(Ctx, TEXT("star"), 50.f, 50.f, 2.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const TArray<FVector2f> Pts = ArtSdf::StarPoints(FVector2f(25.f, 24.f), 21.f, 9.5f, 5);
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Polygon(P, Pts) - 1.5f; };
		C.Shape(Sdf, Pal::Star, Pal::StarLine, 3.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, FVector2f(20.f, 30.f), FVector2f(4.f, 2.5f)); }, FLinearColor(1.f, 1.f, 1.f, 0.7f));
	});
}

FGreyArt GreyArt::Ring(const UObject* Ctx)
{
	const FClayTuning& T = FClayTuning::Get();
	const float Ro = T.RingOuter, Ri = T.RingInner, Size = Ro * 2.f + 4.f;
	return MakeArt(Ctx, FString::Printf(TEXT("ring_%d_%d"), (int32)Ro, (int32)Ri), Size, Size, 2.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f Ctr(Size * 0.5f, Size * 0.5f);
		auto Sdf = [&](const FVector2f& P) { return FMath::Abs((P - Ctr).Size() - (Ro + Ri) * 0.5f) - (Ro - Ri) * 0.5f; };
		C.FillFn(Sdf, [&](const FVector2f& P)
		{
			const FVector2f D = (P - Ctr).GetSafeNormal();
			const float Light = FMath::Clamp(FVector2f::DotProduct(D, FVector2f(-0.6f, 0.8f)), 0.f, 1.f);
			return FMath::Lerp(Pal::Ring, Pal::RingLight, Light * 0.8f);
		});
		C.Stroke(Sdf, Pal::RingLine, 2.5f);
	});
}

FGreyArt GreyArt::Stick(const UObject* Ctx, float H)
{
	const float W = 14.f;
	return MakeArt(Ctx, FString::Printf(TEXT("stick_%d"), (int32)H), W, H, DefaultPPU, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
	{
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 0.5f, H * 0.5f - 0.5f), 6.5f); };
		C.FillFn(Sdf, [&](const FVector2f& P) { return P.X < W * 0.4f ? Pal::StickLight : Pal::Stick; });
		C.Stroke(Sdf, Hex(0x5F585C), 1.5f);
	});
}

FGreyArt GreyArt::StakeGlow(const UObject* Ctx, float H, float BallZ, float BallR, float Pad)
{
	const float W = BallR * 2.f + Pad * 2.f;
	const float TotalH = H + Pad * 2.f;
	return MakeArt(Ctx, FString::Printf(TEXT("stake_glow_%d_%d_%d"), (int32)H, (int32)BallZ, (int32)BallR), W, TotalH, 1.f, FVector2D(0.5, Pad / TotalH), [&](FArtCanvas& C)
	{
		const float Cx = W * 0.5f;
		const FVector2f Ball(Cx, Pad + BallZ);
		C.Paint([&](const FVector2f& P)
		{
			// 尖刺（越往上越细）+ 球形底座
			const float T = FMath::Clamp((P.Y - Ball.Y) / FMath::Max(H - BallZ, 1.f), 0.f, 1.f);
			const float Spike = ArtSdf::Segment(P, Ball, FVector2f(Cx, Pad + H), FMath::Lerp(BallR * 0.35f, 1.5f, T));
			const float D = FMath::Min(Spike, ArtSdf::Circle(P, Ball, BallR));
			const float A = D < 0.f ? 0.85f : FMath::Pow(FMath::Clamp(1.f - D / Pad, 0.f, 1.f), 1.6f);
			return FLinearColor(1.f, 0.97f, 0.72f, A);
		});
	});
}

FGreyArt GreyArt::Fish(const UObject* Ctx)
{
	// 原点 = 鱼身中心，画布范围 x[-100,100] y[-40,80]
	const FVector2f O(100.f, 40.f);
	return MakeArt(Ctx, TEXT("fish"), 200.f, 120.f, DefaultPPU, FVector2D(0.5, 40.0 / 120.0), [&](FArtCanvas& C)
	{
		const TArray<FVector2f> Tail = { O + FVector2f(-55.f, 0.f), O + FVector2f(-96.f, -30.f), O + FVector2f(-96.f, 30.f) };
		const float SpikeBase = FClayLevelArt::Get(TEXT("Fish.SpikeBaseY"), 24.f), SpikeTip = FMath::Min(FClayLevelArt::Get(TEXT("Fish.SpikeTipY"), 75.f), 78.f);
		const TArray<FVector2f> Spike = { O + FVector2f(-10.f, SpikeBase - 4.f), O + FVector2f(10.f, SpikeBase - 4.f), O + FVector2f(0.f, SpikeTip) };
		const TArray<FVector2f> Fin = { O + FVector2f(-30.f, -22.f), O + FVector2f(-5.f, -22.f), O + FVector2f(-24.f, -38.f) };
		// 尖刺在身体后面
		C.Shape([&](const FVector2f& P) { return ArtSdf::Polygon(P, Spike) - 1.f; }, Hex(0x3E9C5E), Pal::FishLine, 2.5f);
		C.Shape([&](const FVector2f& P) { return ArtSdf::Polygon(P, Tail) - 2.f; }, Hex(0x4FAE6E), Pal::FishLine, 3.f);
		C.Shape([&](const FVector2f& P) { return ArtSdf::Polygon(P, Fin) - 1.f; }, Hex(0x4FAE6E), Pal::FishLine, 2.f);
		auto Body = [&](const FVector2f& P) { return ArtSdf::Ellipse(P, O, FVector2f(66.f, 31.f)); };
		C.FillFn(Body, [&](const FVector2f& P) { return P.Y < O.Y - 6.f ? Pal::FishBelly : Pal::Fish; });
		C.Stroke(Body, Pal::FishLine, 3.f);
		// 塑料玩具的分模线
		C.Fill([&](const FVector2f& P) { return FMath::Max(FMath::Abs(P.Y - (O.Y - 6.f)) - 0.8f, Body(P) + 3.f); }, FLinearColor(Pal::FishLine.R, Pal::FishLine.G, Pal::FishLine.B, 0.5f));
		C.Stroke([&](const FVector2f& P) { return ArtSdf::Ellipse(P, O + FVector2f(-38.f, 0.f), FVector2f(5.f, 20.f)); }, Pal::FishLine, 2.f);
		// 眼睛
		C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, O + FVector2f(40.f, 7.f), 8.f); }, Pal::White, Pal::FishLine, 2.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, O + FVector2f(42.f, 7.f), 4.f); }, Pal::Dark);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, O + FVector2f(-20.f, 18.f), FVector2f(14.f, 4.f)); }, FLinearColor(1.f, 1.f, 1.f, 0.45f));
	});
}

FGreyArt GreyArt::Jelly(const UObject* Ctx)
{
	// 原点 = 伞盖中心，画布 x[-45,45] y[-80,40]
	const FVector2f O(45.f, 80.f);
	return MakeArt(Ctx, TEXT("jelly"), 90.f, 120.f, DefaultPPU, FVector2D(0.5, 80.0 / 120.0), [&](FArtCanvas& C)
	{
		// 触手：正弦折线
		for (int32 k = 0; k < 4; ++k)
		{
			const float X0 = -24.f + k * 16.f;
			C.Fill([&](const FVector2f& P)
			{
				float D = 1000.f;
				FVector2f Prev = O + FVector2f(X0, -6.f);
				for (int32 s = 1; s <= 12; ++s)
				{
					const float Y = -6.f - s * 6.f;
					const FVector2f Cur = O + FVector2f(X0 + 4.f * FMath::Sin(s * 0.9f + k), Y);
					D = FMath::Min(D, ArtSdf::Segment(P, Prev, Cur, 2.f));
					Prev = Cur;
				}
				return D;
			}, Pal::JellyLine);
		}
		auto Dome = [&](const FVector2f& P)
		{
			const float E = ArtSdf::Ellipse(P, O + FVector2f(0.f, 2.f), FVector2f(40.f, 36.f));
			// 底边波浪
			const float Wave = O.Y - 6.f + 3.f * FMath::Sin((P.X - O.X) * 0.35f);
			return FMath::Max(E, Wave - P.Y);
		};
		C.FillFn(Dome, [&](const FVector2f& P) { return FMath::Lerp(Pal::Jelly, Hex(0xD9C0F7), FMath::Clamp((P.Y - O.Y) / 36.f, 0.f, 1.f)); });
		C.Stroke(Dome, Pal::JellyLine, 3.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, O + FVector2f(-16.f, 20.f), FVector2f(8.f, 5.f)); }, FLinearColor(1.f, 1.f, 1.f, 0.6f));
		for (float Ex : { -10.f, 10.f })
		{
			C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, O + FVector2f(Ex, 6.f), 3.f); }, Pal::Dark);
		}
	});
}

FGreyArt GreyArt::SeesawPlank(const UObject* Ctx, float Half)
{
	// 原点 = 板中心；右端有一个托住圆环的小槽
	const float W = Half * 2.f + 4.f, H = 18.f + 24.f * 2.f;
	const FVector2f O(W * 0.5f, H * 0.5f);
	const float InnerLip = Half - (FClayTuning::Get().RingOuter * 2.f + 6.f) - 12.f; // 与 ASeesaw 的槽一致
	return MakeArt(Ctx, FString::Printf(TEXT("seesaw_%d_%d"), (int32)Half, (int32)InnerLip), W, H, DefaultPPU, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		auto Plank = [&](const FVector2f& P)
		{
			float D = ArtSdf::Box(P, O, FVector2f(Half, 9.f), 7.f);
			// 槽两侧的挡板
			D = FMath::Min(D, ArtSdf::Box(P, O + FVector2f(Half - 4.f, 18.f), FVector2f(4.f, 12.f), 3.f));
			D = FMath::Min(D, ArtSdf::Box(P, O + FVector2f(InnerLip, 15.f), FVector2f(4.f, 9.f), 3.f));
			return D;
		};
		C.Shape(Plank, Pal::Seesaw, Pal::SeesawLine, 3.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, O + FVector2f(-Half * 0.3f, 3.f), FVector2f(Half * 0.45f, 1.5f), 1.5f); }, FLinearColor(1.f, 1.f, 1.f, 0.5f));
	});
}

FGreyArt GreyArt::SeesawPivot(const UObject* Ctx, float H)
{
	const float W = 70.f;
	return MakeArt(Ctx, FString::Printf(TEXT("seesaw_pivot_%d"), (int32)H), W, H, DefaultPPU, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
	{
		const TArray<FVector2f> Tri = { FVector2f(W * 0.5f, H - 6.f), FVector2f(W - 3.f, 2.f), FVector2f(3.f, 2.f) };
		C.Shape([&](const FVector2f& P) { return ArtSdf::Polygon(P, Tri) - 2.f; }, Pal::Grey, Pal::GreyLine, 3.f);
		C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(W * 0.5f, H - 9.f), 5.f); }, Hex(0xB9B1B6), Pal::GreyLine, 2.f);
	});
}

FGreyArt GreyArt::Platform(const UObject* Ctx, float W, float H)
{
	return MakeArt(Ctx, FString::Printf(TEXT("platform_%dx%d"), (int32)W, (int32)H), W, H, DefaultPPU, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 1.f, H * 0.5f - 1.f), FMath::Min(10.f, H * 0.4f)); };
		C.FillFn(Sdf, [&](const FVector2f& P) { return FMath::Lerp(Hex(0x9E7DE0), Pal::Purple, FMath::Clamp(P.Y / H, 0.f, 1.f)); });
		C.Stroke(Sdf, Pal::PurpleLine, 3.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H - 6.f), FVector2f(W * 0.5f - 12.f, 1.5f), 1.5f); }, FLinearColor(1.f, 1.f, 1.f, 0.45f));
	});
}

FGreyArt GreyArt::ExitDoor(const UObject* Ctx)
{
	const float W = 110.f, H = 160.f;
	return MakeArt(Ctx, TEXT("exit_door"), W, H, DefaultPPU, FVector2D(0.5, 0.0), [&](FArtCanvas& C)
	{
		auto Frame = [&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.5f - 2.f, H * 0.5f - 2.f), 14.f); };
		C.Fill(Frame, Hex(0xDDB2C6, 0.95f));
		// 虚线门框
		C.Fill([&](const FVector2f& P)
		{
			const float D = FMath::Abs(Frame(P) + 2.f) - 2.f;
			const float Dash = FMath::Fmod(P.X + P.Y + 400.f, 16.f) < 10.f ? 0.f : 100.f;
			return D + Dash;
		}, Hex(0x6C5864));
		// 门板（拱形）
		auto Door = [&](const FVector2f& P)
		{
			const float Box = ArtSdf::Box(P, FVector2f(W * 0.5f, 55.f), FVector2f(30.f, 47.f), 2.f);
			const float Arch = ArtSdf::Circle(P, FVector2f(W * 0.5f, 100.f), 30.f);
			return FMath::Min(Box, FMath::Max(Arch, 100.f - P.Y));
		};
		C.Shape(Door, Hex(0xB98AA2), Hex(0x6C5864), 3.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(W * 0.5f + 18.f, 58.f), 4.f); }, Pal::Star);
		// 向上的箭头提示
		C.Fill([&](const FVector2f& P)
		{
			return FMath::Min(ArtSdf::Segment(P, FVector2f(W * 0.5f - 10.f, 132.f), FVector2f(W * 0.5f, 142.f), 2.5f),
				ArtSdf::Segment(P, FVector2f(W * 0.5f + 10.f, 132.f), FVector2f(W * 0.5f, 142.f), 2.5f));
		}, Hex(0x6C5864));
	});
}

FGreyArt GreyArt::Bubble(const UObject* Ctx)
{
	return MakeArt(Ctx, TEXT("bubble"), 16.f, 16.f, 3.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(8.f, 8.f), 7.f); }, FLinearColor(1.f, 1.f, 1.f, 0.18f));
		C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(8.f, 8.f), 7.f); }, FLinearColor(1.f, 1.f, 1.f, 0.85f), 1.5f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(5.5f, 10.5f), 1.6f); }, Pal::White);
	});
}

FGreyArt GreyArt::Droplet(const UObject* Ctx)
{
	return MakeArt(Ctx, TEXT("droplet"), 14.f, 14.f, 3.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, FVector2f(7.f, 7.f), 5.5f); }, Pal::Pink, Pal::PinkLine, 1.5f);
	});
}

FGreyArt GreyArt::WheelCell(const UObject* Ctx)
{
	const float Ro = 124.f, Ri = 72.f, HalfAngle = 18.f, Size = Ro * 2.f + 4.f;
	return MakeArt(Ctx, TEXT("wheel_cell"), Size, Size, 1.5f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f O(Size * 0.5f, Size * 0.5f);
		auto Sector = [&](const FVector2f& P)
		{
			const FVector2f D = P - O;
			const float R = D.Size();
			const float A = FMath::RadiansToDegrees(FMath::Atan2(D.X, D.Y)); // 相对正上方的角度
			const float Radial = FMath::Max(Ri - R, R - Ro);
			const float Angular = FMath::DegreesToRadians(FMath::Abs(A) - HalfAngle) * FMath::Max(R, 1.f);
			return FMath::Max(Radial, Angular);
		};
		C.Fill(Sector, FLinearColor(1.f, 1.f, 1.f, 0.9f));
		C.Stroke(Sector, FLinearColor(0.23f, 0.2f, 0.21f, 0.9f), 3.f);
	});
}

FGreyArt GreyArt::IconCancel(const UObject* Ctx)
{
	return MakeArt(Ctx, TEXT("icon_cancel"), 32.f, 32.f, 2.f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		C.Fill([&](const FVector2f& P)
		{
			return FMath::Min(ArtSdf::Segment(P, FVector2f(7.f, 7.f), FVector2f(25.f, 25.f), 3.f),
				ArtSdf::Segment(P, FVector2f(7.f, 25.f), FVector2f(25.f, 7.f), 3.f));
		}, FLinearColor(0.23f, 0.2f, 0.21f, 1.f));
	});
}

FGreyArt GreyArt::ConsoleFrame(const UObject* Ctx)
{
	const FClayTuning& T = FClayTuning::Get();
	const float W = T.ScreenWidth, H = T.ScreenHeight;
	// 画布坐标原点在左下，画面像素坐标原点在左上，这里换算可玩区
	const FVector2f HoleMin(T.PlayLeft, H - T.PlayBottom), HoleMax(T.PlayRight, H - T.PlayTop + 60.f);
	return MakeArt(Ctx, TEXT("console_frame"), W, H, 0.5f, FVector2D(0.5, 0.5), [&](FArtCanvas& C)
	{
		const FVector2f HoleC = (HoleMin + HoleMax) * 0.5f, HoleHalf = (HoleMax - HoleMin) * 0.5f;
		auto Hole = [&](const FVector2f& P) { return ArtSdf::Box(P, HoleC, HoleHalf, 18.f); };
		auto Body = [&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f(W * 0.5f, H * 0.5f), FVector2f(W * 0.47f, H * 0.47f), 120.f); };
		C.Fill([&](const FVector2f& P) { return -Body(P); }, FLinearColor(0.93f, 0.62f, 0.56f, 1.f)); // 机身外的桌面
		C.Fill([&](const FVector2f& P) { return FMath::Max(Body(P), -Hole(P)); }, FLinearColor(0.36f, 0.45f, 0.47f, 1.f)); // 机身
		C.Stroke(Hole, FLinearColor(0.1f, 0.1f, 0.12f, 1.f), 12.f);
		// 顶部 HUD 栏
		C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, FVector2f((HoleMin.X + HoleMax.X) * 0.5f, H - (T.PlayTop - 42.f)), FVector2f(HoleHalf.X, 42.f), 6.f); }, FLinearColor(0.83f, 0.77f, 0.7f, 1.f));
	});
}

bool GreyArt::PlatformArtLayout(const FString& Key, const FVector2D& BoxSize, FVector2D& OutSize, float& OutCenterZ)
{
	FString Name;
	if (!Key.Split(TEXT("."), nullptr, &Name))
	{
		return false;
	}
	const float W = FClayLevelArt::GetRaw(*(Name + TEXT(".W")), 0.f);
	const float ArtH = FClayLevelArt::GetRaw(*(Name + TEXT(".ArtH")), 0.f);
	const float ArtTop = FClayLevelArt::GetRaw(*(Name + TEXT(".ArtTop")), -1.f);
	if (W <= 0.f || ArtH <= 0.f || ArtTop < 0.f)
	{
		return false;
	}
	const float K = BoxSize.X / W;
	OutSize = FVector2D(BoxSize.X, ArtH * K);
	OutCenterZ = BoxSize.Y * 0.5f + ArtTop * K - ArtH * K * 0.5f;
	return true;
}
