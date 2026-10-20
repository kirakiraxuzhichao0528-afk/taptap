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

FGreyArt TopArt::Body(const UObject* Ctx, float Radius, const FLinearColor& Color, const FLinearColor& RingColor)
{
	const float R = Radius;
	const float Size = R * 2.f + 6.f;
	// 攻击环：装了配件就用配件的颜色，没装是灰色金属
	const FLinearColor RingBase = RingColor.A > 0.f ? RingColor : Mix(Color, FLinearColor(0.55f, 0.55f, 0.58f, 1.f), 0.55f);
	const FString Key = FString::Printf(TEXT("top_body_%d_%s_%s"), FMath::RoundToInt(R), *Color.ToFColor(false).ToHex(), *RingBase.ToFColor(false).ToHex());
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
			return Shade(RingBase, 0.75f + Light * 0.25f);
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

FGreyArt TopArt::Shard(const UObject* Ctx)
{
	const float S = 22.f;
	return Make(Ctx, TEXT("top_shard"), S, S, 3.f, [&](FArtCanvas& C)
	{
		const FVector2f O(S * 0.5f, S * 0.5f);
		const TArray<FVector2f> Pts = { O + FVector2f(0.f, 9.f), O + FVector2f(6.f, 0.f), O + FVector2f(0.f, -9.f), O + FVector2f(-6.f, 0.f) };
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Polygon(P, Pts); };
		C.Shape(Sdf, FLinearColor(1.f, 0.82f, 0.3f, 1.f), FLinearColor(0.55f, 0.32f, 0.08f, 1.f), 1.5f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Segment(P, O + FVector2f(-1.f, 5.f), O + FVector2f(2.f, 1.f), 1.2f); }, FLinearColor(1.f, 1.f, 0.9f, 0.9f));
	});
}

FGreyArt TopArt::Blade(const UObject* Ctx)
{
	const float S = 34.f;
	return Make(Ctx, TEXT("top_blade"), S, S, 3.f, [&](FArtCanvas& C)
	{
		const FVector2f O(S * 0.5f, S * 0.5f);
		// 弯月形刀片：尖朝 +X
		const TArray<FVector2f> Pts = { O + FVector2f(15.f, 0.f), O + FVector2f(-8.f, 10.f), O + FVector2f(-4.f, 0.f), O + FVector2f(-8.f, -10.f) };
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Polygon(P, Pts) - 0.5f; };
		C.Shape(Sdf, FLinearColor(0.86f, 0.9f, 0.95f, 1.f), FLinearColor(0.2f, 0.24f, 0.3f, 1.f), 2.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Segment(P, O + FVector2f(-4.f, 5.f), O + FVector2f(10.f, 0.5f), 1.f); }, FLinearColor(1.f, 1.f, 1.f, 0.9f));
	});
}

FGreyArt TopArt::WindPuff(const UObject* Ctx)
{
	const float S = 48.f;
	return Make(Ctx, TEXT("top_wind"), S, S, 1.5f, [&](FArtCanvas& C)
	{
		const FVector2f O(S * 0.5f, S * 0.5f);
		C.Paint([&](const FVector2f& P)
		{
			const float D = (P - O).Size() / (S * 0.5f);
			const float A = FMath::Clamp(1.f - D, 0.f, 1.f);
			return FLinearColor(0.75f, 0.95f, 0.7f, FMath::SmoothStep(0.f, 0.6f, A) * 0.7f);
		});
	});
}

FGreyArt TopArt::PartIcon(const UObject* Ctx, ETopPart Part)
{
	const float S = 96.f;
	const FLinearColor Col = TopParts::Color(Part);
	return Make(Ctx, FString::Printf(TEXT("top_icon_%d"), (int32)Part), S, S, 1.f, [&](FArtCanvas& C)
	{
		const FVector2f O(S * 0.5f, S * 0.5f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, O, 46.f); }, FLinearColor(0.12f, 0.1f, 0.09f, 0.55f));
		switch (TopParts::SlotOf(Part))
		{
		case ETopSlot::Ring:
		{
			// 攻击环：带齿的圆环
			auto Sdf = [&](const FVector2f& P)
			{
				const FVector2f D = P - O;
				const float Ang = FMath::Atan2(D.Y, D.X);
				const float Teeth = Part == ETopPart::Saw ? FMath::Max(0.f, FMath::Sin(Ang * 8.f)) * 7.f : 0.f;
				return FMath::Abs(D.Size() - 28.f) - (8.f + Teeth * 0.5f) - Teeth * 0.5f;
			};
			C.Shape(Sdf, Col, Ink, 2.5f);
			if (Part == ETopPart::Blade)
			{
				for (int32 i = 0; i < 3; ++i)
				{
					const float A = FMath::DegreesToRadians(30.f + i * 120.f);
					const FVector2f Dir(FMath::Cos(A), FMath::Sin(A));
					const FVector2f Side(-Dir.Y, Dir.X);
					const TArray<FVector2f> Pts = { O + Dir * 44.f, O + Dir * 26.f + Side * 9.f, O + Dir * 30.f };
					C.Shape([&](const FVector2f& P) { return ArtSdf::Polygon(P, Pts); }, FLinearColor(0.95f, 0.97f, 1.f, 1.f), Ink, 2.f);
				}
			}
			if (Part == ETopPart::Magnet)
			{
				C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, O + FVector2f(0.f, 28.f), FVector2f(7.f, 9.f)); }, FLinearColor(0.9f, 0.3f, 0.3f, 1.f));
				C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, O + FVector2f(0.f, -28.f), FVector2f(7.f, 9.f)); }, FLinearColor(0.35f, 0.5f, 0.95f, 1.f));
			}
			break;
		}
		case ETopSlot::Disc:
		{
			// 配重盘：实心圆盘，偏心盘的重心画在一边
			C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, O, 34.f); }, Col, Ink, 2.5f);
			const FVector2f W = Part == ETopPart::Eccentric ? O + FVector2f(13.f, 8.f) : O;
			const float WR = Part == ETopPart::Heavy ? 18.f : Part == ETopPart::Wide ? 8.f : 11.f;
			C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, W, WR); }, Shade(Col, 0.6f), Ink, 2.f);
			if (Part == ETopPart::Wide)
			{
				C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, O, 43.f); }, Col, 3.f);
			}
			break;
		}
		case ETopSlot::Tip:
		{
			// 轴尖：从侧面看的尖头
			const float Half = Part == ETopPart::Flat ? 16.f : Part == ETopPart::Sharp ? 7.f : 12.f;
			const TArray<FVector2f> Pts = { O + FVector2f(-24.f, 26.f), O + FVector2f(24.f, 26.f), O + FVector2f(Half, -22.f), O + FVector2f(-Half, -22.f) };
			C.Shape([&](const FVector2f& P) { return ArtSdf::Polygon(P, Pts); }, Col, Ink, 2.5f);
			if (Part == ETopPart::Ball)
			{
				C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, O + FVector2f(0.f, -26.f), 12.f); }, Shade(Col, 1.2f), Ink, 2.f);
			}
			if (Part == ETopPart::Rubber)
			{
				C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, O + FVector2f(0.f, -24.f), FVector2f(14.f, 6.f), 4.f); }, FLinearColor(0.75f, 0.3f, 0.25f, 1.f));
			}
			break;
		}
		default:
		{
			// 核心：发光的圆
			C.Paint([&](const FVector2f& P)
			{
				const float D = (P - O).Size() / 42.f;
				const float A = FMath::Clamp(1.f - D, 0.f, 1.f);
				return FLinearColor(Col.R, Col.G, Col.B, A * 0.6f);
			});
			C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, O, 20.f); }, Col, Ink, 2.5f);
			if (Part == ETopPart::Shield)
			{
				C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, O, 34.f); }, Col, 4.f);
			}
			if (Part == ETopPart::Dash)
			{
				const TArray<FVector2f> Pts = { O + FVector2f(-8.f, 10.f), O + FVector2f(10.f, 0.f), O + FVector2f(-8.f, -10.f) };
				C.Fill([&](const FVector2f& P) { return ArtSdf::Polygon(P, Pts); }, Cream);
			}
			if (Part == ETopPart::Regen)
			{
				C.Stroke([&](const FVector2f& P) { return FMath::Abs((P - O).Size() - 10.f) - 2.f; }, Cream, 3.f);
			}
			break;
		}
		}
		// G-8 新配件：在槽位的基本形状上加一个记号
		auto Seg = [&](const FVector2f& A, const FVector2f& B, float W, const FLinearColor& SegCol)
		{
			const FVector2f D = (B - A).GetSafeNormal();
			const FVector2f N(-D.Y * W * 0.5f, D.X * W * 0.5f);
			const TArray<FVector2f> Q = { A - N, B - N, B + N, A + N };
			C.Fill([&](const FVector2f& P) { return ArtSdf::Polygon(P, Q); }, SegCol);
		};
		auto Dir = [](float Deg) { return FVector2f(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg))); };
		switch (Part)
		{
		case ETopPart::Turbine:
			for (int32 i = 0; i < 8; ++i) { Seg(O + Dir(i * 45.f) * 20.f, O + Dir(i * 45.f + 25.f) * 42.f, 5.f, Ink); }
			break;
		case ETopPart::Bulwark:
			C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, O, 38.f); }, Ink, 5.f);
			break;
		case ETopPart::Flywheel:
			for (int32 i = 0; i < 5; ++i) { Seg(O, O + Dir(90.f + i * 72.f) * 32.f, 4.f, Ink); }
			break;
		case ETopPart::Spring:
			for (int32 i = 0; i < 5; ++i) { Seg(O + FVector2f(-18.f + i * 9.f, i % 2 ? -14.f : 14.f), O + FVector2f(-9.f + i * 9.f, i % 2 ? 14.f : -14.f), 4.f, Cream); }
			break;
		case ETopPart::Drill:
			for (int32 i = 0; i < 3; ++i) { Seg(O + FVector2f(-14.f, 14.f - i * 12.f), O + FVector2f(12.f, 6.f - i * 12.f), 3.5f, Ink); }
			break;
		case ETopPart::MagTip:
			C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, O + FVector2f(-8.f, -26.f), FVector2f(6.f, 6.f)); }, FLinearColor(0.9f, 0.3f, 0.3f, 1.f));
			C.Fill([&](const FVector2f& P) { return ArtSdf::Box(P, O + FVector2f(8.f, -26.f), FVector2f(6.f, 6.f)); }, FLinearColor(0.35f, 0.5f, 0.95f, 1.f));
			break;
		case ETopPart::Counter:
			C.Stroke([&](const FVector2f& P) { const FVector2f D = P - O; return FMath::Atan2(D.Y, D.X) > 2.4f ? 99.f : FMath::Abs(D.Size() - 11.f) - 1.5f; }, Cream, 3.f);
			Seg(O + Dir(-160.f) * 11.f + FVector2f(0.f, 6.f), O + Dir(-160.f) * 11.f + FVector2f(0.f, -6.f), 5.f, Cream);
			break;
		case ETopPart::Fury:
		{
			const TArray<FVector2f> F = { O + FVector2f(0.f, 14.f), O + FVector2f(9.f, -10.f), O + FVector2f(-9.f, -10.f) };
			C.Fill([&](const FVector2f& P) { return ArtSdf::Polygon(P, F); }, Cream);
			break;
		}
		case ETopPart::Rebound:
			Seg(O + FVector2f(-12.f, 10.f), O + FVector2f(2.f, 0.f), 4.f, Cream);
			Seg(O + FVector2f(2.f, 0.f), O + FVector2f(-4.f, -4.f), 4.f, Cream);
			Seg(O + FVector2f(-4.f, -4.f), O + FVector2f(12.f, -12.f), 4.f, Cream);
			break;
		default:
			break;
		}
	});
}

FGreyArt TopArt::EnemyBullet(const UObject* Ctx)
{
	const float S = 28.f;
	return Make(Ctx, TEXT("top_enemy_bullet"), S, S, 3.f, [&](FArtCanvas& C)
	{
		const FVector2f O(S * 0.5f, S * 0.5f);
		// 外圈淡红光晕 + 深红描边的亮球 + 白色高光
		C.Paint([&](const FVector2f& P)
		{
			const float D = (P - O).Size() / (S * 0.5f);
			return FLinearColor(1.f, 0.3f, 0.25f, FMath::Clamp(1.f - D, 0.f, 1.f) * 0.5f);
		});
		C.Shape([&](const FVector2f& P) { return ArtSdf::Circle(P, O, 8.f); }, FLinearColor(1.f, 0.42f, 0.32f, 1.f), FLinearColor(0.45f, 0.06f, 0.05f, 1.f), 2.f);
		C.Fill([&](const FVector2f& P) { return ArtSdf::Circle(P, O + FVector2f(-2.f, 2.5f), 2.8f); }, FLinearColor(1.f, 0.95f, 0.9f, 0.95f));
	});
}

// ============================================================================
// G-4 场地区块
// ============================================================================

FGreyArt TopArt::Vinyl(const UObject* Ctx, float Radius)
{
	const float R = Radius, Size = R * 2.f + 4.f;
	return Make(Ctx, FString::Printf(TEXT("top_vinyl_%d"), FMath::RoundToInt(R)), Size, Size, FMath::Clamp(500.f / R, 0.5f, 1.5f), [&](FArtCanvas& C)
	{
		const FVector2f O(Size * 0.5f, Size * 0.5f);
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Circle(P, O, R); };
		// 黑胶：一圈圈细纹 + 一道斜着的反光（转起来能看出在转）
		C.FillFn(Sdf, [&](const FVector2f& P)
		{
			const FVector2f D = P - O;
			const float Dist = D.Size() / R;
			const float Groove = 0.5f + 0.5f * FMath::Sin(Dist * 180.f);
			const float Ang = FMath::Atan2(D.Y, D.X);
			const float Shine = FMath::Pow(FMath::Abs(FMath::Cos(Ang - 0.8f)), 12.f) * 0.18f;
			const float V = 0.1f + Groove * 0.035f + Shine;
			return FLinearColor(V, V, V * 1.05f, 1.f);
		});
		C.Stroke(Sdf, FLinearColor(0.05f, 0.04f, 0.04f, 1.f), 4.f);
		C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, O, R * 0.97f); }, FLinearColor(0.3f, 0.3f, 0.32f, 0.6f), 2.f);
	});
}

FGreyArt TopArt::Bowl(const UObject* Ctx, float Radius)
{
	const float R = Radius, Size = R * 2.f + 4.f;
	return Make(Ctx, FString::Printf(TEXT("top_bowl_%d"), FMath::RoundToInt(R)), Size, Size, FMath::Clamp(400.f / R, 0.4f, 1.f), [&](FArtCanvas& C)
	{
		const FVector2f O(Size * 0.5f, Size * 0.5f);
		// 凹下去：越往中心越暗，加几圈等高线，左上边缘受光
		C.Paint([&](const FVector2f& P)
		{
			const FVector2f D = (P - O) / R;
			const float Dist = D.Size();
			if (Dist > 1.f)
			{
				return FLinearColor(0.f, 0.f, 0.f, 0.f);
			}
			const float Depth = 1.f - Dist;
			const float Ring = FMath::Frac(Dist * 6.f) < 0.06f ? 0.08f : 0.f;
			const float Rim = FMath::Clamp(-(D.X * -0.6f + D.Y * 0.8f), 0.f, 1.f) * FMath::SmoothStep(0.8f, 1.f, Dist) * 0.25f;
			return FLinearColor(0.25f, 0.16f, 0.1f, FMath::Clamp(Depth * 0.45f + Ring + Rim, 0.f, 0.6f));
		});
		C.Stroke([&](const FVector2f& P) { return ArtSdf::Circle(P, O, R); }, FLinearColor(0.35f, 0.22f, 0.14f, 0.7f), 4.f);
	});
}

FGreyArt TopArt::Plank(const UObject* Ctx, float Length, float Width)
{
	const float L = Length, W = Width;
	return Make(Ctx, FString::Printf(TEXT("top_plank_%d_%d"), FMath::RoundToInt(L), FMath::RoundToInt(W)), L, W, FMath::Clamp(600.f / L, 0.4f, 1.f), [&](FArtCanvas& C)
	{
		const FVector2f Ctr(L * 0.5f, W * 0.5f);
		auto Sdf = [&](const FVector2f& P) { return ArtSdf::Box(P, Ctr, FVector2f(L * 0.5f - 3.f, W * 0.5f - 3.f), 12.f); };
		C.FillFn(Sdf, [&](const FVector2f& P)
		{
			const float Grain = 0.5f + 0.5f * FMath::Sin(P.Y * 0.35f + FMath::Sin(P.X * 0.01f) * 3.f);
			const float Board = FMath::Frac(P.Y / (W / 3.f)) < 0.03f ? 0.75f : 1.f;
			return FLinearColor((0.62f + Grain * 0.06f) * Board, (0.44f + Grain * 0.05f) * Board, (0.28f + Grain * 0.03f) * Board, 1.f);
		});
		C.Stroke(Sdf, Ink, 4.f);
	});
}

FGreyArt TopArt::SoftDisc(const UObject* Ctx)
{
	const float S = 128.f;
	return Make(Ctx, TEXT("top_softdisc"), S, S, 1.f, [&](FArtCanvas& C)
	{
		const FVector2f O(S * 0.5f, S * 0.5f);
		C.Paint([&](const FVector2f& P)
		{
			const float D = (P - O).Size() / (S * 0.5f);
			return FLinearColor(1.f, 1.f, 1.f, FMath::SmoothStep(0.f, 0.25f, FMath::Clamp(1.f - D, 0.f, 1.f)));
		});
	});
}
