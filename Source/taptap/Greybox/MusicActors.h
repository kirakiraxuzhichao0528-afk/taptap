// 2D 关卡：音乐关02 / 03 的机关（移动平台、五线谱摆锤）。由 AClayGameMode 根据 Level4/5_Layout.json 生成。
// 设计与决策见 Docs/系统设计/2D关卡-音乐关02-03.md（决策 M1～M12）。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxActors.h"
#include "MusicActors.generated.h"

class AClayPlayer;
class ASwitchButton;

/**
 * 移动平台（唱片 / 海报 / 钢琴键 / 普通平台）：整张图是实心平台，在 from、to 两点之间匀速往返（决策 M12）。
 * 填了 "switch" 时改为开关控制：开关被粘土压住 "delay" 秒后移向 to，开关空了回到 from（决策 M9）。
 * 布局 JSON：art、scale / w / h、artRotate、from [x, z]（中心）、to [x, z]、speed、pause（两头停顿秒数）、switch、delay、phase、ringPass（圆环穿过）
 */
UCLASS()
class TAPTAP_API AMovingPlatform : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AMovingPlatform();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	FVector2D GetFrom() const { return From; }
	FVector2D GetTo() const { return To; }
	FVector2D GetSize() const { return Size; }
	/** 0 = 在 from，1 = 在 to */
	float GetAlpha() const { return Alpha; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Box;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;

	FVector2D From = FVector2D::ZeroVector;
	FVector2D To = FVector2D::ZeroVector;
	FVector2D Size = FVector2D(200.0, 30.0);
	float Speed = 120.f;
	float Pause = 0.3f;
	FString SwitchId;
	float Delay = 3.f;
	TWeakObjectPtr<ASwitchButton> Switch;
	float Alpha = 0.f;
	float Dir = 1.f;
	float PauseTimer = 0.f;
	float PressedTime = 0.f;
};

/**
 * 五线谱摆锤（决策 M3）：沿五线谱的轨道上有一个滑块，下面吊着一个音符一直左右摆。
 * 按住空格、角色碰到音符（范围比音符大一圈）就抓住，一直按着就一直挂着、松开空格放手（决策 T38）；滑块带着角色匀速滑到轨道尽头（到头后继续摆）；挂着时按空格松手，带着摆锤的速度飞出去。
 * 空摆锤 returnDelay 秒后滑回起点。
 * 布局 JSON：path [[x, z], ...]（轨道，第一个点是起点）、rope（绳长）、amplitude（摆角，度）、period（秒）、speed（滑动速度）、
 * release [水平倍数, 向上速度]、grab（音符的碰撞半径）、returnDelay、grabHint、bob（"grip" = 圆环把手，套圈关03）、
 * art（五线谱图，默认 Top.Staff）、artCenter [x, z]、artWidth（高按图片比例）
 */
UCLASS()
class TAPTAP_API AStaffRail : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AStaffRail();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 挂着的角色按空格 */
	void Release();
	bool HasRider() const { return Rider.IsValid(); }
	bool IsAtEnd() const { return Slide >= PathLength - 0.5f; }
	FVector2D GetBobPos() const { return BobPos; }
	FVector2D GetBobVelocity() const { return BobVel; }
	FVector2D GetStart() const { return Path.Num() > 0 ? Path[0] : FVector2D::ZeroVector; }
	FVector2D GetEnd() const { return Path.Num() > 0 ? Path.Last() : FVector2D::ZeroVector; }
	float GetRope() const { return Rope; }

private:
	FVector2D PointAt(float Distance, FVector2D* OutDir = nullptr) const;
	void Grab(AClayPlayer* Player);
	void PlaceRider(AClayPlayer* Player) const;
	void UpdateVisual();

	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> StaffSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> RopeSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> BobSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> SliderSprite;

	TArray<FVector2D> Path;
	float PathLength = 0.f;
	float Rope = 100.f;
	float Amplitude = 35.f;
	float Period = 1.8f;
	float Speed = 220.f;
	FVector2D ReleaseBoost = FVector2D(1.4, 380.0);
	float GrabRadius = 24.f;
	float ReturnDelay = 2.f;
	/** 第一次挂上时的提示（"grabHint"，套圈关03 的滑轨换个说法） */
	FString GrabHint = TEXT("抓住摆锤了！一直按着空格，松开就放手");
	/** "bob": "hook"（套圈关03 的带鱼滑索，决策 L27）：挂钩的图从轨道垂到抓手处，跟着绳子的角度摆；不画绳子和滑块 */
	bool bHook = false;
	float HookLen = 0.f;

	TWeakObjectPtr<AClayPlayer> Rider;
	float Slide = 0.f;          // 滑块在轨道上走过的距离
	float SlideVel = 0.f;       // 本帧滑块速度（松手时算进去）
	float SwingTime = 0.f;
	float Angle = 0.f;          // 当前摆角（度，向右为正）
	float EmptyTime = 0.f;      // 没人挂着的时间
	float GrabCooldown = 0.f;
	FVector2D BobPos = FVector2D::ZeroVector;
	FVector2D BobVel = FVector2D::ZeroVector;
	bool bHintShown = false;
};
