#include "Greybox/ClayTuning.h"
#include "Greybox/ClayLevelArt.h"
#include "Dom/JsonObject.h"

FClayTuning& FClayTuning::Get()
{
	static FClayTuning Instance;
	return Instance;
}

void FClayTuning::LoadFromJson(const TSharedPtr<FJsonObject>& Json)
{
	*this = FClayTuning();
	// 物件缩放要先读：下面的圆环尺寸、各物件的美术尺寸都受它影响
	double Scale;
	if (Json.IsValid() && Json->TryGetNumberField(TEXT("objectScale"), Scale) && Scale > 0.05)
	{
		ObjectScale = (float)Scale;
	}
	if (Json.IsValid() && Json->TryGetNumberField(TEXT("clayScale"), Scale) && Scale > 0.05)
	{
		ClayScale = (float)Scale;
	}
	// 圆环尺寸默认取美术图（外半径 = 图宽一半，内半径 = 环的内圈），布局 JSON 的 tuning 仍可覆盖
	RingOuter = FClayLevelArt::Get(TEXT("Ring.Outer"), RingOuter);
	RingInner = FClayLevelArt::Get(TEXT("Ring.Inner"), RingInner);
	if (!Json.IsValid())
	{
		LevelLength = LevelWidth;
		return;
	}

	// JSON 键名 = 字段名首字母小写
	struct FEntry { const TCHAR* Key; float* Value; };
	const FEntry Floats[] = {
		{ TEXT("screenWidth"), &ScreenWidth }, { TEXT("screenHeight"), &ScreenHeight },
		{ TEXT("playLeft"), &PlayLeft }, { TEXT("playTop"), &PlayTop }, { TEXT("playRight"), &PlayRight }, { TEXT("playBottom"), &PlayBottom },
		{ TEXT("floorZ"), &FloorZ }, { TEXT("upperLineZ"), &UpperLineZ }, { TEXT("floatTargetZ"), &FloatTargetZ },
		{ TEXT("waterLineZ"), &WaterLineZ }, { TEXT("airClayGravity"), &AirClayGravity }, { TEXT("airClayDamping"), &AirClayDamping },
		{ TEXT("airRingGravity"), &AirRingGravity }, { TEXT("airRingDamping"), &AirRingDamping },
		{ TEXT("levelLength"), &LevelLength },
		{ TEXT("bodyRadiusRatio"), &BodyRadiusRatio },
		{ TEXT("walkSpeedBase"), &WalkSpeedBase }, { TEXT("walkSpeedPerBody"), &WalkSpeedPerBody },
		{ TEXT("heavyGravityScale"), &HeavyGravityScale }, { TEXT("jumpBase"), &JumpBase }, { TEXT("jumpPerSplit"), &JumpPerSplit },
		{ TEXT("swimGravity"), &SwimGravity }, { TEXT("swimMaxFall"), &SwimMaxFall }, { TEXT("swimKick"), &SwimKick }, { TEXT("swimHover"), &SwimHover },
		{ TEXT("kickCooldown"), &KickCooldown }, { TEXT("floatSpring"), &FloatSpring }, { TEXT("floatDamping"), &FloatDamping },
		{ TEXT("floatMaxSpeed"), &FloatMaxSpeed }, { TEXT("floatKick"), &FloatKick }, { TEXT("zoneSoftness"), &ZoneSoftness },
		{ TEXT("placeRange"), &PlaceRange }, { TEXT("pushForce"), &PushForce }, { TEXT("slideMaxSpeed"), &SlideMaxSpeed },
		{ TEXT("clayGravity"), &ClayGravity }, { TEXT("clayDamping"), &ClayDamping }, { TEXT("clayMassKg"), &ClayMassKg },
		{ TEXT("pierceSpeed"), &PierceSpeed }, { TEXT("rotateStep"), &RotateStep }, { TEXT("wheelScale"), &WheelScale }, { TEXT("recallTime"), &RecallTime }, { TEXT("splitLockTime"), &SplitLockTime },
		{ TEXT("ringGravity"), &RingGravity }, { TEXT("ringDamping"), &RingDamping }, { TEXT("ringMassKg"), &RingMassKg },
		{ TEXT("ringOuter"), &RingOuter }, { TEXT("ringInner"), &RingInner }, { TEXT("pegCatch"), &PegCatch },
		{ TEXT("ringPushRatio"), &RingPushRatio }, { TEXT("ringPushMax"), &RingPushMax }, { TEXT("ringLiftMax"), &RingLiftMax },
		{ TEXT("flowSpeed"), &FlowSpeed }, { TEXT("flowFade"), &FlowFade }, { TEXT("flowGain"), &FlowGain },
		{ TEXT("flowCentering"), &FlowCentering },
		{ TEXT("seesawTiltSpeed"), &SeesawTiltSpeed }, { TEXT("seesawFlipSpeed"), &SeesawFlipSpeed },
		{ TEXT("seesawImpactSpeed"), &SeesawImpactSpeed },
		{ TEXT("exposureBias"), &ExposureBias },
	};
	for (const FEntry& E : Floats)
	{
		double V;
		if (Json->TryGetNumberField(E.Key, V))
		{
			*E.Value = static_cast<float>(V);
		}
	}
	bool BoolValue;
	if (Json->TryGetBoolField(TEXT("underwater"), BoolValue))
	{
		bUnderwater = BoolValue;
	}
	if (Json->TryGetBoolField(TEXT("fallReset"), BoolValue))
	{
		bFallReset = BoolValue;
	}
	if (Json->TryGetBoolField(TEXT("ringFloorReset"), BoolValue))
	{
		bRingFloorReset = BoolValue;
	}
	int32 IntValue;
	if (Json->TryGetNumberField(TEXT("bodyMax"), IntValue))
	{
		BodyMax = IntValue;
	}
	if (Json->TryGetNumberField(TEXT("swimMinSplits"), IntValue))
	{
		SwimMinSplits = FMath::Max(IntValue, 1);
	}
	// 体型数组：bodyHeights / bodyWidths（各 5 个数，对应状态 1~5）
	for (const TPair<const TCHAR*, float*>& Arr : { TPair<const TCHAR*, float*>(TEXT("bodyHeights"), BodyHeights), TPair<const TCHAR*, float*>(TEXT("bodyWidths"), BodyWidths) })
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Json->TryGetArrayField(Arr.Key, Values) && Values->Num() == 5)
		{
			for (int32 i = 0; i < 5; ++i)
			{
				Arr.Value[i] = (float)(*Values)[i]->AsNumber();
			}
		}
	}
	LevelWidth = PlayRight - PlayLeft;
	LevelHeight = PlayBottom - PlayTop;
	LevelLength = FMath::Max(LevelLength, LevelWidth);
}

bool Clay2D::PointInPolygon(const FVector2D& P, const TArray<FVector2D>& Poly)
{
	bool bInside = false;
	for (int32 i = 0, j = Poly.Num() - 1; i < Poly.Num(); j = i++)
	{
		const FVector2D& A = Poly[i];
		const FVector2D& B = Poly[j];
		if (((A.Y > P.Y) != (B.Y > P.Y)) && (P.X < (B.X - A.X) * (P.Y - A.Y) / (B.Y - A.Y) + A.X))
		{
			bInside = !bInside;
		}
	}
	return bInside;
}
