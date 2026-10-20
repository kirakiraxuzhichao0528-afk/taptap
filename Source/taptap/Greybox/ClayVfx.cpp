#include "Greybox/ClayVfx.h"
#include "Greybox/ClayTuning.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
	const TCHAR* SystemPath(ClayVfx::EEffect Effect)
	{
		using E = ClayVfx::EEffect;
		switch (Effect)
		{
		case E::Collected: return TEXT("/Game/VFX/NS_Collected.NS_Collected");
		case E::DoorSea: return TEXT("/Game/VFX/NS_Lv01DoorOpen.NS_Lv01DoorOpen");
		case E::DoorMusic: return TEXT("/Game/VFX/NS_Lv02DoorOpen.NS_Lv02DoorOpen");
		case E::ClayTail: return TEXT("/Game/VFX/NS_ClayTail.NS_ClayTail");
		default: return nullptr;
		}
	}

	UNiagaraSystem* Load(ClayVfx::EEffect Effect)
	{
		static TStrongObjectPtr<UNiagaraSystem> Cache[(int32)ClayVfx::EEffect::Count];
		static bool bTried[(int32)ClayVfx::EEffect::Count] = {};
		const int32 I = (int32)Effect;
		if (I < 0 || I >= (int32)ClayVfx::EEffect::Count)
		{
			return nullptr;
		}
		if (!bTried[I])
		{
			bTried[I] = true;
			Cache[I].Reset(LoadObject<UNiagaraSystem>(nullptr, SystemPath(Effect)));
			if (!Cache[I].IsValid())
			{
				UE_LOG(LogTemp, Warning, TEXT("[Vfx] 加载不到 %s"), SystemPath(Effect));
			}
		}
		return Cache[I].Get();
	}

	/** 特效按 Z 朝上做（气泡往 +Z 飘），和 2D 关卡一样（画面 = XZ 平面），不用转 */
	FRotator PlaneRotation()
	{
		return FRotator::ZeroRotator;
	}

	void Setup(UNiagaraComponent* C)
	{
		if (C)
		{
			C->SetTranslucentSortPriority(ClayLayer::Fx);
		}
	}
}

UNiagaraComponent* ClayVfx::SpawnAt(const UObject* WorldContext, EEffect Effect, const FVector2D& Pos, float Scale)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UNiagaraSystem* System = World ? Load(Effect) : nullptr;
	if (!System)
	{
		return nullptr;
	}
	UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, FVector(Pos.X, 200.0, Pos.Y), PlaneRotation(), FVector(Scale), true, true, ENCPoolMethod::None, false);
	Setup(C);
	return C;
}

UNiagaraComponent* ClayVfx::SpawnAttached(EEffect Effect, USceneComponent* AttachTo, const FVector2D& Offset, float Scale)
{
	UNiagaraSystem* System = AttachTo ? Load(Effect) : nullptr;
	if (!System)
	{
		return nullptr;
	}
	UNiagaraComponent* C = UNiagaraFunctionLibrary::SpawnSystemAttached(System, AttachTo, NAME_None, FVector(Offset.X, 200.0, Offset.Y), PlaneRotation(),
		FVector(Scale), EAttachLocation::KeepRelativeOffset, false, ENCPoolMethod::None, true, false);
	if (C)
	{
		C->SetUsingAbsoluteRotation(true);
		C->SetWorldRotation(PlaneRotation());
	}
	Setup(C);
	return C;
}
