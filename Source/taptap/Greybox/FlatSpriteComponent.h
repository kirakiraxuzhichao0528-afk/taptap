// 2D 关卡灰盒：一张贴在 XZ 平面上的图片（程序生成的双面四边形 + Paper2D 半透明无光照材质）。
// 以后换正式美术时，把它替换成 Spine 骨骼组件或 PaperSprite 即可，逻辑不受影响。
#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "Greybox/GreyboxArt.h"
#include "FlatSpriteComponent.generated.h"

class UMaterialInstanceDynamic;
class UTexture2D;

/** 图片和后面画面的混合方式（美术稿里的图层混合模式）：正片叠底 / 叠加都是 Modulate 材质（后面的画面 × 颜色），
 *  叠加按「暗部 = 2 × 背景 × 颜色」近似。三种材质都在标准半透明通道（Before DOF），按排序一层层叠 */
enum class EClayBlend : uint8 { Normal, Multiply, Overlay };

UCLASS(ClassGroup = (Greybox), meta = (BlueprintSpawnableComponent))
class TAPTAP_API UFlatSpriteComponent : public UProceduralMeshComponent
{
	GENERATED_BODY()

public:
	UFlatSpriteComponent(const FObjectInitializer& ObjectInitializer);

	/** 设置图片；Size 为空时使用素材自带尺寸 */
	void SetArt(const FGreyArt& Art, FVector2D OverrideSize = FVector2D::ZeroVector);
	void SetSize(FVector2D NewSize);
	void SetTint(const FLinearColor& NewTint);
	void SetOpacity(float Opacity);
	void SetFlipX(bool bFlip);
	void SetLayer(int32 SortPriority, float DepthOffset = 0.f);
	/** 混合方式（默认普通）；可以在 SetArt 前后调用 */
	void SetBlend(EClayBlend NewBlend);
	/** 只显示图片的一部分（UV 0~1，左上为原点），用于播放图集里的某一帧 */
	void SetUVRect(const FVector2D& InMin, const FVector2D& InMax);

	FVector2D GetSize() const { return Size; }
	/** 图片原点（0~1，左下为 0,0） */
	FVector2D GetPivot() const { return Pivot; }
	/** 把图片的底边中心摆到父组件局部坐标 (X, BottomZ)，深度 Y */
	void PlaceBottom(float X, float BottomZ, float Y = 0.f);
	const FLinearColor& GetTint() const { return Tint; }

private:
	void RebuildQuad();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Texture;

	EClayBlend Blend = EClayBlend::Normal;

	FVector2D Size = FVector2D(100.0, 100.0);
	FVector2D Pivot = FVector2D(0.5, 0.5);
	FLinearColor Tint = FLinearColor::White;
	FVector2D UVMin = FVector2D(0.0, 0.0);
	FVector2D UVMax = FVector2D(1.0, 1.0);
	bool bFlipX = false;
	bool bHasMesh = false;
};
