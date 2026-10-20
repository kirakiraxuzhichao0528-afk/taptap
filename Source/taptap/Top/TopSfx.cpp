#include "Top/TopSfx.h"
#include "Greybox/ClaySettings.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"
#include "AudioDevice.h"
#include "Misc/FileHelper.h"
#include "Greybox/ClayAudio.h"

namespace
{
	constexpr int32 Rate = 22050;

	/** 一段声音的合成器：往 Buf 里叠加各种成分，最后转 16 位 */
	struct FSynth
	{
		TArray<float> Buf;
		explicit FSynth(float Seconds) { Buf.SetNumZeroed(FMath::CeilToInt(Seconds * Rate)); }
		int32 Num() const { return Buf.Num(); }
		static float T(int32 i) { return (float)i / Rate; }

		/** 正弦（频率从 F0 指数滑到 F1），包络 = 起音 Attack 秒 + 指数衰减 Decay（每秒） */
		void Tone(float Start, float Dur, float F0, float F1, float Amp, float Decay, float Attack = 0.004f, float Harm3 = 0.f)
		{
			float Phase = 0.f;
			const int32 I0 = FMath::Max(0, (int32)(Start * Rate)), I1 = FMath::Min(Num(), (int32)((Start + Dur) * Rate));
			for (int32 i = I0; i < I1; ++i)
			{
				const float Tl = T(i) - Start;
				const float F = F0 * FMath::Pow(F1 / F0, Tl / Dur);
				Phase += 2.f * PI * F / Rate;
				const float Env = FMath::Min(1.f, Tl / Attack) * FMath::Exp(-Tl * Decay);
				Buf[i] += (FMath::Sin(Phase) + Harm3 * FMath::Sin(Phase * 3.f)) * Amp * Env;
			}
		}
		/** 噪声：一阶低通（截止从 C0 滑到 C1，Hz），包络同上；Rise > 0 时先渐强 Rise 秒 */
		void Noise(float Start, float Dur, float C0, float C1, float Amp, float Decay, float Rise = 0.002f, uint32 Seed = 7)
		{
			FRandomStream Rng(Seed);
			float Lp = 0.f;
			const int32 I0 = FMath::Max(0, (int32)(Start * Rate)), I1 = FMath::Min(Num(), (int32)((Start + Dur) * Rate));
			for (int32 i = I0; i < I1; ++i)
			{
				const float Tl = T(i) - Start;
				const float Cut = C0 * FMath::Pow(C1 / C0, Tl / Dur);
				const float A = 1.f - FMath::Exp(-2.f * PI * Cut / Rate);
				Lp += (Rng.FRandRange(-1.f, 1.f) - Lp) * A;
				const float Env = FMath::Min(1.f, Tl / Rise) * FMath::Exp(-Tl * Decay) * FMath::Min(1.f, (Dur - Tl) / 0.01f);
				Buf[i] += Lp * Amp * Env;
			}
		}
		/** 金属撞击：几个不成整数倍的泛音一起衰减 */
		void Metal(float Start, float Dur, float Base, float Amp, float Decay)
		{
			const float Ratios[5] = { 1.f, 1.59f, 2.14f, 2.83f, 3.71f };
			const float Amps[5] = { 1.f, 0.7f, 0.5f, 0.35f, 0.2f };
			for (int32 k = 0; k < 5; ++k)
			{
				Tone(Start, Dur, Base * Ratios[k], Base * Ratios[k] * 0.995f, Amp * Amps[k], Decay * (1.f + k * 0.35f), 0.001f);
			}
		}
		/** 一个音符（基音 + 一点三次泛音，像小号角） */
		void Note(float Start, float Dur, float Freq, float Amp)
		{
			Tone(Start, Dur, Freq, Freq, Amp, 3.f / Dur, 0.01f, 0.25f);
		}
		TArray<uint8> ToPcm(float Gain) const
		{
			TArray<uint8> Pcm;
			Pcm.SetNumUninitialized(Num() * 2);
			int16* Out = reinterpret_cast<int16*>(Pcm.GetData());
			for (int32 i = 0; i < Num(); ++i)
			{
				// 软削波，叠加多了也不会爆音
				const float S = FMath::Tanh(Buf[i] * Gain);
				Out[i] = (int16)FMath::Clamp(S * 32000.f, -32767.f, 32767.f);
			}
			return Pcm;
		}
	};

	float Midi(float Note) { return 440.f * FMath::Pow(2.f, (Note - 69.f) / 12.f); }

	TArray<uint8> Make(TopSfx::ESound S)
	{
		using E = TopSfx::ESound;
		switch (S)
		{
		case E::HitLight:
		{
			FSynth X(0.18f);
			X.Metal(0.f, 0.18f, 1250.f, 0.35f, 28.f);
			X.Noise(0.f, 0.03f, 6000.f, 2000.f, 0.5f, 90.f);
			return X.ToPcm(1.2f);
		}
		case E::HitHeavy:
		{
			FSynth X(0.35f);
			X.Metal(0.f, 0.35f, 900.f, 0.45f, 14.f);
			X.Metal(0.f, 0.25f, 1700.f, 0.25f, 22.f);
			X.Tone(0.f, 0.2f, 160.f, 70.f, 0.6f, 18.f);
			X.Noise(0.f, 0.05f, 7000.f, 2500.f, 0.6f, 60.f);
			return X.ToPcm(1.3f);
		}
		case E::HitTaken:
		{
			FSynth X(0.4f);
			X.Tone(0.f, 0.35f, 120.f, 48.f, 0.9f, 11.f);
			X.Metal(0.f, 0.3f, 420.f, 0.35f, 13.f);
			X.Noise(0.f, 0.08f, 2500.f, 400.f, 0.6f, 35.f);
			return X.ToPcm(1.3f);
		}
		case E::Wall:
		{
			FSynth X(0.2f);
			X.Tone(0.f, 0.18f, 150.f, 70.f, 0.8f, 20.f);
			X.Noise(0.f, 0.06f, 1500.f, 300.f, 0.5f, 45.f);
			return X.ToPcm(1.1f);
		}
		case E::Topple:
		{
			FSynth X(0.3f);
			X.Tone(0.f, 0.25f, 700.f, 180.f, 0.6f, 10.f, 0.003f, 0.2f);
			X.Noise(0.f, 0.05f, 3000.f, 1000.f, 0.3f, 60.f);
			return X.ToPcm(1.f);
		}
		case E::Dash:
		{
			FSynth X(0.32f);
			X.Noise(0.f, 0.32f, 600.f, 3500.f, 1.1f, 6.f, 0.06f, 11);
			X.Tone(0.f, 0.25f, 220.f, 440.f, 0.15f, 8.f, 0.04f);
			return X.ToPcm(1.f);
		}
		case E::Shard:
		{
			FSynth X(0.12f);
			X.Tone(0.f, 0.12f, 2400.f, 2400.f, 0.5f, 35.f, 0.002f);
			X.Tone(0.f, 0.08f, 3600.f, 3600.f, 0.2f, 50.f, 0.002f);
			return X.ToPcm(1.f);
		}
		case E::LevelUp:
		{
			FSynth X(0.7f);
			const float Notes[4] = { 72.f, 76.f, 79.f, 84.f };
			for (int32 k = 0; k < 4; ++k)
			{
				X.Note(k * 0.08f, k == 3 ? 0.5f : 0.2f, Midi(Notes[k]), 0.4f);
			}
			return X.ToPcm(1.f);
		}
		case E::CardPick:
		{
			FSynth X(0.25f);
			X.Note(0.f, 0.12f, Midi(81.f), 0.4f);
			X.Note(0.06f, 0.18f, Midi(88.f), 0.4f);
			X.Noise(0.f, 0.02f, 8000.f, 4000.f, 0.25f, 120.f);
			return X.ToPcm(1.f);
		}
		case E::Star5:
		{
			FSynth X(1.1f);
			const float Chord[4] = { 72.f, 76.f, 79.f, 83.f };
			for (int32 k = 0; k < 4; ++k)
			{
				X.Note(k * 0.05f, 1.f, Midi(Chord[k]), 0.3f);
				X.Tone(k * 0.05f + 0.1f, 0.8f, Midi(Chord[k] + 24.f), Midi(Chord[k] + 24.f), 0.08f, 4.f, 0.05f);
			}
			return X.ToPcm(1.f);
		}
		case E::BossAppear:
		{
			FSynth X(1.6f);
			X.Tone(0.f, 1.6f, 55.f, 50.f, 0.9f, 1.2f, 0.4f, 0.3f);
			X.Tone(0.f, 1.6f, 82.f, 78.f, 0.5f, 1.4f, 0.5f);
			X.Noise(0.f, 1.5f, 200.f, 120.f, 1.2f, 1.f, 0.3f, 23);
			X.Metal(0.35f, 1.f, 180.f, 0.25f, 3.f);
			return X.ToPcm(1.2f);
		}
		case E::DuelStart:
		{
			FSynth X(1.f);
			X.Metal(0.f, 1.f, 260.f, 0.6f, 4.f);
			X.Metal(0.f, 0.6f, 610.f, 0.3f, 7.f);
			X.Tone(0.f, 0.4f, 100.f, 40.f, 0.8f, 8.f);
			X.Noise(0.f, 0.1f, 6000.f, 1500.f, 0.7f, 30.f);
			return X.ToPcm(1.3f);
		}
		case E::Grind:
		{
			FSynth X(0.24f);
			X.Noise(0.f, 0.24f, 2600.f, 1800.f, 0.7f, 2.f, 0.02f, 31);
			X.Tone(0.f, 0.24f, 95.f, 105.f, 0.2f, 2.f, 0.02f, 0.6f);
			X.Metal(0.f, 0.2f, 1900.f, 0.08f, 12.f);
			return X.ToPcm(1.f);
		}
		case E::Mash:
		{
			FSynth X(0.06f);
			X.Noise(0.f, 0.05f, 9000.f, 3000.f, 0.6f, 80.f, 0.001f, 41);
			X.Tone(0.f, 0.05f, 1600.f, 1100.f, 0.25f, 70.f, 0.001f);
			return X.ToPcm(1.f);
		}
		case E::Win:
		{
			FSynth X(1.4f);
			const float Notes[4] = { 67.f, 72.f, 76.f, 79.f };
			for (int32 k = 0; k < 3; ++k)
			{
				X.Note(k * 0.14f, 0.2f, Midi(Notes[k]), 0.4f);
			}
			X.Note(0.42f, 0.95f, Midi(84.f), 0.45f);
			X.Note(0.42f, 0.95f, Midi(79.f), 0.3f);
			X.Note(0.42f, 0.95f, Midi(76.f), 0.25f);
			return X.ToPcm(1.f);
		}
		case E::Lose:
		{
			FSynth X(1.3f);
			const float Notes[3] = { 67.f, 63.f, 60.f };
			for (int32 k = 0; k < 3; ++k)
			{
				X.Note(k * 0.25f, k == 2 ? 0.8f : 0.3f, Midi(Notes[k]), 0.4f);
				X.Note(k * 0.25f, k == 2 ? 0.8f : 0.3f, Midi(Notes[k]) * 1.006f, 0.2f);
			}
			return X.ToPcm(1.f);
		}
		default:
			return {};
		}
	}

	/** 同一种声音的最短间隔（秒），免得一帧撞好几下时叠成噪音 */
	float MinGap(TopSfx::ESound S)
	{
		using E = TopSfx::ESound;
		switch (S)
		{
		case E::Shard: return 0.035f;
		case E::HitLight: case E::HitHeavy: case E::HitTaken: case E::Wall: return 0.06f;
		case E::Mash: return 0.03f;
		default: return 0.1f;
		}
	}
}

int32 TopSfx::ExportAll(const FString& Dir)
{
	static const TCHAR* Names[(int32)ESound::Count] = { TEXT("HitLight"), TEXT("HitHeavy"), TEXT("HitTaken"), TEXT("Wall"), TEXT("Topple"), TEXT("Dash"),
		TEXT("Shard"), TEXT("LevelUp"), TEXT("CardPick"), TEXT("Star5"), TEXT("BossAppear"), TEXT("DuelStart"), TEXT("Grind"), TEXT("Mash"), TEXT("Win"), TEXT("Lose") };
	int32 Count = 0;
	for (int32 k = 0; k < (int32)ESound::Count; ++k)
	{
		const TArray<uint8> Pcm = Make((ESound)k);
		TArray<uint8> Wav;
		auto U32 = [&Wav](uint32 V) { Wav.Append(reinterpret_cast<const uint8*>(&V), 4); };
		auto U16 = [&Wav](uint16 V) { Wav.Append(reinterpret_cast<const uint8*>(&V), 2); };
		auto Tag = [&Wav](const char* S) { Wav.Append(reinterpret_cast<const uint8*>(S), 4); };
		Tag("RIFF"); U32(36 + Pcm.Num()); Tag("WAVE");
		Tag("fmt "); U32(16); U16(1); U16(1); U32(Rate); U32(Rate * 2); U16(2); U16(16);
		Tag("data"); U32(Pcm.Num()); Wav.Append(Pcm);
		if (FFileHelper::SaveArrayToFile(Wav, *(Dir / FString::Printf(TEXT("%02d_%s.wav"), k, Names[k]))))
		{
			++Count;
		}
	}
	return Count;
}

namespace
{
	/** 音效师给了文件的换成文件（决策 A2），其余还是程序合成 */
	const TCHAR* FileKey(TopSfx::ESound Sound)
	{
		using E = TopSfx::ESound;
		switch (Sound)
		{
		case E::HitLight:
		case E::HitHeavy: return TEXT("Top.HitSmall");
		case E::HitTaken: return TEXT("Top.HitBig");
		case E::Wall: return TEXT("Top.Edge");
		case E::Dash: return TEXT("Top.Dash");
		case E::LevelUp: return TEXT("Top.CardPopup");
		case E::CardPick: return TEXT("Top.CardPick");
		case E::Lose: return TEXT("Top.Death");
		default: return nullptr;
		}
	}
}

void TopSfx::Play(const UObject* WorldContext, ESound Sound, float Volume, float Pitch)
{
	if (const TCHAR* Key = FileKey(Sound))
	{
		if (ClayAudio::Has(Key))
		{
			ClayAudio::Play(WorldContext, Key, Sound == ESound::HitHeavy ? 1.f : Volume, Pitch, MinGap(Sound));
			return;
		}
	}
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || !World->GetAudioDeviceRaw() || Sound >= ESound::Count)
	{
		return;
	}
	const FClaySettings& Settings = FClaySettings::Get();
	const float Gain = FMath::Clamp(Volume, 0.f, 1.f) * Settings.MasterVolume * Settings.SfxVolume;
	if (Gain <= 0.01f)
	{
		return;
	}
	static double LastTime[(int32)ESound::Count] = {};
	const double Now = World->GetRealTimeSeconds();
	double& Last = LastTime[(int32)Sound];
	if (Now >= Last && Now - Last < MinGap(Sound))
	{
		return;
	}
	Last = Now;

	static TArray<uint8> Cache[(int32)ESound::Count];
	TArray<uint8>& Pcm = Cache[(int32)Sound];
	if (Pcm.Num() == 0)
	{
		Pcm = Make(Sound);
		if (Pcm.Num() == 0)
		{
			return;
		}
	}
	USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>();
	Wave->SetSampleRate(Rate);
	Wave->NumChannels = 1;
	Wave->Duration = (float)Pcm.Num() / 2 / Rate;
	Wave->SoundGroup = SOUNDGROUP_Default;
	Wave->bLooping = false;
	Wave->QueueAudio(Pcm.GetData(), Pcm.Num());
	UGameplayStatics::PlaySound2D(World, Wave, Gain * 0.8f, Pitch);
}
