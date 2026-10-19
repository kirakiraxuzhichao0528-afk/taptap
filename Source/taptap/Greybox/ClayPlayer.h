// 2D 关卡灰盒：粘土小人。身体由若干块粘土组成，分裂越多越小越轻，水中可活动的高度区间随之改变。
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "ClayPlayer.generated.h"

class UFlatSpriteComponent;
class AClayPiece;

UCLASS()
class TAPTAP_API AClayPlayer : public ACharacter
{
	GENERATED_BODY()

public:
	AClayPlayer(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	void MoveInput(float Axis);
	void JumpInput();

	// ---- 身体（决策 P21）----
	// 本体 5 块决定状态 / 体型 / 浮力；吸收「额外粘土」后多一块临时粘土，只增加可分裂的数量。
	// 分裂时先消耗临时粘土（主角不变），回收时先补本体，本体满了才补回临时粘土。
	int32 GetBodyMax() const { return BodyMax; }              // 本体上限（5）
	int32 GetBody() const { return BodyMax - CoreSplits; }    // 本体剩余 = 当前状态 1~5
	int32 Splits() const { return CoreSplits; }               // 本体已分裂块数（浮力分档用）
	int32 GetTempMax() const { return bHasTemp ? 1 : 0; }
	int32 GetTempLeft() const { return TempLeft; }
	int32 GetTotalBody() const { return GetBody() + TempLeft; }       // 还能用的粘土总数（HUD）
	int32 GetTotalMax() const { return BodyMax + GetTempMax(); }
	int32 GetPieceCount() const { return Pieces.Num(); }
	bool CanSplit() const { return TempLeft > 0 || GetBody() >= 2; }
	/** 分裂 / 回收的转换动画期间，不能再次分裂 */
	bool IsTransforming() const { return TransformTimer > 0.f; }
	void OnPiecePlaced(AClayPiece* Piece);
	void OnPieceReturned(AClayPiece* Piece);
	bool OwnsPiece(const AClayPiece* Piece) const;
	/**
	 * 被机关弹飞（关卡2 的跷跷板）：落地之前保持弹出时的水平速度。
	 * 普通的空中操作会把水平速度限制在走路速度、松手时还会刹车，弹射的落点就不准了
	 */
	void LaunchByProp(const FVector2D& Velocity);

	/** 挂在五线谱摆锤上（音乐关，决策 M3）：移动由摆锤接管，按空格松手。传 nullptr 表示松开 */
	void SetHangingOn(AActor* Rail) { HangingOn = Rail; }
	AActor* GetHangingOn() const { return HangingOn.Get(); }
	bool IsHanging() const { return HangingOn.IsValid(); }
	/** 空格按着（抓滑索 / 摆锤：按住抓住、松开放手，决策 T38）；控制器每帧设置 */
	void SetGrabHeld(bool bHeld) { bGrabHeld = bHeld; }
	bool IsGrabHeld() const { return bGrabHeld; }
	/** 在水里（关卡1 一直在；有水位线的关卡：掉进水里以后，直到走管道出去，决策 K2） */
	bool IsInWater() const;
	/** 在水里游（低重力 + 空格蹬水）：关卡1 分裂 ≥ 2 块；有水位线的关卡分裂 ≥ swimMinSplits 块 */
	bool IsSwimming() const;
	/** 被管道送出水（决策 K4） */
	void LeaveWater() { bInWater = false; }

	FVector2D GetCenter2D() const;
	bool InRange(const FVector2D& Point) const;
	void SetRangeVisible(bool bVisible, float Opacity = 1.f);

	/** 水中状态描述（HUD 用） */
	FString GetZoneText() const;

	/** 站在「被子」上（引导关的床，家具的 stickyBody）且本体太重：不能走、不能跳 */
	bool IsStuckOnQuilt() const;
	/** 动不了时上一次按方向键 / 跳跃的时间（引导关 3 秒后出提示），没按过时 < 0 */
	double StuckTryTime = -1.0;

private:
	TWeakObjectPtr<AActor> HangingOn;
	float PropLaunchSpeed = 0.f; // > 0：正在被机关弹飞
	float SlideTimer = 0.f;      // > 0：在很滑的斜面上或刚滑出去
	float SlideDownhillX = 0.f;  // 这一帧贴着很滑的斜面时，下坡方向（-1 / +1），否则 0
	float SlideStuckTime = 0.f;
	bool bGrabHeld = false;  // 贴着很滑的斜面、在空中却不动的时间（架在边角上卡住）
	// 音效（决策 A3、A5）：走路时循环脚步声；从空中落地时「落地」
	void TickSfx();
	TWeakObjectPtr<class UAudioComponent> FootstepLoop;
	/** 跳起来时的软泥拖尾（Niagara，挂在角色身上） */
	TWeakObjectPtr<class UNiagaraComponent> JumpTail;
	bool bSfxWasGrounded = true;
	float SfxLastVZ = 0.f;
	void LimitSlideSpeed(float DeltaSeconds);
	void ApplyBodySize(bool bInitial);
	/** 角色推圆环：不走物理碰撞（会被弹飞），按角色速度可控地推着走 */
	void PushRings();

	// ---- 逐帧动画（第 4 步，见 Docs/技术档案/2D关卡-主角动画.md） ----
	enum class EAnimMode : uint8 { Idle, Move, JumpTakeoff, JumpAir, JumpLand, Transition };
	/** 美术动画是否可用；不可用时用程序画的灰盒小人 */
	bool bAnimArt = false;
	EAnimMode AnimMode = EAnimMode::Idle;
	float AnimTime = 0.f;
	int32 TransitionState = 0;      // 转换动画属于哪个状态的文件夹（S<n>.Split = (n+1)-to-n）
	bool bTransitionReverse = false; // 回收时倒放
	FString AppliedClipKey;
	/** 开始一段转换动画，返回时长（秒）；没有这段动画时返回 0 */
	float StartTransition(int32 State, bool bReverse);
	void SetAnimMode(EAnimMode Mode);
	void TickAnimation(float DeltaSeconds);
	void TickGreyboxVisual();
	void UpdateVisualHover(float DeltaSeconds);
	float VisualHover = 0.f;
	void ShowFrame(const struct FClayAnimClip& Clip, int32 Frame, bool bFlip);
	void UpdateVertical(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Sprite;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> RangeSprite;

	TArray<TWeakObjectPtr<AClayPiece>> Pieces;
	int32 BodyMax = 5;
	int32 CoreSplits = 0;
	bool bHasTemp = false;
	int32 TempLeft = 0;
	int32 AppliedBody = -1;
	float KickCooldown = 0.f;
	float TransformTimer = 0.f;
	float Time = 0.f;
	float SquashTime = 0.f;
	bool bFacingLeft = false;
	bool bInFlow = false;
	bool bInWater = false; // 有水位线的关卡：进了水（出水只能走管道）
};
