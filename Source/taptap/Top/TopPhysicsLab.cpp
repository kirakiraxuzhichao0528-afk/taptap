// 陀螺关 G-7：物理实验（-GreyboxLevel=3 -GreyboxShot=1 -GreyboxTest -TopPhysics）。
// 在盆里摆几组陀螺，记录绕盆转了多少度、离中心多远、倾斜、同向 / 反向对撞的结果、擦边加速，并截图。
// 结果写在日志里，搜 [Lab]；截图 Saved/GreyboxTest/shot_top_lab_*.png。见 Docs/技术档案/陀螺关-G7陀螺盘战场.md。
#include "Top/TopGameMode.h"
#include "Top/TopActor.h"
#include "Top/TopParts.h"
#include "Top/TopStadium.h"
#include "Top/TopTuning.h"
#include "Misc/Paths.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "GenericPlatform/GenericPlatformMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogTopLab, Log, All);

namespace
{
	struct FLabTrack
	{
		TWeakObjectPtr<ATop> Top;
		FString Name;
		float LastAngle = 0.f;
		float Turned = 0.f;
		float MinDist = 1e9f;
		float MaxTilt = 0.f;
		float StartSpin = 0.f;
		FVector2D StartVel = FVector2D::ZeroVector;
		/** 绕哪个点算「转了多少度」（默认盆中心；山包实验绕山顶） */
		FVector2D Pivot = FVector2D::ZeroVector;
		bool bWasAirborne = false;
		float MaxSpeed = 0.f;
	};
	TArray<FLabTrack> GTracks;

	const TCHAR* TipName(int32 Tip)
	{
		switch (Tip)
		{
		case (int32)ETopPart::Sharp: return TEXT("尖头");
		case (int32)ETopPart::Flat: return TEXT("平头");
		case (int32)ETopPart::Rubber: return TEXT("橡胶");
		case (int32)ETopPart::Ball: return TEXT("球头");
		default: return TEXT("普通");
		}
	}
}

void ATopGameMode::TickPhysicsLab(float Prev)
{
	const float S = AutoShotTime;
	auto Crossed = [&](float At) { return Prev < S + At && ElapsedTime >= S + At; };
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("GreyboxTest");
	auto Shot = [&](float At, const TCHAR* Name)
	{
		if (Crossed(At))
		{
			FScreenshotRequest::RequestScreenshot(Dir / FString::Printf(TEXT("shot_top_lab_%s.png"), Name), true, false);
		}
	};
	ATop* P = PlayerTop.Get();
	if (!P || ElapsedTime < S)
	{
		return;
	}
	FTopTuning& T = FTopTuning::Get();
	const FVector2D C = TopStadium::Center();

	auto ClearOthers = [&]()
	{
		for (int32 i = Tops.Num() - 1; i >= 0; --i)
		{
			ATop* Top = Tops[i].Get();
			if (Top && !Top->IsPlayer())
			{
				Top->Destroy();
				Tops.RemoveAt(i);
			}
		}
		GTracks.Reset();
	};
	auto Add = [&](const FString& Name, float Radius, const FVector2D& Pos, int32 Tip, float SpinDir, float SpinFrac, const FLinearColor& Color) -> ATop*
	{
		ATop* Top = SpawnTop((int32)ETopKind::Dummy, Radius, Color, Pos);
		if (Top)
		{
			Top->MaxSpin = 1000.f;
			Top->Spin = 1000.f * SpinFrac;
			Top->EnemyTip = (int8)Tip;
			Top->SpinDir = SpinDir;
			Top->Home = Pos;
			FLabTrack Tr;
			Tr.Top = Top;
			Tr.Name = Name;
			Tr.LastAngle = TopStadium::AngleOf(Pos);
			Tr.StartSpin = Top->Spin;
			GTracks.Add(Tr);
		}
		return Top;
	};
	auto Report = [&](const TCHAR* Title)
	{
		for (const FLabTrack& Tr : GTracks)
		{
			if (const ATop* Top = Tr.Top.Get())
			{
				UE_LOG(LogTopLab, Display, TEXT("[Lab] %s %s：绕盆 %+.0f°（逆时针为正），离中心 %.0f（最近 %.0f），倾斜 %.2f（最大 %.2f），转速 %.0f，速度 %.0f%s"), Title, *Tr.Name, Tr.Turned,
					FVector2D::Distance(Top->Pos, C), Tr.MinDist, Top->Tilt.Size(), Tr.MaxTilt, Top->Spin, Top->Vel.Size(), Top->IsAlive() ? TEXT("") : TEXT("（倒下）"));
			}
		}
	};

	// 玩家钉在中心当「柱子」，不参与实验（G-8 标签实验之前）
	if (ElapsedTime < S + 25.55f)
	{
		P->Pos = C;
		P->Vel = FVector2D::ZeroVector;
		P->Spin = P->MaxSpin;
	}

	// 每帧：累计绕盆角度、最近距离、最大倾斜
	for (FLabTrack& Tr : GTracks)
	{
		if (const ATop* Top = Tr.Top.Get())
		{
			const FVector2D Rel = Top->Pos - (Tr.Pivot.IsZero() ? C : Tr.Pivot);
			const float A = FMath::RadiansToDegrees(FMath::Atan2(Rel.Y, Rel.X));
			float D = A - Tr.LastAngle;
			D = D > 180.f ? D - 360.f : D < -180.f ? D + 360.f : D;
			Tr.Turned += D;
			Tr.LastAngle = A;
			Tr.MinDist = FMath::Min(Tr.MinDist, (float)FVector2D::Distance(Top->Pos, C));
			Tr.MaxTilt = FMath::Max(Tr.MaxTilt, (float)Top->Tilt.Size());
			Tr.bWasAirborne |= Top->IsAirborne();
			Tr.MaxSpeed = FMath::Max(Tr.MaxSpeed, (float)Top->Vel.Size());
		}
	}

	// ---- 实验 1：盆壁上放手（不同轴尖、左右旋），看绕盆和往中心掉 ----
	if (Crossed(0.1f))
	{
		bTestNoSpawn = true;
		T.DummyHomeSpring = 0.f;
		ClearOthers();
		TestCamWidth = 5000.f;
		TestCamFocus = C;
		const float R = 1750.f;
		Add(TEXT("右旋 尖头"), 40.f, TopStadium::PointAt(20.f, R), (int32)ETopPart::Sharp, 1.f, 1.f, FLinearColor(0.85f, 0.85f, 0.9f));
		Add(TEXT("右旋 普通"), 40.f, TopStadium::PointAt(55.f, R), -1, 1.f, 1.f, FLinearColor(0.6f, 0.6f, 0.65f));
		Add(TEXT("右旋 平头"), 40.f, TopStadium::PointAt(125.f, R), (int32)ETopPart::Flat, 1.f, 1.f, FLinearColor(0.3f, 0.75f, 0.35f));
		Add(TEXT("右旋 橡胶"), 40.f, TopStadium::PointAt(160.f, R), (int32)ETopPart::Rubber, 1.f, 1.f, FLinearColor(0.8f, 0.25f, 0.25f));
		Add(TEXT("右旋 球头"), 40.f, TopStadium::PointAt(195.f, R), (int32)ETopPart::Ball, 1.f, 1.f, FLinearColor(0.95f, 0.9f, 0.75f));
		Add(TEXT("左旋 平头"), 40.f, TopStadium::PointAt(330.f, R), (int32)ETopPart::Flat, -1.f, 1.f, FLinearColor(0.2f, 0.75f, 0.85f));
		Add(TEXT("右旋 平头 低转速 20%"), 40.f, TopStadium::PointAt(235.f, R), (int32)ETopPart::Flat, 1.f, 0.2f, FLinearColor(0.5f, 0.5f, 0.2f));
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 1：在半径 %.0f 的盆壁上静止放手（坡度加速度 %.0f）"), R, TopStadium::SlopeAccel(R));
	}
	for (int32 k = 1; k <= 6; ++k)
	{
		if (Crossed(0.1f + k))
		{
			Report(*FString::Printf(TEXT("%d 秒"), k));
		}
	}
	Shot(2.6f, TEXT("orbit"));
	Shot(5.0f, TEXT("orbit2"));

	// ---- 实验 2：低转速晃动、画圈、擦地、倒下（和一只满转速的对照） ----
	if (Crossed(6.4f))
	{
		ClearOthers();
		TestCamWidth = 1100.f;
		TestCamFocus = TopStadium::PointAt(0.f, 560.f);
		Add(TEXT("低转速 12%"), 55.f, TopStadium::PointAt(0.f, 520.f) + FVector2D(0.0, 150.0), -1, 1.f, 0.12f, FLinearColor(0.9f, 0.6f, 0.3f));
		Add(TEXT("满转速 对照"), 55.f, TopStadium::PointAt(0.f, 520.f) + FVector2D(0.0, -170.0), -1, 1.f, 1.f, FLinearColor(0.4f, 0.6f, 0.9f));
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 2：低转速 vs 满转速（放在半径 520 附近）"));
	}
	for (int32 k = 1; k <= 8; ++k)
	{
		if (Crossed(6.4f + k * 0.75f))
		{
			Report(*FString::Printf(TEXT("晃动 %.2f 秒"), k * 0.75f));
		}
	}
	Shot(8.4f, TEXT("wobble1"));
	Shot(10.2f, TEXT("wobble2"));
	Shot(12.6f, TEXT("wobble3"));

	// ---- 实验 3：同向 / 反向对撞 ----
	static float CollideAt = -1.f;
	if (Crossed(12.8f))
	{
		ClearOthers();
		TestCamWidth = 1500.f;
		TestCamFocus = TopStadium::PointAt(0.f, 650.f);
		const FVector2D A = TopStadium::PointAt(0.f, 650.f);
		ATop* S1 = Add(TEXT("同向 A（右）"), 40.f, A + FVector2D(-220.0, 160.0), -1, 1.f, 1.f, FLinearColor(0.85f, 0.4f, 0.3f));
		ATop* S2 = Add(TEXT("同向 B（右）"), 40.f, A + FVector2D(220.0, 160.0), -1, 1.f, 0.7f, FLinearColor(0.85f, 0.4f, 0.3f));
		ATop* O1 = Add(TEXT("反向 A（右）"), 40.f, A + FVector2D(-220.0, -200.0), -1, 1.f, 1.f, FLinearColor(0.3f, 0.5f, 0.85f));
		ATop* O2 = Add(TEXT("反向 B（左）"), 40.f, A + FVector2D(220.0, -200.0), -1, -1.f, 0.7f, FLinearColor(0.3f, 0.5f, 0.85f));
		for (ATop* X : { S1, O1 }) { if (X) { X->Vel = FVector2D(550.0, 0.0); } }
		for (ATop* X : { S2, O2 }) { if (X) { X->Vel = FVector2D(-550.0, 0.0); } }
		CollideAt = ElapsedTime;
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 3：两对陀螺以 550 迎面相撞（A 满转速，B 70%%）"));
	}
	Shot(13.15f, TEXT("collide"));
	if (Crossed(13.6f))
	{
		for (const FLabTrack& Tr : GTracks)
		{
			if (const ATop* Top = Tr.Top.Get())
			{
				UE_LOG(LogTopLab, Display, TEXT("[Lab] 对撞后 %s：转速 %.0f → %.0f（%+.0f），速度 %.0f"), *Tr.Name, Tr.StartSpin, Top->Spin, Top->Spin - Tr.StartSpin, Top->Vel.Size());
			}
		}
	}

	// ---- 实验 4：擦着护栏走，右旋 / 左旋 ----
	if (Crossed(13.8f))
	{
		ClearOthers();
		TestCamWidth = 2400.f;
		TestCamFocus = TopStadium::PointAt(30.f, 1900.f);
		const float Rr = TopStadium::Radius() - 41.f;
		ATop* R1 = Add(TEXT("擦边 右旋"), 40.f, TopStadium::PointAt(0.f, Rr), (int32)ETopPart::Flat, 1.f, 1.f, FLinearColor(0.85f, 0.55f, 0.25f));
		ATop* L1 = Add(TEXT("擦边 左旋"), 40.f, TopStadium::PointAt(180.f, Rr), (int32)ETopPart::Flat, -1.f, 1.f, FLinearColor(0.25f, 0.75f, 0.85f));
		for (ATop* X : { R1, L1 })
		{
			if (X)
			{
				// 沿护栏逆时针 500、往外贴 150
				X->Vel = TopStadium::TangentCCW(X->Pos) * 500.f + TopStadium::Outward(X->Pos) * 150.f;
			}
		}
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 4：贴着护栏、逆时针 500 出发"));
	}
	Shot(14.4f, TEXT("grind"));
	if (Crossed(14.8f))
	{
		for (const FLabTrack& Tr : GTracks)
		{
			if (const ATop* Top = Tr.Top.Get())
			{
				const float Along = (float)FVector2D::DotProduct(Top->Vel, TopStadium::TangentCCW(Top->Pos));
				UE_LOG(LogTopLab, Display, TEXT("[Lab] 1 秒后 %s：沿护栏逆时针速度 %.0f，绕盆 %+.0f°，离中心 %.0f"), *Tr.Name, Along, Tr.Turned, FVector2D::Distance(Top->Pos, C));
			}
		}
	}
	// ================= G-8 场地组件 =================
	auto FindZone = [&](ETopZoneType Type) -> const FTopZone*
	{
		for (const FTopZone& Z : Zones)
		{
			if (Z.Type == Type) { return &Z; }
		}
		return nullptr;
	};
	auto LogSpin = [&](const TCHAR* Title)
	{
		for (const FLabTrack& Tr : GTracks)
		{
			if (const ATop* Top = Tr.Top.Get())
			{
				UE_LOG(LogTopLab, Display, TEXT("[Lab] %s %s：转速 %.0f → %.0f（%+.0f），速度 %.0f（最大 %.0f），腾空过=%d，绕 %+.0f°，位置 (%.0f, %.0f)%s"), Title, *Tr.Name, Tr.StartSpin, Top->Spin, Top->Spin - Tr.StartSpin,
					Top->Vel.Size(), Tr.MaxSpeed, Tr.bWasAirborne ? 1 : 0, Tr.Turned, Top->Pos.X, Top->Pos.Y, Top->IsAlive() ? TEXT("") : TEXT("（倒下）"));
			}
		}
	};
	auto SetPivot = [&](const FVector2D& Pivot)
	{
		FLabTrack& Tr = GTracks.Last();
		Tr.Pivot = Pivot;
		if (const ATop* Top = Tr.Top.Get())
		{
			const FVector2D Rel = Top->Pos - Pivot;
			Tr.LastAngle = FMath::RadiansToDegrees(FMath::Atan2(Rel.Y, Rel.X));
		}
	};
	// ---- 实验 5：冰面 / 胶垫 / 普通盆面，同样以 500 冲进去 ----
	// 钢珠会滚到盆中间乱撞，组件和标签实验时先收起来（实验 10 再放一颗）
	static TArray<FTopBall> SavedBalls;
	if (Crossed(15.4f))
	{
		SavedBalls = Balls;
		Balls.Reset();
		ClearOthers();
		TestCamWidth = 5000.f;
		TestCamFocus = C;
		struct FCase { const TCHAR* Name; FVector2D Center; };
		TArray<FCase> Cases;
		if (const FTopZone* Ice = FindZone(ETopZoneType::Ice)) { Cases.Add({ TEXT("冰面"), Ice->Pos }); }
		if (const FTopZone* Mat = FindZone(ETopZoneType::Mat)) { Cases.Add({ TEXT("胶垫"), Mat->Pos }); }
		Cases.Add({ TEXT("普通"), TopStadium::PointAt(110.f, 1450.f) });
		for (const FCase& K : Cases)
		{
			const FVector2D Fwd = TopStadium::TangentCCW(K.Center);
			if (ATop* X = Add(K.Name, 40.f, K.Center - Fwd * 150.f, -1, 1.f, 1.f, FLinearColor(0.6f, 0.7f, 0.9f)))
			{
				X->Vel = Fwd * 500.f;
			}
		}
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 5：以 500 冲进冰面 / 胶垫 / 普通盆面"));
	}
	if (Crossed(16.2f)) { LogSpin(TEXT("0.8 秒后")); }
	// ---- 实验 6：小山包旁静止放手（绕山顶转多少度）；漩涡坑：慢的、快的 ----
	if (Crossed(16.4f))
	{
		ClearOthers();
		if (const FTopZone* Hill = FindZone(ETopZoneType::Hill))
		{
			const FVector2D Out = (Hill->Pos - C).GetSafeNormal();
			if (Add(TEXT("山包 平头"), 40.f, Hill->Pos - Out * (Hill->Radius * 0.6f), (int32)ETopPart::Flat, 1.f, 1.f, FLinearColor(0.3f, 0.75f, 0.35f)))
			{
				SetPivot(Hill->Pos);
			}
		}
		if (const FTopZone* V = FindZone(ETopZoneType::Vortex))
		{
			const FVector2D Side = TopStadium::TangentCCW(V->Pos);
			if (Add(TEXT("漩涡 慢"), 40.f, V->Pos + Side * (V->Radius * 0.6f), -1, 1.f, 1.f, FLinearColor(0.8f, 0.6f, 0.3f)))
			{
				SetPivot(V->Pos);
			}
			if (ATop* X = Add(TEXT("漩涡 快"), 40.f, V->Pos - Side * (V->Radius + 60.f), -1, 1.f, 1.f, FLinearColor(0.9f, 0.3f, 0.3f)))
			{
				X->Vel = Side * 950.f;
				SetPivot(V->Pos);
			}
		}
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 6：山包旁静止放手（绕山顶的角度）；漩涡里慢的、以 950 穿过的（绕漩涡的角度）"));
	}
	Shot(18.0f, TEXT("hill_vortex"));
	if (Crossed(19.4f))
	{
		LogSpin(TEXT("3 秒后"));
		for (const FLabTrack& Tr : GTracks)
		{
			if (const ATop* Top = Tr.Top.Get())
			{
				UE_LOG(LogTopLab, Display, TEXT("[Lab]   %s 离参照点 %.0f"), *Tr.Name, FVector2D::Distance(Top->Pos, Tr.Pivot));
			}
		}
	}
	// ---- 实验 7：齿条：右旋 / 左旋都沿逆时针 500 擦过 ----
	if (Crossed(19.6f))
	{
		ClearOthers();
		if (const FTopZone* Rk = FindZone(ETopZoneType::Rack))
		{
			const float Rr = TopStadium::Radius() - 41.f;
			for (int32 k = 0; k < 2; ++k)
			{
				const float SpinDir = k == 0 ? 1.f : -1.f;
				// 两只放在同一段齿条的不同位置，隔开免得互撞
				const FVector2D Pos = TopStadium::PointAt(Rk->A0 + (k == 0 ? 2.f : 16.f), Rr);
				if (ATop* X = Add(k == 0 ? TEXT("齿条 右旋") : TEXT("齿条 左旋"), 40.f, Pos, (int32)ETopPart::Flat, SpinDir, 0.6f, FLinearColor(0.85f, 0.55f, 0.25f)))
				{
					X->Vel = TopStadium::TangentCCW(Pos) * 500.f + TopStadium::Outward(Pos) * 150.f;
				}
			}
			TestCamWidth = 1800.f;
			TestCamFocus = TopStadium::PointAt(Rk->A0 + 12.f, 1900.f);
		}
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 7：齿条上逆时针 500 擦过（转速 60%%）"));
	}
	Shot(20.2f, TEXT("rack"));
	if (Crossed(20.6f)) { LogSpin(TEXT("1 秒后")); }
	// ---- 实验 8：搅拌臂扫过一只静止的陀螺 ----
	if (Crossed(20.8f))
	{
		ClearOthers();
		if (const FTopZone* Sw = FindZone(ETopZoneType::Sweeper))
		{
			// 放在杆子转过来的前方
			const float Ahead = FMath::DegreesToRadians(Sw->SpinAngle + (Sw->AngVel > 0.f ? 40.f : -40.f));
			Add(TEXT("搅拌臂"), 40.f, Sw->Pos + FVector2D(FMath::Cos(Ahead), FMath::Sin(Ahead)) * (Sw->Length * 0.85f), -1, 1.f, 1.f, FLinearColor(0.7f, 0.7f, 0.75f));
			TestCamWidth = 1400.f;
			TestCamFocus = Sw->Pos;
		}
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 8：搅拌臂扫过静止的陀螺"));
	}
	Shot(21.3f, TEXT("sweeper"));
	if (Crossed(22.3f)) { LogSpin(TEXT("1.5 秒后")); }
	// ---- 实验 9：跳台：以 800 冲上去，落点旁边放一只小的 ----
	if (Crossed(22.5f))
	{
		ClearOthers();
		if (const FTopZone* Rp = FindZone(ETopZoneType::Ramp))
		{
			const FVector2D Ax = Rp->Axis();
			if (ATop* X = Add(TEXT("跳台"), 45.f, Rp->Pos - Ax * (Rp->Length * 0.9f), -1, 1.f, 1.f, FLinearColor(0.4f, 0.6f, 0.95f)))
			{
				X->Vel = Ax * 800.f;
			}
			Add(TEXT("落点旁的小陀螺"), 26.f, Rp->Pos + Ax * (Rp->Length * 0.5f + 330.f) + Rp->Side() * 90.f, -1, 1.f, 0.4f, FLinearColor(0.6f, 0.8f, 0.5f));
			TestCamWidth = 1600.f;
			TestCamFocus = Rp->Pos + Ax * 200.f;
		}
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 9：以 800 冲上跳台"));
	}
	Shot(22.85f, TEXT("ramp_air"));
	if (Crossed(23.9f)) { LogSpin(TEXT("1.4 秒后")); }
	// ---- 实验 10：钢珠以 700 撞向一只陀螺 ----
	if (Crossed(24.1f))
	{
		ClearOthers();
		if (SavedBalls.Num() > 0)
		{
			Balls = { SavedBalls[0] };
			const FVector2D Target = TopStadium::PointAt(110.f, 1350.f);
			Add(TEXT("被钢珠撞"), 40.f, Target, -1, 1.f, 1.f, FLinearColor(0.8f, 0.5f, 0.5f));
			Balls[0].Pos = Target + FVector2D(-400.0, 0.0);
			Balls[0].Vel = FVector2D(700.0, 0.0);
			TestCamWidth = 1600.f;
			TestCamFocus = Target;
		}
		UE_LOG(LogTopLab, Display, TEXT("[Lab] 实验 10：钢珠以 700 撞过去"));
	}
	Shot(24.62f, TEXT("ball"));
	if (Crossed(25.3f))
	{
		LogSpin(TEXT("1.2 秒后"));
		if (Balls.Num() > 0)
		{
			UE_LOG(LogTopLab, Display, TEXT("[Lab]   钢珠速度 %.0f"), Balls[0].Vel.Size());
		}
	}

	if (Crossed(25.4f))
	{
		Balls.Reset();
	}

	// ================= G-8 标签：同样的撞法，换不同的配件 =================
	struct FLoad { const TCHAR* Name; TArray<ETopPart> Parts; bool bDummyCharges; };
	static const TArray<FLoad> Loads = {
		{ TEXT("没有配件 撞人"), {}, false },
		{ TEXT("撞击×4（锯齿 宽盘 钻头 怒核）撞人"), { ETopPart::Saw, ETopPart::Wide, ETopPart::Drill, ETopPart::Fury }, false },
		{ TEXT("没有配件 被撞"), {}, true },
		{ TEXT("守势×4（护甲环 重盘 橡胶 护盾核）被撞"), { ETopPart::Bulwark, ETopPart::Heavy, ETopPart::Rubber, ETopPart::Shield }, true },
		{ TEXT("反旋核 撞右旋"), { ETopPart::Counter }, false },
	};
	static float DummyStart = 0.f, PlayerStart = 0.f;
	static TWeakObjectPtr<ATop> TagDummy;
	for (int32 i = 0; i < Loads.Num(); ++i)
	{
		const float At = 25.6f + i * 1.3f;
		if (Crossed(At))
		{
			ClearOthers();
			const FLoad& Ld = Loads[i];
			P->Loadout = FTopLoadout();
			for (ETopPart Pt : Ld.Parts)
			{
				P->Loadout.Apply(Pt);
			}
			P->bShield = false;
			P->RecomputeStats();
			P->Spin = P->MaxSpin * 0.45f; // 低于 50%，怒核生效（每组都一样）
			P->Tilt = FVector2D::ZeroVector;
			// 盆的左边、沿切线方向撞（避开搅拌臂、谱号、转盘）
			const FVector2D Base = TopStadium::PointAt(180.f, 600.f);
			const FVector2D Fwd(0.0, 1.0);
			P->Pos = Base;
			P->Vel = Ld.bDummyCharges ? FVector2D::ZeroVector : Fwd * 600.f;
			ATop* Dm = Add(TEXT("对手"), 40.f, Base + Fwd * 260.f, -1, 1.f, 1.f, FLinearColor(0.7f, 0.5f, 0.4f));
			if (Dm)
			{
				Dm->Vel = Ld.bDummyCharges ? -Fwd * 600.f : FVector2D::ZeroVector;
			}
			TagDummy = Dm;
			DummyStart = Dm ? Dm->Spin : 0.f;
			PlayerStart = P->Spin;
			TestCamWidth = 1200.f;
			TestCamFocus = Base + Fwd * 130.f;
		}
		if (Crossed(At + 0.9f))
		{
			const ATop* Dm = TagDummy.Get();
			const float DmSpin = Dm ? Dm->Spin : 0.f;
			UE_LOG(LogTopLab, Display, TEXT("[Lab] 标签 %s：玩家转速 %.0f → %.0f（%+.0f），对手 %.0f → %.0f（%+.0f），玩家速度 %.0f，对手速度 %.0f，玩家%s"),
				Loads[i].Name, PlayerStart, P->Spin, P->Spin - PlayerStart, DummyStart, DmSpin, DmSpin - DummyStart, P->Vel.Size(), Dm ? Dm->Vel.Size() : 0.f, P->SpinDir > 0.f ? TEXT("右旋") : TEXT("左旋"));
		}
	}
	Shot(25.6f + 1.3f + 0.25f, TEXT("tag_impact"));
	if (Crossed(25.6f + Loads.Num() * 1.3f + 0.3f))
	{
		FPlatformMisc::RequestExit(false);
	}
}
