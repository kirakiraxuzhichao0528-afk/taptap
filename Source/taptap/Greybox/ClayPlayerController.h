// 2D 关卡灰盒：键鼠操作（按「2d操作」教学图）。
//  A/D ←/→ 移动    空格/W 跳跃（漂浮时为蹬水）
//  Shift：进入 / 退出分裂状态，角色旁出现轮盘（长条 / 方块 / 三角 / × 取消）
//  分裂状态下：右键切换轮盘选项；左键按住拖动预览，松开放置（放置后自动退出）；滚轮旋转长条/三角
//  普通状态下：左键点击范围内的粘土回收      R：高亮回收范围与可回收粘土
//  Esc：暂停菜单（继续 / 重新开始 / 返回卧室 / 设置 / 退出）
//  F1 名称标签   F2 切换关卡1 / 关卡2（调试）   F5 重置关卡（重新读取 JSON）   F9 导出程序素材 PNG
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Actor.h"
#include "Greybox/ClayTuning.h"
#include "Greybox/ClayPiece.h"
#include "Greybox/GreyboxPauseMenu.h"
#include "ClayPlayerController.generated.h"

class UProceduralMeshComponent;
class UFlatSpriteComponent;
class AClayPlayer;

/** 放置预览：一个只用于查询的碰撞探针 + 半透明虚影 + 下落箭头 */
UCLASS()
class TAPTAP_API AClayPreview : public AActor
{
	GENERATED_BODY()

public:
	enum class EState : uint8 { Green, Yellow, Red };

	AClayPreview();
	virtual void Tick(float DeltaSeconds) override;
	/** 换形状时播一次变形动画：从方块换到三角 / 长条播「方块变X」，其他情况播「球变成该形状」 */
	void SetShape(EClayShape NewShape);
	/** bSnapped：长条已经吸到两块平台的边角上（决策 T24），只要没被别的东西挡住就算贴住、粘住 */
	AClayPiece::FPlacementTest Evaluate(const FVector2D& Pos, float Angle, const TArray<const AActor*>& Ignore, bool bSnapped = false);
	/** 从隐藏变成显示时也播一次变形动画 */
	void Show(bool bVisible);
	EState GetState() const { return State; }

private:
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Probe;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Ghost;
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Arrow;
	/** 变形动画（播放时代替虚影）：图集来自 Tools/prepare_morph.py */
	UPROPERTY()
	TObjectPtr<UFlatSpriteComponent> Morph;

	/** 用 UI 切图显示预览（黄 / 绿两套图，红色 = 黄图染红）；没有切图时返回 false，继续用灰盒虚影 */
	bool ApplyArt();
	/** From：换形状前的形状（Count = 从小球开始） */
	void StartMorph(EClayShape From = EClayShape::Count);
	void StopMorph();

	EClayShape Shape = EClayShape::Count;
	EState State = EState::Yellow;
	FString AppliedArtKey;
	/** 变形动画已播放的时间；< 0 表示没在播 */
	float MorphTime = -1.f;
	int32 MorphFrames = 0;
	float MorphFps = 24.f;
	/** 方块变长条：图里的方块是正的、最后的长条是斜的，旋转和中心从第一帧慢慢过渡到最后一帧 */
	bool bMorphTurn = false;
	float MorphRotFrom = 0.f;
	float MorphRotTo = 0.f;
	FVector2D MorphOffsetFrom = FVector2D::ZeroVector;
	FVector2D MorphOffsetTo = FVector2D::ZeroVector;
};

/** 分裂轮盘：角色右上方的一段弧形，4 格依次为 长条 / 方块 / 三角 / × */
UCLASS()
class TAPTAP_API AClaySplitWheel : public AActor
{
	GENERATED_BODY()

public:
	static constexpr int32 NumSlots = 4;
	static constexpr int32 CancelSlot = 3;

	AClaySplitWheel();
	virtual void BeginPlay() override;

	void Show(bool bVisible);
	void UpdateWheel(const FVector2D& Center, int32 Selected, float DeltaSeconds);

	/** 轮盘格子 → 形状（× 返回 Count） */
	static EClayShape SlotShape(int32 Slot);
	static int32 ShapeSlot(EClayShape Shape);

private:
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Cells;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> Icons;
	/** 美术图模式：每格「普通」「选中」各一张 */
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> ArtNormal;
	UPROPERTY()
	TArray<TObjectPtr<UFlatSpriteComponent>> ArtSelected;
	bool bArtMode = false;

	float Appear = 0.f;
	bool bVisible = false;
};

UCLASS()
class TAPTAP_API AClayPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	enum class EMode : uint8 { Normal, Split, Dragging };
	/** 暂停目录的页面（决策 U12、U13）；暂停菜单和陀螺关共用 FGreyboxPauseMenu（决策 G31） */
	using EMenuPage = FGreyboxPauseMenu::EPage;
	static constexpr int32 NumSettingsRows = FGreyboxPauseMenu::NumSettingsRows;
	static constexpr int32 NumSliders = FGreyboxPauseMenu::NumSliders;

	AClayPlayerController();
	/** 自动测试：长条搭桥吸附（决策 T24），吸上了返回 true 并改写 Pos / Angle */
	static bool DebugSnapBar(const UWorld* World, FVector2D& Pos, float& Angle);

	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;

	// ---- 给 HUD ----
	EMode GetMode() const { return Mode; }
	bool IsPlacing() const { return Mode == EMode::Dragging; }
	int32 GetWheelSlot() const { return WheelSlot; }
	EClayShape GetSelectedShape() const { return AClaySplitWheel::SlotShape(WheelSlot); }
	AClayPreview::EState GetPreviewState() const;
	bool GetMouseWorld(FVector2D& Out) const;

	bool IsMenuOpen() const { return PauseMenu.IsOpen(); }
	EMenuPage GetMenuPage() const { return PauseMenu.GetPage(); }
	/** 当前页面里选中的项：目录 0～2；确认框 0 确认 / 1 取消；设置 0～8（见 NumSettingsRows） */
	int32 GetMenuIndex() const { return PauseMenu.GetIndex(); }
	const FGreyboxPauseMenu& GetPauseMenu() const { return PauseMenu; }
	/**
	 * HUD 每帧把可点的区域（屏幕坐标）告诉控制器：
	 * item_<n>（当前页面的第 n 项）、sliderfill_<n>（滑条可拖动的范围）、qualityL / qualityR、radioYes / radioNo、completeOk
	 */
	void SetUIRects(TMap<FName, FBox2D>&& Rects) { PauseMenu.SetUIRects(MoveTemp(Rects)); }
	/** HUD 每帧把顶部栏「菜单」按钮的屏幕矩形告诉控制器 */
	void SetMenuButtonRect(const FBox2D& Rect) { PauseMenu.SetMenuButtonRect(Rect); }

	// ---- 自动测试用 ----
	/** Slot < 0 表示退出分裂状态 */
	void DebugEnterSplit(int32 Slot);
	void DebugSetMenu(bool bOpen);
	void DebugSetMenuPage(EMenuPage Page, int32 Index = 0);
	/** 在指定位置显示放置预览（截图用） */
	void DebugShowPreview(const FVector2D& Pos, EClayShape Shape);

private:
	void TickComplete();
	void SetMenuOpen(bool bOpen);
	/** 暂停菜单的回调：重来 / 返回卧室 / 刷新画面设置交给 GameMode */
	FGreyboxPauseMenu::FHooks MenuHooks();
	bool MouseIn(const FName& Name, FVector2D* OutMouse = nullptr) const;

	void EnterSplit(AClayPlayer* ClayPawn);
	void ExitSplit();
	/** 玩家主动取消分裂（Shift、点 ×）：播「取消分裂」再退出 */
	void CancelSplit();
	void TickSplit(AClayPlayer* ClayPawn, bool bHasMouse, const FVector2D& Mouse);
	void UpdateHighlights(AClayPlayer* ClayPawn, AClayPiece* Hovered);

	UPROPERTY(Transient)
	TObjectPtr<AClayPreview> Preview;
	UPROPERTY(Transient)
	TObjectPtr<AClaySplitWheel> Wheel;

	EMode Mode = EMode::Normal;
	int32 WheelSlot = 1; // 默认方块
	float Angles[(int32)EClayShape::Count] = { 0.f, 0.f, 0.f };
	float RangeHintTimer = 0.f;

	FGreyboxPauseMenu PauseMenu;

	bool ClickedMenuButton() const;
};
