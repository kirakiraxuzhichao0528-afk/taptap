// 陀螺关：全部手感参数。默认值写在这里，Content/Greybox/Level3_Layout.json 的 "tuning" 可以覆盖（F5 热重载）。
// 单位：长度 = 1920x1080 画面中的像素（决策 T11），时间 = 秒，转速 = 0～MaxSpin 的点数。
#pragma once

#include "CoreMinimal.h"

class FJsonObject;

struct FTopTuning
{
	// ---- 场地 ----
	/** 场地外框（镜头、刷怪的范围）；陀螺盘的中心在外框正中（G-7） */
	float ArenaWidth = 6000.f;
	float ArenaHeight = 4000.f;

	// ---- G-7 陀螺盘（决策 G35、G38～G40） ----
	/** 护栏半径（盆的直径 = 2 倍） */
	float StadiumRadius = 2200.f;
	/** 中心平台（几乎是平的）占半径的比例 */
	float StadiumFlat = 0.16f;
	/** 护栏边的坡度加速度（指向中心）；往里按 ((u − Flat) / (1 − Flat))^SlopeExp 变小 */
	float SlopeAccel = 450.f;
	float SlopeExp = 1.3f;
	/** 陀螺效应：坡度加速度里往下的部分 × (1 − GyroDown × k)，横向（沿等高线）的部分 = GyroSide × k；k = 轴尖抓地 × 转速比例 */
	float GyroDown = 0.6f;
	float GyroSide = 2.4f;
	/** 贴着护栏时沿护栏滚的加速度（× 转速比例 × 抓地）、每秒掉的转速 */
	float RailGrind = 520.f;
	float RailGrindDecay = 6.f;
	/** G-8 齿条：沿自己滚的方向擦过每秒回的转速 / 逆着擦每秒掉的转速（都按速度 500 算）、把陀螺往护栏贴的加速度 */
	float RackGain = 90.f;
	float RackLoss = 120.f;
	float RackHold = 120.f;
	/** 倾斜（弧度）：满转速时扶正的速度（每秒）、低转速时变大的速度、进动角速度（满转速时；转速越低越快） */
	float TiltStand = 6.f;
	float TiltGrow = 1.8f;
	float TiltPrecess = 1.3f;
	/** 倾斜时轴尖偏了，陀螺往一边走：加速度 = TiltWalk × 倾斜 × 抓地 */
	float TiltWalk = 1500.f;
	/** 被撞时歪多少：接近速度 × TiltHit（最多 TiltHitMax） */
	float TiltHit = 0.0011f;
	float TiltHitMax = 0.4f;
	/** 活着时最多歪多少；超过 TiltScrape 边缘擦地，每秒多掉 ScrapeDecay × (超出 / 0.2) */
	float TiltMax = 0.62f;
	float TiltScrape = 0.44f;
	float ScrapeDecay = 45.f;
	/** 坡上往下坡方向歪多少（画面用，弧度，护栏边最大） */
	float SlopeLean = 0.22f;
	/** 碎片顺坡往中间滑（× 坡度加速度） */
	float ShardSlide = 0.35f;
	/** 左右旋（决策 G39）：同向对撞的侧甩 / 伤害倍数，反向的侧甩 / 伤害倍数、偷转速比例 */
	float SameSpinKick = 1.3f;
	float SameSpinDamage = 1.15f;
	float OppoSpinKick = 0.2f;
	float OppoSpinDamage = 0.8f;
	float SpinSteal = 0.4f;
	/** 敌人左旋的概率（决策 G40） */
	float LeftSpinChance = 0.33f;
	/** 轴尖划痕留多久（秒） */
	float TrailTime = 1.2f;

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
	/** 玩家长大后镜头拉远：宽度 = CamWidth × (1 + CamZoomPerGrowth × (半径 / 1 级半径 − 1)) */
	float CamZoomPerGrowth = 0.3f;
	/** 撞击震屏：接近速度 → 像素 */
	float ShakePerSpeed = 0.012f;
	float ShakeMax = 18.f;

	// ---- G-2 成长（决策 G15～G17） ----
	int32 MaxLevel = 10;
	/** 每升一级半径变大多少（1 级半径的比例）：10 级约 2.5 倍 */
	float GrowthPerLevel = 0.167f;
	/** 撞比自己小的陀螺时，自己掉的转速再乘（对方半径 / 我的半径）^SizeDamageExp（最多 1） */
	float SizeDamageExp = 3.f;
	/** 升到 N+1 级需要 XpBase + XpPerLevel × N 经验 */
	float XpBase = 8.f;
	float XpPerLevel = 4.f;
	// 碎片
	float ShardBase = 3.f;
	float ShardPerMass = 2.f;
	float ShardMax = 20.f;
	/** 碎片在地上停留的时间、最后闪烁的时间 */
	float ShardLife = 20.f;
	float ShardBlink = 3.f;
	/** 拾取圈 = 玩家半径 + PickupRadius */
	float PickupRadius = 120.f;
	float ShardFlySpeed = 1100.f;
	/** 每颗碎片回多少转速 */
	float ShardSpin = 4.f;
	// 刷怪位置：离玩家 FoodMinDist～FoodMaxDist（乘镜头拉远倍数）
	float FoodMinDist = 900.f;
	float FoodMaxDist = 1600.f;
	/** 敌人 / 木桩的转速基数 = DummySpinPerMass ×（半径 / 玩家半径）²（小的一两下就倒） */
	float DummySpinPerMass = 300.f;

	// ---- G-2 配件效果 ----
	float BladeDamage = 25.f;
	float BladeSpeed = 900.f;
	float BladeLife = 0.8f;
	float BladeRadius = 14.f;
	/** 刃旋风：环绕飞刃离身体的距离、角速度（度/秒）、每片对同一只陀螺的伤害和间隔 */
	float OrbitPad = 45.f;
	float OrbitSpeed = 300.f;
	float OrbitDamage = 20.f;
	float OrbitHitInterval = 0.4f;
	/** 震荡：范围、推力 */
	float SawShockRadius = 200.f;
	float SawShockPush = 400.f;
	/** 磁环：把比自己小的陀螺拉过来的加速度（每星） */
	float MagnetPull = 250.f;
	/** 黑洞：每秒磨掉对方转速上限的比例 */
	float BlackHoleDrain = 0.15f;
	float BlackHoleRatio = 0.7f;
	/** 疾风：触发速度、尾迹存在时间、每秒掉转速 */
	float WindSpeed = 600.f;
	float WindLife = 0.7f;
	float WindDrain = 150.f;
	/** 护盾：低于这个伤害的轻碰不消耗护盾 */
	float ShieldMinDamage = 10.f;
	/** 连闪：第一次冲刺后多久内可以再冲一次 */
	float DoubleDashWindow = 0.6f;

	// ---- G-3 难度（决策 G21） ----
	/** 每多少秒升一档、最高几档 */
	float TierSeconds = 60.f;
	float MaxTier = 9.f;
	/** 场上敌人上限 = PopBase + PopPerTier × 档 */
	float PopBase = 16.f;
	float PopPerTier = 2.f;
	/** 每档：敌人转速 / 速度 / 弹幕型开火频率提高多少 */
	float SpinPerTier = 0.05f;
	float SpeedPerTier = 0.03f;
	float FirePerTier = 0.05f;
	/** 离玩家超过这么远的敌人回收重刷 */
	float DespawnDist = 3500.f;

	// ---- G-3 敌人行为（决策 G20） ----
	float WanderAccel = 600.f;
	/** 游走型：比玩家小时，玩家进入这个距离就逃 */
	float FleeRange = 500.f;
	float ChaserAccel = 750.f;
	float ChaseRange = 900.f;
	/** 追击型：进入这个距离开始蓄力，蓄力时间、冲刺速度、冷却 */
	float ChargeRange = 450.f;
	float WindUpTime = 0.5f;
	float ChargeSpeed = 900.f;
	float ChargeCooldown = 2.5f;
	float ShooterAccel = 500.f;
	/** 弹幕型：和玩家保持的距离范围、开火间隔 */
	float ShooterNear = 450.f;
	float ShooterFar = 700.f;
	float FireInterval = 2.2f;
	float BruteAccel = 300.f;

	// ---- G-3 敌人弹幕（决策 G23） ----
	/** 伤害 = EnemyBulletDamage × clamp((发射者半径 / 玩家半径)^SizeDamageExp, 0.05, 2.5) */
	float EnemyBulletDamage = 35.f;
	float EnemyBulletSpeed = 340.f;
	float EnemyBulletLife = 3.5f;
	/** 弹幕半径 = EnemyBulletRadius × 发射者体型比（发射者半径 / 玩家 1 级半径，最少 0.7） */
	float EnemyBulletRadius = 10.f;

	// ---- G-5 Boss（决策 G24） ----
	/** Boss 半径 = 出场时玩家半径 × BossRadiusMul；转速；咬合前最低剩多少比例 */
	float BossRadiusMul = 1.6f;
	float BossSpin = 1200.f;   // 10-17 降约 25%（决策 T28）；10-19 试玩「打不过」再减半（决策 T39）
	float BossMinSpinFrac = 0.25f;
	float BossSpawnDist = 1300.f;
	float BossAccel = 520.f;
	float BossWindUp = 0.7f;
	float BossChargeCooldown = 3.5f;
	float BossFireInterval = 3.f;

	// ---- G-5 咬合对拼（决策 G25、G26） ----
	/** 你每秒打 Boss = DuelPlayerAttack × 锯齿环倍数 */
	float DuelPlayerAttack = 100.f;
	/** Boss 每秒打你 = DuelBossAttack × 减伤 × 连打倍数 */
	float DuelBossAttack = 34.5f; // 10-19 减半（决策 T39）
	/** Boss 猛击：伤害、间隔 */
	float DuelSurge = 45.f;       // 10-19 减半（决策 T39）
	float DuelSurgeInterval = 4.f;
	/** 配件轮流发动的间隔 */
	float DuelBurstInterval = 2.f;
	/** 回转核：每星每秒回多少 */
	float DuelRegenPerStar = 8.f;
	/** 连打 QTE 的分量：Boss 伤害 × (1 + DuelMashRange) → × (1 − DuelMashRange) */
	float DuelMashRange = 0.15f;
	/** 镜头推近到多少倍宽、开头慢动作多久、几倍速 */
	float DuelZoom = 0.55f;
	float DuelIntroTime = 0.8f;
	float DuelIntroScale = 0.25f;

	static FTopTuning& Get();
	void LoadFromJson(const TSharedPtr<FJsonObject>& Json);

	float MassForRadius(float Radius) const { return FMath::Pow(Radius / FMath::Max(PlayerRadius, 1.f), MassExponent); }
};
