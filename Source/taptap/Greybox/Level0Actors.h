// 2D 关卡：引导关（床铺，关卡 0）的物件与引导流程。设计见 Docs/系统设计/2D关卡-引导关.md
#pragma once

#include "CoreMinimal.h"
#include "Greybox/GreyboxActors.h"
#include "Level0Actors.generated.h"

class UBoxComponent;
class UFlatSpriteComponent;
class AClayPlayer;

/**
 * 家具：一张图 + 若干个看不见的碰撞方块（引导关的桌子、沙发、床、柜子，以及没有图的拖鞋、书堆、书柜）。
 * 布局 JSON：
 *   "x"（图片底边中心）、"z"（图片底边，默认地面）、"art"（资源清单 key；没有图时按 "w" / "h" 画灰盒）、
 *   "boxes": [[x0, z0, x1, z1], ...]（碰撞方块，图片像素，图片左下角为原点、Y 向上；不写 = 整张图），
 *   "decor": true（只显示、没有碰撞，如窗户）、"front": true（画在角色前面）、
 *   "checkpoint": true（站上去记为检查点：掉到地板时回到这里，决策 F5）、
 *   "stickyBody": N（本体 >= N 块时站在上面动不了，床的被子）、
 *   "cone": [上宽, 下宽]（吊灯的光锥：从图的底边一直照到地板，半透明盖在物件和角色前面，决策 F17）
 *   "coneArt": 清单里的光锥图（有图时代替程序画的 cone，按「叠加」混合）
 */
UCLASS()
class TAPTAP_API AFurniture : public AGreyboxActor
{
	GENERATED_BODY()

public:
	AFurniture();
	virtual void Configure(const FJsonObject& Json) override;

	bool IsCheckpoint() const { return bCheckpoint; }
	/** 检查点的出生位置：第一块碰撞方块的顶面中心（x, 脚底高度） */
	FVector2D GetCheckpoint() const { return CheckpointPos; }
	int32 GetStickyBody() const { return StickyBody; }

private:
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	UPROPERTY()
	TArray<TObjectPtr<UBoxComponent>> Boxes;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Cone;

	bool bCheckpoint = false;
	FVector2D CheckpointPos = FVector2D::ZeroVector;
	int32 StickyBody = 0;
};

/** 台灯：角色碰到就关灯（灯光消失、灯变暗），之后圆形收缩转场、通关 */
UCLASS()
class TAPTAP_API ATableLamp : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ATableLamp();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY()
	TObjectPtr<UBoxComponent> Trigger;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	/** 灯光：灯罩下方的一团暖光，关灯时消失 */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Light;

	bool bOff = false;
	float Time = 0.f;
	/** 灯光呼吸时的不透明度倍数（美术出的光圈调淡一些） */
	float LightScale = 1.f;
};

/**
 * 引导流程（决策 F5、F7）：下方文本框按步骤显示，每一步等玩家做到再往下走；掉到地板回到检查点；
 * 床上动不了时的提示、床头久久不用方块时的提示。
 * 布局 JSON（"type": "Tutorial"）：
 *   "steps": [{ "text": "...", "wait": "time" | "split" | "shapes" | "drag" | "rotate" | "place" | "recall" | "reach", "x": 到达的位置 }, ...]
 *   "lineTime"（自动翻下一句的秒数）、"bedText" / "bedDelay"、"cabinetText" / "cabinetDelay"、"fallText"（掉到地板时的提示）
 */
UCLASS()
class TAPTAP_API ATutorialDirector : public AGreyboxActor
{
	GENERATED_BODY()

public:
	ATutorialDirector();
	virtual void Configure(const FJsonObject& Json) override;
	virtual void Tick(float DeltaSeconds) override;

	/** 点鼠标：旁白句子立即翻到下一句（要求操作的句子不受影响） */
	void OnClick();
	/** 自动测试：当前句子是否在等玩家操作 */
	bool IsWaitingAction() const;
	int32 GetStep() const { return Step; }

private:
	struct FStep
	{
		FString Text;
		FString Wait;
		float X = 0.f;
	};

	void SetStep(int32 NewStep);
	bool IsStepDone(const FStep& S, AClayPlayer* P) const;
	/** 这句引导要求的操作 → AClayGameMode::TutorialAllow 的位（决策 T31） */
	static uint32 AllowedFor(const FString& Wait);
	void UpdateCheckpoint(AClayPlayer* P);
	void RespawnFromFloor(AClayPlayer* P);
	/** 显示一组旁白（插在当前步骤前面，按 lineTime 自动翻） */
	void PushLines(const TArray<FString>& Lines);

	TArray<FStep> Steps;
	int32 Step = -1;
	float StepTime = 0.f;
	float LineTime = 2.6f;
	/** 插进来的旁白（床上、床头的提示），显示完再回到当前步骤 */
	TArray<FString> Queued;
	float QueuedTime = 0.f;

	TArray<FString> BedText;
	float BedDelay = 3.f;
	TArray<FString> CabinetText;
	float CabinetDelay = 30.f;
	FString FallText;
	float StuckTryTime = 0.f;
	bool bBedHintShown = false;
	float BedFreeTime = 0.f;
	bool bCabinetHintShown = false;
	int32 BlocksAtBed = -1;

	FVector2D Checkpoint = FVector2D::ZeroVector;
	bool bHasCheckpoint = false;
};
