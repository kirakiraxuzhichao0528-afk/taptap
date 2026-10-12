// 陀螺关：全部手感参数。默认值写在这里，Content/Greybox/Level3_Layout.json 的 "tuning" 可以覆盖（F5 热重载）。
// 单位：长度 = 1920x1080 画面中的像素（决策 T11），时间 = 秒，转速 = 0～MaxSpin 的点数。
#pragma once

#include "CoreMinimal.h"

class FJsonObject;

struct FTopTuning
{
	// ---- 场地 ----
	float ArenaWidth = 6000.f;
	float ArenaHeight = 4000.f;

	// ---- 体型与质量 ----
	/** 玩家 1 级时的半径 */
	float PlayerRadius = 40.f;
	/** 质量 = (半径 / PlayerRadius)^2：体型翻倍，质量变成 4 倍 */
	float MassExponent = 2.f;

	// ---- 移动（WASD） ----
	/** 推动的加速度 */
	float Accel = 1100.f;
	/** 速度阻尼（每秒）。最高速度约 = Accel / Damping；越小越滑、漂移越长 */
	float Damping = 1.5f;
	/** 输入方向和当前速度相反时，加速度乘这个数（掉头更跟手） */
	float ReverseBoost = 1.8f;

	// ---- 转速 ----
	float MaxSpin = 1000.f;
	/** 每秒自然掉多少转速 */
	float SpinDecay = 6.f;
	/** 转速低于这个比例时开始晃、推动变弱 */
	float LowSpinFrac = 0.3f;
	/** 转速最低时推动力剩多少 */
	float LowSpinAccelMul = 0.45f;

	// ---- 冲刺（空格） ----
	float DashSpeed = 950.f;
	float DashCost = 30.f;
	float DashCooldown = 0.7f;
	/** 冲刺持续时间：期间阻尼变小、撞击伤害提高 */
	float DashTime = 0.25f;
	float DashDamping = 0.4f;
	float DashDamageMul = 1.6f;

	// ---- 稳住（Shift） ----
	float BrakeDamping = 5.f;
	float BrakeAccelMul = 0.35f;
	/** 稳住时抗撞的质量倍数（被撞飞的距离变短） */
	float BrakeMassMul = 2.5f;
	/** 稳住时受到的撞击伤害倍数 */
	float BrakeDamageMul = 0.6f;
	/** 稳住时转速自然掉得更快 */
	float BrakeDecayMul = 2.f;

	// ---- 碰撞 ----
	/** 陀螺互撞的弹性（0～1） */
	float Restitution = 0.55f;
	/** 陀螺转起来互相排斥：碰撞时额外的分离速度（按双方转速比例） */
	float SpinRepel = 260.f;
	/** 同向旋转的陀螺在接触点摩擦，把彼此往侧面甩的速度 */
	float SpinKick = 180.f;
	/** 撞击伤害 = 接近速度 × HitDamage × 对方质量占比 × 2 */
	float HitDamage = 0.1f;
	/** 低于这个接近速度的轻碰不掉转速 */
	float HitMinSpeed = 120.f;
	float WallRestitution = 0.65f;
	float WallDamage = 0.02f;

	// ---- 倒下 ----
	/** 倒下动画时长 */
	float ToppleTime = 1.2f;
	/** 木桩陀螺倒下后多久复活 */
	float DummyRespawn = 3.f;
	/** 木桩陀螺被撞开后回原位的弹簧力度（每秒） */
	float DummyHomeSpring = 0.8f;

	// ---- 表现 ----
	/** 满转速时画面上的旋转角速度（度/秒） */
	float SpinVisualRate = 1500.f;
	/** 转速最低时的晃动幅度（半径的比例） */
	float WobbleAmount = 0.12f;
	float CamLookAhead = 0.3f;
	/** 镜头跟随速度（每秒） */
	float CamSmooth = 5.f;
	/** 镜头宽度（全屏 1920，决策 G14） */
	float CamWidth = 1920.f;
	/** 撞击震屏：接近速度 → 像素 */
	float ShakePerSpeed = 0.012f;
	float ShakeMax = 18.f;

	static FTopTuning& Get();
	void LoadFromJson(const TSharedPtr<FJsonObject>& Json);

	float MassForRadius(float Radius) const { return FMath::Pow(Radius / FMath::Max(PlayerRadius, 1.f), MassExponent); }
};
