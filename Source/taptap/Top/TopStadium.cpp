#include "Top/TopStadium.h"
#include "Top/TopTuning.h"

FVector2D TopStadium::Center()
{
	const FTopTuning& T = FTopTuning::Get();
	return FVector2D(T.ArenaWidth * 0.5f, T.ArenaHeight * 0.5f);
}

float TopStadium::Radius()
{
	return FTopTuning::Get().StadiumRadius;
}

float TopStadium::Slope01(float Dist)
{
	const FTopTuning& T = FTopTuning::Get();
	const float U = Dist / FMath::Max(T.StadiumRadius, 1.f);
	const float K = FMath::Clamp((U - T.StadiumFlat) / FMath::Max(1.f - T.StadiumFlat, 0.01f), 0.f, 1.f);
	return FMath::Pow(K, T.SlopeExp);
}

float TopStadium::Height01(float Dist)
{
	// 坡度的积分：((u − Flat) / (1 − Flat))^(SlopeExp + 1)
	const FTopTuning& T = FTopTuning::Get();
	const float U = Dist / FMath::Max(T.StadiumRadius, 1.f);
	const float K = FMath::Clamp((U - T.StadiumFlat) / FMath::Max(1.f - T.StadiumFlat, 0.01f), 0.f, 1.f);
	return FMath::Pow(K, T.SlopeExp + 1.f);
}

float TopStadium::SlopeAccel(float Dist)
{
	return FTopTuning::Get().SlopeAccel * Slope01(Dist);
}

FVector2D TopStadium::Outward(const FVector2D& P)
{
	const FVector2D D = P - Center();
	const double L = D.Size();
	return L > 0.5 ? D / L : FVector2D::ZeroVector;
}

FVector2D TopStadium::TangentCCW(const FVector2D& P)
{
	const FVector2D O = Outward(P);
	return FVector2D(-O.Y, O.X);
}

float TopStadium::AngleOf(const FVector2D& P)
{
	const FVector2D D = P - Center();
	float A = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X));
	return A < 0.f ? A + 360.f : A;
}

FVector2D TopStadium::PointAt(float AngleDeg, float Dist)
{
	const float A = FMath::DegreesToRadians(AngleDeg);
	return Center() + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Dist;
}

bool TopStadium::ClampInside(FVector2D& P, float Margin)
{
	const FVector2D C = Center();
	const FVector2D D = P - C;
	const double L = D.Size();
	const double Max = FMath::Max(Radius() - Margin, 1.f);
	if (L <= Max)
	{
		return false;
	}
	P = C + D / L * Max;
	return true;
}

FVector2D TopStadium::RandomPoint(float MinR, float MaxR)
{
	// 面积均匀：半径按平方取
	const float A = FMath::FRandRange(0.f, 2.f * PI);
	const float R = FMath::Sqrt(FMath::FRandRange(MinR * MinR, MaxR * MaxR));
	return Center() + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
}
