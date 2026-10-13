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
	/** 换形状时播一次「球变成该形状」的变形动画 */
	void SetShape(EClayShape NewShape);
	AClayPiece::FPlacementTest Evaluate(const FVector2D& Pos, float Angle, const TArray<const AActor*>& Ignore);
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
	void StartMorph();
	void StopMorph();

	EClayShape Shape = EClayShape::Count;
	EState State = EState::Yellow;
	FString AppliedArtKey;
	/** 变形动画已播放的时间；< 0 表示没在播 */
	float MorphTime = -1.f;
	int32 MorphFrames = 0;
	float MorphFps = 24.f;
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
	/** 暂停目录的页面（决策 U12、U13） */
	enum class EMenuPage : uint8 { Closed, Menu, Settings, ConfirmRestart, ConfirmQuit };
	/** 设置窗口的 9 行 */
	static constexpr int32 NumSettingsRows = 9;
	static constexpr int32 NumSliders = 5;

	AClayPlayerController();

	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;

	// ---- 给 HUD ----
	EMode GetMode() const { return Mode; }
	bool IsPlacing() const { return Mode == EMode::Dragging; }
	int32 GetWheelSlot() const { return WheelSlot; }
	EClayShape GetSelectedShape() const { return AClaySplitWheel::SlotShape(WheelSlot); }
	AClayPreview::EState GetPreviewState() const;
	bool GetMouseWorld(FVector2D& Out) const;

	bool IsMenuOpen() const { return MenuPage != EMenuPage::Closed; }
	EMenuPage GetMenuPage() const { return MenuPage; }
	/** 当前页面里选中的项：目录 0～2；确认框 0 确认 / 1 取消；设置 0～8（见 NumSettingsRows） */
	int32 GetMenuIndex() const { return MenuIndex; }
	/**
	 * HUD 每帧把可点的区域（屏幕坐标）告诉控制器：
	 * item_<n>（当前页面的第 n 项）、sliderfill_<n>（滑条可拖动的范围）、qualityL / qualityR、radioYes / radioNo、completeOk
	 */
	void SetUIRects(TMap<FName, FBox2D>&& Rects) { UIRects = MoveTemp(Rects); }
	/** HUD 每帧把顶部栏「菜单」按钮的屏幕矩形告诉控制器 */
	void SetMenuButtonRect(const FBox2D& Rect) { MenuButtonRect = Rect; }

	// ---- 自动测试用 ----
	/** Slot < 0 表示退出分裂状态 */
	void DebugEnterSplit(int32 Slot);
	void DebugSetMenu(bool bOpen);
	void DebugSetMenuPage(EMenuPage Page, int32 Index = 0);
	/** 在指定位置显示放置预览（截图用） */
	void DebugShowPreview(const FVector2D& Pos, EClayShape Shape);

private:
	void TickMenu(float DeltaTime);
	void TickComplete();
	void ActivateMenuItem(int32 Index);
	void SetMenuOpen(bool bOpen);
	void SetMenuPage(EMenuPage Page, int32 Index);
	int32 MenuItemCount() const;
	/** 设置窗口：左右键 / 点箭头调整当前行 */
	void AdjustSetting(int32 Row, int32 Dir);
	bool MouseIn(const FName& Name, FVector2D* OutMouse = nullptr) const;

	void EnterSplit(AClayPlayer* ClayPawn);
	void ExitSplit();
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

	EMenuPage MenuPage = EMenuPage::Closed;
	int32 MenuIndex = 0;
	int32 DragSlider = INDEX_NONE;
	TMap<FName, FBox2D> UIRects;
	FBox2D MenuButtonRect = FBox2D(ForceInit);

	bool ClickedMenuButton() const;
};
