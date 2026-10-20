// 2D 关卡灰盒：关卡物件。全部由 AClayGameMode 根据 Level1_Layout.json 生成。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/GreyboxArt.h"
#include "GreyboxActors.generated.h"

class FJsonObject;
class UBoxComponent;
class USphereComponent;
class UCapsuleComponent;
class UFlatSpriteComponent;
class UPrimitiveComponent;
class AClayPiece;
class APumpButton;
struct FFlowSample;

// 碰撞标签：放置判定与支撑判定都靠它
namespace ClayTags
{
	extern const FName Solid;   // 实体：会挡住粘土放置
	extern const FName Sticky;  // 静态支点：粘土贴上去会黏住
	extern const FName Support; // 活动支点：粘土贴上去会变成动态刚体（如跷跷板）
	extern const FName Soft;    // 软体：不算支点（水宝宝）
	extern const FName Slippery; // 很滑的斜面：角色站不住（关卡2 的专辑 / 海报）
	extern const FName Player;
}

namespace ClayCollision
{
	/** 圆环专用的碰撞对象类型（DefaultEngine.ini 里定义的 "Ring"）：与角色只重叠不阻挡，推动由代码控制 */
	constexpr ECollisionChannel RingChannel = ECC_GameTraceChannel1;

	void MakeSolid(UPrimitiveComponent* Comp, FName SupportTag);
	void MakeTrigger(UPrimitiveComponent* Comp);
	void LockToPlane(UPrimitiveComponent* Comp);
}

/** 所有灰盒物件的基类：带一个在 HUD 上显示的名字标签 */
UCLASS(Abstract)
class TAPTAP_API AGreyboxActor : public AActor
{
	GENERATED_BODY()

public:
	AGreyboxActor();

	virtual void Configure(const FJsonObject& Json);
	virtual FVector GetLabelAnchor() const { return GetActorLocation() + FVector(0.0, 0.0, LabelOffsetZ); }

	UPROPERTY(VisibleAnywhere, Category = "Greybox")
	FString Label;

	/** 布局 JSON 里的 "id"：其他物件用它引用这个物件（例如电线 → 音箱） */
	FString ActorId;

	static double Num(const FJsonObject& Json, const TCHAR* Key, double Default);
	static bool Bool(const FJsonObject& Json, const TCHAR* Key, bool Default);

protected:
	UFlatSpriteComponent* CreateSprite(FName Name, USceneComponent* Parent);
	UFlatSpriteComponent* AddRuntimeSprite(USceneComponent* Parent);
	USceneComponent* CreateRoot();

	float LabelOffsetZ = -40.f;
};

/**
 * 静态实体：平台、地面、墙、斜面。
 * 布局 JSON 的 "angle"（度，逆时针为正）让它倾斜；"slippery": true 时角色站不住、会滑下去（关卡2 的专辑 / 海报，决策 R5）
 */
UCLASS()
class TAPTAP_API ASolidBlock : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ASolidBlock();
	virtual void Configure(const FJsonObject& Json) override;
	void Setup(const FVector2D& Center, const FVector2D& Extent, bool bPlatformArt);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Box;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UFlatSpriteComponent> Sprite;

private:
	/** "art"：资源清单 key（默认 L1.Platform）；整张图都是碰撞体（关卡2 的专辑 / 海报，决策 R13） */
	FString ArtKey = TEXT("L1.Platform");
	/** "artRotate": 90 / -90：图片在碰撞盒里再转 90°（竖图当横着的斜面用，例如海报的长边当滑道） */
	float ArtRotate = 0.f;
};

/** 游戏机外壳上的一个装饰（贝壳、沙钱、海星，决策 L25）：Rect 是 1920x1080 画面里的位置，由 HUD 画 */
struct FFrameDecor
{
	FString Art;
	FBox2D Rect;
};

/**
 * 背景 + 地面图 + 漂浮气泡 + 游戏机边框。
 * 布局 JSON 根节点："background"（整张背景图的 key）、"frame"（边框 key，"" = 没有边框）、
 * "backdrop"（分层背景的配置文件，相对 Content，例如 Art/Backdrop_Sea.json；有它时不画整张背景，决策 L24）、
 * "frameDecor"（外壳装饰的配置文件，例如 Art/FrameDecor_Sea.json，决策 L25）
 */
UCLASS()
class TAPTAP_API ABackdrop : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ABackdrop();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	const TArray<FFrameDecor>& GetFrameDecor() const { return FrameDecor; }

private:
	/** 分层背景的一层（一份拷贝）：卷轴关卡里 depth < 1 的层每 TileW 重复一次 */
	struct FSeaLayer
	{
		FGreyArt Main, Alt;
		FVector2D Center = FVector2D::ZeroVector; // 画面像素（y 朝下）
		FVector2D Size = FVector2D::ZeroVector;
		float Depth = 1.f, Sway = 0.f, Period = 6.f, Phase = 0.f, Drift = 0.f, Wrap = 0.f, Bob = 0.f, Opacity = 1.f, Angle = 0.f;
		FVector3f Pulse = FVector3f(1.f, 1.f, 1.f);   // 最低、最高、周期
		FVector3f Blink = FVector3f(0.f, 0.f, 0.f);   // 最短间隔、最长间隔、持续
		float NextBlink = 0.f, BlinkLeft = 0.f;
		int32 SpriteIndex = 0;
	};
	void BuildLayers(const FString& RelPath);
	void TickLayers(float DeltaSeconds);

	FString BackgroundKey = TEXT("L1.Background");
	FString FrameKey = TEXT("Common.Frame");
	FString BackdropPath;
	FString FrameDecorPath;
	/** 氛围光（10-21 美术给的整屏图层）：布局 JSON "atmosphere": { "art", "blend": "multiply" / "overlay" / "normal",
	 *  "layer": "top"（盖住家具和角色）/ "wallpaper"（只叠在背景墙纸上，分层背景的窗户、地板等盖在它上面）/ 不写 = 背景层上、家具下，
	 *  "opacity": 0～1（图层不透明度，默认 1） } */
	FString AtmosphereKey;
	float AtmosphereOpacity = 1.f;
	FString AtmosphereBlend;
	FString AtmosphereLayer;
	void BuildAtmosphere();
	/** 分层背景的 keepBackground：照常画整张背景，图层叠在上面（音乐关的窗户、地板，决策 R25） */
	bool bKeepBackground = false;
	TArray<FFrameDecor> FrameDecor;
	TArray<FSeaLayer> Layers;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> LayerSprites;
	/** 泡沫：两张上下接着，一直往上飘 */
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> FoamSprites;
	FVector2D FoamPos = FVector2D::ZeroVector;
	FVector2D FoamSize = FVector2D::ZeroVector;
	float FoamRise = 0.f;
	float FoamDepth = 1.f;
	int32 FoamCols = 1;
	float LayerTime = 0.f;

	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Background;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Frame;
	/** 顶部栏底板：和 UI 稿一样放在边框下面，边缘被边框盖住 */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> TopBar;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> GroundSprite;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Bubbles;
	TArray<FVector4f> BubbleState; // x, 速度, 相位, 大小
	FVector FrameBase = FVector::ZeroVector;
	FVector TopBarBase = FVector::ZeroVector;
};

/**
 * 水泵：向上喷水。两种用法：
 * - "pad": true（关卡1 现在的用法，决策 L19）：水泵就是黄色按钮，按钮上有重量（粘土或角色）时从按钮上方喷水流；
 *   "bonusClay": true 时开局在上面放一块额外粘土。
 * - 不带 pad：紫色喷气口，由 PumpButton 控制（"pumps": ["<id>"]，决策 L11）。两种可以同时用。
 */
UCLASS()
class TAPTAP_API APump : public AGreyboxActor
{
	GENERATED_BODY()

public:
	APump();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	virtual void BeginPlay() override;

	bool IsActive() const { return bActive; }
	bool SampleFlow(const FVector& Pos, const AActor* Who, FFlowSample& Out) const;
	float GetTopZ() const;
	const FString& GetId() const { return Id; }
	void AddButton(APumpButton* Button);

private:
	float ColumnHeight() const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Base;
	/** 自带的压板（"pad": true 时启用） */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> PadTrigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> BaseSprite;
	/** 水流：美术是一张气泡柱，循环滚动 UV；没有美术时是灰盒光柱 + 箭头 */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Beam;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Chevrons;

	FString Id;
	bool bPad = false;
	bool bBonusClay = false;
	float PressBlend = 0.f;
	TArray<TWeakObjectPtr<AActor>> PadWeights;
	float Width = 60.f;
	float Height = 46.f;
	float Bottom = 0.f;
	float FlowTop = 566.f;
	float FlowWidth = 85.f;
	bool bArtFlow = false;
	float BeamArtHeight = 423.f;
	bool bActive = false;
	bool bSfxActive = false;
	TWeakObjectPtr<class UAudioComponent> FlowLoop;
	float ActiveBlend = 0.f;
	float Time = 0.f;
	TArray<TWeakObjectPtr<APumpButton>> Buttons;
};

/** 水泵按钮：上面有重量（粘土或角色）时，打开它控制的水泵 */
UCLASS()
class TAPTAP_API APumpButton : public AGreyboxActor
{
	GENERATED_BODY()

public:
	APumpButton();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsPressed() const { return Weights.Num() > 0; }
	bool IsPressing(const AActor* Who) const;
	const TArray<FString>& GetPumpIds() const { return PumpIds; }
	float GetTopZ() const;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Base;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> PadTrigger;
	/** 美术图（底座 + 按钮一张图）；灰盒时是底座 */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> BaseSprite;
	/** 灰盒压板（有美术图时隐藏） */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PadSprite;

	TArray<FString> PumpIds;
	float Width = 160.f;
	float Height = 41.f;
	bool bArt = false;
	bool bSfxPressed = false;
	bool bBonusClay = false;
	float PressBlend = 0.f;
	TArray<TWeakObjectPtr<AActor>> Weights;
};

/** 水宝宝：被三角尖端以足够速度扎到就会爆开，放出里面的东西 */
UCLASS()
class TAPTAP_API AWaterBaby : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AWaterBaby();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	void Pop();
	float GetRadius() const { return Radius; }
	bool IsPopped() const { return bPopped; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Sphere;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> ContentSprite;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Droplets;

	float Radius = 60.f;
	FVector2D BaseSize = FVector2D(120.0, 120.0);
	FString Content; // "star" / "ring" / "key" / ""
	FString RingLabel;
	float KeyScale = 0.6f; // "key"：钥匙的缩放、破了以后往上浮多高（音乐关02，决策 M5）
	float KeyRise = 120.f;
	bool bPopped = false;
	float PopTime = 0.f;
	float Time = 0.f;
};

/** 收集用的奖励星星 */
UCLASS()
class TAPTAP_API ARewardStar : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ARewardStar();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Trigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	/** "art"：资源清单 key（默认 L1.Star），关卡2 的门票 / 拨片 / 小吉他 */
	FString ArtKey = TEXT("L1.Star");
	float Time = 0.f;
	bool bCollected = false;
};

/** 套圈用的圆环 */
UCLASS()
class TAPTAP_API ARing : public AGreyboxActor
{
	GENERATED_BODY()

public:
	enum class EState : uint8 { Free, OnSpike, OnStick };

	ARing();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void SetFree(const FVector2D& Velocity = FVector2D::ZeroVector);
	FVector2D GetVelocity2D() const;
	void SetVelocity2D(const FVector2D& Velocity);
	void AttachToPeg(int32 PegIndex, bool bSnap);
	void Launch(const FVector2D& Velocity);
	/**
	 * 沿固定的弧线飞到 To（套圈关02 的跷跷板，决策 T20）：飞行中不受物理、不碰东西，最高点 ApexZ；
	 * 到了以后从那里自由下落，正好套进下面的桩
	 */
	void FlyTo(const FVector2D& To, float ApexZ);
	bool IsFlying() const { return FlyDuration > 0.f; }
	/** 被送圈平台托着（套圈关02，决策 K3）：不受物理，位置由平台每帧设置；放开时从当前位置自由下落 */
	void SetHeld(bool bInHeld);
	bool IsHeld() const { return bHeld; }
	/** 跷跷板的圆环：掉到地面 1 秒后回到这个跷跷板上（决策 K8） */
	TWeakObjectPtr<class ASeesaw> ResetSeesaw;
	/** 回原位后重新挂起来（套圈关03 按钮下面的圆环，决策 K18） */
	bool bRehangAtHome = false;
	EState GetState() const { return State; }
	bool IsFree() const { return State == EState::Free; }

private:
	/** 上一帧的速度（判断撞到东西，播碰撞音效） */
	FVector SfxPrevVel = FVector::ZeroVector;
	/** 套在桩 / 鱼刺上时：上半圈画在桩后面，下半圈画在桩前面，看起来是套进去的 */
	void UpdateLayers();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Sphere;
	/** 圆环图分成上下两半：Sprite = 下半圈，SpriteBack = 上半圈 */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> SpriteBack;

	EState State = EState::Free;
	int32 Peg = INDEX_NONE;
	float ReleaseGrace = 0.f;
	FVector2D LaunchVelocity = FVector2D::ZeroVector;
	float LaunchHold = 0.f; // 弹射后锁定速度的时间，避免跷跷板继续推动造成轨迹随帧率变化
	/** 生成时的位置：掉到地面 1 秒后回到这里（tuning.fallReset，决策 M10） */
	FVector Home = FVector::ZeroVector;
	float FloorTime = 0.f;
	bool bHeld = false;
	/** FlyTo：起点、终点、弧线中间的控制点高度；FlyDuration > 0 表示正在飞 */
	FVector2D FlyFrom = FVector2D::ZeroVector;
	FVector2D FlyEnd = FVector2D::ZeroVector;
	float FlyControlZ = 0.f;
	float FlyDuration = 0.f;
	float FlyTime = 0.f;
};

/**
 * 木棍（美术：珊瑚桩）：圆环的目标。图是固定高度的，底部有一个球形底座，圆环套上后落在球顶。
 * 布局 JSON："x"，"z" = 球形底座的底（默认在地面上；球下面的尖被边框挡住），"scale"（整体缩放，音乐关03 的针更短）。
 */
UCLASS()
class TAPTAP_API AStick : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AStick();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	/** 第一次碰到时闪一下的外发光 */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Glow;
	float TipZ = 420.f;
	float BallTopZ = 80.f;
	float HalfW = 20.f;
};

/** 漂浮的塑料鱼，背上的尖刺套着一个圆环 */
UCLASS()
class TAPTAP_API AFish : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AFish();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCapsuleComponent> Body;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	bool bHasRing = true;
	bool bFlip = false; // 美术里鱼头朝右；"flip": true 时朝左
	float Scale = 1.f;
	FString RingLabel;
};

/** 漂浮的水母（静止的支点） */
UCLASS()
class TAPTAP_API AJellyfish : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AJellyfish();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Dome;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	FVector2D BaseSize = FVector2D(90.0, 120.0);
	float Time = 0.f;
};

/** 跷跷板：两侧按重量缓慢倾斜；粘土从高处砸到翘起的一端会快速翻转，把另一端槽里的圆环弹出去 */
UCLASS()
class TAPTAP_API ASeesaw : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ASeesaw();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void OnImpact(AClayPiece* Piece, const FVector& Velocity, const FVector& Point);
	/** 圆环没套中、掉到地面后：跷跷板回到初始角度，圆环放回槽里（"ringReset": true，决策 K8） */
	void RearmRing(ARing* Ring);
	FVector2D CupPosition() const;
	float GetHalf() const { return Half; }
	float GetAngle() const { return Angle; }

private:
	FVector2D PlankDir() const;
	float LeverOf(const FVector& Pos) const;
	/** 板一端放圆环的槽的内宽 */
	float CupWidth() const;

	UPROPERTY()
	TObjectPtr<USceneComponent> Arm;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Plank;
	UPROPERTY()
	TObjectPtr<UBoxComponent> LipOuter;
	UPROPERTY()
	TObjectPtr<UBoxComponent> LipInner;
	UPROPERTY()
	TObjectPtr<UBoxComponent> WeightZone;
	UPROPERTY()
	TObjectPtr<UBoxComponent> PivotBox;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PlankSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PivotSprite;

	float Half = 125.f;
	float MaxAngle = 14.f;
	float Angle = -14.f;
	float TargetAngle = -14.f;
	float FlipTimer = 0.f;
	FVector2D LaunchVelocity = FVector2D(-430.0, 640.0);
	bool bHasRing = true;
	bool bRingReset = false;
	FString RingLabel;
	/** "targetX"：弹出的圆环沿固定弧线飞到离这个 x 最近的空桩上（< 0 = 按 launch 速度用物理弹，决策 T20）；"apexZ"：弧线最高点 */
	float TargetX = -1.f;
	float ApexZ = 450.f;
};

/** 出口：3 个圆环都套上后从下方缓缓升起 */
UCLASS()
class TAPTAP_API AExitGate : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AExitGate();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void Open();
	bool IsOpen() const { return bOpen; }
	/** "needStars": true 时奖励也要收齐才出现（套圈关02，决策 K7）；关卡1 只看圆环 */
	bool NeedsStars() const { return bNeedStars; }
	/** 出现时的提示（"openMessage"，默认是关卡1 的） */
	const FString& GetOpenMessage() const { return OpenMessage; }

private:
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* Other, UPrimitiveComponent* OtherComp, int32 BodyIndex, bool bFromSweep, const FHitResult& Sweep);
	void ApplyRise(float Alpha);

	UPROPERTY()
	TObjectPtr<USceneComponent> Mover;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> PlatformBox;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> DoorTrigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> PlatformSprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> DoorSprite;

	float Rise = 140.f;
	bool bNeedStars = false;
	bool bNoPlatform = false;
	FString OpenMessage = TEXT("三个圆环都套上了！出口升起——分裂3块浮上去吧");
	bool bOpen = false;
	float OpenTime = -1.f;
};
