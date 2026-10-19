// 音效 / 背景音乐（决策 A1～A6）：音效师给的 wav 由 Tools/prepare_audio.py 转好、Tools/import_audio.py 导入，
// 清单 Content/Greybox/SoundManifest.json：key（如 "Clay.Recall"）→ SoundWave 资源、是否循环、音量。
// 音量 = 系统设置的总音量 × 音效（或背景音乐）音量 × 清单里的 volume × 调用时给的 Volume。
// -nosound（自动测试）时没有音频设备，什么也不做。
#pragma once

#include "CoreMinimal.h"

class UObject;
class UAudioComponent;

namespace ClayAudio
{
	/** 清单里有这个 key、资源也加载得到 */
	bool Has(const TCHAR* Key);
	/** 播一次。同一个 key 两次之间至少隔 MinGap 秒（连着触发的碰撞、落地不叠成一片） */
	void Play(const UObject* WorldContext, const TCHAR* Key, float Volume = 1.f, float Pitch = 1.f, float MinGap = 0.05f);

	/**
	 * 循环音（脚步、水流、磁带转动）：Loop 指向调用方保存的组件。bOn 时没在放就开始（淡入），
	 * 不是 bOn 时淡出停下。每帧调用也没关系（放着的时候按 Volume 更新音量，可以做远近）。WorldContext 是物件时组件挂在它身上，物件销毁时一起停。
	 * bMusic：按背景音乐的音量算（播放器里放的抒情歌），否则按音效。
	 */
	void SetLoop(const UObject* WorldContext, TWeakObjectPtr<UAudioComponent>& Loop, const TCHAR* Key, bool bOn, float Volume = 1.f, bool bMusic = false);

	/** 背景音乐：换关时调用；Key 为空 = 停掉。同一首在放就不重新开始 */
	void PlayMusic(const UObject* WorldContext, const TCHAR* Key);
	/** 设置里改了音量：正在放的背景音乐跟着变 */
	void ApplyVolumes();
}
