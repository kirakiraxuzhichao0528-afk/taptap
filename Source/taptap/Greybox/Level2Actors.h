// 2D 关卡：关卡2「录音机」的机关。全部由 AClayGameMode 根据 Level2_Layout.json 生成，用 "id" 互相引用。
// 设计与决策见 Docs/系统设计/2D关卡-关卡2录音机.md（决策 R1～R9）。
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxActors.h"
#include "Level2Actors.generated.h"

class AClayPlayer;

/**
 * 音箱（播放器）：播放音乐时按节拍震动，站在上面的角色按分裂块数被弹起（决策 R4）。
 * 布局 JSON：x（中心）、z（底边，默认地面）、w、h、playing、beat（秒）、
 * bounce（分裂 1～4 块时弹起的高度，相对音箱顶面）、antenna [相对中心的 x, 顶端高度]（不可通行的天线）、rock（是不是摇滚乐那台）、
 * scale（美术图整体缩放，音乐关的收音机比关卡2 小）、antennaSolid（false = 天线不挡人）
 */
UCLASS()
class TAPTAP_API ASpeaker : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ASpeaker();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	void SetPlaying(bool bNewPlaying);
	bool IsPlaying() const { return bPlaying; }
	bool IsRock() const { return bRock; }
	float GetTopZ() const { return GetActorLocation().Z + Height * 0.5f; }

private:
	void Beat();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Body;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> TopTrigger;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Antenna;
	/** 天线顶上的空气墙（布局 antennaWall = 往上加的高度），不让角色直接跳过天线 */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> AntennaWall;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> BodySprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> AntennaSprite;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Notes;

	float Width = 400.f;
	float Height = 250.f;               // 机身（碰撞）高度；有美术图时 = 机身顶面
	FVector2D SpriteSize = FVector2D(400.0, 250.0);
	float BeatInterval = 0.8f;
	TArray<float> BounceHeights;
	bool bPlaying = false;
	bool bRock = false;
	TWeakObjectPtr<class UAudioComponent> TapeLoop;
	TWeakObjectPtr<class UAudioComponent> HissLoop;
	TWeakObjectPtr<class UAudioComponent> SongLoop;
	float BeatTimer = 0.f;
	float Pulse = 0.f;
	float Time = 0.f;
};

/**
 * 称重跷跷板（决策 R6）：左端是小刀，右端是重块。
 * 左端重量 = 站在左半边的角色本体块数 + 左半边的粘土；右端 = 重块 + 右半边的粘土。重的一端落下，相等时保持不动。
 * 左端落下时小刀切断电线；从「左端落下」翻回「右端落下」时，把站在左边的角色弹出去。
 * 布局 JSON：x、pivotZ、half、maxAngle、block（重块重量）、launch [vx, vz]（[0, 0] = 不弹）、cord（电线的 id）、
 * target（小刀戳破的水宝宝 id，音乐关02 的钥匙泡泡，决策 M5）
 */
UCLASS()
class TAPTAP_API AWeighSeesaw : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AWeighSeesaw();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsLeftDown() const { return bLeftDown; }

private:
	FVector2D PlankDir() const;
	float LeverOf(const FVector& Pos) const;

	UPROPERTY()
	TObjectPtr<USceneComponent> Arm;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Plank;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> BlockBox;
	UPROPERTY()
	TObjectPtr<UBoxComponent> WeightZone;
	UPROPERTY()
	TObjectPtr<UBoxComponent> PivotBox;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PlankSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> KnifeSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> BlockSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PivotSprite;

	float Half = 150.f;
	float PlankOffset = 0.f;            // 板的中心相对转动中心的偏移（美术图里支点不在板的正中间）
	float Thick = 10.f;                 // 板的半厚
	float MaxAngle = 14.f;
	float BlockWeight = 2.f;
	float BlockSize = 60.f;
	FVector2D LaunchVelocity = FVector2D(500.0, 900.0);
	FString CordId;
	FString TargetId;
	float Angle = 0.f;
	bool bLeftDown = false;
	bool bCutDone = false;
	float LastLeft = 0.f;
	float LastRight = 0.f;
};

/**
 * 电线：从音箱连到插座。被跷跷板的小刀切断后，它供电的音箱停止播放。
 * 布局 JSON：from [x, z]（音箱那头）、to [x, z]（插座）、cutAt（切口在线上的位置 0～1）、speaker（音箱的 id）
 */
UCLASS()
class TAPTAP_API ACord : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ACord();
	virtual void Configure(const FJsonObject& Json) override;

	void Cut();
	bool IsCut() const { return bCut; }

private:
	void PlaceSegment(UFlatSpriteComponent* S, const FVector2D& A, const FVector2D& B);

	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> SegmentA;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> SegmentB;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Socket;

	FVector2D From = FVector2D::ZeroVector;
	FVector2D To = FVector2D(300.0, 0.0);
	float CutAt = 0.8f;
	FString SpeakerId;
	bool bCut = false;
	bool bArt = false;                  // 美术图：整条电线一张图（右端是插头），切断后换成断开的图
};

/**
 * 开关：放上粘土就打开它控制的音箱，拿走后保持打开（决策 R7）。
 * 布局 JSON：x、z（底边）、w、h、speaker（音箱的 id）、invisible、latch（false = 拿走就关，平台读 IsPressed，决策 M9）
 */
UCLASS()
class TAPTAP_API ASwitchButton : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ASwitchButton();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsOn() const { return bOn; }
	/** 这一帧开关上有没有粘土（不锁定的开关用它，决策 M9） */
	bool IsPressed() const { return bPressed; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Base;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Trigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;

	float Width = 60.f;
	float Height = 18.f;
	FString SpeakerId;
	bool bOn = false;
	bool bInvisible = false;            // 开关画在音箱图里（播放器2 顶上的黄色按钮），只要碰撞
	bool bLatch = true;                 // "latch": false 时粘土拿走就关（音乐关03 控制平台的开关，决策 M9）
	bool bPressed = false;
	void SetLook(bool bLookOn);
};

/**
 * 钥匙：碰到就拿到（开上锁的门用）。
 * 布局 JSON：x、z、scale、appearOn（"rings" = 所有圆环套中后才出现，音乐关03，决策 M10）
 */
UCLASS()
class TAPTAP_API AKeyItem : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AKeyItem();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 运行时生成（泡泡破了，决策 M5）：慢慢浮到 RiseToZ */
	void InitFloating(float InScale, float RiseToZ);
	bool IsAvailable() const { return !bTaken && !bWaitRings; }

private:
	void ApplyArt();
	float Scale = 1.f;
	bool bWaitRings = false;
	float RiseTo = -1.f;

	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Trigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	float Time = 0.f;
	bool bTaken = false;
};

/**
 * 大号（管道）：喇叭口两侧有边沿，开口只有最小体型（状态 1）钻得进去（决策 R8）；
 * 进去后角色沿管道自动滑到出口。
 * 布局 JSON：x（喇叭口中心）、z（喇叭口边沿的顶）、gap（开口宽度）、rim（边沿高度）、body [w, h]（喇叭口下方的管身）、
 * path [[x, z], ...]（管道经过的点，最后一个是出口）、exitVelocity [vx, vz]、
 * reward（开窗大号，决策 R23：管身的小窗里看得到奖励，钻过管道就拿到，窗户变成空栏杆；算一个收集物）
 */
UCLASS()
class TAPTAP_API ATuba : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ATuba();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsCarrying() const { return Rider.IsValid(); }

private:
	UFUNCTION()
	void OnEnter(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);
	void StartRide(AClayPlayer* Player);
	void FinishRide();
	void TryEnter(AClayPlayer* Player);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> BodyBox;
	/** 美术图模式：管身上半截（喇叭往左鼓出来的那部分）。下半截 BodyBox 收窄，左下角的细管口外面是空的，人从那里出来（决策 T25） */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> UpperBox;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> RimLeft;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> RimRight;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> EnterTrigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> BodySprite;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> PipeSprites;

	TArray<FVector2D> Path;
	FVector2D ExitVelocity = FVector2D(150.0, 0.0);
	float Gap = 60.f;
	float RimHeight = 40.f;
	int32 MaxBody = 1;
	/** 美术图模式（决策 R14）：喇叭口是能站的面，状态 1 落上去被吸进去，更大的提示钻不进去 */
	bool bBellPlatform = false;
	bool bReward = false;
	bool bRewardTaken = false;
	FVector2D PathStart = FVector2D::ZeroVector;
	double TooBigMessageTime = -10.0;
	TWeakObjectPtr<AClayPlayer> Rider;
	float RideDistance = 0.f;
};

/** 上锁的门（出口）：靠近显示「按 E」提示，有钥匙时按 E 通关（设计文档草图）。布局 JSON：x、z（底边）、size、scale */
UCLASS()
class TAPTAP_API ALockedDoor : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ALockedDoor();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsPlayerNear() const;
	/** 按 E：有钥匙就开门通关，否则提示需要钥匙 */
	void TryOpen();

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Trigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> DoorSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> LockSprite;

	FVector2D Size = FVector2D(110.0, 160.0);
	bool bOpen = false;
	bool bArt = false;
};
