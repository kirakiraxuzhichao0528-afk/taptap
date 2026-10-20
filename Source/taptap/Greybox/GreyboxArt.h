// 2D 关卡灰盒：程序绘制的全部美术素材。
// FArtCanvas 是一个 CPU 侧的 SDF 光栅器（坐标单位 = 世界单位 uu，原点左下，Y 向上），
// UGreyboxArtSubsystem 负责把画好的图缓存成 UTexture2D，并可导出 PNG 给美术当尺寸参考。
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Greybox/ClayTuning.h"
#include "GreyboxArt.generated.h"

class UTexture2D;

class FArtCanvas
{
public:
	FArtCanvas(float InWidth, float InHeight, float InPixelsPerUnit);

	using FSdf = TFunctionRef<float(const FVector2f&)>;
	using FColorFn = TFunctionRef<FLinearColor(const FVector2f&)>;

	/** 用 SDF 填充纯色（抗锯齿） */
	void Fill(FSdf Sdf, const FLinearColor& Color);
	/** 用 SDF 填充，颜色由坐标决定（渐变、花纹） */
	void FillFn(FSdf Sdf, FColorFn ColorFn);
	/** 沿形状边界内侧描边 */
	void Stroke(FSdf Sdf, const FLinearColor& Color, float Width);
	/** 填充 + 描边 */
	void Shape(FSdf Sdf, const FLinearColor& FillColor, const FLinearColor& LineColor, float LineWidth);
	/** 逐像素自定义（返回带 alpha 的颜色，叠加在已有内容上） */
	void Paint(FColorFn PixelFn);

	TArray<FColor> ToColors() const;

	const float Width;
	const float Height;
	const float PPU;
	int32 PixelsX = 1;
	int32 PixelsY = 1;

private:
	void Blend(int32 Index, const FLinearColor& Color, float Coverage);
	FVector2f PixelCenter(int32 X, int32 Y) const;
	TArray<FLinearColor> Pixels; // 存储 sRGB 数值 + 直通 alpha
};

/** SDF 基本形状（距离 <0 表示在内部） */
namespace ArtSdf
{
	float Circle(const FVector2f& P, const FVector2f& C, float R);
	float Box(const FVector2f& P, const FVector2f& C, const FVector2f& Half, float Round = 0.f);
	float Segment(const FVector2f& P, const FVector2f& A, const FVector2f& B, float R);
	float Polygon(const FVector2f& P, const TArray<FVector2f>& Verts);
	float Ellipse(const FVector2f& P, const FVector2f& C, const FVector2f& Radii);
	float SmoothMin(float A, float B, float K);
	TArray<FVector2f> StarPoints(const FVector2f& C, float ROuter, float RInner, int32 Points, float RotDeg = 90.f);
}

/** 一张画好的素材：贴图 + 它在世界里的尺寸（uu） */
struct FGreyArt
{
	UTexture2D* Texture = nullptr;
	FVector2D Size = FVector2D::ZeroVector;
	/** 素材的原点在贴图中的位置（0~1，左下为 0,0） */
	FVector2D Pivot = FVector2D(0.5, 0.5);
};

UCLASS()
class TAPTAP_API UGreyboxArtSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UGreyboxArtSubsystem* Get(const UObject* WorldContext);

	/** 按 Key 缓存：第一次调用时执行 Painter 绘制 */
	UTexture2D* GetOrPaint(const FString& Key, float Width, float Height, float PPU, TFunctionRef<void(FArtCanvas&)> Painter);

	/** 把已生成的全部素材导出为 PNG，返回导出数量 */
	int32 ExportAll(const FString& Directory) const;

	/**
	 * 按资源清单（Content/Art/ArtManifest.json）的 key 取美术贴图。
	 * 清单里没有这一项、或贴图资源还没导入时，返回的 Texture 为空，调用方应改用灰盒图。
	 */
	FGreyArt FindArt(const FString& Key);
	/** 重新读取资源清单（F5 重置关卡时调用） */
	void ReloadManifest();

private:
	struct FManifestEntry
	{
		FString Asset;
		FVector2D Pivot = FVector2D(0.5, 0.5);
		FVector2D Size = FVector2D::ZeroVector;
	};
	TMap<FString, FManifestEntry> Manifest;
	bool bManifestLoaded = false;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> LoadedArt;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTexture2D>> Textures;

	struct FPixels
	{
		int32 W = 0;
		int32 H = 0;
		TArray<FColor> Data;
	};
	TMap<FString, FPixels> PixelCache;
};

/** 关卡用到的每一样素材 */
namespace GreyArt
{
	/** 美术图（来自资源清单）；没有时返回 Fallback 的结果 */
	FGreyArt FromManifest(const UObject* Ctx, const FString& Key, TFunctionRef<FGreyArt()> Fallback);
	/** 美术图是否已导入 */
	bool HasManifestArt(const UObject* Ctx, const FString& Key);

	FGreyArt Background(const UObject* Ctx);
	/** 灰盒游戏机边框：整张画面大小，中间按可玩区镂空 */
	FGreyArt ConsoleFrame(const UObject* Ctx);
	FGreyArt Ground(const UObject* Ctx);
	FGreyArt Player(const UObject* Ctx);
	FGreyArt Clay(const UObject* Ctx, EClayShape Shape);
	FGreyArt ClayGhost(const UObject* Ctx, EClayShape Shape);
	FGreyArt ClayGlow(const UObject* Ctx, EClayShape Shape);
	FGreyArt ArrowDown(const UObject* Ctx);
	FGreyArt RangeRing(const UObject* Ctx, float Radius);
	FGreyArt PumpBase(const UObject* Ctx, float W, float H);
	FGreyArt PumpPad(const UObject* Ctx, float W);
	FGreyArt FlowBeam(const UObject* Ctx);
	FGreyArt FlowChevron(const UObject* Ctx);
	FGreyArt WaterBaby(const UObject* Ctx, float R);
	FGreyArt Star(const UObject* Ctx);
	FGreyArt Ring(const UObject* Ctx);
	FGreyArt Stick(const UObject* Ctx, float H);
	/** 珊瑚桩外圈的发光（第一次碰到时闪一下提示玩家）：原点在桩的底边中心；BallZ / BallR = 球形底座的中心高度和半径，Pad = 发光向外扩的距离 */
	FGreyArt StakeGlow(const UObject* Ctx, float H, float BallZ, float BallR, float Pad);
	FGreyArt Fish(const UObject* Ctx);
	FGreyArt Jelly(const UObject* Ctx);
	FGreyArt SeesawPlank(const UObject* Ctx, float Half);
	FGreyArt SeesawPivot(const UObject* Ctx, float H);
	/**
	 * 平台图怎么画（烟管鱼平台，决策 L23）：尺寸文件里有 <名>.ArtH / <名>.ArtTop（整张图高、图顶到能站的面）时，
	 * 图按碰撞宽度等比缩放，能站的面对齐碰撞顶面，鳍和尾巴伸出碰撞外。OutSize = 图的大小，OutCenterZ = 图中心相对碰撞中心的高度。
	 * 没有这两项时返回 false（照旧把图拉满碰撞框）
	 */
	bool PlatformArtLayout(const FString& Key, const FVector2D& BoxSize, FVector2D& OutSize, float& OutCenterZ);
	FGreyArt Platform(const UObject* Ctx, float W, float H);
	FGreyArt ExitDoor(const UObject* Ctx);
	FGreyArt Bubble(const UObject* Ctx);
	FGreyArt Droplet(const UObject* Ctx);
	/** 分裂轮盘的一格：圆环扇区，朝向正上方，原点在轮盘圆心 */
	FGreyArt WheelCell(const UObject* Ctx);
	FGreyArt IconCancel(const UObject* Ctx);

	/**
	 * 粘土的包围盒尺寸（碰撞朝向：长条横放、三角尖朝下）。
	 * 取自美术图（LevelArt_L1.json：方块 90x90、三角 100x86、长条竖图 12x145 横放为 145x12），没有时用灰盒尺寸。
	 */
	FVector2D ClaySize(EClayShape Shape);
	/** 粘土的碰撞轮廓（局部坐标，X 右 Y 上，原点为包围盒中心） */
	void ClayOutline(EClayShape Shape, TArray<FVector2D>& Out, float Inflate = 0.f);
	/** 三角尖端在局部坐标中的位置 */
	FVector2D TriangleTip();
	/**
	 * 粘土的美术图（L1.ClayBlock / L1.ClayTriangle / L1.ClayBar），没有时用灰盒图。
	 * OutRotation：贴图需要转的角度——美术里长条是竖着画的（转 90°）、三角尖朝上（转 180°）
	 */
	FGreyArt ClayArt(const UObject* Ctx, EClayShape Shape, float& OutRotation);

}
