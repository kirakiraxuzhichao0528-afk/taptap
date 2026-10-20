#include "Top/TopMesh.h"
#include "Top/TopActor.h"
#include "Top/TopArt.h"
#include "Top/TopGameMode.h"
#include "Top/TopParts.h"
#include "Top/TopStadium.h"
#include "Top/TopTuning.h"
#include "Top/TopZones.h"
#include "Greybox/GreyboxArt.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Texture2D.h"
#include "Engine/CollisionProfile.h"

namespace
{
	UMaterialInterface* SpriteMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (!Cached.IsValid())
		{
			Cached = LoadObject<UMaterialInterface>(nullptr, TEXT("/Paper2D/TranslucentUnlitSpriteMaterial.TranslucentUnlitSpriteMaterial"));
		}
		return Cached.Get();
	}

	FVector To3(const FVector2D& P) { return FVector(P.X, 0.0, P.Y); }

	FVector2D Rot(const FVector2D& V, float Rad)
	{
		const float C = FMath::Cos(Rad), S = FMath::Sin(Rad);
		return FVector2D(V.X * C - V.Y * S, V.X * S + V.Y * C);
	}

	FVector2D Polar(float Rad, float R) { return FVector2D(FMath::Cos(Rad), FMath::Sin(Rad)) * R; }

	// 统一的光：从左上方照下来（俯视的 x 右 y 上，z 朝镜头）
	const FVector LightDir = FVector(-0.45, 0.55, 0.70).GetSafeNormal();
}

// ============================================================================
// 配色、光照
// ============================================================================

FLinearColor TopLook::Hex(uint32 RGB, float A)
{
	// 美术给的十六进制是 sRGB，顶点色要线性值（实测：直接用 sRGB 值画出来整体发白）
	FLinearColor C = FLinearColor::FromSRGBColor(FColor((RGB >> 16) & 255, (RGB >> 8) & 255, RGB & 255));
	C.A = A;
	return C;
}

FLinearColor TopLook::FromLinear(const FLinearColor& C)
{
	return C;
}

FLinearColor TopLook::Mul(const FLinearColor& C, float K, float A)
{
	return FLinearColor(FMath::Min(C.R * K, 1.f), FMath::Min(C.G * K, 1.f), FMath::Min(C.B * K, 1.f), A < 0.f ? C.A : A);
}

FLinearColor TopLook::WithA(const FLinearColor& C, float A)
{
	return FLinearColor(C.R, C.G, C.B, A);
}

float TopLook::Light(const FVector2D& NormalXY, float NormalZ)
{
	const FVector N = FVector(NormalXY.X, NormalXY.Y, NormalZ).GetSafeNormal();
	return FMath::Clamp((float)FVector::DotProduct(N, LightDir), 0.f, 1.f);
}

float TopLook::Metal(const FVector2D& Dir)
{
	// 左上方向最亮，右下最暗，再加一点锐利的高光
	const FVector2D L(-0.63, 0.77);
	const float D = (float)FVector2D::DotProduct(Dir.GetSafeNormal(), L);
	return 0.55f + 0.3f * D + 0.35f * FMath::Pow(FMath::Max(D, 0.f), 8.f);
}

// ============================================================================
// UTopMeshComponent
// ============================================================================

UTopMeshComponent::UTopMeshComponent(const FObjectInitializer& ObjectInitializer)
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

void UTopMeshComponent::SetLayer(int32 SortPriority)
{
	SetTranslucentSortPriority(SortPriority);
}

void UTopMeshComponent::Begin()
{
	Verts.Reset();
	Tris.Reset();
	Colors.Reset();
}

void UTopMeshComponent::Commit()
{
	if (!Material)
	{
		if (UMaterialInterface* Parent = SpriteMaterial())
		{
			Material = UMaterialInstanceDynamic::Create(Parent, this);
			// 白贴图：颜色全靠顶点色
			const FGreyArt White = TopArt::Solid(this);
			if (White.Texture)
			{
				Material->SetTextureParameterValue(TEXT("SpriteTexture"), White.Texture);
			}
		}
	}
	if (Verts.Num() == 0)
	{
		if (bCreated)
		{
			ClearMeshSection(0);
			bCreated = false;
		}
		return;
	}
	TArray<FVector> Normals;
	Normals.Init(FVector(0.0, 1.0, 0.0), Verts.Num());
	TArray<FVector2D> UVs;
	UVs.Init(FVector2D(0.5, 0.5), Verts.Num());
	TArray<FProcMeshTangent> Tangents;
	Tangents.Init(FProcMeshTangent(1.f, 0.f, 0.f), Verts.Num());
	if (bCreated && Verts.Num() == LastVertCount && Tris.Num() == LastTriCount)
	{
		UpdateMeshSection_LinearColor(0, Verts, Normals, UVs, Colors, Tangents, false);
	}
	else
	{
		CreateMeshSection_LinearColor(0, Verts, Tris, Normals, UVs, Colors, Tangents, false, false);
		bCreated = true;
		LastVertCount = Verts.Num();
		LastTriCount = Tris.Num();
		SetMaterial(0, Material);
	}
}

void UTopMeshComponent::Tri(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& CA, const FLinearColor& CB, const FLinearColor& CC)
{
	const int32 I = Verts.Num();
	Verts.Add(To3(A));
	Verts.Add(To3(B));
	Verts.Add(To3(C));
	Colors.Add(CA);
	Colors.Add(CB);
	Colors.Add(CC);
	// 双面材质，绕序无所谓；统一一个方向
	Tris.Add(I);
	Tris.Add(I + 2);
	Tris.Add(I + 1);
}

void UTopMeshComponent::Quad(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, const FLinearColor& CA, const FLinearColor& CB, const FLinearColor& CC, const FLinearColor& CD)
{
	const int32 I = Verts.Num();
	Verts.Add(To3(A));
	Verts.Add(To3(B));
	Verts.Add(To3(C));
	Verts.Add(To3(D));
	Colors.Add(CA);
	Colors.Add(CB);
	Colors.Add(CC);
	Colors.Add(CD);
	Tris.Append({ I, I + 2, I + 1, I, I + 3, I + 2 });
}

void UTopMeshComponent::Disc(const FVector2D& C, float R, const FLinearColor& Center, const FLinearColor& Edge, int32 Seg)
{
	const int32 I = Verts.Num();
	Verts.Add(To3(C));
	Colors.Add(Center);
	for (int32 k = 0; k < Seg; ++k)
	{
		Verts.Add(To3(C + Polar(2.f * PI * k / Seg, R)));
		Colors.Add(Edge);
	}
	for (int32 k = 0; k < Seg; ++k)
	{
		Tris.Append({ I, I + 1 + (k + 1) % Seg, I + 1 + k });
	}
}

void UTopMeshComponent::Ring(const FVector2D& C, float R0, float R1, const FLinearColor& Inner, const FLinearColor& Outer, float A0, float A1, int32 Seg)
{
	const int32 I = Verts.Num();
	const float Ra0 = FMath::DegreesToRadians(A0), Ra1 = FMath::DegreesToRadians(A1);
	for (int32 k = 0; k <= Seg; ++k)
	{
		const float A = FMath::Lerp(Ra0, Ra1, (float)k / Seg);
		Verts.Add(To3(C + Polar(A, R0)));
		Verts.Add(To3(C + Polar(A, R1)));
		Colors.Add(Inner);
		Colors.Add(Outer);
	}
	for (int32 k = 0; k < Seg; ++k)
	{
		const int32 B = I + k * 2;
		Tris.Append({ B, B + 2, B + 1, B + 1, B + 2, B + 3 });
	}
}

void UTopMeshComponent::Line(const FVector2D& A, const FVector2D& B, float Width, const FLinearColor& CA, const FLinearColor& CB)
{
	const FVector2D D = (B - A).GetSafeNormal();
	const FVector2D N(-D.Y * Width * 0.5f, D.X * Width * 0.5f);
	Quad(A - N, A + N, B + N, B - N, CA, CA, CB, CB);
}

void UTopMeshComponent::Line(const FVector2D& A, const FVector2D& B, float Width, const FLinearColor& Col)
{
	Line(A, B, Width, Col, Col);
}

void UTopMeshComponent::Fan(const FVector2D& Center, const TArray<FVector2D>& Outline, const FLinearColor& CenterCol, const FLinearColor& EdgeCol)
{
	const int32 I = Verts.Num();
	Verts.Add(To3(Center));
	Colors.Add(CenterCol);
	for (const FVector2D& P : Outline)
	{
		Verts.Add(To3(P));
		Colors.Add(EdgeCol);
	}
	const int32 N = Outline.Num();
	for (int32 k = 0; k < N; ++k)
	{
		Tris.Append({ I, I + 1 + (k + 1) % N, I + 1 + k });
	}
}

void UTopMeshComponent::FanColored(const FVector2D& Center, const FLinearColor& CenterCol, const TArray<FVector2D>& Outline, const TArray<FLinearColor>& EdgeCols)
{
	const int32 I = Verts.Num();
	Verts.Add(To3(Center));
	Colors.Add(CenterCol);
	for (int32 k = 0; k < Outline.Num(); ++k)
	{
		Verts.Add(To3(Outline[k]));
		Colors.Add(EdgeCols.IsValidIndex(k) ? EdgeCols[k] : CenterCol);
	}
	const int32 N = Outline.Num();
	for (int32 k = 0; k < N; ++k)
	{
		Tris.Append({ I, I + 1 + (k + 1) % N, I + 1 + k });
	}
}

// ============================================================================
// ATopStadiumVisual
// ============================================================================

namespace
{
	using namespace TopLook;

	// 配色（决策 G37：战斗陀螺竞技场）
	const uint32 MatColor = 0x26332F;     // 切割垫
	const uint32 MatLine = 0x3D4F47;
	const uint32 ShellColor = 0x203052;   // 深蓝塑料外壳
	const uint32 RailColor = 0xB8C1CD;    // 金属护栏
	const uint32 BowlCenter = 0xBCC9D8;   // 盆：中心浅
	const uint32 BowlRim = 0x6F87A6;      // 盆：外圈深
	const uint32 HazardColor = 0xF2C230;
	const uint32 Orange = 0xF07B2D;

	constexpr int32 LayerGround = -260;
	constexpr int32 LayerDevices = -186;
	constexpr int32 LayerTrails = -178;
	constexpr int32 LayerRailTop = -172;

	/** 在高度 H01 处的半径（二分） */
	float RadiusAtHeight(float H)
	{
		float Lo = 0.f, Hi = TopStadium::Radius();
		for (int32 i = 0; i < 30; ++i)
		{
			const float Mid = (Lo + Hi) * 0.5f;
			(TopStadium::Height01(Mid) < H ? Lo : Hi) = Mid;
		}
		return (Lo + Hi) * 0.5f;
	}
}

ATopStadiumVisual::ATopStadiumVisual()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	auto Make = [this](const TCHAR* Name, int32 Layer)
	{
		UTopMeshComponent* M = CreateDefaultSubobject<UTopMeshComponent>(Name);
		M->SetupAttachment(GetRootComponent());
		M->SetLayer(Layer);
		return M;
	};
	Ground = Make(TEXT("Ground"), LayerGround);
	Devices = Make(TEXT("Devices"), LayerDevices);
	Trails = Make(TEXT("Trails"), LayerTrails);
	RailTop = Make(TEXT("RailTop"), LayerRailTop);
}

void ATopStadiumVisual::Build(const TArray<FTopZone>& Zones, const TArray<FTopPillar>& Pillars)
{
	const FVector2D C = TopStadium::Center();
	const float Rr = TopStadium::Radius();
	UTopMeshComponent& M = *Ground;
	M.Begin();

	// ---- 切割垫：深绿灰 + 网格（每 100 细线，每 500 粗线） ----
	const float Ext = Rr + 2600.f;
	M.Quad(C + FVector2D(-Ext, -Ext), C + FVector2D(Ext, -Ext), C + FVector2D(Ext, Ext), C + FVector2D(-Ext, Ext), Hex(MatColor));
	for (float X = -Ext; X <= Ext; X += 100.f)
	{
		const bool bMajor = FMath::IsNearlyZero(FMath::Fmod(FMath::Abs(X), 500.f), 1.f);
		const FLinearColor Col = Hex(MatLine, bMajor ? 0.8f : 0.35f);
		const float W = bMajor ? 5.f : 2.f;
		M.Line(C + FVector2D(X, -Ext), C + FVector2D(X, Ext), W, Col);
		M.Line(C + FVector2D(-Ext, X), C + FVector2D(Ext, X), W, Col);
	}

	// ---- 外壳投在垫子上的影子（往右下偏一点） ----
	M.Ring(C + FVector2D(40.0, -50.0), Rr + 300.f, Rr + 430.f, FLinearColor(0.f, 0.f, 0.f, 0.45f), FLinearColor(0.f, 0.f, 0.f, 0.f), 0.f, 360.f, 160);

	// ---- 外壳：深蓝塑料，内沿亮、外沿往下倒（暗），按光照逐段上色 ----
	const int32 Seg = 180;
	auto ShellBand = [&](float R0, float R1, float Lean0, float Lean1, float Base0, float Base1)
	{
		// Lean：法线往外（+）/ 往里（-）歪多少
		for (int32 k = 0; k < Seg; ++k)
		{
			const float A0 = 2.f * PI * k / Seg, A1 = 2.f * PI * (k + 1) / Seg;
			const FVector2D O0 = Polar(A0, 1.f), O1 = Polar(A1, 1.f);
			auto Col = [&](const FVector2D& O, float Lean, float Base)
			{
				return Mul(Hex(ShellColor), Base * (0.55f + 0.8f * Light(O * Lean, 1.f)));
			};
			M.Quad(C + O0 * R0, C + O1 * R0, C + O1 * R1, C + O0 * R1, Col(O0, Lean0, Base0), Col(O1, Lean0, Base0), Col(O1, Lean1, Base1), Col(O0, Lean1, Base1));
		}
	};
	ShellBand(Rr + 55.f, Rr + 85.f, -0.8f, -0.2f, 1.25f, 1.1f);   // 内沿的倒角
	ShellBand(Rr + 85.f, Rr + 280.f, -0.05f, 0.1f, 1.f, 0.95f);   // 顶面
	ShellBand(Rr + 280.f, Rr + 320.f, 0.6f, 1.6f, 0.9f, 0.6f);    // 外沿往下

	// ---- 警示条纹：黄黑斜条（每条 3°，外圈错开半条） ----
	{
		const float R0 = Rr + 100.f, R1 = Rr + 140.f;
		for (int32 k = 0; k < 120; ++k)
		{
			const float A0 = FMath::DegreesToRadians(k * 3.f), A1 = FMath::DegreesToRadians(k * 3.f + 3.f), Sk = FMath::DegreesToRadians(1.6f);
			const FLinearColor Col = k % 2 ? Hex(0x1C1C1E) : Hex(HazardColor);
			M.Quad(C + Polar(A0, R0), C + Polar(A1, R0), C + Polar(A1 + Sk, R1), C + Polar(A0 + Sk, R1), Col);
		}
		M.Ring(C, R0 - 3.f, R0, Hex(0x111111, 0.8f), Hex(0x111111, 0.8f), 0.f, 360.f, 180);
		M.Ring(C, R1, R1 + 3.f, Hex(0x111111, 0.8f), Hex(0x111111, 0.8f), 0.f, 360.f, 180);
	}
	// ---- 刻度：每 5° 一格，30° 一长格 ----
	for (int32 k = 0; k < 72; ++k)
	{
		const float A = FMath::DegreesToRadians(k * 5.f);
		const bool bLong = k % 6 == 0;
		M.Line(C + Polar(A, Rr + 160.f), C + Polar(A, Rr + (bLong ? 215.f : 185.f)), bLong ? 6.f : 3.f, Hex(0xD7DEE8, bLong ? 0.9f : 0.6f));
	}
	// ---- 螺丝 ×16：六角头 + 十字槽 + 影子 ----
	for (int32 k = 0; k < 16; ++k)
	{
		const float A = 2.f * PI * (k + 0.5f) / 16.f;
		const FVector2D P = C + Polar(A, Rr + 248.f);
		M.Disc(P + FVector2D(5.0, -7.0), 30.f, FLinearColor(0.f, 0.f, 0.f, 0.45f), FLinearColor(0.f, 0.f, 0.f, 0.f), 20);
		TArray<FVector2D> Hexa;
		TArray<FLinearColor> HexCol;
		for (int32 h = 0; h < 6; ++h)
		{
			const FVector2D D = Polar(A + h * PI / 3.f, 1.f);
			Hexa.Add(P + D * 26.f);
			HexCol.Add(Mul(Hex(0xB9C0CA), 0.7f + 0.6f * Light(D * 0.6f, 1.f)));
		}
		M.FanColored(P, Hex(0xC8CED6), Hexa, HexCol);
		const FVector2D Sx = Polar(A + 0.4f, 13.f), Sy = Polar(A + 0.4f + PI * 0.5f, 13.f);
		M.Line(P - Sx, P + Sx, 5.f, Hex(0x3A3F47));
		M.Line(P - Sy, P + Sy, 5.f, Hex(0x3A3F47));
	}

	// ---- 金属护栏：朝里的面（按光照）+ 顶面高光带 ----
	for (int32 k = 0; k < 240; ++k)
	{
		const float A0 = 2.f * PI * k / 240.f, A1 = 2.f * PI * (k + 1) / 240.f;
		const FVector2D O0 = Polar(A0, 1.f), O1 = Polar(A1, 1.f);
		auto Face = [&](const FVector2D& O) { return Mul(Hex(RailColor), 0.45f + 0.75f * Light(-O * 1.2f, 0.6f)); };
		auto Top = [&](const FVector2D& O) { return Mul(Hex(RailColor), 0.9f + 0.35f * Metal(O)); };
		M.Quad(C + O0 * Rr, C + O1 * Rr, C + O1 * (Rr + 28.f), C + O0 * (Rr + 28.f), Face(O0), Face(O1), Face(O1), Face(O0));
		M.Quad(C + O0 * (Rr + 28.f), C + O1 * (Rr + 28.f), C + O1 * (Rr + 58.f), C + O0 * (Rr + 58.f), Top(O0), Top(O1), Top(O1), Top(O0));
	}

	// ---- 盆：一圈一圈，颜色 = 塑料底色（中心浅、外圈深）× 光照（坡度算法线：凹面，左上盆壁暗、右下亮）× 护栏边暗角 ----
	{
		const int32 Rings = 56, Spokes = 192;
		auto Col = [&](float R, const FVector2D& O)
		{
			const float U = R / Rr;
			const float SlopeAngle = TopStadium::Slope01(R) * 0.8f;
			const float L = Light(-O * FMath::Sin(SlopeAngle), FMath::Cos(SlopeAngle));
			const float AO = 1.f - 0.4f * FMath::SmoothStep(0.9f, 1.f, U);
			const FLinearColor Base = FMath::Lerp(Hex(BowlCenter), Hex(BowlRim), FMath::Pow(U, 1.4f));
			return Mul(Base, (0.42f + 0.75f * L) * AO);
		};
		auto RAt = [&](int32 i) { return Rr * FMath::Pow((float)i / Rings, 0.85f); };
		for (int32 i = 0; i < Rings; ++i)
		{
			const float Ra = RAt(i), Rb = RAt(i + 1);
			for (int32 k = 0; k < Spokes; ++k)
			{
				const float A0 = 2.f * PI * k / Spokes, A1 = 2.f * PI * (k + 1) / Spokes;
				const FVector2D O0 = Polar(A0, 1.f), O1 = Polar(A1, 1.f);
				M.Quad(C + O0 * Ra, C + O1 * Ra, C + O1 * Rb, C + O0 * Rb, Col(Ra, O0), Col(Ra, O1), Col(Rb, O1), Col(Rb, O0));
			}
		}
	}
	// ---- 放射状加强筋 ×24：亮线 + 暗线（模具的筋） ----
	for (int32 k = 0; k < 24; ++k)
	{
		const float A = 2.f * PI * k / 24.f;
		const FVector2D O = Polar(A, 1.f), Side(-O.Y * 5.0, O.X * 5.0);
		M.Line(C + O * (Rr * 0.2f), C + O * (Rr - 40.f), 7.f, FLinearColor(1.f, 1.f, 1.f, 0.0f), FLinearColor(1.f, 1.f, 1.f, 0.10f));
		M.Line(C + O * (Rr * 0.2f) + Side, C + O * (Rr - 40.f) + Side, 3.f, FLinearColor(0.f, 0.f, 0.f, 0.0f), FLinearColor(0.f, 0.f, 0.f, 0.12f));
	}
	// ---- 等高线：等高差，越往外越密，看得出坡（暗线 + 下面一条亮线，像压出来的槽） ----
	for (int32 k = 1; k <= 12; ++k)
	{
		const float R = RadiusAtHeight(k / 13.f);
		M.Ring(C, R - 3.f, R + 3.f, Hex(0x14233D, 0.22f), Hex(0x14233D, 0.22f), 0.f, 360.f, 180);
		M.Ring(C, R + 3.f, R + 7.f, FLinearColor(1.f, 1.f, 1.f, 0.14f), FLinearColor(1.f, 1.f, 1.f, 0.f), 0.f, 360.f, 180);
	}
	// ---- 中心平台的边：一圈刻线 ----
	{
		const float R = Rr * FTopTuning::Get().StadiumFlat;
		M.Ring(C, R + 8.f, R + 16.f, Hex(0x14233D, 0.35f), Hex(0x14233D, 0.35f), 0.f, 360.f, 120);
	}
	// ---- 护栏边的暗角（护栏挡光） ----
	M.Ring(C, Rr - 140.f, Rr, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.32f), 0.f, 360.f, 180);
	// ---- 装置的静态底座：加速道的槽、磁铁座、谱号底座 ----
	for (const FTopZone& Z : Zones)
	{
		if (Z.Type == ETopZoneType::Track)
		{
			M.Ring(C, Z.R0 - 10.f, Z.R0, Hex(0x14233D, 0.f), Hex(0x14233D, 0.35f), Z.A0, Z.A1 + (Z.A1 < Z.A0 ? 360.f : 0.f), 64);
			M.Ring(C, Z.R1, Z.R1 + 10.f, FLinearColor(1.f, 1.f, 1.f, 0.25f), FLinearColor(1.f, 1.f, 1.f, 0.f), Z.A0, Z.A1 + (Z.A1 < Z.A0 ? 360.f : 0.f), 64);
		}
		else if (Z.Type == ETopZoneType::Magnet)
		{
			M.Disc(Z.Pos, 120.f, Hex(0x2B3140, 0.9f), Hex(0x2B3140, 0.f), 40);
		}
		// ---- G-8 场地组件（静态部分） ----
		else if (Z.Type == ETopZoneType::Ice)
		{
			// 冰面：淡青色光滑面 + 斜着的高光条 + 亮边
			M.Disc(Z.Pos, Z.Radius, Hex(0xDDF4FA, 0.75f), Hex(0xA8DCEB, 0.6f), 48);
			for (int32 k = -2; k <= 2; ++k)
			{
				const FVector2D D(0.707, 0.707), S(-0.707, 0.707);
				const float Off = k * Z.Radius * 0.3f;
				const float Half = FMath::Sqrt(FMath::Max(Z.Radius * Z.Radius * 0.8f - Off * Off, 0.f));
				M.Line(Z.Pos + S * Off - D * Half, Z.Pos + S * Off + D * Half, k % 2 ? 6.f : 14.f, FLinearColor(1.f, 1.f, 1.f, k % 2 ? 0.25f : 0.4f));
			}
			M.Ring(Z.Pos, Z.Radius - 6.f, Z.Radius, FLinearColor(1.f, 1.f, 1.f, 0.7f), FLinearColor(1.f, 1.f, 1.f, 0.f), 0.f, 360.f, 48);
		}
		else if (Z.Type == ETopZoneType::Mat)
		{
			// 防滑胶垫：深灰橡胶 + 一格一格的防滑点 + 倒角边
			M.Disc(Z.Pos + FVector2D(6.0, -8.0), Z.Radius + 4.f, FLinearColor(0.f, 0.f, 0.f, 0.35f), FLinearColor(0.f, 0.f, 0.f, 0.f), 48);
			M.Disc(Z.Pos, Z.Radius, Hex(0x3A3D42), Hex(0x2C2E32), 48);
			for (float X = -Z.Radius; X <= Z.Radius; X += 36.f)
			{
				for (float Y = -Z.Radius; Y <= Z.Radius; Y += 36.f)
				{
					if (X * X + Y * Y < (Z.Radius - 20.f) * (Z.Radius - 20.f))
					{
						M.Disc(Z.Pos + FVector2D(X, Y), 7.f, Hex(0x55595F), Hex(0x45484D), 8);
					}
				}
			}
			M.Ring(Z.Pos, Z.Radius - 8.f, Z.Radius, Hex(0x5A5E64), Hex(0x2A2C30), 0.f, 360.f, 48);
		}
		else if (Z.Type == ETopZoneType::Hill || Z.Type == ETopZoneType::Vortex)
		{
			// 山包（凸）/ 漩涡坑（凹）：按光照上色的圆顶 / 凹面 + 等高圈
			const float Sign = Z.Type == ETopZoneType::Hill ? 1.f : -1.f;
			const FLinearColor Base = Z.Type == ETopZoneType::Hill ? Hex(0xB8C4D2) : Hex(0x5C6E88);
			const int32 Rings = 14, Spokes = 64;
			for (int32 i = 0; i < Rings; ++i)
			{
				const float Ra = Z.Radius * i / Rings, Rb = Z.Radius * (i + 1) / Rings;
				for (int32 k = 0; k < Spokes; ++k)
				{
					const FVector2D O0 = Polar(2.f * PI * k / Spokes, 1.f), O1 = Polar(2.f * PI * (k + 1) / Spokes, 1.f);
					auto Col = [&](float Rr2, const FVector2D& O)
					{
						const float Slope = 0.9f * Rr2 / Z.Radius;
						const float L = Light(O * (Sign * FMath::Sin(Slope)), FMath::Cos(Slope));
						const float Edge = 1.f - FMath::SmoothStep(0.85f, 1.f, Rr2 / Z.Radius);
						return WithA(Mul(Base, 0.5f + 0.7f * L), 0.25f + 0.75f * Edge);
					};
					M.Quad(Z.Pos + O0 * Ra, Z.Pos + O1 * Ra, Z.Pos + O1 * Rb, Z.Pos + O0 * Rb, Col(Ra, O0), Col(Ra, O1), Col(Rb, O1), Col(Rb, O0));
				}
			}
			for (int32 k = 1; k <= 3; ++k)
			{
				const float R = Z.Radius * FMath::Sqrt(k / 4.f);
				M.Ring(Z.Pos, R - 2.f, R + 2.f, Hex(0x14233D, 0.25f), Hex(0x14233D, 0.25f), 0.f, 360.f, 64);
			}
		}
		else if (Z.Type == ETopZoneType::Rack)
		{
			// 齿条：护栏内侧一排金属齿（梯形），每 2.5° 一个
			const float A1 = Z.A1 + (Z.A1 < Z.A0 ? 360.f : 0.f);
			M.Ring(C, Rr - 34.f, Rr, Hex(0x4A5260), Hex(0x6A7382), Z.A0, A1, 48);
			for (float A = Z.A0; A < A1 - 1.f; A += 2.5f)
			{
				const float R0 = FMath::DegreesToRadians(A + 0.3f), R1 = FMath::DegreesToRadians(A + 2.2f);
				const float Mid = FMath::DegreesToRadians(A + 1.25f);
				const FVector2D O = Polar(Mid, 1.f);
				const FLinearColor Col = Mul(Hex(0xC9D0D9), 0.7f + 0.5f * Metal(-O));
				M.Quad(C + Polar(R0, Rr - 30.f), C + Polar(R1, Rr - 30.f), C + Polar(FMath::DegreesToRadians(A + 1.7f), Rr - 58.f), C + Polar(FMath::DegreesToRadians(A + 0.8f), Rr - 58.f), Col);
			}
		}
		else if (Z.Type == ETopZoneType::Ramp)
		{
			// 跳台：斜板（低的一头暗、高的一头亮）+ 两边黄黑条纹 + 箭头
			const FVector2D Ax = Z.Axis(), Sd = Z.Side();
			const float L = Z.Length * 0.5f, W = Z.Width * 0.5f;
			M.Quad(Z.Pos - Ax * L - Sd * W + FVector2D(10.0, -14.0), Z.Pos + Ax * L - Sd * W + FVector2D(10.0, -14.0), Z.Pos + Ax * L + Sd * W + FVector2D(10.0, -14.0), Z.Pos - Ax * L + Sd * W + FVector2D(10.0, -14.0), FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.45f), FLinearColor(0.f, 0.f, 0.f, 0.45f), FLinearColor(0.f, 0.f, 0.f, 0.f));
			M.Quad(Z.Pos - Ax * L - Sd * W, Z.Pos + Ax * L - Sd * W, Z.Pos + Ax * L + Sd * W, Z.Pos - Ax * L + Sd * W, Hex(0x6A7382), Hex(0xD8DEE6), Hex(0xD8DEE6), Hex(0x6A7382));
			for (int32 k = 0; k < 8; ++k)
			{
				const float T0 = -L + Z.Length * k / 8.f, T1 = T0 + Z.Length / 16.f;
				for (float Side : { -1.f, 1.f })
				{
					const FVector2D In = Sd * (Side * (W - 22.f)), Out = Sd * (Side * W);
					M.Quad(Z.Pos + Ax * T0 + In, Z.Pos + Ax * T1 + In, Z.Pos + Ax * (T1 + 12.f) + Out, Z.Pos + Ax * (T0 + 12.f) + Out, Hex(HazardColor));
				}
			}
			for (int32 k = 0; k < 2; ++k)
			{
				const float T = -L * 0.4f + k * L * 0.6f;
				const FLinearColor Col = Hex(Orange, 0.9f);
				M.Line(Z.Pos + Ax * T - Sd * (W * 0.45f), Z.Pos + Ax * (T + 40.f), 12.f, Col);
				M.Line(Z.Pos + Ax * T + Sd * (W * 0.45f), Z.Pos + Ax * (T + 40.f), 12.f, Col);
			}
		}
	}
	for (const FTopPillar& P : Pillars)
	{
		M.Disc(P.Pos + FVector2D(8.0, -10.0), P.Radius * 1.45f, FLinearColor(0.f, 0.f, 0.f, 0.4f), FLinearColor(0.f, 0.f, 0.f, 0.f), 32);
		M.Ring(P.Pos, P.Radius * 0.9f, P.Radius * 1.3f, Hex(0x8C96A4), Hex(0x5A6270), 0.f, 360.f, 40);
		M.Disc(P.Pos, P.Radius * 0.9f, Hex(0xC4CBD4), Hex(0x9AA3AF), 32);
		for (int32 b = 0; b < 6; ++b)
		{
			M.Disc(P.Pos + Polar(b * PI / 3.f + 0.3f, P.Radius * 1.1f), 6.f, Hex(0xDDE2E8), Hex(0x8C96A4), 10);
		}
	}
	M.Commit();
}

void ATopStadiumVisual::Render(const TArray<FTopZone>& Zones, const TArray<FTopPillar>& Pillars, const TArray<TWeakObjectPtr<ATop>>& Tops, const TArray<FTopBall>& Balls, float Now)
{
	const FVector2D C = TopStadium::Center();
	const float Rr = TopStadium::Radius();

	// ---- 装置 ----
	UTopMeshComponent& D = *Devices;
	D.Begin();
	for (const FTopZone& Z : Zones)
	{
		switch (Z.Type)
		{
		case ETopZoneType::Turntable:
		{
			// 中心转盘：深色底座 + 转动的金属盘（放射槽、外圈螺丝）+ 橙色转向标志
			const float R = Z.Radius;
			const float Spin = FMath::DegreesToRadians(Z.SpinAngle);
			D.Disc(Z.Pos + FVector2D(10.0, -14.0), R * 1.04f, FLinearColor(0.f, 0.f, 0.f, 0.35f), FLinearColor(0.f, 0.f, 0.f, 0.f), 64);
			D.Disc(Z.Pos, R, Hex(0x3A4252), Hex(0x2A303C), 64);
			TArray<FVector2D> Pl;
			TArray<FLinearColor> PlCol;
			for (int32 k = 0; k < 72; ++k)
			{
				const FVector2D O = Polar(2.f * PI * k / 72.f, 1.f);
				Pl.Add(Z.Pos + O * R * 0.94f);
				PlCol.Add(Mul(Hex(0xA9B3C0), 0.75f + 0.5f * Metal(O)));
			}
			D.FanColored(Z.Pos, Hex(0xC9D0D9), Pl, PlCol);
			for (int32 k = 0; k < 12; ++k)
			{
				const float A = Spin + 2.f * PI * k / 12.f;
				D.Line(Z.Pos + Polar(A, R * 0.36f), Z.Pos + Polar(A, R * 0.86f), 14.f, Hex(0x3A4252, 0.75f));
				D.Disc(Z.Pos + Polar(A + PI / 12.f, R * 0.88f), 7.f, Hex(0xE6EAEF), Hex(0x7D8796), 10);
			}
			D.Disc(Z.Pos, R * 0.3f, Hex(0xFFA25A), Hex(Orange), 40);
			for (int32 k = 0; k < 3; ++k)
			{
				const float A = Spin + 2.f * PI * k / 3.f;
				D.Tri(Z.Pos + Polar(A, R * 0.24f), Z.Pos + Polar(A + 0.5f, R * 0.08f), Z.Pos + Polar(A - 0.5f, R * 0.08f), Hex(0xFFF1E0));
			}
			break;
		}
		case ETopZoneType::Track:
		{
			// 环形加速道：奶油色底 + 五条谱线 + 流动的箭头（沿推的方向）
			const float A1 = Z.A1 + (Z.A1 < Z.A0 ? 360.f : 0.f);
			D.Ring(C, Z.R0, Z.R1, Hex(0xF4E3B5, 0.30f), Hex(0xF4E3B5, 0.30f), Z.A0, A1, 64);
			for (int32 k = 1; k <= 5; ++k)
			{
				const float R = FMath::Lerp(Z.R0, Z.R1, k / 6.f);
				D.Ring(C, R - 2.f, R + 2.f, Hex(0x6A4A2A, 0.55f), Hex(0x6A4A2A, 0.55f), Z.A0, A1, 64);
			}
			const float Mid = (Z.R0 + Z.R1) * 0.5f, Half = (Z.R1 - Z.R0) * 0.32f;
			const float Step = 9.f;
			const float Shift = FMath::Fmod(Now * 30.f, Step);
			for (float A = Z.A0 + Shift; A < A1 - 2.f; A += Step)
			{
				const float Ar = FMath::DegreesToRadians(A);
				const float Tip = FMath::DegreesToRadians(A + 3.5f * Z.Dir);
				const FLinearColor Col = Hex(Orange, 0.75f * FMath::Clamp((A - Z.A0) / 6.f, 0.f, 1.f) * FMath::Clamp((A1 - A) / 6.f, 0.f, 1.f));
				D.Line(C + Polar(Ar, Mid - Half), C + Polar(Tip, Mid), 10.f, Col);
				D.Line(C + Polar(Ar, Mid + Half), C + Polar(Tip, Mid), 10.f, Col);
			}
			break;
		}
		case ETopZoneType::Magnet:
		{
			// 磁铁：向内收缩的脉动圈 + 红蓝马蹄铁
			for (int32 k = 0; k < 3; ++k)
			{
				const float F = 1.f - FMath::Frac(Now * 0.5f + k / 3.f);
				const float R = Z.Radius * FMath::Max(F, 0.05f);
				D.Ring(Z.Pos, R - 4.f, R + 4.f, Hex(0xE0405A, 0.45f * F), Hex(0xE0405A, 0.45f * F), 0.f, 360.f, 64);
			}
			D.Ring(Z.Pos, 48.f, 84.f, Hex(0xD8324A), Hex(0xB0243A), 90.f, 270.f, 24);
			D.Ring(Z.Pos, 48.f, 84.f, Hex(0x3A6FD8), Hex(0x2A54B0), -90.f, 90.f, 24);
			D.Disc(Z.Pos, 48.f, Hex(0x2B3140), Hex(0x2B3140), 24);
			D.Quad(Z.Pos + FVector2D(-84.0, -10.0), Z.Pos + FVector2D(-48.0, -10.0), Z.Pos + FVector2D(-48.0, 10.0), Z.Pos + FVector2D(-84.0, 10.0), Hex(0xEDEDED));
			D.Quad(Z.Pos + FVector2D(48.0, -10.0), Z.Pos + FVector2D(84.0, -10.0), Z.Pos + FVector2D(84.0, 10.0), Z.Pos + FVector2D(48.0, 10.0), Hex(0xEDEDED));
			break;
		}
		default:
			break;
		}
	}
	// G-8 漩涡坑：三条转动的螺旋线
	for (const FTopZone& Z : Zones)
	{
		if (Z.Type != ETopZoneType::Vortex)
		{
			continue;
		}
		const float Rot = FMath::DegreesToRadians(Z.SpinAngle);
		for (int32 Arm = 0; Arm < 3; ++Arm)
		{
			FVector2D Prev = Z.Pos;
			for (int32 k = 1; k <= 16; ++k)
			{
				const float U = k / 16.f;
				const FVector2D Pt = Z.Pos + Polar(Rot + Arm * 2.f * PI / 3.f + U * 3.2f, Z.Radius * 0.92f * U);
				D.Line(Prev, Pt, 6.f, FLinearColor(1.f, 1.f, 1.f, 0.35f * (1.f - U * 0.6f)));
				Prev = Pt;
			}
		}
		D.Disc(Z.Pos, Z.Radius * 0.12f, Hex(0x14233D, 0.7f), Hex(0x14233D, 0.f), 20);
	}
	// 谱号保险杠被撞时亮一圈
	for (const FTopPillar& P : Pillars)
	{
		if (P.Flash > 0.01f)
		{
			D.Ring(P.Pos, P.Radius * 1.3f, P.Radius * (1.3f + 0.5f * P.Flash), Hex(0xFFD566, 0.8f * P.Flash), Hex(0xFFD566, 0.f), 0.f, 360.f, 40);
		}
	}
	D.Commit();

	// ---- 护栏上的钢琴键（白键、黑键缝，弹起的键变金色往里伸） ----
	UTopMeshComponent& K = *RailTop;
	K.Begin();
	for (const FTopZone& Z : Zones)
	{
		if (Z.Type != ETopZoneType::RailKeys)
		{
			continue;
		}
		const float Span = FMath::Fmod(Z.A1 - Z.A0 + 720.f, 360.f);
		const float Each = Span / Z.Keys;
		for (int32 k = 0; k < Z.Keys; ++k)
		{
			const bool bOn = k == Z.Key;
			const float A0 = Z.A0 + Each * k + 0.4f, A1 = Z.A0 + Each * (k + 1) - 0.4f;
			const float In = bOn ? 95.f : 58.f;
			K.Ring(C, Rr - In - 6.f, Rr - In, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.35f), A0, A1, 6);
			K.Ring(C, Rr - In, Rr + 10.f, bOn ? Hex(0xFFE08A) : Hex(0xF4F2EC), bOn ? Hex(0xFFC93D) : Hex(0xD8D5CC), A0, A1, 6);
			K.Ring(C, Rr - In, Rr - In + 6.f, Hex(0x2A2A2A, 0.6f), Hex(0x2A2A2A, 0.f), A0, A1, 6);
			if (k > 0 && k % 7 != 3)
			{
				// 黑键：压在两个白键的缝上
				const float B = Z.A0 + Each * k;
				K.Ring(C, Rr - In * 0.6f, Rr + 10.f, Hex(0x222226), Hex(0x3A3A40), B - Each * 0.18f, B + Each * 0.18f, 3);
			}
		}
	}
	// ---- G-8 搅拌臂：金属杆 + 螺丝 + 中心轴，转得快的一头带一点残影 ----
	for (const FTopZone& Z : Zones)
	{
		if (Z.Type != ETopZoneType::Sweeper)
		{
			continue;
		}
		for (int32 Arm = 0; Arm < Z.Arms; ++Arm)
		{
			FVector2D A, B;
			TopZones::SweeperArm(Z, Arm, A, B);
			const FVector2D Dir = (B - A).GetSafeNormal();
			// 残影：往转动的反方向拖一点
			const FVector2D Back = FVector2D(Dir.Y, -Dir.X) * (Z.AngVel > 0.f ? 1.f : -1.f);
			K.Quad(B, B + Back * 50.f, A + Back * 6.f, A, FLinearColor(1.f, 1.f, 1.f, 0.f), FLinearColor(1.f, 1.f, 1.f, 0.f), FLinearColor(1.f, 1.f, 1.f, 0.f), FLinearColor(1.f, 1.f, 1.f, 0.f));
			K.Line(A + FVector2D(8.0, -12.0), B + FVector2D(8.0, -12.0), Z.Width + 6.f, FLinearColor(0.f, 0.f, 0.f, 0.35f));
			K.Line(A, B, Z.Width, Mul(Hex(0x8C96A4), 0.8f + 0.4f * Metal(FVector2D(-Dir.Y, Dir.X))), Mul(Hex(0xC9D0D9), 0.8f + 0.4f * Metal(FVector2D(-Dir.Y, Dir.X))));
			K.Line(A, B, Z.Width * 0.3f, Hex(HazardColor, 0.8f));
			K.Disc(B, Z.Width * 0.5f, Hex(0xC9D0D9), Hex(0x8C96A4), 12);
			for (int32 b = 1; b <= 3; ++b)
			{
				K.Disc(A + (B - A) * (b / 4.f), 5.f, Hex(0xEDF0F3), Hex(0x6A7382), 8);
			}
		}
		K.Disc(Z.Pos + FVector2D(6.0, -9.0), 46.f, FLinearColor(0.f, 0.f, 0.f, 0.4f), FLinearColor(0.f, 0.f, 0.f, 0.f), 24);
		K.Disc(Z.Pos, 40.f, Hex(0xD7DDE4), Hex(0x6A7382), 24);
		K.Disc(Z.Pos, 14.f, Hex(Orange), Hex(0xB0541C), 12);
	}
	// ---- G-8 钢珠：影子 + 镜面钢球（左上高光、右下反光）+ 滚动的反射条 ----
	for (const FTopBall& B : Balls)
	{
		K.Disc(B.Pos + FVector2D(B.Radius * 0.25f, -B.Radius * 0.35f), B.Radius * 1.05f, FLinearColor(0.f, 0.f, 0.f, 0.45f), FLinearColor(0.f, 0.f, 0.f, 0.f), 24);
		TArray<FVector2D> Pts;
		TArray<FLinearColor> Cols;
		for (int32 k = 0; k < 32; ++k)
		{
			const FVector2D O = Polar(2.f * PI * k / 32.f, 1.f);
			Pts.Add(B.Pos + O * B.Radius);
			Cols.Add(Mul(Hex(0x8A94A2), 0.45f + 0.6f * Metal(O)));
		}
		K.FanColored(B.Pos + FVector2D(-B.Radius * 0.25f, B.Radius * 0.25f), Hex(0xE8ECF0), Pts, Cols);
		const FVector2D V = B.Vel.GetSafeNormal();
		if (!V.IsNearlyZero())
		{
			// 滚动：一条暗色反射带横在运动方向上，按滚过的角度来回移动
			const FVector2D Sd(-V.Y, V.X);
			const float Off = FMath::Sin(B.Roll) * B.Radius * 0.6f;
			const float Half = FMath::Sqrt(FMath::Max(B.Radius * B.Radius - Off * Off, 0.f)) * 0.9f;
			K.Line(B.Pos + V * Off - Sd * Half, B.Pos + V * Off + Sd * Half, B.Radius * 0.12f, FLinearColor(0.1f, 0.12f, 0.15f, 0.35f * FMath::Abs(FMath::Cos(B.Roll))));
		}
		K.Disc(B.Pos + FVector2D(-B.Radius * 0.35f, B.Radius * 0.38f), B.Radius * 0.18f, FLinearColor(1.f, 1.f, 1.f, 0.95f), FLinearColor(1.f, 1.f, 1.f, 0.f), 12);
	}
	K.Commit();

	// ---- 轴尖划痕：每只陀螺最近 ~1.2 秒的路线，越旧越淡 ----
	UTopMeshComponent& Tr = *Trails;
	Tr.Begin();
	for (const TWeakObjectPtr<ATop>& W : Tops)
	{
		const ATop* T = W.Get();
		if (!T || T->Trail.Num() < 2)
		{
			continue;
		}
		const FLinearColor Base = T->IsPlayer() ? Hex(0x2A5BB0) : Hex(0x1C2433);
		const float Width = FMath::Clamp(T->Radius * 0.12f, 3.f, 14.f);
		const int32 N = T->Trail.Num();
		for (int32 i = 1; i < N; ++i)
		{
			const float A0 = 0.38f * (float)(i - 1) / (N - 1), A1 = 0.38f * (float)i / (N - 1);
			if (FVector2D::DistSquared(T->Trail[i - 1], T->Trail[i]) < 1.0)
			{
				continue;
			}
			Tr.Line(T->Trail[i - 1], T->Trail[i], Width, WithA(Base, A0), WithA(Base, A1));
		}
	}
	Tr.Commit();
}

// ============================================================================
// 陀螺组件
// ============================================================================

namespace
{
	/** 攻击环的外形（0～1，乘半径）：Phi = 局部角（弧度），Dir = 转向（齿朝转动方向） */
	enum class ERingShape : uint8 { Basic, Saw, Blade, Magnet, Wanderer, Chaser, Shooter, Brute, Boss, Dummy, Turbine, Bulwark };

	ERingShape ShapeFor(const ATop& T)
	{
		if (T.IsPlayer())
		{
			switch (T.Loadout.Part[(int32)ETopSlot::Ring])
			{
			case (int32)ETopPart::Saw: return ERingShape::Saw;
			case (int32)ETopPart::Blade: return ERingShape::Blade;
			case (int32)ETopPart::Magnet: return ERingShape::Magnet;
			case (int32)ETopPart::Turbine: return ERingShape::Turbine;
			case (int32)ETopPart::Bulwark: return ERingShape::Bulwark;
			default: return ERingShape::Basic;
			}
		}
		switch (T.Kind)
		{
		case ETopKind::Wanderer: return ERingShape::Wanderer;
		case ETopKind::Chaser: return ERingShape::Chaser;
		case ETopKind::Shooter: return ERingShape::Shooter;
		case ETopKind::Brute: return ERingShape::Brute;
		case ETopKind::Boss: return ERingShape::Boss;
		default: return ERingShape::Dummy;
		}
	}

	float Profile(ERingShape S, float Phi, float Dir)
	{
		auto Teeth = [&](int32 N, float Base, float Amp, float Pow)
		{
			float T = FMath::Frac(Phi * N / (2.f * PI));
			if (Dir < 0.f)
			{
				T = 1.f - T;
			}
			// 齿：慢慢升起、在转动方向的前沿陡落
			const float Rise = FMath::Pow(T, Pow);
			return Base + Amp * Rise;
		};
		switch (S)
		{
		case ERingShape::Saw: return Teeth(14, 0.9f, 0.1f, 1.f);
		case ERingShape::Blade: return Teeth(3, 0.64f, 0.36f, 1.7f);
		case ERingShape::Magnet: return 0.94f + 0.06f * FMath::Cos(Phi * 4.f);
		case ERingShape::Wanderer: return 0.86f + 0.14f * (0.5f + 0.5f * FMath::Cos(Phi * 5.f));
		case ERingShape::Chaser: return Teeth(3, 0.72f, 0.28f, 1.2f);
		case ERingShape::Shooter: return 0.96f;
		case ERingShape::Brute: return 0.86f + 0.14f * FMath::Clamp(3.f * FMath::Cos(Phi * 8.f), 0.f, 1.f);
		case ERingShape::Boss: return Teeth(6, 0.7f, 0.3f, 2.f);
		case ERingShape::Dummy: return 0.95f - 0.07f * FMath::Clamp(4.f * FMath::Cos(Phi * 4.f) - 3.f, 0.f, 1.f);
		case ERingShape::Turbine: return Teeth(9, 0.8f, 0.2f, 2.2f);
		case ERingShape::Bulwark: return 0.95f + 0.05f * FMath::Clamp(2.f * FMath::Cos(Phi * 6.f), -1.f, 1.f);
		default: return Teeth(3, 0.84f, 0.16f, 1.f);
		}
	}

	/** 这一帧怎么从「陀螺上的点（局部，已转好）+ 高度」投到俯视画面：沿倾斜方向压扁，越高的层往倾斜方向错开越多 */
	struct FTiltProj
	{
		FVector2D Dir = FVector2D(1.0, 0.0);
		float Cos = 1.f;
		float Sin = 0.f;
		FVector2D operator()(const FVector2D& P, float H) const
		{
			const float Par = (float)FVector2D::DotProduct(P, Dir);
			return P - Dir * Par + Dir * (Par * Cos + H * Sin);
		}
	};
}

void TopBodyMesh::Draw(UTopMeshComponent& M, const ATop& Top, float SpinRate, float Opacity, float Pop)
{
	const FTopTuning& T = FTopTuning::Get();
	// G-8 腾空：画大一点（离镜头近），影子拉远、变淡
	const float AirK = Top.IsAirborne() && Top.AirMax > 0.f ? FMath::Sin(PI * (1.f - Top.AirTime / Top.AirMax)) : 0.f;
	const float R = Top.Radius * Pop * (1.f + 0.35f * AirK);
	const FVector2D TiltV = Top.ShowTilt;
	const float Theta = FMath::Min((float)TiltV.Size(), 1.45f);
	FTiltProj P;
	P.Dir = Theta > 0.001f ? TiltV / TiltV.Size() : FVector2D(1.0, 0.0);
	P.Cos = FMath::Cos(Theta);
	P.Sin = FMath::Sin(Theta);
	const float Spin = FMath::DegreesToRadians(Top.Angle);
	const float Dim = Top.IsAlive() ? 1.f : 0.68f;
	auto A = [&](float Alpha) { return Alpha * Opacity; };
	auto Shade = [&](const FLinearColor& C, float K, float Alpha = 1.f) { return Mul(C, K * Dim, A(Alpha)); };

	// ---- 影子：地上，往右下偏，倾斜时往倾斜方向拉长 ----
	{
		TArray<FVector2D> Sh;
		const FVector2D Off = FVector2D(R * 0.10f, -R * 0.16f) + P.Dir * (R * 0.45f * P.Sin) + FVector2D(0.9, -1.2) * (Top.Radius * 1.1f * AirK);
		for (int32 k = 0; k < 28; ++k)
		{
			const FVector2D O = Polar(2.f * PI * k / 28.f, R * 1.02f);
			const float Par = (float)FVector2D::DotProduct(O, P.Dir);
			Sh.Add(Off + O + P.Dir * (Par * 0.45f * P.Sin));
		}
		M.Fan(Off, Sh, FLinearColor(0.f, 0.f, 0.f, A(0.38f * (1.f - 0.5f * AirK))), FLinearColor(0.f, 0.f, 0.f, 0.f));
	}

	// ---- 轴尖：着地点在原点；轴从轴尖连到配重盘中心（直立时被盖住，歪了才露出来） ----
	const int32 Tip = Top.TipPart();
	{
		float TipR = 0.13f;
		FLinearColor TipCol = Hex(0x7D8796);
		switch (Tip)
		{
		case (int32)ETopPart::Sharp: TipR = 0.09f; TipCol = Hex(0xE3E8EE); break;
		case (int32)ETopPart::Flat: TipR = 0.21f; TipCol = Hex(0x2A2D33); break;
		case (int32)ETopPart::Rubber: TipR = 0.18f; TipCol = Hex(0x8A2A2A); break;
		case (int32)ETopPart::Ball: TipR = 0.17f; TipCol = Hex(0xF2EEE2); break;
		case (int32)ETopPart::Drill: TipR = 0.11f; TipCol = Hex(0xC8A060); break;
		case (int32)ETopPart::MagTip: TipR = 0.16f; TipCol = Hex(0xE0C040); break;
		default: break;
		}
		M.Line(FVector2D::ZeroVector, P(FVector2D::ZeroVector, R * 0.42f), R * 0.16f, Shade(Hex(0x4A505A), 1.f), Shade(Hex(0x6A717C), 1.f));
		M.Disc(FVector2D::ZeroVector, R * TipR, Shade(TipCol, 1.25f), Shade(TipCol, 0.8f), 14);
	}

	// ---- 配重盘：下面一层（暗，当厚度）+ 上面一层（金属高光）；重盘带孔、宽盘更大、偏心盘有偏心块 ----
	const int32 DiscPart = Top.IsPlayer() ? Top.Loadout.Part[(int32)ETopSlot::Disc] : -1;
	const float DiscR = (DiscPart == (int32)ETopPart::Wide ? 0.99f : DiscPart == (int32)ETopPart::Heavy || DiscPart == (int32)ETopPart::Flywheel ? 0.84f : 0.8f) * R;
	const FLinearColor DiscCol = DiscPart == (int32)ETopPart::Heavy ? Hex(0x4A505C) : DiscPart == (int32)ETopPart::Spring ? Hex(0x8A6AB8) : DiscPart == (int32)ETopPart::Flywheel ? Hex(0x4A8A7A) : Hex(0x6A7382);
	auto DiscLayer = [&](float H, float Bright)
	{
		TArray<FVector2D> Pts;
		TArray<FLinearColor> Cols;
		for (int32 k = 0; k < 40; ++k)
		{
			const FVector2D O = Polar(2.f * PI * k / 40.f, 1.f);
			Pts.Add(P(O * DiscR, H));
			Cols.Add(Shade(DiscCol, Bright * (0.7f + 0.55f * Metal(O))));
		}
		M.FanColored(P(FVector2D::ZeroVector, H), Shade(DiscCol, Bright), Pts, Cols);
	};
	DiscLayer(R * 0.3f, 0.45f);
	DiscLayer(R * 0.44f, 1.f);
	if (DiscPart == (int32)ETopPart::Heavy)
	{
		for (int32 k = 0; k < 6; ++k)
		{
			M.Disc(P(Polar(Spin + k * PI / 3.f, DiscR * 0.78f), R * 0.44f), R * 0.06f, Shade(Hex(0x1E2128), 1.f), Shade(Hex(0x1E2128), 1.f), 8);
		}
	}
	if (DiscPart == (int32)ETopPart::Flywheel)
	{
		// 飞轮：外圈厚、中间 5 根辐条
		for (int32 k = 0; k < 5; ++k)
		{
			M.Line(P(FVector2D::ZeroVector, R * 0.44f), P(Polar(Spin + k * 2.f * PI / 5.f, DiscR * 0.9f), R * 0.44f), R * 0.07f, Shade(Hex(0x2E5A50), 1.f));
		}
	}
	if (DiscPart == (int32)ETopPart::Spring)
	{
		// 弹簧：一圈圈的线圈
		for (int32 k = 0; k < 12; ++k)
		{
			const float A0 = Spin + k * 2.f * PI / 12.f;
			M.Line(P(Polar(A0, DiscR * 0.7f), R * 0.44f), P(Polar(A0 + 0.35f, DiscR * 0.95f), R * 0.44f), R * 0.05f, Shade(Hex(0xE8E0F4), 1.f, 0.8f));
		}
	}
	if (DiscPart == (int32)ETopPart::Eccentric)
	{
		M.Disc(P(Polar(Spin + 0.6f, DiscR * 0.62f), R * 0.46f), R * 0.2f, Shade(Hex(0xE0B04A), 1.2f), Shade(Hex(0xA87A20), 1.f), 16);
	}

	// ---- 攻击环：外形按配件 / 种类，齿跟着转，金属高光固定在左上；转得快时糊成一圈 ----
	const ERingShape Shape = ShapeFor(Top);
	const FLinearColor RingBase = FromLinear(Top.IsPlayer() ? (Top.GetRingColor().A > 0.f ? Top.GetRingColor() : Top.GetColor()) : Top.GetColor());
	const float Blur = FMath::Clamp((SpinRate - 350.f) / 1000.f, 0.f, 0.85f);
	auto RingOutline = [&](float SpinOffset, float Scale, TArray<FVector2D>& Local)
	{
		Local.Reset();
		for (int32 k = 0; k < 96; ++k)
		{
			const float Phi = 2.f * PI * k / 96.f;
			Local.Add(Polar(Phi + Spin + SpinOffset, R * Profile(Shape, Phi, Top.SpinDir) * Scale));
		}
	};
	TArray<FVector2D> Local;
	// 下层：深色，稍大一圈 = 描边 + 厚度
	RingOutline(0.f, 1.06f, Local);
	{
		TArray<FVector2D> Pts;
		for (const FVector2D& L : Local)
		{
			Pts.Add(P(L, R * 0.48f));
		}
		M.Fan(P(FVector2D::ZeroVector, R * 0.48f), Pts, Shade(Hex(0x101318), 1.f), Shade(Hex(0x101318), 1.f));
	}
	// 残影：往转动的反方向拖两层
	for (int32 g = 2; g >= 1 && Blur > 0.f; --g)
	{
		RingOutline(Top.SpinDir * 0.22f * g, 1.f, Local);
		TArray<FVector2D> Pts;
		for (const FVector2D& L : Local)
		{
			Pts.Add(P(L, R * 0.6f));
		}
		M.Fan(P(FVector2D::ZeroVector, R * 0.6f), Pts, Shade(RingBase, 0.8f, 0.3f * Blur), Shade(RingBase, 0.8f, 0.3f * Blur));
	}
	RingOutline(0.f, 1.f, Local);
	{
		TArray<FVector2D> Pts;
		TArray<FLinearColor> Cols;
		for (const FVector2D& L : Local)
		{
			Pts.Add(P(L, R * 0.6f));
			Cols.Add(Shade(RingBase, 0.55f + 0.7f * Metal(L), 1.f - 0.45f * Blur));
		}
		M.FanColored(P(FVector2D::ZeroVector, R * 0.6f), Shade(RingBase, 0.75f), Pts, Cols);
	}
	// 运动模糊：齿根到齿尖之间糊成一圈
	if (Blur > 0.f)
	{
		float MinP = 1.f;
		for (int32 k = 0; k < 48; ++k)
		{
			MinP = FMath::Min(MinP, Profile(Shape, 2.f * PI * k / 48.f, Top.SpinDir));
		}
		TArray<FVector2D> In, Out;
		for (int32 k = 0; k <= 48; ++k)
		{
			const FVector2D O = Polar(2.f * PI * k / 48.f, 1.f);
			In.Add(P(O * R * MinP, R * 0.61f));
			Out.Add(P(O * R, R * 0.61f));
		}
		for (int32 k = 0; k < 48; ++k)
		{
			M.Quad(In[k], In[k + 1], Out[k + 1], Out[k], Shade(RingBase, 1.f, 0.55f * Blur), Shade(RingBase, 1.f, 0.55f * Blur), Shade(RingBase, 1.2f, 0.25f * Blur), Shade(RingBase, 1.2f, 0.25f * Blur));
		}
	}
	// 环上的细节：内圈刻线、螺丝（弹幕型：炮口）
	{
		TArray<FVector2D> Pts;
		for (int32 k = 0; k <= 40; ++k)
		{
			Pts.Add(P(Polar(2.f * PI * k / 40.f, R * 0.66f), R * 0.61f));
		}
		for (int32 k = 0; k < 40; ++k)
		{
			M.Line(Pts[k], Pts[k + 1], FMath::Max(1.5f, R * 0.025f), Shade(Hex(0x0E1014), 1.f, 0.45f));
		}
		const int32 Bolts = Shape == ERingShape::Shooter ? 6 : 3;
		for (int32 k = 0; k < Bolts; ++k)
		{
			const FVector2D B = P(Polar(Spin + 2.f * PI * k / Bolts + 0.5f, R * (Shape == ERingShape::Shooter ? 0.8f : 0.56f)), R * 0.62f);
			if (Shape == ERingShape::Shooter)
			{
				M.Disc(B, R * 0.09f, Shade(Hex(0x14161B), 1.f), Shade(Hex(0x14161B), 1.f), 10);
			}
			else
			{
				M.Disc(B, R * 0.05f, Shade(Hex(0xE8ECF0), 1.f), Shade(Hex(0x9AA3AF), 1.f), 8);
			}
		}
		if (Shape == ERingShape::Magnet)
		{
			for (int32 k = 0; k < 4; ++k)
			{
				const FVector2D B = P(Polar(Spin + k * PI * 0.5f, R * 0.82f), R * 0.62f);
				M.Disc(B, R * 0.1f, Shade(k % 2 ? Hex(0x3A6FD8) : Hex(0xD8324A), 1.1f), Shade(k % 2 ? Hex(0x2A54B0) : Hex(0xB0243A), 1.f), 10);
			}
		}
	}

	// ---- 核心：颜色按核心配件，上面是转向箭头（右旋橙、左旋青），跟着转 ----
	const int32 CorePart = Top.IsPlayer() ? Top.Loadout.Part[(int32)ETopSlot::Core] : -1;
	FLinearColor CoreCol = Hex(0xD9DDE3);
	switch (CorePart)
	{
	case (int32)ETopPart::Regen: CoreCol = Hex(0x5BC07A); break;
	case (int32)ETopPart::Dash: CoreCol = Hex(0xF28C38); break;
	case (int32)ETopPart::Shield: CoreCol = Hex(0x5CC8E8); break;
	case (int32)ETopPart::Counter: CoreCol = Hex(0x22C8E0); break;
	case (int32)ETopPart::Fury: CoreCol = Hex(0xE04848); break;
	case (int32)ETopPart::Rebound: CoreCol = Hex(0x9A70E0); break;
	default: break;
	}
	const float CoreH = R * 0.8f;
	{
		TArray<FVector2D> Pts;
		TArray<FLinearColor> Cols;
		for (int32 k = 0; k < 32; ++k)
		{
			const FVector2D O = Polar(2.f * PI * k / 32.f, 1.f);
			Pts.Add(P(O * R * 0.38f, CoreH));
			Cols.Add(Shade(CoreCol, 0.7f + 0.5f * Metal(O)));
		}
		M.FanColored(P(FVector2D::ZeroVector, CoreH), Shade(CoreCol, 1.15f), Pts, Cols);
	}
	{
		const FLinearColor ArrowCol = Top.SpinDir > 0.f ? Hex(0xFF8A2A) : Hex(0x22C8E0);
		// 弧：从 Spin 开始沿转动方向扫 250°，末端一个箭头
		const int32 N = 18;
		const float Sweep = -Top.SpinDir * FMath::DegreesToRadians(250.f);
		TArray<FVector2D> In, Out;
		for (int32 k = 0; k <= N; ++k)
		{
			const float Ang = Spin + Sweep * k / N;
			In.Add(P(Polar(Ang, R * 0.2f), CoreH));
			Out.Add(P(Polar(Ang, R * 0.28f), CoreH));
		}
		for (int32 k = 0; k < N; ++k)
		{
			M.Quad(In[k], In[k + 1], Out[k + 1], Out[k], Shade(ArrowCol, 1.f, 0.95f));
		}
		const float End = Spin + Sweep;
		const float Ahead = End + Sweep / FMath::Abs(Sweep) * 0.55f;
		M.Tri(P(Polar(End, R * 0.14f), CoreH), P(Polar(End, R * 0.34f), CoreH), P(Polar(Ahead, R * 0.24f), CoreH), Shade(ArrowCol, 1.f, 0.95f));
	}
	M.Disc(P(FVector2D::ZeroVector, R * 0.82f), R * 0.08f, Shade(Hex(0xFFFFFF), 1.f), Shade(Hex(0xB9C0CA), 1.f), 12);
	M.Disc(P(FVector2D(-R * 0.025f, R * 0.03f), R * 0.83f), R * 0.03f, FLinearColor(1.f, 1.f, 1.f, A(0.9f)), FLinearColor(1.f, 1.f, 1.f, A(0.9f)), 6);
	(void)T;
}
