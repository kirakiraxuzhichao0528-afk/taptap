#include "Top/TopZones.h"
#include "Top/TopActor.h"
#include "Top/TopArt.h"
#include "Top/TopStadium.h"
#include "Greybox/FlatSpriteComponent.h"
#include "Greybox/ClayTuning.h"
#include "Dom/JsonObject.h"

namespace
{
	// 区块画面的层级：地面 -200 之上、碎片 -5 之下
	constexpr int32 LayerZoneLow = -190;
	constexpr int32 LayerZone = -180;
	constexpr int32 LayerZoneHigh = -170;

	// 默认参数（JSON 里的 strength 再乘上去）
	constexpr float TurntableSpin = 100.f;   // 度/秒，顺时针
	constexpr float TurntableGrip = 2.2f;
	constexpr float TurntableFling = 0.35f;
	constexpr float MagnetPull = 1100.f;
	constexpr float SeesawSlope = 950.f;
	constexpr float BowlPull = 750.f;
	constexpr float CurrentPush = 900.f;
	constexpr float StaffPush = 1250.f;
	constexpr float BubbleDrag = 3.f;
	constexpr float WaveSpeed = 900.f;
	constexpr float WaveMax = 700.f;
	constexpr float WavePush = 650.f;
	constexpr float WaveDamage = 15.f;
	constexpr float PianoPush = 700.f;
	constexpr float TrackPush = 950.f;
	constexpr float RailKeyPush = 900.f;
	// G-8 场地组件
	constexpr float HillPush = 700.f;
	constexpr float VortexPull = 800.f;
	constexpr float VortexSwirl = 300.f;

	/** 冲量越重越小：除以质量的平方根 */
	float MassScale(const ATop& T) { return 1.f / FMath::Sqrt(FMath::Max(T.Mass, 0.2f)); }

	FGreyArt Manifest(const UObject* Ctx, const TCHAR* Key)
	{
		UGreyboxArtSubsystem* Sub = UGreyboxArtSubsystem::Get(Ctx);
		return Sub ? Sub->FindArt(Key) : FGreyArt();
	}
}

// ============================================================================
// FTopZone
// ============================================================================

FVector2D FTopZone::Axis() const
{
	const float A = FMath::DegreesToRadians(Angle);
	return FVector2D(FMath::Cos(A), FMath::Sin(A));
}

bool TopZones::InArc(float A, float A0, float A1)
{
	const float Span = FMath::Fmod(A1 - A0 + 720.f, 360.f);
	const float D = FMath::Fmod(A - A0 + 720.f, 360.f);
	return D <= Span;
}

int32 TopZones::RailKeyAt(const FTopZone& Z, float A)
{
	if (!InArc(A, Z.A0, Z.A1))
	{
		return -1;
	}
	const float Span = FMath::Max(FMath::Fmod(Z.A1 - Z.A0 + 720.f, 360.f), 1.f);
	const float D = FMath::Fmod(A - Z.A0 + 720.f, 360.f);
	return FMath::Clamp(FMath::FloorToInt(D / Span * Z.Keys), 0, Z.Keys - 1);
}

bool FTopZone::IsRect() const
{
	return Type == ETopZoneType::Seesaw || Type == ETopZoneType::Current || Type == ETopZoneType::Staff || Type == ETopZoneType::Piano || Type == ETopZoneType::Ramp;
}

FVector2D FTopZone::ToLocal(const FVector2D& P) const
{
	const FVector2D D = P - Pos;
	return FVector2D(FVector2D::DotProduct(D, Axis()), FVector2D::DotProduct(D, Side()));
}

FVector2D FTopZone::FromLocal(const FVector2D& L) const
{
	return Pos + Axis() * L.X + Side() * L.Y;
}

bool FTopZone::Contains(const FVector2D& P, float Margin) const
{
	if (Type == ETopZoneType::Rack)
	{
		return FVector2D::Distance(P, TopStadium::Center()) >= TopStadium::Radius() - 160.f - Margin && TopZones::InArc(TopStadium::AngleOf(P), A0, A1);
	}
	if (Type == ETopZoneType::Track || Type == ETopZoneType::RailKeys)
	{
		const float D = (float)FVector2D::Distance(P, TopStadium::Center());
		const float Lo = Type == ETopZoneType::Track ? R0 : TopStadium::Radius() - 160.f;
		const float Hi = Type == ETopZoneType::Track ? R1 : TopStadium::Radius() + 10.f;
		return D >= Lo - Margin && D <= Hi + Margin && TopZones::InArc(TopStadium::AngleOf(P), A0, A1);
	}
	if (IsRect())
	{
		const FVector2D L = ToLocal(P);
		return FMath::Abs(L.X) <= Length * 0.5f + Margin && FMath::Abs(L.Y) <= Width * 0.5f + Margin;
	}
	return FVector2D::Distance(P, Pos) <= Radius + Margin;
}

// ============================================================================
// JSON
// ============================================================================

bool TopZones::ParseType(const FString& Name, ETopZoneType& Out)
{
	static const TPair<const TCHAR*, ETopZoneType> Map[] = {
		{ TEXT("turntable"), ETopZoneType::Turntable }, { TEXT("magnet"), ETopZoneType::Magnet }, { TEXT("seesaw"), ETopZoneType::Seesaw },
		{ TEXT("bowl"), ETopZoneType::Bowl }, { TEXT("speaker"), ETopZoneType::Speaker }, { TEXT("current"), ETopZoneType::Current },
		{ TEXT("bubbles"), ETopZoneType::Bubbles }, { TEXT("staff"), ETopZoneType::Staff }, { TEXT("piano"), ETopZoneType::Piano },
		{ TEXT("track"), ETopZoneType::Track }, { TEXT("railkeys"), ETopZoneType::RailKeys },
		{ TEXT("ice"), ETopZoneType::Ice }, { TEXT("mat"), ETopZoneType::Mat }, { TEXT("hill"), ETopZoneType::Hill }, { TEXT("vortex"), ETopZoneType::Vortex },
		{ TEXT("rack"), ETopZoneType::Rack }, { TEXT("sweeper"), ETopZoneType::Sweeper }, { TEXT("ramp"), ETopZoneType::Ramp },
	};
	for (const TPair<const TCHAR*, ETopZoneType>& M : Map)
	{
		if (Name.Equals(M.Key, ESearchCase::IgnoreCase))
		{
			Out = M.Value;
			return true;
		}
	}
	return false;
}

const TCHAR* TopZones::TypeName(ETopZoneType T)
{
	switch (T)
	{
	case ETopZoneType::Turntable: return TEXT("旋转唱盘");
	case ETopZoneType::Magnet: return TEXT("磁铁区");
	case ETopZoneType::Seesaw: return TEXT("跷跷板");
	case ETopZoneType::Bowl: return TEXT("碗形凹地");
	case ETopZoneType::Speaker: return TEXT("音箱");
	case ETopZoneType::Current: return TEXT("水流");
	case ETopZoneType::Bubbles: return TEXT("泡泡区");
	case ETopZoneType::Staff: return TEXT("五线谱");
	case ETopZoneType::Piano: return TEXT("钢琴键");
	case ETopZoneType::Track: return TEXT("环形加速道");
	case ETopZoneType::RailKeys: return TEXT("护栏钢琴键");
	case ETopZoneType::Ice: return TEXT("冰面");
	case ETopZoneType::Mat: return TEXT("防滑胶垫");
	case ETopZoneType::Hill: return TEXT("小山包");
	case ETopZoneType::Vortex: return TEXT("小漩涡坑");
	case ETopZoneType::Rack: return TEXT("齿条护栏");
	case ETopZoneType::Sweeper: return TEXT("搅拌臂");
	case ETopZoneType::Ramp: return TEXT("跳台");
	default: return TEXT("?");
	}
}

FTopZone TopZones::FromJson(const FJsonObject& Obj, ETopZoneType Type)
{
	FTopZone Z;
	Z.Type = Type;
	// 各类型的默认尺寸 / 周期
	switch (Type)
	{
	case ETopZoneType::Seesaw: Z.Length = 1100.f; Z.Width = 240.f; Z.Period = 6.f; break;
	case ETopZoneType::Speaker: Z.Radius = 130.f; Z.Period = 3.5f; break;
	case ETopZoneType::Current: Z.Length = 2000.f; Z.Width = 280.f; break;
	case ETopZoneType::Staff: Z.Length = 2400.f; Z.Width = 330.f; break;
	case ETopZoneType::Piano: Z.Length = 1300.f; Z.Width = 200.f; Z.Period = 0.14f; break;
	case ETopZoneType::Bubbles: Z.Radius = 300.f; break;
	case ETopZoneType::Track: Z.R0 = 1180.f; Z.R1 = 1420.f; Z.A0 = 0.f; Z.A1 = 100.f; break;
	case ETopZoneType::RailKeys: Z.A0 = 0.f; Z.A1 = 36.f; Z.Period = 0.12f; break;
	case ETopZoneType::Rack: Z.A0 = 0.f; Z.A1 = 30.f; break;
	case ETopZoneType::Sweeper: Z.Length = 300.f; Z.Width = 34.f; break;
	case ETopZoneType::Ramp: Z.Length = 240.f; Z.Width = 190.f; break;
	case ETopZoneType::Ice: case ETopZoneType::Mat: case ETopZoneType::Hill: case ETopZoneType::Vortex: Z.Radius = 240.f; break;
	default: Z.Radius = 450.f; break;
	}
	auto Num = [&Obj](const TCHAR* F, float& V) { double D = 0.0; if (Obj.TryGetNumberField(F, D)) { V = (float)D; } };
	double X = 0.0, Y = 0.0;
	Obj.TryGetNumberField(TEXT("x"), X);
	Obj.TryGetNumberField(TEXT("y"), Y);
	Z.Pos = FVector2D(X, Y);
	Num(TEXT("r"), Z.Radius);
	Num(TEXT("len"), Z.Length);
	Num(TEXT("w"), Z.Width);
	Num(TEXT("angle"), Z.Angle);
	Num(TEXT("strength"), Z.Strength);
	Num(TEXT("r0"), Z.R0);
	Num(TEXT("r1"), Z.R1);
	Num(TEXT("a0"), Z.A0);
	Num(TEXT("a1"), Z.A1);
	Num(TEXT("dir"), Z.Dir);
	float KeysF = (float)Z.Keys;
	Num(TEXT("keys"), KeysF);
	Z.Keys = FMath::Max(1, FMath::RoundToInt(KeysF));
	// G-7：极坐标摆放 "at": [角度, 离中心距离]（盆的中心 = 外框正中）
	const TArray<TSharedPtr<FJsonValue>>* At = nullptr;
	if (Obj.TryGetArrayField(TEXT("at"), At) && At->Num() == 2)
	{
		Z.Pos = TopStadium::PointAt((float)(*At)[0]->AsNumber(), (float)(*At)[1]->AsNumber());
	}
	Num(TEXT("speed"), Z.AngVel);
	float ArmsF = (float)Z.Arms;
	Num(TEXT("arms"), ArmsF);
	Z.Arms = FMath::Clamp(FMath::RoundToInt(ArmsF), 1, 4);
	// 跳台默认沿逆时针切线（和右旋陀螺绕盆的方向一致）
	bool bTangent = false;
	if (Obj.TryGetBoolField(TEXT("tangent"), bTangent) && bTangent)
	{
		Z.Angle = TopStadium::AngleOf(Z.Pos) + 90.f * Z.Dir;
	}
	Num(TEXT("period"), Z.Period);
	// 让同类区块别同时动（相位错开）
	Z.Timer = FMath::FRandRange(0.f, FMath::Max(Z.Period, 0.01f));
	return Z;
}

// ============================================================================
// 效果
// ============================================================================

void TopZones::Tick(FTopZone& Z, float Dt)
{
	Z.Timer += Dt;
	switch (Z.Type)
	{
	case ETopZoneType::Turntable:
		Z.SpinAngle -= TurntableSpin * Z.Strength * Dt;
		break;
	case ETopZoneType::Sweeper:
	case ETopZoneType::Vortex:
		Z.SpinAngle += (Z.Type == ETopZoneType::Sweeper ? Z.AngVel : 90.f) * Dt;
		break;
	case ETopZoneType::Seesaw:
		Z.Tilt = FMath::Sin(2.f * PI * Z.Timer / FMath::Max(Z.Period, 0.5f));
		break;
	case ETopZoneType::Speaker:
		if (Z.WaveR >= 0.f)
		{
			Z.WaveR += WaveSpeed * Dt;
			if (Z.WaveR > WaveMax * Z.Strength)
			{
				Z.WaveR = -1.f;
			}
		}
		if (Z.Timer >= Z.Period)
		{
			Z.Timer -= Z.Period;
			Z.WaveR = Z.Radius;
			++Z.WaveId;
		}
		break;
	case ETopZoneType::Piano:
		if (Z.Timer >= Z.Period)
		{
			Z.Timer -= Z.Period;
			// 从左到右依次弹起，弹完一轮停一拍
			Z.Key = (Z.Key + 1) % (PianoKeys + 4);
			++Z.PopId;
		}
		break;
	case ETopZoneType::RailKeys:
		if (Z.Timer >= Z.Period)
		{
			Z.Timer -= Z.Period;
			// 顺着逆时针依次弹起，弹完一轮停三拍
			Z.Key = (Z.Key + 1) % (Z.Keys + 3);
			++Z.PopId;
		}
		break;
	default:
		break;
	}
}

FVector2D TopZones::TerrainAccel(const FTopZone& Z, const FVector2D& P, FVector2D& OutSwirl)
{
	OutSwirl = FVector2D::ZeroVector;
	if ((Z.Type != ETopZoneType::Hill && Z.Type != ETopZoneType::Vortex) || !Z.Contains(P))
	{
		return FVector2D::ZeroVector;
	}
	const FVector2D D = P - Z.Pos;
	const float Dist = (float)D.Size();
	if (Dist < 1.f)
	{
		return FVector2D::ZeroVector;
	}
	const FVector2D Out = D / Dist;
	const float K = Dist / FMath::Max(Z.Radius, 1.f);
	if (Z.Type == ETopZoneType::Hill)
	{
		// 圆顶：高 = 1 − (d / r)²，往外的坡度 ∝ d / r
		return Out * HillPush * Z.Strength * K;
	}
	// 漩涡坑：漏斗形，中心 30% 以外都按满力往里拉（压过盆的坡度，慢的出不来），外加逆时针打转
	OutSwirl = FVector2D(-Out.Y, Out.X) * VortexSwirl * Z.Strength * FMath::Sin(K * PI);
	return -Out * VortexPull * Z.Strength * FMath::Min(K / 0.3f, 1.f);
}

bool TopZones::Surface(const FTopZone& Z, const FVector2D& P, FTopSurface& Surf)
{
	if ((Z.Type != ETopZoneType::Ice && Z.Type != ETopZoneType::Mat && Z.Type != ETopZoneType::Vortex) || !Z.Contains(P))
	{
		return false;
	}
	switch (Z.Type)
	{
	case ETopZoneType::Ice:
		Surf.Grip *= 0.05f;
		Surf.DampMul *= 0.15f;
		Surf.AccelMul *= 0.4f;
		break;
	case ETopZoneType::Mat:
		Surf.Grip *= 2.f;
		Surf.DampAdd += 1.5f;
		Surf.Drain += 12.f;
		break;
	default:
		Surf.Grip *= 0.5f; // 漏斗壁滑，绕得没那么猛（不加阻尼：冲得快的要能掠过去）
		break;
	}
	return true;
}

void TopZones::SweeperArm(const FTopZone& Z, int32 Arm, FVector2D& OutA, FVector2D& OutB)
{
	const float A = FMath::DegreesToRadians(Z.SpinAngle + 360.f * Arm / FMath::Max(Z.Arms, 1));
	OutA = Z.Pos;
	OutB = Z.Pos + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Z.Length;
}

bool TopZones::Force(const FTopZone& Z, const ATop& Top, FVector2D& OutAccel, float& OutExtraDamping)
{
	OutAccel = FVector2D::ZeroVector;
	OutExtraDamping = 0.f;
	if (!Z.Contains(Top.Pos))
	{
		return false;
	}
	const FVector2D D = Top.Pos - Z.Pos;
	const float Dist = (float)D.Size();
	const FVector2D Out = Dist > 1.f ? D / Dist : FVector2D::ZeroVector;
	switch (Z.Type)
	{
	case ETopZoneType::Turntable:
	{
		// 贴着盘面转：把切向速度拉向盘面速度，外加一点离心力
		const float W = FMath::DegreesToRadians(TurntableSpin * Z.Strength);
		const FVector2D Tangent(Out.Y, -Out.X); // 顺时针
		const float Surface = W * Dist;
		const float Vt = (float)FVector2D::DotProduct(Top.Vel, Tangent);
		OutAccel = Tangent * (Surface - Vt) * TurntableGrip + Out * W * W * Dist * TurntableFling;
		return true;
	}
	case ETopZoneType::Magnet:
		// 越近越强；中心一小圈「吸住」
		OutAccel = -Out * MagnetPull * Z.Strength * (0.3f + 0.7f * (1.f - Dist / Z.Radius));
		OutExtraDamping = Dist < Z.Radius * 0.25f ? 3.f : 0.f;
		return true;
	case ETopZoneType::Seesaw:
		OutAccel = Z.Axis() * SeesawSlope * Z.Strength * Z.Tilt;
		return true;
	case ETopZoneType::Bowl:
		OutAccel = -Out * BowlPull * Z.Strength * (Dist / Z.Radius);
		return true;
	case ETopZoneType::Current:
		OutAccel = Z.Axis() * CurrentPush * Z.Strength;
		return true;
	case ETopZoneType::Staff:
		OutAccel = Z.Axis() * StaffPush * Z.Strength;
		return true;
	case ETopZoneType::Bubbles:
		OutExtraDamping = BubbleDrag * Z.Strength;
		return true;
	case ETopZoneType::Track:
		// 沿逆时针切线推（dir = -1 顺时针），和右旋陀螺绕盆的方向一致
		OutAccel = TopStadium::TangentCCW(Top.Pos) * TrackPush * Z.Strength * Z.Dir;
		return true;
	default:
		return false;
	}
}

bool TopZones::Impulse(const FTopZone& Z, int32 ZoneIndex, ATop& Top, FVector2D& OutImpulse, float& OutDamage)
{
	OutImpulse = FVector2D::ZeroVector;
	OutDamage = 0.f;
	if (Z.Type == ETopZoneType::Speaker)
	{
		if (Z.WaveR < 0.f)
		{
			return false;
		}
		const FVector2D D = Top.Pos - Z.Pos;
		const float Dist = (float)D.Size();
		int32& Mark = Top.ZoneMarks.FindOrAdd(ZoneIndex, -1);
		if (Mark == Z.WaveId || FMath::Abs(Dist - Z.WaveR) > Top.Radius + 25.f)
		{
			return false;
		}
		Mark = Z.WaveId;
		OutImpulse = D.GetSafeNormal() * WavePush * Z.Strength * MassScale(Top);
		OutDamage = WaveDamage * Z.Strength;
		return true;
	}
	if (Z.Type == ETopZoneType::RailKeys)
	{
		// 贴着护栏、在弹起的键上：往盆里弹，顺带沿护栏送一点
		const float Dist = (float)FVector2D::Distance(Top.Pos, TopStadium::Center());
		if (Z.Key < 0 || Z.Key >= Z.Keys || Dist + Top.Radius < TopStadium::Radius() - 30.f)
		{
			return false;
		}
		int32& Mark = Top.ZoneMarks.FindOrAdd(ZoneIndex, -1);
		if (TopZones::RailKeyAt(Z, TopStadium::AngleOf(Top.Pos)) != Z.Key || Mark == Z.PopId)
		{
			return false;
		}
		Mark = Z.PopId;
		OutImpulse = (-TopStadium::Outward(Top.Pos) + TopStadium::TangentCCW(Top.Pos) * 0.25f).GetSafeNormal() * RailKeyPush * Z.Strength * MassScale(Top);
		return true;
	}
	if (Z.Type == ETopZoneType::Piano)
	{
		if (Z.Key < 0 || Z.Key >= PianoKeys || !Z.Contains(Top.Pos, Top.Radius * 0.5f))
		{
			return false;
		}
		const FVector2D L = Z.ToLocal(Top.Pos);
		const float KeyW = Z.Length / PianoKeys;
		const int32 Under = FMath::Clamp(FMath::FloorToInt((L.X + Z.Length * 0.5f) / KeyW), 0, PianoKeys - 1);
		int32& Mark = Top.ZoneMarks.FindOrAdd(ZoneIndex, -1);
		if (Under != Z.Key || Mark == Z.PopId)
		{
			return false;
		}
		Mark = Z.PopId;
		// 往离开琴键的方向弹（看陀螺在中线哪一侧），顺带往前送一点
		const float SideSign = L.Y >= 0.f ? 1.f : -1.f;
		OutImpulse = (Z.Side() * SideSign + Z.Axis() * 0.25f).GetSafeNormal() * PianoPush * Z.Strength * MassScale(Top);
		return true;
	}
	return false;
}

// ============================================================================
// 画面
// ============================================================================

void TopZones::BuildVisual(FTopZone& Z, const UObject* Ctx, FMakeProp MakeProp)
{
	// G-7：盆上的装置由 ATopStadiumVisual 用程序化网格画
	if (Z.Type == ETopZoneType::Turntable || Z.Type == ETopZoneType::Magnet || Z.Type == ETopZoneType::Track || Z.Type == ETopZoneType::RailKeys || Z.Type >= ETopZoneType::Ice)
	{
		return;
	}
	auto Add = [&Z](ATopProp* P) { if (P) { Z.Props.Add(P); } };
	const FVector2D Rect(Z.Length, Z.Width);
	switch (Z.Type)
	{
	case ETopZoneType::Turntable:
	{
		// [0] 唱片 [1] 中间的专辑封面
		Add(MakeProp(TopArt::Vinyl(Ctx, Z.Radius), Z.Pos, FVector2D::ZeroVector, 0.f, LayerZone, FLinearColor::White));
		const FGreyArt Album = Manifest(Ctx, TEXT("L2.Album"));
		const float S = Z.Radius * 0.62f;
		Add(MakeProp(Album.Texture ? Album : TopArt::SoftDisc(Ctx), Z.Pos, FVector2D(S, S * (Album.Texture ? Album.Size.Y / FMath::Max(Album.Size.X, 1.0) : 1.0)), 0.f, LayerZone + 1, Album.Texture ? FLinearColor::White : FLinearColor(0.8f, 0.3f, 0.3f, 1.f)));
		break;
	}
	case ETopZoneType::Magnet:
	{
		// [0] 淡紫底 [1] 外圈磁场 [2] 内圈
		Add(MakeProp(TopArt::SoftDisc(Ctx), Z.Pos, FVector2D(Z.Radius * 2.f, Z.Radius * 2.f), 0.f, LayerZoneLow, FLinearColor(0.55f, 0.35f, 0.7f, 0.25f)));
		// 外圈：程序画的清晰圆环（关卡1 的红圈只有 108 像素，放大到整个磁场会糊）；内圈：关卡1 红圈
		Add(MakeProp(TopArt::Outline(Ctx, Z.Radius - 7.f), Z.Pos, FVector2D::ZeroVector, 0.f, LayerZone, FLinearColor(0.85f, 0.2f, 0.25f, 1.f)));
		const FGreyArt Ring = Manifest(Ctx, TEXT("L1.Ring"));
		Add(MakeProp(Ring.Texture ? Ring : TopArt::Outline(Ctx, 100.f), Z.Pos, FVector2D(Z.Radius * 0.5f, Z.Radius * 0.5f), 0.f, LayerZone, FLinearColor::White));
		break;
	}
	case ETopZoneType::Seesaw:
	{
		// [0] 木板 [1] 前半段阴影 [2] 后半段阴影 [3] 支点
		Add(MakeProp(TopArt::Plank(Ctx, Z.Length, Z.Width), Z.Pos, FVector2D::ZeroVector, Z.Angle, LayerZone, FLinearColor::White));
		const FVector2D Half(Z.Length * 0.5f, Z.Width - 10.f);
		Add(MakeProp(TopArt::Solid(Ctx), Z.FromLocal(FVector2D(Z.Length * 0.25f, 0.0)), Half, Z.Angle, LayerZone + 1, FLinearColor(0.f, 0.f, 0.f, 0.f)));
		Add(MakeProp(TopArt::Solid(Ctx), Z.FromLocal(FVector2D(-Z.Length * 0.25f, 0.0)), Half, Z.Angle, LayerZone + 1, FLinearColor(0.f, 0.f, 0.f, 0.f)));
		const FGreyArt Pivot = Manifest(Ctx, TEXT("L2.SeesawPivot"));
		if (Pivot.Texture)
		{
			Add(MakeProp(Pivot, Z.Pos, Pivot.Size * 0.9f, 0.f, LayerZone + 2, FLinearColor::White));
		}
		break;
	}
	case ETopZoneType::Bowl:
		Add(MakeProp(TopArt::Bowl(Ctx, Z.Radius), Z.Pos, FVector2D::ZeroVector, 0.f, LayerZone, FLinearColor::White));
		break;
	case ETopZoneType::Speaker:
	{
		// [0] 冲击波圈 [1] 收音机
		Add(MakeProp(TopArt::Outline(Ctx, 100.f), Z.Pos, FVector2D::ZeroVector, 0.f, LayerZoneHigh, FLinearColor(0.95f, 0.45f, 0.5f, 0.f)));
		const FGreyArt Radio = Manifest(Ctx, TEXT("L2.Speaker2"));
		if (Radio.Texture)
		{
			const float K = Z.Radius * 2.3f / FMath::Max(Radio.Size.X, 1.0);
			Add(MakeProp(Radio, Z.Pos, Radio.Size * K, 0.f, 6, FLinearColor::White));
		}
		break;
	}
	case ETopZoneType::Current:
	{
		// [0] 水带 [1] 喷口 [2..7] 顺流漂的泡泡
		Add(MakeProp(TopArt::Solid(Ctx), Z.Pos, Rect, Z.Angle, LayerZoneLow, FLinearColor(0.45f, 0.72f, 0.95f, 0.38f)));
		const FGreyArt Nozzle = Manifest(Ctx, TEXT("L1.Nozzle"));
		if (Nozzle.Texture)
		{
			Add(MakeProp(Nozzle, Z.FromLocal(FVector2D(-Z.Length * 0.5f, 0.0)), Nozzle.Size * 2.f, Z.Angle - 90.f, LayerZone + 1, FLinearColor::White));
		}
		else
		{
			Z.Props.Add(nullptr);
		}
		const FGreyArt Bub = Manifest(Ctx, TEXT("L1.Bubbles"));
		for (int32 i = 0; i < 6; ++i)
		{
			Add(MakeProp(Bub.Texture ? Bub : TopArt::SoftDisc(Ctx), Z.Pos, Bub.Texture ? Bub.Size * 0.45f : FVector2D(40.0, 40.0), Z.Angle + 90.f, LayerZone, FLinearColor(1.f, 1.f, 1.f, 0.8f)));
		}
		break;
	}
	case ETopZoneType::Bubbles:
	{
		// [0] 淡黄底 [1..] 泡泡
		Add(MakeProp(TopArt::SoftDisc(Ctx), Z.Pos, FVector2D(Z.Radius * 2.f, Z.Radius * 2.f), 0.f, LayerZoneLow, FLinearColor(1.f, 0.92f, 0.55f, 0.28f)));
		const FGreyArt Bub = Manifest(Ctx, TEXT("L1.Bubbles"));
		for (int32 i = 0; i < 5; ++i)
		{
			const float A = 2.f * PI * i / 5.f + 0.4f;
			const FVector2D P = Z.Pos + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Z.Radius * (i % 2 ? 0.55f : 0.25f);
			Add(MakeProp(Bub.Texture ? Bub : TopArt::SoftDisc(Ctx), P, Bub.Texture ? Bub.Size * 0.5f : FVector2D(50.0, 50.0), i * 37.f, LayerZone, FLinearColor::White));
		}
		break;
	}
	case ETopZoneType::Staff:
	{
		const FGreyArt Staff = Manifest(Ctx, TEXT("Top.Staff"));
		Add(MakeProp(TopArt::Solid(Ctx), Z.Pos, Rect, Z.Angle, LayerZoneLow, FLinearColor(1.f, 0.97f, 0.88f, 0.35f)));
		Add(MakeProp(Staff.Texture ? Staff : TopArt::Solid(Ctx), Z.Pos, Rect, Z.Angle, LayerZone, Staff.Texture ? FLinearColor::White : FLinearColor(0.95f, 0.8f, 0.45f, 0.5f)));
		break;
	}
	case ETopZoneType::Piano:
	{
		// [0] 发亮的键 [1..] 琴键铺满
		const float KeyW = Z.Length / PianoKeys;
		Add(MakeProp(TopArt::Solid(Ctx), Z.Pos, FVector2D(KeyW, Z.Width), Z.Angle, LayerZone + 2, FLinearColor(1.f, 0.9f, 0.5f, 0.f)));
		const FGreyArt Piano = Manifest(Ctx, TEXT("Top.Piano"));
		if (Piano.Texture)
		{
			const float TileL = Piano.Size.X * Z.Width / FMath::Max(Piano.Size.Y, 1.0);
			const int32 Tiles = FMath::Max(1, FMath::CeilToInt(Z.Length / TileL));
			const float Each = Z.Length / Tiles;
			for (int32 i = 0; i < Tiles; ++i)
			{
				Add(MakeProp(Piano, Z.FromLocal(FVector2D(-Z.Length * 0.5f + Each * (i + 0.5f), 0.0)), FVector2D(Each, Z.Width), Z.Angle, LayerZone, FLinearColor::White));
			}
		}
		else
		{
			for (int32 i = 0; i < PianoKeys; ++i)
			{
				Add(MakeProp(TopArt::Solid(Ctx), Z.FromLocal(FVector2D(-Z.Length * 0.5f + KeyW * (i + 0.5f), 0.0)), FVector2D(KeyW - 6.f, Z.Width), Z.Angle, LayerZone, FLinearColor(0.97f, 0.95f, 0.9f, 1.f)));
			}
		}
		break;
	}
	default:
		break;
	}
}

void TopZones::RenderVisual(FTopZone& Z, float Now)
{
	auto Sprite = [&Z](int32 I) -> UFlatSpriteComponent*
	{
		return Z.Props.IsValidIndex(I) && Z.Props[I].IsValid() ? Z.Props[I]->GetSprite() : nullptr;
	};
	switch (Z.Type)
	{
	case ETopZoneType::Turntable:
		for (int32 i = 0; i < 2; ++i)
		{
			if (UFlatSpriteComponent* S = Sprite(i))
			{
				S->SetRelativeRotation(Clay2D::AngleToRot(Z.SpinAngle));
			}
		}
		break;
	case ETopZoneType::Magnet:
	{
		// 外圈、内圈交替脉动
		const float K = 0.5f + 0.5f * FMath::Sin(Now * 3.f);
		if (UFlatSpriteComponent* S = Sprite(1)) { S->SetTint(FLinearColor(0.85f, 0.2f, 0.25f, 0.45f + 0.45f * K)); S->SetRelativeScale3D(FVector(1.f - 0.03f * K)); }
		if (UFlatSpriteComponent* S = Sprite(2)) { S->SetTint(FLinearColor(1.f, 1.f, 1.f, 0.85f - 0.4f * K)); S->SetRelativeScale3D(FVector(0.9f + 0.15f * K)); }
		break;
	}
	case ETopZoneType::Seesaw:
		// 低的一头变暗（Tilt > 0 = 沿方向往下，前半段低）
		if (UFlatSpriteComponent* S = Sprite(1)) { S->SetTint(FLinearColor(0.f, 0.f, 0.f, FMath::Max(Z.Tilt, 0.f) * 0.4f)); }
		if (UFlatSpriteComponent* S = Sprite(2)) { S->SetTint(FLinearColor(0.f, 0.f, 0.f, FMath::Max(-Z.Tilt, 0.f) * 0.4f)); }
		break;
	case ETopZoneType::Speaker:
		if (UFlatSpriteComponent* S = Sprite(0))
		{
			const bool bOn = Z.WaveR >= 0.f;
			S->SetVisibility(bOn);
			if (bOn)
			{
				const float K = Z.WaveR / FMath::Max(WaveMax * Z.Strength, 1.f);
				S->SetRelativeScale3D(FVector(Z.WaveR / 100.f));
				S->SetTint(FLinearColor(0.95f, 0.45f, 0.5f, 0.9f * (1.f - K)));
			}
		}
		// 收音机随冲击波一鼓一鼓
		if (UFlatSpriteComponent* S = Sprite(1))
		{
			const float Since = Z.WaveR >= 0.f ? (Z.WaveR - Z.Radius) / WaveSpeed : 1.f;
			S->SetRelativeScale3D(FVector(1.f + 0.08f * FMath::Max(0.f, 1.f - Since * 4.f)));
		}
		break;
	case ETopZoneType::Current:
		// 泡泡顺流漂，漂到头回到源头
		for (int32 i = 0; i < 6; ++i)
		{
			if (Z.Props.IsValidIndex(2 + i) && Z.Props[2 + i].IsValid())
			{
				const float T = FMath::Frac(Now * 0.25f * Z.Strength + i / 6.f);
				const float Across = FMath::Sin(i * 2.1f + Now) * Z.Width * 0.25f;
				Z.Props[2 + i]->SetActorLocation(Clay2D::To3D(Z.FromLocal(FVector2D(-Z.Length * 0.5f + Z.Length * T, Across))));
				Z.Props[2 + i]->GetSprite()->SetTint(FLinearColor(1.f, 1.f, 1.f, 0.8f * FMath::Sin(T * PI)));
			}
		}
		break;
	case ETopZoneType::Bubbles:
		for (int32 i = 1; i < Z.Props.Num(); ++i)
		{
			if (UFlatSpriteComponent* S = Sprite(i))
			{
				S->SetRelativeScale3D(FVector(1.f + 0.06f * FMath::Sin(Now * 2.f + i)));
			}
		}
		break;
	case ETopZoneType::Staff:
		if (UFlatSpriteComponent* S = Sprite(1))
		{
			S->SetTint(FLinearColor(1.f, 1.f, 1.f, 0.85f + 0.15f * FMath::Sin(Now * 4.f)));
		}
		break;
	case ETopZoneType::Piano:
		if (Z.Props.IsValidIndex(0) && Z.Props[0].IsValid())
		{
			const bool bOn = Z.Key >= 0 && Z.Key < PianoKeys;
			Z.Props[0]->GetSprite()->SetTint(FLinearColor(1.f, 0.9f, 0.5f, bOn ? 0.6f : 0.f));
			if (bOn)
			{
				const float KeyW = Z.Length / PianoKeys;
				Z.Props[0]->SetActorLocation(Clay2D::To3D(Z.FromLocal(FVector2D(-Z.Length * 0.5f + KeyW * (Z.Key + 0.5f), 0.0))));
			}
		}
		break;
	default:
		break;
	}
}
