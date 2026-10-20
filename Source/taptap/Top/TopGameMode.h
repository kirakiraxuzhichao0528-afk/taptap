// 陀螺关：GameMode（-GreyboxLevel=3 或 F2 切过来时由 UTaptapGameInstance 换成这个）。
// 读 Content/Greybox/Level3_Layout.json 生成场地，固定步长模拟所有陀螺的移动和碰撞（自己写的圆形碰撞，决策 G12），
// 镜头跟随玩家（大地图 + 全屏，决策 G13、G14）。
// G-2：碎片与经验、升级三选一、配件效果、食物刷新（决策 G15～G18）。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Top/TopParts.h"
#include "Top/TopDuel.h"
#include "Top/TopZones.h"
#include "TopGameMode.generated.h"

class ATop;
enum class ETopKind : uint8;
class ATopFx;
class ATopSpritePool;
class ATopStadiumVisual;
class ACameraActor;
class FJsonObject;

/** 场地里的圆形障碍 */
struct FTopPillar
{
	FVector2D Pos = FVector2D::ZeroVector;
	float Radius = 60.f;
	/** 高音谱号保险杠：撞上去反弹并加速、不掉转速（决策 G30） */
	bool bBumper = false;
	float Flash = 0.f;
	TWeakObjectPtr<AActor> Prop;
	FVector2D PropSize = FVector2D::ZeroVector;
};

/** G-8 滚动钢珠：会顺坡滚的重球，撞到陀螺按相对速度掉转速，自己不掉 */
struct FTopBall
{
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Vel = FVector2D::ZeroVector;
	float Radius = 46.f;
	float Mass = 3.f;
	/** 画面：滚了多少（弧度）、滚动方向 */
	float Roll = 0.f;
	/** 玩家最后一次碰它的时间（3 秒内它撞倒的敌人算玩家的） */
	double PlayerTouch = -100.0;
};

/** 最近一次和玩家有关的撞击（F1 调试面板显示） */
struct FTopHitInfo
{
	float Closing = 0.f;
	float DamageToPlayer = 0.f;
	float DamageToOther = 0.f;
	float OtherRadius = 0.f;
	bool bCrit = false;
	double Time = -1.0;
};

/** 地上的经验碎片 */
struct FTopShard
{
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Vel = FVector2D::ZeroVector;
	float Life = 0.f;
	bool bAttracted = false;
};

/** 飞行物（飞刃；G-3 的敌人弹幕也用它） */
struct FTopBullet
{
	FVector2D Pos = FVector2D::ZeroVector;
	FVector2D Vel = FVector2D::ZeroVector;
	float Life = 0.f;
	float Damage = 0.f;
	float Radius = 14.f;
	float Angle = 0.f;
	bool bFromPlayer = true;
	/** 敌人弹幕：发射者（反甲还给它）和它的半径（伤害按体型比算） */
	TWeakObjectPtr<ATop> Source;
	float SourceRadius = 40.f;
};

/** 疾风尾迹的一团气流 */
struct FTopPuff
{
	FVector2D Pos = FVector2D::ZeroVector;
	float Life = 0.f;
};

/** 升级时的一张配件卡 */
struct FTopOffer
{
	ETopPart Part = ETopPart::Saw;
	/** 现在几星（0 = 没装，选了变 1 星） */
	int32 FromStar = 0;
	bool bReplace = false;
	ETopPart Old = ETopPart::Saw;
	int32 OldStar = 0;
};

UCLASS()
class TAPTAP_API ATopGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATopGameMode();

	static ATopGameMode* Get(const UObject* WorldContext);

	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual void Tick(float DeltaSeconds) override;

	/** F5 / R：重新读取 JSON，整局重来 */
	void ResetLevel();

	ATop* GetPlayerTop() const { return PlayerTop.Get(); }
	const TArray<TWeakObjectPtr<ATop>>& GetTops() const { return Tops; }
	const TArray<FTopZone>& GetZones() const { return Zones; }
	FVector2D GetCameraCenter() const { return CamPos; }
	/** 自动测试在操控玩家时，控制器不写输入 */
	bool IsScripted() const;

	// ---- 成长 ----
	/** 从 Level 级升到下一级需要的经验 */
	float XpToNext(int32 Level) const;
	/** 玩家的拾取圈半径（含磁环） */
	float PickupRange() const;
	bool IsChoosing() const { return bChoosing; }
	const TArray<FTopOffer>& GetOffers() const { return Offers; }
	/** 选第 Index 张卡（0～2） */
	void ChooseOffer(int32 Index);
	/** HUD 画卡片时写入（屏幕像素），控制器用来判断鼠标点了哪张 */
	TArray<FBox2D> CardRects;
	/** 鼠标停在哪张卡上（换了一张就播「选择技能鼠标悬停」） */
	int32 SfxHoverCard = INDEX_NONE;
	/** OnImpact 期间：撞的是场地上的障碍物（立柱、搅拌臂）而不是护栏 */
	bool bSfxObstacle = false;

	// ---- 给 HUD ----
	bool bShowDebug = false;
	FTopHitInfo LastHit;
	FString Message;
	float MessageTimer = 0.f;
	void ShowMessage(const FString& Text, float Duration = 2.5f);
	int32 GetShardCount() const { return Shards.Num(); }
	int32 Kills = 0;
	// ---- Boss 与咬合（G-5） ----
	ATop* GetBoss() const { return Boss.Get(); }
	bool IsDueling() const { return bDuel; }
	const FTopDuelState& GetDuel() const { return Duel; }
	/** 咬合中连打空格（控制器调用） */
	void OnMashPressed();
	/** 当前连打力度（0～1） */
	float GetMash() const;
	/** 咬合开始后过了多久（真实时间）；咬合结束的倒计时 */
	float GetDuelClock() const { return DuelClock; }
	bool IsDuelEnding() const { return bDuel && Duel.IsOver(); }
	struct FPopup
	{
		FString Text;
		int32 Part = -1;
		bool bPlayerSide = true;
		float Life = 0.f;
	};
	const TArray<FPopup>& GetPopups() const { return Popups; }
	/** 完成界面（G27）：返回卧室 / 继续玩；自由模式里按 Esc 重新打开 */
	bool IsResultScreen() const { return bResultScreen; }
	bool IsFreePlay() const { return bFreePlay; }
	void ConfirmReturn();
	void ContinueFreePlay();
	void OpenResult();
	/** 这局通关用了多久 */
	float ClearTime = 0.f;

	// ---- 流程（G-6，决策 G33、G34） ----
	static constexpr int32 TutorialPages = 5;
	/** 操作教学：当前第几张（-1 = 没在看） */
	bool IsTutorial() const { return TutorialPage >= 0; }
	int32 GetTutorialPage() const { return TutorialPage; }
	/** 下一张；看完记下「看过了」，开局时接着放开场水泡 */
	void NextTutorial();
	void SkipTutorial();
	/** H：重看教学（场地停住） */
	void ShowTutorial();
	/** 开场水泡：已经放了多久（-1 = 没在放）；总长 IntroTime */
	static constexpr float IntroHold = 2.5f;
	static constexpr float IntroShrink = 0.6f;
	bool IsIntro() const { return IntroTimer >= 0.f; }
	float GetIntroTimer() const { return IntroTimer; }
	/** 失败界面：倒下 1.5 秒后弹出 */
	bool IsFailScreen() const { return bFailScreen; }
	/** 重来（失败界面 R） */
	void Retry() { ResetLevel(); }
	/** 选卡 / 结算 / 教学 / 开场时整个场地停住 */
	bool IsFrozen() const { return bChoosing || bResultScreen || bFailScreen || TutorialPage >= 0 || IntroTimer >= 0.f; }
	/** 系统设置里的亮度：相机曝光补偿 */
	void ApplyDisplaySettings();

	/** 本局玩了多久（选卡、倒下时不走），难度档位（决策 G21） */
	float GetPlayTime() const { return PlayTime; }
	int32 GetTier() const;
	int32 GetEnemyCount() const;

private:
	FString GetLayoutPath() const;
	TSharedPtr<FJsonObject> LoadLayout();
	void BuildLevel();
	void DestroyLevel();
	void SetupCamera();
	void UpdateCamera(float DeltaSeconds, bool bSnap);
	ATop* SpawnTop(int32 KindIndex, float Radius, const FLinearColor& Color, const FVector2D& Pos);

	// 模拟
	void StepSim(float Dt);
	void StepTop(ATop& Top, float Dt);
	/** G-7：盆的坡度 + 陀螺效应、倾斜（扶正 / 变大 / 进动 / 走偏 / 擦地），见系统文档 G-7 第 3 节 */
	void StepStadium(ATop& Top, float Dt);
	/** G-8 跳台 / 弹簧床：腾空 Duration 秒；落地时 Land（冲击波） */
	void StartAirborne(ATop& Top, float Duration);
	/** G-8：钢珠的移动和碰撞（护栏、保险杠、搅拌臂、彼此、陀螺） */
	void StepBalls(float Dt);
	/** G-8：圆（位置、速度、半径）撞搅拌臂；撞到了返回接近速度（没撞 = 0），Point / Normal 是接触点和朝外的法线 */
	float CollideSweepers(FVector2D& Pos, FVector2D& Vel, float Radius, float Restitution, FVector2D& OutPoint, FVector2D& OutNormal);
	void Land(ATop& Top);
	void StepPlayerParts(ATop& P, float Dt);
	/** 区块对这只陀螺的推力（加到 Vel 上）和额外阻尼（G-4） */
	float ApplyZones(ATop& Top, float Dt);
	void StepShards(float Dt);
	void StepBullets(float Dt);
	void CollideTops(ATop& A, ATop& B);
	void CollideStatic(ATop& Top, float Dt);
	/** 撞击：A 撞 B（B 为空 = 墙 / 柱） */
	void OnImpact(ATop* A, ATop* B, const FVector2D& Point, const FVector2D& Normal, float Closing);
	/** 掉转速的唯一入口：处理护盾、反甲、倒下掉碎片 */
	void ApplyDamage(ATop* Target, float Amount, ATop* Source);
	void OnToppled(ATop* Dead, ATop* Killer);
	void DropShards(const FVector2D& Pos, int32 Count);
	void AddXp(float Amount);
	void MakeOffers();
	void Shockwave(ATop* Source, ATop* Except, const FVector2D& Center, float Damage);
	FVector2D FireBlade(const ATop& From, const FVector2D& Dir);
	ATop* SpawnBoss();
	void StartDuel(ATop& Player, ATop& TheBoss);
	void TickDuel(float DeltaSeconds);

	// 敌人（G-3）
	/** 删掉倒下的和离太远的，数量低于上限就补 */
	void MaintainPopulation();
	/** 按难度随机一种敌人刷在玩家附近的空位（KindOverride >= 0 时指定种类） */
	ATop* SpawnEnemy(int32 KindOverride = -1);
	ETopKind PickEnemyKind() const;
	float FoodSpinFor(float Radius, float PlayerRadius) const;
	/** 敌人的推动方向和加速度；返回这一步用的阻尼 */
	float StepEnemyAI(ATop& E, float Dt);
	void FireEnemyBullet(ATop& From, const FVector2D& Dir);

	void RenderPools();
	void TickAutoTest(float DeltaSeconds);
	/** G-7 物理实验（-TopPhysics），实现在 TopPhysicsLab.cpp */
	void TickPhysicsLab(float Prev);

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	UPROPERTY(Transient)
	TObjectPtr<ATopFx> Fx;

	UPROPERTY(Transient)
	TObjectPtr<ATopSpritePool> ShardPool;

	UPROPERTY(Transient)
	TObjectPtr<ATopSpritePool> BladePool;

	UPROPERTY(Transient)
	TObjectPtr<ATopSpritePool> WindPool;

	UPROPERTY(Transient)
	TObjectPtr<ATopSpritePool> EnemyBulletPool;

	TArray<TWeakObjectPtr<AActor>> LevelActors;
	TArray<TWeakObjectPtr<ATop>> Tops;
	TWeakObjectPtr<ATop> PlayerTop;
	TArray<FTopPillar> Pillars;
	TArray<FTopBall> Balls;
	/** 陀螺盘的画面（G-7） */
	TWeakObjectPtr<ATopStadiumVisual> StadiumVisual;
	TArray<FTopZone> Zones;
	TArray<FTopShard> Shards;
	TArray<FTopBullet> Bullets;
	TArray<FTopPuff> Puffs;
	TArray<FTopOffer> Offers;
	bool bChoosing = false;
	float PlayTime = 0.f;
	TWeakObjectPtr<ATop> Boss;
	bool bBossSpawned = false;
	bool bDuel = false;
	FTopDuelState Duel;
	FVector2D DuelCenter = FVector2D::ZeroVector;
	float DuelAngle = 0.f;
	float DuelClock = 0.f;
	// 音效（决策 T34）：咬合摩擦声的间隔、连着吸碎片的计数（音调往上走）
	float GrindSfxTimer = 0.f;
	/** 自动测试走完：平时退出；带 -RoomReturnTest 时回 3D 房间（决策 F14） */
	void FinishAutoTest();
	bool bRoomReturnRequested = false;
	int32 ShardStreak = 0;
	double LastShardSfx = -10.0;
	float DuelEndTimer = 0.f;
	float DuelSparkTimer = 0.f;
	TArray<double> MashTimes;
	TArray<FPopup> Popups;
	bool bResultScreen = false;
	bool bFreePlay = false;
	int32 TutorialPage = -1;
	/** 教学是开局时弹的（看完放开场水泡），还是中途按 H 重看的（看完直接继续） */
	bool bTutorialAtStart = false;
	float IntroTimer = -1.f;
	bool bFailScreen = false;
	float FailDelay = -1.f;
	/** 开局流程：第一次进关先看教学，否则直接放开场水泡（自动测试跳过） */
	void BeginRunFlow();
	FVector2D SpawnPoint = FVector2D(1000.0, 1000.0);
	bool bBuilt = false;
	bool bPlayerDownShown = false;

	float SimAccumulator = 0.f;
	FVector2D CamPos = FVector2D::ZeroVector;
	float ShakeAmp = 0.f;
	/** 当前镜头宽度（跟着玩家体型变） */
	float CamViewWidth = 1920.f;

	// 自动测试：-GreyboxShot=<秒> [-GreyboxTest]
	float AutoShotTime = -1.f;
	float ElapsedTime = 0.f;
	float NextTestStep = 0.f;
	/** 第一次撞到陀螺后稍等一下截图（看火花） */
	float SparkShotAt = -1.f;
	TArray<TWeakObjectPtr<ATop>> TestTops;
	/** 自动测试前半段不自然刷怪（数值不被干扰） */
	bool bTestNoSpawn = false;
	/** G-5 测试里已经截过的图（按位） */
	int32 TestShotMask = 0;
	double NextMashAt = 0.0;
	/** G-4 区块测试：第几个区块、开始时间、起点；俯瞰截图时镜头宽度 */
	int32 ZoneTestIndex = -1;
	float ZoneTestAt = 0.f;
	float ZoneTestWait = 0.f;
	FVector2D ZoneTestStart = FVector2D::ZeroVector;
	float TestCamWidth = 0.f;
	FVector2D TestCamFocus = FVector2D::ZeroVector;
	float G6At = 0.f;
};
