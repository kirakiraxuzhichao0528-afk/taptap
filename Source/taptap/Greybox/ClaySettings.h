// 2D 关卡：系统设置（暂停目录 →「系统设置」，决策 U13）。
// 音量、亮度存在用户配置（Saved/Config/<平台>/GameUserSettings.ini 的 [ClaySettings] 段）；
// 画质、全屏交给引擎的 UGameUserSettings（引擎启动时会自己读回来）。
#pragma once

#include "CoreMinimal.h"

struct FClaySettings
{
	// 0～1。音效按「总音量 × 音效」、背景音乐按「总音量 × 背景音乐」播放（ClayAudio，决策 A6）；互动物品音量还没有声音可接
	float MasterVolume = 1.f;
	float MusicVolume = 1.f;
	float SfxVolume = 1.f;
	float InteractVolume = 1.f;
	/** 0～1，0.5 = 正常；换算成曝光补偿 -1～+1 EV */
	float Brightness = 0.5f;

	static FClaySettings& Get();
	void Load();
	void Save() const;
	/** 恢复默认：音量全满、亮度正常、画质中、窗口模式 */
	void ResetToDefaults();

	/** 0～4：总音量、背景音乐、音效、互动物品音量、亮度（设置窗口里的 5 根滑条） */
	float GetSlider(int32 Index) const;
	void SetSlider(int32 Index, float Value);

	float BrightnessExposure() const { return (Brightness - 0.5f) * 2.f; }

	/** 画质：0 低、1 中、2 高（对应引擎画质等级 1 / 2 / 3） */
	static int32 GetQuality();
	static void SetQuality(int32 Quality);
	static const TCHAR* QualityName(int32 Quality);
	static bool IsFullscreen();
	static void SetFullscreen(bool bFullscreen);
};
