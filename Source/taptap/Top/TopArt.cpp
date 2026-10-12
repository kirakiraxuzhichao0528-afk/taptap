#include "Top/TopArt.h"

namespace
{
	FGreyArt Make(const UObject* Ctx, const FString& Key, float W, float H, float PPU, TFunctionRef<void(FArtCanvas&)> Painter)
	{
		FGreyArt Art;
		Art.Size = FVector2D(W, H);
		Art.Pivot = FVector2D(0.5, 0.5);
		if (UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(Ctx))
		{
			Art.Texture = Sub->GetOrPaint(Key, W, H, PPU, Painter);
		}
		return Art;
	}

	FLinearColor Shade(const FLinearColor& C, float K)
	{
		return FLinearColor(FMath::Clamp(C.R * K, 0.f, 1.f), FMath::Clamp(C.G * K, 0.f, 1.f), FMath::Clamp(C.B * K, 0.f, 1.f), C.A);
	}

	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T)
	{
		return FLinearColor(FMath::Lerp(A.R, B.R, T), FMath::Lerp(A.G, B.G, T), FMath::Lerp(A.B, B.B, T), FMath::Lerp(A.A, B.A, T));
	}

	const FLinearColor Ink(0.16f, 0.12f, 0.11f, 1.f);
	const FLinearColor Cream(0.97f, 0.93f, 0.84f, 1.f);
}

FGreyArt TopArt::Body(const UObject* Ctx, float Radius, const FLinearColor& Color)
{
	const float R = Radius;
	const float Size = R * 2.f + 6.f;
	const FString Key = FString::Printf(TEXT("top_body_%d_%s"), FMath::RoundToInt(R), *Color.ToFColor(false).ToHex());
	return Make(Ctx, Key, Size, Size, R < 60.f ? 3.f : 2.f, [&](FArtCanvas& C)
	{
		const FVector2f O(Size * 0.5f, Size * 0.5f);
		// 3 个齿的方向（贴图里固定，旋转靠组件转）
		TArray<FVector2f> Teeth;
		for (int32 i = 0; i < 3; ++i)
		{
			const float A = FMath::DegreesToRadians(90.f + i * 120.f);
			Teeth.Add(O + FVector2f(FMath::Cos(A), FMath::Sin(A)) * (R * 0.86f));
		}
		auto RingSdf = [&](const FVector2f& P)
		{
			float D = ArtSdf::Circle(P, O, R * 0.93f);
			for (const FVector2f& T : Teeth)
			{
				D = FMath::Min(D, ArtSdf::Circle(P, T, R * 0.15f));
			}
			return D;
		};
		// 攻击环：深色金属，左上受光
		C.FillFn(RingSdf, [&](const FVector2f& P)
		{
			const FVector2f D = (P - O) / R;
			const float Light = FMath::Clamp(-D.X * 0.6f + D.Y * 0.8f, -1.f, 1.f);
			return Shade(Mix(Color, FLinearColor(0.55f, 0.55f, 0.58f, 1.f), 0.55f), 0.75f + Light * 0.25f);
		});
		C.Stroke(RingSdf, Ink, FMath::Max(2.f, R * 0.05f));
		// 齿上的高光，转起来能看出方向
		for (const FVector2f& T : Teeth)
		{
			C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, T, R * 0.07f); }, FLinearColor(1.f, 0.96f, 0.85f, 0.85f));
		}
		// 配重盘
		auto DiscSdf = [&](const FVector2f& P) { return ArtSdf::Circle(P, O, R * 0.72f); };
		C.FillFn(DiscSdf, [&](const FVector2f& P)
		{
			const FVector2f D = (P - O) / R;
			const float Light = FMath::Clamp(-D.X * 0.6f + D.Y * 0.8f, -1.f, 1.f);
			return Shade(Color, 0.92f + Light * 0.15f);
		});
		C.Stroke(DiscSdf, Shade(Color, 0.45f), FMath::Max(1.5f, R * 0.035f));
		// 辐条（和齿错开 60°）
		for (int32 i = 0; i < 3; ++i)
		{
			const float A = FMath::DegreesToRadians(150.f + i * 120.f);
			const FVector2f Dir(FMath::Cos(A), FMath::Sin(A));
			C.Fill([&](const FVector2f& P) { return ArtSdf::Segment(P, O + Dir * (R * 0.3f), O + Dir * (R * 0.66f), R * 0.06f); }, Shade(Color, 1.35f));
		}
		// 中心盖 + 轴心
		auto CapSdf = [&](const FVector2f& P) { return ArtSdf::Circle(P, O, R * 0.3f); };
		C.Shape(CapSdf, Cream, Ink, FMath::Max(1.5f, R * 0.04f));
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, O, R * 0.09f); }, Shade(Color, 0.6f));
		C.Fill([&](const FVector2f& P) { return ArtSdf::Ellipse(P, O + FVector2f(-R * 0.1f, R * 0.12f), FVector2f(R * 0.09f, R * 0.05f)); }, FLinearColor(1.f, 1.f, 1.f, 0.8f));
	});
}

FGreyArt TopArt::Shadow(const UObject* Ctx, float Radius)
{
	const float R = Radius * 1.15f;
	const float Size = R * 2.f + 4.f;
	return Make(Ctx, FString::Printf(TEXT("top_shadow_%d"), FMath::RoundToInt(Radius)), Size, Size, 1.f, [&](FArtCanvas& C)
	{
		const FVector2f O(Size * 0.5f, Size * 0.5f);
		C.Paint([&](const FVector2f& P)
		{
			const float D = (P - O).Size() / R;
			const float A = FMath::Clamp(1.f - D, 0.f, 1.f);
			return FLinearColor(0.f, 0.f, 0.f, FMath::SmoothStep(0.f, 0.45f, A) * 0.35f);
		});
	});
}

FGreyArt TopArt::Outline(const UObject* Ctx, float Radius)
{
	const float R = Radius + 7.f;
	const float Size = R * 2.f + 4.f;
	return Make(Ctx, FString::Printf(TEXT("top_outline_%d"), FMath::RoundToInt(Radius)), Size, Size, 2.f, [&](FArtCanvas& C)
	{
		const FVector2f O(Size * 0.5f, Size * 0.5f);
		C.Fill([&](const FVector2f& P) { return FMath::Abs((P - O).Size() - (R - 2.5f)) - 2.5f; }, FLinearColor::White);
	});
}

FGreyArt TopArt::FloorTile(const UObject* Ctx)
{
	const float S = 512.f;
	return Make(Ctx, TEXT("top_floor"), S, S, 0.5f, [&](FArtCanvas& C)
	{
		// 书桌木纹：横向条纹 + 每 128 一条浅缝
		C.Paint([&](const FVector2f& P)
		{
			const float Grain = FMath::Sin(P.Y * 0.09f + FMath::Sin(P.X * 0.012f) * 2.f) * 0.5f + 0.5f;
			FLinearColor Col = Mix(FLinearColor(0.80f, 0.66f, 0.50f, 1.f), FLinearColor(0.75f, 0.60f, 0.45f, 1.f), Grain);
			const float Gx = FMath::Abs(FMath::Fmod(P.X, 128.f) - 64.f);
			const float Gy = FMath::Abs(FMath::Fmod(P.Y, 128.f) - 64.f);
			if (Gx > 62.f || Gy > 62.f)
			{
				Col = Shade(Col, 0.9f);
			}
			return Col;
		});
	});
}

FGreyArt TopArt::Pillar(const UObject* Ctx, float Radius)
{
	const float R = Radius;
	const float Size = R * 2.f + 6.f;
	return Make(Ctx, FString::Printf(TEXT("top_pillar_%d"), FMath::RoundToInt(R)), Size, Size, 1.5f, [&](FArtCanvas& C)
	{
		const FVector2f O(Size * 0.5f, Size * 0.5f);
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Circle(P, O, R); };
		C.FillFn(Sdf, [&](const FVector2f& P)
		{
			const FVector2f D = (P - O) / R;
			const float Light = FMath::Clamp(-D.X * 0.6f + D.Y * 0.8f, -1.f, 1.f);
			return FLinearColor(0.58f + Light * 0.1f, 0.45f + Light * 0.08f, 0.38f + Light * 0.06f, 1.f);
		});
		C.Stroke(Sdf, Ink, 3.f);
		C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, O, R * 0.7f); }, FLinearColor(0.f, 0.f, 0.f, 0.18f), 2.f);
	});
}

FGreyArt TopArt::Spark(const UObject* Ctx)
{
	const float S = 36.f;
	return Make(Ctx, TEXT("top_spark"), S, S, 2.f, [&](FArtCanvas& C)
	{
		const FVector2f O(S * 0.5f, S * 0.5f);
		C.Paint([&](const FVector2f& P)
		{
			const float D = (P - O).Size() / (S * 0.5f);
			const float A = FMath::Clamp(1.f - D, 0.f, 1.f);
			// 橙红外圈 + 亮黄内核：在浅色木纹地面上也看得清
			const FLinearColor Col = Mix(FLinearColor(0.95f, 0.35f, 0.08f, 1.f), FLinearColor(1.f, 0.92f, 0.45f, 1.f), FMath::Clamp(A * 1.6f - 0.4f, 0.f, 1.f));
			return FLinearColor(Col.R, Col.G, Col.B, FMath::Clamp(A * 2.2f, 0.f, 1.f));
		});
	});
}

FGreyArt TopArt::Solid(const UObject* Ctx)
{
	return Make(Ctx, TEXT("top_solid"), 8.f, 8.f, 1.f, [&](FArtCanvas& C)
	{
		C.Paint([](const FVector2f&) { return FLinearColor::White; });
	});
}
