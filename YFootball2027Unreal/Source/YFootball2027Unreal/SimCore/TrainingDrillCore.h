#pragma once
// Pure C++20 Training Drill & Set-Piece Physics Core (zero UE dependencies).
// Shared by Training Practice UI/Manager, SimMatchCore corner/aerial upgrades, and offline clang++ tests.

#include "SimCore/SimMatchCore.h"
#include "SimCore/Shootout27.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace YDrill
{
	using YSim::Vec3;
	static constexpr float PI_D = 3.14159265359f;

	inline float ClampF(float V, float Lo, float Hi)
	{
		return V < Lo ? Lo : (V > Hi ? Hi : V);
	}

	inline float LerpF(float A, float B, float T)
	{
		return A + (B - A) * T;
	}

	struct FRng
	{
		uint32_t State = 20270421u;
		explicit FRng(uint32_t Seed = 20270421u) : State(Seed ? Seed : 20270421u) {}
		float Next01()
		{
			uint32_t X = State;
			X ^= X << 13;
			X ^= X >> 17;
			X ^= X << 5;
			State = X ? X : 2463534242u;
			return static_cast<float>(State & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
		}
		float Range(float Lo, float Hi) { return Lo + (Hi - Lo) * Next01(); }
		// Approximate standard normal via Box-Muller clamped to [-3.2, 3.2]
		float Gauss()
		{
			const float U1 = std::max(1e-5f, Next01());
			const float U2 = Next01();
			const float Z = std::sqrt(-2.f * std::log(U1)) * std::cos(2.f * PI_D * U2);
			return ClampF(Z, -3.2f, 3.2f);
		}
	};

	// =========================================================================
	// 1. Derived Training & Set-Piece Attributes (from existing 32 UE stats)
	// =========================================================================
	struct FDrillRatings
	{
		float CurveSkill = 68.f;      // 弧线球与旋控
		float AerialPassSkill = 68.f; // 空中传球精度
		float PenaltySkill = 68.f;    // 点球主罚
		float GKPenaltySkill = 45.f;  // 门将扑点
		float AerialDuelSkill = 68.f; // 高空争顶
		float ClearanceSkill = 65.f;  // 防守解围
		float GKAerialSkill = 45.f;   // 门将高空出击
	};

	inline FDrillRatings ComputeDrillRatings(const YSim::FSimPlayerProfile& P)
	{
		FDrillRatings R;
		R.CurveSkill = ClampF(
			0.38f * P.Crossing + 0.24f * P.LongPass + 0.16f * P.FootPower + 0.12f * P.Vision + 0.10f * P.Balance +
			(P.bHasCurveShot ? 8.f : 0.f) + (P.bHasOutsideCurve ? 7.f : 0.f) + (P.bHasPinpointCross ? 6.f : 0.f),
			25.f, 105.f);
		R.AerialPassSkill = ClampF(
			0.42f * P.Crossing + 0.30f * P.LongPass + 0.16f * P.Vision + 0.12f * P.FootPower +
			(P.bHasPinpointLong ? 7.f : 0.f) + (P.bHasPinpointCross ? 7.f : 0.f),
			25.f, 105.f);
		R.PenaltySkill = ClampF(
			0.44f * P.Finishing + 0.20f * P.ShotPower + 0.14f * P.FootPower + 0.12f * P.Vision + 0.10f * P.Balance +
			(P.bHasPenaltySpec ? 14.f : 0.f),
			25.f, 105.f);
		R.GKPenaltySkill = ClampF(
			0.28f * P.GKReflexes + 0.26f * P.GKSaving + 0.18f * P.GKCatching + 0.16f * P.GKReach + 0.12f * P.GKAwareness +
			(P.HeightM - 1.80f) * 45.f + (P.bHasGKPenalty ? 12.f : 0.f),
			25.f, 105.f);
		R.AerialDuelSkill = ClampF(
			0.34f * P.Jumping + 0.30f * P.Heading + 0.20f * P.Strength + 0.16f * P.Positioning +
			(P.HeightM - 1.78f) * 95.f + (P.bHasHeadingSkill ? 8.f : 0.f),
			25.f, 105.f);
		R.ClearanceSkill = ClampF(
			0.32f * P.Heading + 0.24f * P.Jumping + 0.22f * P.Strength + 0.14f * P.FootPower + 0.08f * P.DefAwareness +
			(P.bHasHeadingSkill ? 6.f : 0.f),
			25.f, 105.f);
		R.GKAerialSkill = ClampF(
			0.34f * P.GKAwareness + 0.26f * P.GKCatching + 0.22f * P.GKReach + 0.18f * P.Jumping +
			(P.HeightM - 1.82f) * 75.f,
			25.f, 105.f);
		return R;
	}

	// =========================================================================
	// 2. Shared RK2 Aerodynamic Drag + Magnus Flight Integrator
	//    (identical constants to SimMatchCore.cpp ComputeAccel / PlanFlight)
	// =========================================================================
	inline Vec3 ComputeAeroAccel(const Vec3& V, const Vec3& Spin)
	{
		const float Speed = V.Len();
		const float Cd = 0.46f - 0.25f * ClampF(Speed / 19.f, 0.f, 1.f);
		Vec3 A = V * (-0.042f * Cd * Speed) + Vec3::Cross(Spin, V) * 0.0115f;
		A.Z -= YSim::GravityZ;
		return A;
	}

	inline Vec3 PlanAeroFlight(const Vec3& Delta, const Vec3& Spin, float Seconds, float SpeedLimit)
	{
		const float SafeT = std::max(0.25f, Seconds);
		Vec3 Launch = Delta * (1.f / SafeT);
		Launch.Z += 0.5f * YSim::GravityZ * SafeT;
		const float H = SafeT / 32.f;
		const float Decay = std::exp(-0.55f * H);
		for (int Pass = 0; Pass < 6; ++Pass)
		{
			Vec3 V = Launch;
			Vec3 S = Spin;
			Vec3 D{};
			for (int I = 0; I < 32; ++I)
			{
				const Vec3 Mid = V + ComputeAeroAccel(V, S) * (0.5f * H);
				D += Mid * H;
				V += ComputeAeroAccel(Mid, S) * H;
				S = S * Decay;
			}
			Launch += (Delta - D) * (1.08f / SafeT);
		}
		const float Mag = Launch.Len();
		return Mag > SpeedLimit ? Launch * (SpeedLimit / Mag) : Launch;
	}

	inline std::vector<Vec3> SampleAeroArc(const Vec3& Start, const Vec3& LaunchVel, const Vec3& Spin, float DurationSec, float StepDt = 1.f / 60.f)
	{
		std::vector<Vec3> Pts;
		const int Steps = std::max(2, static_cast<int>(std::ceil(DurationSec / StepDt)));
		Pts.reserve(Steps + 1);
		Vec3 Pos = Start;
		Vec3 Vel = LaunchVel;
		Vec3 S = Spin;
		Pts.push_back(Pos);
		const float SubDt = StepDt * 0.5f;
		for (int I = 0; I < Steps; ++I)
		{
			for (int K = 0; K < 2; ++K)
			{
				const Vec3 A1 = ComputeAeroAccel(Vel, S);
				const Vec3 Mid = Vel + A1 * (SubDt * 0.5f);
				const Vec3 A2 = ComputeAeroAccel(Mid, S);
				Pos += Mid * SubDt;
				Vel += A2 * SubDt;
				S = S * std::exp(-0.55f * SubDt);
			}
			if (Pos.Z < YSim::BallRadius)
			{
				Pos.Z = YSim::BallRadius;
				Pts.push_back(Pos);
				break;
			}
			Pts.push_back(Pos);
		}
		return Pts;
	}

	// =========================================================================
	// 3. Penalty Drill Physics (5.0s Swipe Hold + Euclidean Length Power)
	// =========================================================================
	enum class EPenaltyOutcome : uint8_t
	{
		Goal = 0,
		GoalThroughHands = 1, // 漏勺：门将扑对方向但脱手漏进
		SavedClean = 2,       // 稳健扑住
		SavedParried = 3,     // 极限扑出/托出
		Post = 4,             // 中柱
		Crossbar = 5,         // 横梁
		Wide = 6,             // 打歪
		Skied = 7             // 打飞机
	};

	inline bool IsPenaltyGoal(EPenaltyOutcome O)
	{
		return O == EPenaltyOutcome::Goal || O == EPenaltyOutcome::GoalThroughHands;
	}

	inline const char* PenaltyOutcomeCN(EPenaltyOutcome O)
	{
		switch (O)
		{
		case EPenaltyOutcome::Goal:             return "破门得分";
		case EPenaltyOutcome::GoalThroughHands: return "漏勺！扑对方向脱手破门";
		case EPenaltyOutcome::SavedClean:       return "稳健扑住";
		case EPenaltyOutcome::SavedParried:     return "极限扑出";
		case EPenaltyOutcome::Post:             return "击中门柱弹出";
		case EPenaltyOutcome::Crossbar:         return "击中横梁弹出";
		case EPenaltyOutcome::Wide:             return "打歪偏出底线";
		case EPenaltyOutcome::Skied:            return "打飞机！高出横梁";
		default:                                return "结束";
		}
	}

	struct FPenaltySwipeResult
	{
		float StartX = 0.f, StartY = 0.f;
		float EndX = 0.f, EndY = 0.f;
		float HoldSec = 0.f;
		bool bTimedOut = false;
		float EuclideanLen = 0.f;
		float Power = 0.5f;   // 0.12 .. 1.25 (strictly increasing with Euclidean length)
		float TargetY = 0.f;  // World Y at goal line in UE5 left-handed coords (-Y left, +Y right when looking +X)
		float TargetZ = 0.9f; // Height in meters
	};

	inline FPenaltySwipeResult EvaluatePenaltySwipe(
		float P0X, float P0Y, float P1X, float P1Y,
		float HoldSec, float RefPixelLen, bool bIsAttack)
	{
		FPenaltySwipeResult Out;
		Out.StartX = P0X; Out.StartY = P0Y;
		Out.EndX = P1X;   Out.EndY = P1Y;
		Out.bTimedOut = (HoldSec >= 5.0f);
		Out.HoldSec = ClampF(HoldSec, 0.f, 5.0f);

		const float Dx = P1X - P0X;
		const float Dy = P1Y - P0Y; // screen down is +Y
		Out.EuclideanLen = std::sqrt(Dx * Dx + Dy * Dy);
		const float Ref = std::max(40.f, RefPixelLen);
		const float LNorm = Out.EuclideanLen / Ref;
		Out.Power = ClampF(LNorm, 0.12f, 1.25f);

		// UE5 left-handed coordinates (+X forward, +Y right, +Z up):
		// Screen left (-Dx) => goal left (-Y); Screen right (+Dx) => goal right (+Y); Screen up (-Dy) => higher Z
		const float DxNorm = ClampF(Dx / Ref, -1.25f, 1.25f);
		const float DyUpNorm = ClampF(-Dy / Ref, -0.35f, 1.35f);

		if (bIsAttack)
		{
			Out.TargetY = ClampF(DxNorm * 4.10f, -4.40f, 4.40f);
			// Longer upward swipe or excessive Euclidean length lifts height naturally
			const float OverLift = std::max(0.f, Out.Power - 0.88f) * 0.95f;
			Out.TargetZ = ClampF(0.28f + DyUpNorm * 2.15f + OverLift, 0.14f, 3.35f);
		}
		else
		{
			// GK diving: short swipe covers center, longer swipe commits toward top/bottom corner
			Out.TargetY = ClampF(DxNorm * 3.55f, -3.55f, 3.55f);
			Out.TargetZ = ClampF(0.55f + DyUpNorm * 1.55f, 0.28f, 2.25f);
		}
		return Out;
	}

	struct FPenaltyShotResolution
	{
		EPenaltyOutcome Outcome = EPenaltyOutcome::Goal;
		float AimY = 0.f, AimZ = 0.8f;
		float ActualY = 0.f, ActualZ = 0.8f;
		float DiveY = 0.f, DiveZ = 0.9f;
		float EffectiveDiveY = 0.f, EffectiveDiveZ = 0.9f;
		float Power = 0.6f;
		float SpeedMs = 28.f;
		float FlightSec = 0.44f;
		bool bRightSide = false;
		bool bFooledKeeper = false;
		bool bLimitSave = false;
		bool bKeeperSpill = false;
		Vec3 LaunchVel{};
		Vec3 Spin{};
		std::vector<Vec3> Trajectory;
		float TakerRating = 70.f;
		float KeeperRating = 70.f;
		float ScatterY = 0.3f, ScatterZ = 0.2f;
	};

    // Continue the measured incoming tangent. The drill adjudicates the
    // outcome at the line, including a possible deflection through the gloves.
    inline YSim::FSimBall PenaltyAtLine(const FPenaltyShotResolution& R)
    {
        YSim::FSimBall B;
        const int I=std::min(int(R.Trajectory.size())-1,int(R.FlightSec*60.f+.5f));
        B.Vel=I>0?(R.Trajectory[I]-R.Trajectory[I-1])*60.f:R.LaunchVel;
        B.Spin=R.Spin*std::exp(-.55f*R.FlightSec);
        const float Clear=YSim::BallRadius+YSim::Goal::CordRadius;
        B.Pos={YSim::PitchHalfX+Clear,std::clamp(R.ActualY,Clear-YSim::GoalHalfY,YSim::GoalHalfY-Clear),
               std::clamp(R.ActualZ,YSim::BallRadius,YSim::GoalHeightZ-Clear)};
        if(R.bKeeperSpill)
        {
            B.Vel=B.Vel*.47f;
            B.Spin=B.Spin*.60f;
        }
        return B;
    }

	inline FPenaltyShotResolution ResolvePenaltyKick(
		const YSim::FSimPlayerProfile& Taker,
		const YSim::FSimPlayerProfile& Keeper,
		const FPenaltySwipeResult& ShotSwipe,
		float KeeperDiveY, float KeeperDiveZ, float KeeperDiveTiming, // 0..1 (1 = crisp read)
		FRng& Rng,
		bool bForceZeroNoiseForDebug = false)
	{
		FPenaltyShotResolution Res;
		const FDrillRatings TR = ComputeDrillRatings(Taker);
		const FDrillRatings KR = ComputeDrillRatings(Keeper);
		Res.TakerRating = TR.PenaltySkill;
		Res.KeeperRating = KR.GKPenaltySkill;
		Res.AimY = ShotSwipe.TargetY;
		Res.AimZ = ShotSwipe.TargetZ;
		Res.Power = ShotSwipe.Power;
		Res.DiveY = ClampF(KeeperDiveY, -3.55f, 3.55f);
		Res.DiveZ = ClampF(KeeperDiveZ, 0.25f, 2.30f);

		const float TNorm = ClampF((TR.PenaltySkill - 25.f) / 75.f, 0.f, 1.05f);
		const float KNorm = ClampF((KR.GKPenaltySkill - 25.f) / 75.f, 0.f, 1.05f);
		const float Over = std::max(0.f, Res.Power - 0.78f);

		// Scatter grows sharply when shooter rating is low OR Euclidean swipe length overpowers
		Res.ScatterY = (1.18f - 0.84f * TNorm) * (0.62f + 0.82f * Res.Power) + Over * 1.95f;
		Res.ScatterZ = (0.72f - 0.50f * TNorm) * (0.55f + 0.88f * Res.Power) + Over * 2.15f;

		const float NY = bForceZeroNoiseForDebug ? 0.f : Rng.Gauss() * 0.58f;
		const float NZ = bForceZeroNoiseForDebug ? 0.f : Rng.Gauss() * 0.58f;
		Res.ActualY = Res.AimY + NY * Res.ScatterY;
		Res.ActualZ = std::max(0.11f, Res.AimZ + NZ * Res.ScatterZ + Over * (0.52f + 0.55f * (1.f - TNorm)));

		// Speed from Euclidean length power + shot power stat
		Res.SpeedMs = ClampF(20.5f + Res.Power * 12.8f + (Taker.ShotPower / 100.f) * 3.8f, 20.f, 39.f);
		const Vec3 Start(41.5f, 0.f, YSim::BallRadius);
		const Vec3 Target(YSim::PitchHalfX, Res.ActualY, Res.ActualZ);
		const float Dist = (Target - Start).Len();
		Res.FlightSec = ClampF(Dist / std::max(16.f, Res.SpeedMs) * 1.08f, 0.30f, 0.62f);

		const float SideSpin = (Taker.LeftFoot ? 1.f : -1.f) * ClampF(4.f + 0.08f * TR.CurveSkill, 4.f, 12.f);
		Res.Spin = { 0.f, 2.5f * Res.Power, SideSpin * (Res.ActualY >= 0.f ? 0.4f : -0.4f) };
		Res.LaunchVel = PlanAeroFlight(Target - Start, Res.Spin, Res.FlightSec, Res.SpeedMs * 1.06f);
		Res.Trajectory = SampleAeroArc(Start, Res.LaunchVel, Res.Spin, Res.FlightSec + 0.14f, 1.f / 60.f);

		// Compute keeper effective reach center & timing
		const float EffectiveReachScale = (0.72f + 0.36f * KNorm) * ClampF(KeeperDiveTiming, 0.50f, 1.05f);
		Res.EffectiveDiveY = Res.DiveY * EffectiveReachScale;
		Res.EffectiveDiveZ = LerpF(0.85f, Res.DiveZ, ClampF(0.55f + 0.45f * KNorm, 0.45f, 1.0f));

		const bool bCenterShot = std::fabs(Res.ActualY) < 0.85f;
		const bool bCenterDive = std::fabs(Res.DiveY) < 0.90f;
		Res.bRightSide = (bCenterShot && bCenterDive) || (Res.ActualY * Res.DiveY > 0.15f);
		Res.bFooledKeeper = !Res.bRightSide && std::fabs(Res.ActualY) >= 0.85f;

		// 1) Frame misses & woodwork (can happen even if keeper was completely fooled!)
		const bool bNearPost = std::fabs(std::fabs(Res.ActualY) - YSim::Goal::PostY) <= YSim::BallRadius + YSim::Goal::PostRadius && Res.ActualZ <= YSim::Goal::BarZ + YSim::Goal::PostRadius;
		const bool bNearBar = std::fabs(Res.ActualZ - YSim::Goal::BarZ) <= YSim::BallRadius + YSim::Goal::PostRadius && std::fabs(Res.ActualY) <= YSim::Goal::PostY + YSim::Goal::PostRadius;
		if (bNearBar) { Res.Outcome = EPenaltyOutcome::Crossbar; return Res; }
		if (bNearPost) { Res.Outcome = EPenaltyOutcome::Post; return Res; }
		if (Res.ActualZ > YSim::GoalHeightZ + 0.08f) { Res.Outcome = EPenaltyOutcome::Skied; return Res; }
		if (std::fabs(Res.ActualY) > YSim::GoalHalfY + 0.08f) { Res.Outcome = EPenaltyOutcome::Wide; return Res; }

		// 2) Keeper save / howler ("漏勺") / limit save ("极限扑出")
		const float ReachRadius = 0.68f + 0.64f * KNorm + (Keeper.HeightM - 1.80f) * 0.55f;
		const float DistToDive = std::hypot(Res.ActualY - Res.EffectiveDiveY, Res.ActualZ - Res.EffectiveDiveZ);
		const float CornerHardness = (std::fabs(Res.ActualY) > 2.55f ? 0.22f : 0.f) + (Res.ActualZ > 1.75f ? 0.16f : 0.f);
		const float SpeedHardness = std::max(0.f, (Res.SpeedMs - 24.f) * 0.020f);

		if (Res.bRightSide && DistToDive <= ReachRadius + 0.12f)
		{
			// Even diving the right way, weak GK (low GKSaving/GKCatching/GKReflexes) can spill a "漏勺" goal!
			const float FirmSaveProb = ClampF(0.28f + 0.72f * KNorm - CornerHardness - SpeedHardness, 0.08f, 0.96f);
			const float Roll = Rng.Next01();
			if (Roll < FirmSaveProb)
			{
				Res.Outcome = (Roll < FirmSaveProb * 0.58f && Res.SpeedMs < 32.f && std::fabs(Res.ActualY) < 2.6f)
					? EPenaltyOutcome::SavedClean
					: EPenaltyOutcome::SavedParried;
			}
			else
			{
				Res.bKeeperSpill = true;
				Res.Outcome = EPenaltyOutcome::GoalThroughHands;
			}
			return Res;
		}

		// Wrong dive or slightly out of reach: small chance of miracle fingertip / trailing-leg limit save
		if (DistToDive <= ReachRadius + 1.15f)
		{
			const float MiracleChance = ClampF(
				(0.02f + 0.19f * KNorm * KNorm) * (1.f - ClampF((DistToDive - ReachRadius) / 1.25f, 0.f, 1.f)) *
				(1.f - CornerHardness) * ClampF(1.1f - SpeedHardness * 1.4f, 0.35f, 1.f),
				0.0f, 0.22f);
			if (Rng.Next01() < MiracleChance)
			{
				Res.bLimitSave = true;
				Res.Outcome = EPenaltyOutcome::SavedParried;
				return Res;
			}
		}

		Res.Outcome = EPenaltyOutcome::Goal;
		return Res;
	}

	// =========================================================================
	// 4. Corner Drill Trajectory (Raw -> Standard Arc -> Attribute Deviation -> "负负得正")
	// =========================================================================
	struct FCornerDeliveryPlan
	{
		bool bLeftCorner = true;
		Vec3 CornerSpot{};
		std::vector<Vec3> RawWorldPts;
		std::vector<Vec3> StandardWorldPts;
		std::vector<Vec3> ActualWorldPts;

		Vec3 RawLanding{};
		Vec3 StandardLanding{};
		Vec3 ActualLanding{};

		float RawMaxBendM = 0.f;      // Signed bend relative to chord (+X inward positive)
		float StandardSpinZ = 0.f;
		float ActualSpinZ = 0.f;
		float StandardFlightSec = 1.35f;
		float ActualFlightSec = 1.35f;
		Vec3 StandardLaunchVel{};
		Vec3 ActualLaunchVel{};

		bool bRawIsProper = false;      // 用户手绘是否符合“正规角球弧线”
		float RawQualityScore = 0.f;    // 0..100
		float DeviationDistM = 0.f;     // |ActualLanding - StandardLanding|
		float SpinDeviationRad = 0.f;   // |ActualSpinZ - StandardSpinZ|
		float CurveSkillUsed = 68.f;
		float AerialPassSkillUsed = 68.f;
		bool bInswingerIntended = true;
		bool bFootAffinityBonus = false;
		bool bDoubleNegative = false;   // 负负得正！
		bool bActualInGoldenZone = false;
		std::string SummaryCN;
	};

	inline bool IsInCornerGoldenZone(const Vec3& P)
	{
		// Golden attacking box zone when attacking +X (goal line X = 52.5)
		return P.X >= 40.8f && P.X <= 48.8f && std::fabs(P.Y) <= 6.8f;
	}

	inline bool IsInValidCornerBoxZone(const Vec3& P)
	{
		return P.X >= 38.5f && P.X <= 50.2f && std::fabs(P.Y) <= 10.5f;
	}

	inline Vec3 CornerSpotWorld(bool bLeftCorner, float AttackDir = 1.f)
	{
		// UE5 left-handed (+X forward, +Y right, +Z up): facing +X goal, LEFT corner is -Y, RIGHT corner is +Y
		const float SideSign = bLeftCorner ? -1.f : 1.f;
		return Vec3(AttackDir * (YSim::PitchHalfX - 0.6f), SideSign * (YSim::PitchHalfY - 0.6f), YSim::BallRadius);
	}

	/** Convert a 2D screen-space mouse polyline (from full-screen 3D swipe) into world-space corner points
	 *  anchored at CornerSpot and oriented by the taker's facing yaw (TakerFacingYawRad). */
	inline std::vector<Vec3> MapScreenSwipeToCornerWorldPts(
		const std::vector<std::pair<float, float>>& ScreenPts,
		float ViewportW, float ViewportH,
		const Vec3& CornerSpot,
		float TakerFacingYawRad,
		bool /*bLeftCorner*/)
	{
		std::vector<Vec3> Out;
		if (ScreenPts.empty()) return Out;
		const float RefLen = std::max(120.f, std::min(ViewportW, ViewportH) * 0.42f);
		const float P0X = ScreenPts.front().first;
		const float P0Y = ScreenPts.front().second;
		// UE5 left-handed planar basis from taker facing yaw: Forward=(cos,sin), Right=(-sin,cos)
		const Vec3 Fwd(std::cos(TakerFacingYawRad), std::sin(TakerFacingYawRad), 0.f);
		const Vec3 Right(-std::sin(TakerFacingYawRad), std::cos(TakerFacingYawRad), 0.f);

		Out.reserve(ScreenPts.size());
		for (size_t I = 0; I < ScreenPts.size(); ++I)
		{
			if (I == 0) { Out.push_back(CornerSpot); continue; }
			const float Dx = (ScreenPts[I].first - P0X) / RefLen;
			const float DyUp = -(ScreenPts[I].second - P0Y) / RefLen; // screen up = forward from taker
			// Forward distance maps upward swipe cleanly across the 34m corner-to-box sightline
			const float FwdDist = ClampF(DyUp * 38.f, 4.f, 48.f);
			// Lateral offset bends/aims left/right relative to taker facing (goal mouth <-> edge of box)
			const float LatDist = ClampF(Dx * 20.f, -18.f, 18.f);
			Vec3 P = CornerSpot + Fwd * FwdDist + Right * LatDist;
			P.X = ClampF(P.X, 18.f, 54.0f);
			P.Y = ClampF(P.Y, -34.5f, 34.5f);
			P.Z = YSim::BallRadius;
			Out.push_back(P);
		}
		if (Out.size() == 1)
		{
			Out.push_back(Vec3(45.5f, 0.f, YSim::BallRadius));
		}
		return Out;
	}

	inline FCornerDeliveryPlan BuildCornerDeliveryPlan(
		const YSim::FSimPlayerProfile& Taker,
		bool bLeftCorner,
		const std::vector<Vec3>& InRawPts,
		float HoldSec,
		FRng& Rng,
		float ForcedDevBiasX = 0.f,
		float ForcedDevBiasY = 0.f,
		bool bUseForcedBias = false,
		float TakerFacingYawRad = 0.f,
		bool bUseFacingFit = false)
	{
		FCornerDeliveryPlan Plan;
		Plan.bLeftCorner = bLeftCorner;
		Plan.CornerSpot = CornerSpotWorld(bLeftCorner, 1.f);
		const float SideSign = bLeftCorner ? -1.f : 1.f;

		const FDrillRatings TR = ComputeDrillRatings(Taker);
		Plan.CurveSkillUsed = TR.CurveSkill;
		Plan.AerialPassSkillUsed = TR.AerialPassSkill;

		// Ensure at least 2 valid points starting at corner spot
		Plan.RawWorldPts = InRawPts;
		if (Plan.RawWorldPts.size() < 2)
		{
			Plan.RawWorldPts.clear();
			const Vec3 DefEnd(45.5f, -SideSign * 0.5f, YSim::BallRadius);
			for (int I = 0; I <= 10; ++I)
			{
				const float T = I / 10.f;
				Vec3 P = Plan.CornerSpot * (1.f - T) + DefEnd * T;
				P.X += std::sin(T * PI_D) * 2.4f; // mild inswinger default
				Plan.RawWorldPts.push_back(P);
			}
		}
		Plan.RawWorldPts.front().X = Plan.CornerSpot.X;
		Plan.RawWorldPts.front().Y = Plan.CornerSpot.Y;
		Plan.RawWorldPts.front().Z = YSim::BallRadius;

		Plan.RawLanding = Plan.RawWorldPts.back();
		Plan.RawLanding.X = ClampF(Plan.RawLanding.X, 18.f, 54.5f);
		Plan.RawLanding.Y = ClampF(Plan.RawLanding.Y, -34.5f, 34.5f);
		Plan.RawLanding.Z = YSim::BallRadius;

		// Compute signed bend relative to chord (positive = bends toward +X goal line = inswinger)
		const Vec3 Chord = Plan.RawLanding - Plan.CornerSpot;
		const float ChordLen = std::max(1.f, Chord.Len2D());
		float PathLen = 0.f;
		float SignedMaxBend = 0.f;
		for (size_t I = 0; I < Plan.RawWorldPts.size(); ++I)
		{
			if (I > 0) PathLen += (Plan.RawWorldPts[I] - Plan.RawWorldPts[I - 1]).Len2D();
			// Perpendicular component pointing toward +X side of the chord
			const Vec3 Rel = Plan.RawWorldPts[I] - Plan.CornerSpot;
			const float T = ClampF((Rel.X * Chord.X + Rel.Y * Chord.Y) / (ChordLen * ChordLen), 0.f, 1.f);
			const Vec3 Proj = Plan.CornerSpot + Chord * T;
			const float BendX = Plan.RawWorldPts[I].X - Proj.X;
			if (std::fabs(BendX) > std::fabs(SignedMaxBend)) SignedMaxBend = BendX;
		}
		Plan.RawMaxBendM = SignedMaxBend;
		Plan.bInswingerIntended = (SignedMaxBend >= 0.f);
		const float Zigzag = PathLen / ChordLen;

		// Check if user's raw stroke is a "proper" standard corner trajectory
		const bool bEndValid = IsInValidCornerBoxZone(Plan.RawLanding);
		const bool bBendValid = (std::fabs(SignedMaxBend) >= 1.1f && std::fabs(SignedMaxBend) <= 6.8f);
		const bool bSmooth = (Zigzag >= 1.005f && Zigzag <= 1.45f);
		Plan.bRawIsProper = bEndValid && bBendValid && bSmooth;

		float Score = 100.f;
		if (!IsInCornerGoldenZone(Plan.RawLanding))
		{
			const float DxG = std::max(0.f, std::max(40.8f - Plan.RawLanding.X, Plan.RawLanding.X - 48.8f));
			const float DyG = std::max(0.f, std::fabs(Plan.RawLanding.Y) - 6.8f);
			Score -= ClampF(std::hypot(DxG, DyG) * 4.5f, 0.f, 52.f);
		}
		if (!bBendValid) Score -= 22.f;
		if (!bSmooth) Score -= ClampF((Zigzag - 1.45f) * 35.f, 12.f, 28.f);
		Plan.RawQualityScore = ClampF(Score, 5.f, 100.f);

		// Fit Standard Physical Arc (smooth Magnus ballistic trajectory matching user's target & bend sign)
		// Recall: Cross((0,0,wz), (vx,vy,0)) = (-wz*vy, wz*vx, 0).
		// Left corner (+Y): vy < 0 => wz > 0 curves toward +X (inward).
		// Right corner (-Y): vy > 0 => wz < 0 curves toward +X (inward).
		const float ClampedBend = ClampF(SignedMaxBend, -6.5f, 6.5f);
		const float VySign = (Chord.Y < 0.f) ? 1.f : -1.f;
		Plan.StandardSpinZ = ClampF(VySign * ClampedBend * 3.1f, -19.5f, 19.5f);

		const float HoldFactor = ClampF(HoldSec / 5.0f, 0.15f, 1.0f);
		// Quicker/shorter whip = faster driven delivery; longer draw = loftier float
		Plan.StandardFlightSec = ClampF(0.95f + ChordLen * 0.017f - (1.f - HoldFactor) * 0.08f, 1.05f, 2.05f);
		// When fitting from a direct 3D screen swipe, gently regularize the fitted target along taker's facing line
		// while leaving Plan.RawLanding untouched so "非正规 + 大偏差 = 负负得正" remains authentic!
		Vec3 FitTarget = Plan.RawLanding;
		if (bUseFacingFit)
		{
			const Vec3 Fwd(std::cos(TakerFacingYawRad), std::sin(TakerFacingYawRad), 0.f);
			const float TProj = ClampF(((FitTarget.X - Plan.CornerSpot.X) * Fwd.X + (FitTarget.Y - Plan.CornerSpot.Y) * Fwd.Y), 18.f, 44.f);
			const Vec3 FacingAnchor = Plan.CornerSpot + Fwd * TProj;
			FitTarget.X = LerpF(FitTarget.X, FacingAnchor.X, 0.22f);
			FitTarget.Y = LerpF(FitTarget.Y, FacingAnchor.Y, 0.14f);
		}
		const Vec3 StdTarget(FitTarget.X, FitTarget.Y, 1.85f);
		const Vec3 StdSpin(0.f, -2.5f, Plan.StandardSpinZ);
		Plan.StandardLaunchVel = PlanAeroFlight(StdTarget - Plan.CornerSpot, StdSpin, Plan.StandardFlightSec, 32.f);
		Plan.StandardWorldPts = SampleAeroArc(Plan.CornerSpot, Plan.StandardLaunchVel, StdSpin, Plan.StandardFlightSec + 0.55f, 1.f / 60.f);
		Plan.StandardLanding = Plan.StandardWorldPts.back();
		// Pick landing point near header height Z=1.85m along standard arc for crisp comparison
		for (const auto& P : Plan.StandardWorldPts)
		{
			if (P.X < 51.0f && (P - Plan.CornerSpot).Len2D() > ChordLen * 0.65f && P.Z <= 2.15f)
			{
				Plan.StandardLanding = P;
				break;
			}
		}

		// Foot affinity bonus: Left corner (-Y) favors right foot for inswinger, left foot for outswinger
		const bool bNaturalInswinger = (bLeftCorner && !Taker.LeftFoot) || (!bLeftCorner && Taker.LeftFoot);
		Plan.bFootAffinityBonus = (Plan.bInswingerIntended && bNaturalInswinger) || (!Plan.bInswingerIntended && !bNaturalInswinger);
		const float EffSkill = ClampF(
			0.55f * TR.CurveSkill + 0.30f * TR.AerialPassSkill + 0.15f * Taker.Vision + (Plan.bFootAffinityBonus ? 4.5f : -2.5f),
			25.f, 105.f);
		const float SkillNorm = ClampF((EffSkill - 25.f) / 75.f, 0.f, 1.05f);
		const float ErrMag = (1.0f - SkillNorm) * 1.15f; // Elite ~0.06, Avg ~0.40, Poor ~0.85

		float OffX = 0.f, OffY = 0.f, dSpinZ = 0.f, dFlight = 0.f;
		if (bUseForcedBias)
		{
			OffX = ForcedDevBiasX;
			OffY = ForcedDevBiasY;
			dSpinZ = ErrMag * -VySign * 6.5f;
			dFlight = ErrMag * 0.16f;
		}
		else
		{
			// Combine systematic player quirk (low skill drifts slightly flat/deep) + Gaussian scatter
			const float MaxDevM = 0.55f + ErrMag * 7.2f;
			OffX = Rng.Gauss() * 0.42f * MaxDevM + (1.f - SkillNorm) * Rng.Range(-1.3f, 1.3f);
			OffY = Rng.Gauss() * 0.45f * MaxDevM + (1.f - SkillNorm) * Rng.Range(-2.0f, 2.0f);
			dSpinZ = Rng.Gauss() * (1.2f + ErrMag * 9.0f);
			dFlight = Rng.Gauss() * (0.04f + ErrMag * 0.30f);
		}

		Plan.ActualSpinZ = ClampF(Plan.StandardSpinZ + dSpinZ, -22.f, 22.f);
		Plan.ActualFlightSec = ClampF(Plan.StandardFlightSec + dFlight, 0.90f, 2.35f);
		const Vec3 ActTarget(
			ClampF(FitTarget.X + OffX, 26.f, 53.6f),
			ClampF(FitTarget.Y + OffY, -28.f, 28.f),
			ClampF(1.85f + (bUseForcedBias ? 0.f : Rng.Gauss() * ErrMag * 0.55f), 0.55f, 3.25f));
		const Vec3 ActSpin(0.f, -2.5f + (Plan.ActualSpinZ - Plan.StandardSpinZ) * 0.12f, Plan.ActualSpinZ);
		Plan.ActualLaunchVel = PlanAeroFlight(ActTarget - Plan.CornerSpot, ActSpin, Plan.ActualFlightSec, 33.f);
		Plan.ActualWorldPts = SampleAeroArc(Plan.CornerSpot, Plan.ActualLaunchVel, ActSpin, Plan.ActualFlightSec + 0.70f, 1.f / 60.f);
		Plan.ActualLanding = ActTarget;
		for (const auto& P : Plan.ActualWorldPts)
		{
			if (P.X < 51.0f && (P - Plan.CornerSpot).Len2D() > ChordLen * 0.60f && P.Z <= 2.15f)
			{
				Plan.ActualLanding = P;
				break;
			}
		}

		Plan.DeviationDistM = (Plan.ActualLanding - Plan.StandardLanding).Len2D();
		Plan.SpinDeviationRad = std::fabs(Plan.ActualSpinZ - Plan.StandardSpinZ);
		Plan.bActualInGoldenZone = IsInCornerGoldenZone(Plan.ActualLanding);

		// Explicit "负负得正" detection: bad raw stroke + large player deviation -> lands cleanly in Golden Zone!
		const bool bRawMissedGolden = !Plan.bRawIsProper || !IsInCornerGoldenZone(Plan.RawLanding);
		const bool bLargeDeviation = (Plan.DeviationDistM >= 1.65f || Plan.SpinDeviationRad >= 3.2f);
		Plan.bDoubleNegative = bRawMissedGolden && bLargeDeviation && Plan.bActualInGoldenZone;

		if (Plan.bDoubleNegative)
		{
			Plan.SummaryCN = "负负得正！手绘非正规轨迹与球员偏差相互抵消，球意外旋入黄金危险区";
		}
		else if (Plan.bRawIsProper && Plan.bActualInGoldenZone)
		{
			Plan.SummaryCN = "精准到位！标准弧线完美命中门前黄金危险区";
		}
		else if (Plan.bRawIsProper && !Plan.bActualInGoldenZone)
		{
			Plan.SummaryCN = "轨迹偏离！手绘标准但球员弧线/空中传球能力不足导致失准";
		}
		else if (!Plan.bRawIsProper && !Plan.bActualInGoldenZone)
		{
			Plan.SummaryCN = "落点不佳：轨迹不够正规且未能落入危险区";
		}
		else
		{
			Plan.SummaryCN = "落点尚可，可继续优化弧线弯度与目标区域";
		}
		return Plan;
	}

	// =========================================================================
	// 5. Corner Positioning Templates, Aerial Duels & Clearances
	//    (shared between Corner Practice and formal SimMatchCore!)
	// =========================================================================
	struct FCornerFormationSlot
	{
		Vec3 Pos{};
		float FacingYaw = 0.f;
		bool bBoxReady = false;
	};

	inline std::array<FCornerFormationSlot, 11> BuildAttackingCornerSlots(
		float AttackDir, float SideSign, int32_t TakerSlotIdx, const std::vector<YSim::FSimPlayerProfile>& XI)
	{
		// Rank non-GK outfield players by AerialDuelSkill so tall headers attack central/near-post zones!
		std::vector<int32_t> Outfield;
		for (int32_t S = 1; S < 11; ++S) if (S != TakerSlotIdx) Outfield.push_back(S);
		std::sort(Outfield.begin(), Outfield.end(), [&](int32_t A, int32_t B)
		{
			const float SA = (A < (int32_t)XI.size()) ? ComputeDrillRatings(XI[A]).AerialDuelSkill : 65.f;
			const float SB = (B < (int32_t)XI.size()) ? ComputeDrillRatings(XI[B]).AerialDuelSkill : 65.f;
			return SA > SB;
		});

		std::array<FCornerFormationSlot, 11> Res{};
		// Slot 0: own GK stays back near own goal
		Res[0] = { { -AttackDir * 48.0f, 0.f, 0.f }, AttackDir > 0.f ? 0.f : PI_D, false };
		// Taker at corner spot
		const Vec3 Corner(AttackDir * (YSim::PitchHalfX - 0.6f), SideSign * (YSim::PitchHalfY - 0.6f), 0.f);
		Res[TakerSlotIdx] = { { Corner.X - AttackDir * 0.4f, Corner.Y + SideSign * 0.3f, 0.f }, std::atan2(-SideSign * 1.f, -AttackDir * 0.35f), false };

		// 9 tactical roles assigned by aerial ranking (strongest headers -> penalty spot & near post!)
		const Vec3 RoleCoords[9] = {
			{ AttackDir * 43.2f,  SideSign * 0.2f, 0.f }, // 0: Central power header
			{ AttackDir * 46.8f,  SideSign * 3.8f, 0.f }, // 1: Near-post flick-on
			{ AttackDir * 46.6f, -SideSign * 5.2f, 0.f }, // 2: Far-post lurker
			{ AttackDir * 47.4f, -SideSign * 1.3f, 0.f }, // 3: 6-yard target
			{ AttackDir * 49.4f,  SideSign * 0.5f, 0.f }, // 4: GK screener (legal position)
			{ AttackDir * 41.4f, -SideSign * 3.0f, 0.f }, // 5: Back-penalty runner
			{ AttackDir * 34.2f,  SideSign * 2.4f, 0.f }, // 6: Edge-of-box D rebounder L
			{ AttackDir * 32.6f, -SideSign * 3.8f, 0.f }, // 7: Edge-of-box D rebounder R
			{ AttackDir * 12.0f,  0.f, 0.f }              // 8: Rest defense sweeper
		};
		for (size_t K = 0; K < Outfield.size() && K < 9; ++K)
		{
			const int32_t S = Outfield[K];
			Res[S].Pos = RoleCoords[K];
			Res[S].FacingYaw = std::atan2(-RoleCoords[K].Y * 0.12f, AttackDir * 6.f);
			Res[S].bBoxReady = (K <= 5);
		}
		return Res;
	}

	inline std::array<FCornerFormationSlot, 11> BuildDefendingCornerSlots(
		float DefendGoalDir, float SideSign, const std::vector<YSim::FSimPlayerProfile>& DefXI,
		const std::array<FCornerFormationSlot, 11>& AttSlots, int32_t TakerSlotIdx)
	{
		// Rank defenders by ClearanceSkill so best headers mark top attackers & central zone
		std::vector<int32_t> Outfield;
		for (int32_t S = 1; S < 11; ++S) Outfield.push_back(S);
		std::sort(Outfield.begin(), Outfield.end(), [&](int32_t A, int32_t B)
		{
			const float SA = (A < (int32_t)DefXI.size()) ? ComputeDrillRatings(DefXI[A]).ClearanceSkill : 65.f;
			const float SB = (B < (int32_t)DefXI.size()) ? ComputeDrillRatings(DefXI[B]).ClearanceSkill : 65.f;
			return SA > SB;
		});

		std::array<FCornerFormationSlot, 11> Res{};
		// Defending GK slightly off the line toward corner-facing side
		Res[0] = { { DefendGoalDir * 51.1f, SideSign * 0.55f, 0.f }, DefendGoalDir > 0.f ? PI_D : 0.f, true };

		// Gather top attacking box threats to man-mark
		std::vector<Vec3> Threats;
		for (int32_t S = 1; S < 11; ++S)
		{
			if (S != TakerSlotIdx && AttSlots[S].bBoxReady) Threats.push_back(AttSlots[S].Pos);
		}

		// 3 zonal defenders + 1 near-post guard + 4 man markers + 2 counter outlets
		const Vec3 Zonal[4] = {
			{ DefendGoalDir * 51.5f, SideSign * 3.1f, 0.f }, // Near-post guard
			{ DefendGoalDir * 47.2f, SideSign * 3.4f, 0.f }, // Zonal near
			{ DefendGoalDir * 46.2f, 0.0f,            0.f }, // Zonal center
			{ DefendGoalDir * 46.8f, -SideSign * 3.6f, 0.f } // Zonal far
		};
		for (size_t K = 0; K < Outfield.size(); ++K)
		{
			const int32_t S = Outfield[K];
			if (K < 4)
			{
				Res[S].Pos = Zonal[K];
				Res[S].bBoxReady = true;
			}
			else if (K < 8 && (K - 4) < Threats.size())
			{
				const Vec3 T = Threats[K - 4];
				Res[S].Pos = { ClampF(T.X + DefendGoalDir * 0.95f, -51.5f, 51.5f), T.Y + SideSign * 0.4f, 0.f };
				Res[S].bBoxReady = true;
			}
			else if (K == 8)
			{
				Res[S].Pos = { DefendGoalDir * 30.0f, SideSign * 6.5f, 0.f };
				Res[S].bBoxReady = false;
			}
			else
			{
				Res[S].Pos = { DefendGoalDir * 14.0f, -SideSign * 4.5f, 0.f };
				Res[S].bBoxReady = false;
			}
			Res[S].FacingYaw = std::atan2(SideSign * 22.f - Res[S].Pos.Y, DefendGoalDir * 51.f - Res[S].Pos.X);
		}
		return Res;
	}

	enum class EAerialOutcome : uint8_t
	{
		None = 0,
		GKClaim = 1,          // 门将高空摘球
		GKPunch = 2,          // 门将双拳击球解围
		AttackHeaderShot = 3, // 进攻方头球攻门
		AttackFlickOn = 4,    // 进攻方前点摆渡
		DefHeaderClear = 5,   // 防守方头球解围
		DefFootClear = 6      // 防守方大脚解围
	};

	struct FAerialDuelResult
	{
		EAerialOutcome Outcome = EAerialOutcome::None;
		int32_t WinnerIdx = -1;
		int32_t LoserIdx = -1;
		float WinnerScore = 0.f;
		float LoserScore = 0.f;
		Vec3 ExitVel{};
		Vec3 ExitSpin{};
	};

	inline FAerialDuelResult ResolveAerialDuel(
		int32_t AttackerIdx, const YSim::FSimPlayerProfile& Attacker, float AttTiming, float AttFatigueMul,
		int32_t DefenderIdx, const YSim::FSimPlayerProfile& Defender, float DefTiming, float DefFatigueMul,
		int32_t GKIdx, const YSim::FSimPlayerProfile* GK, float DistBallToGK,
		const Vec3& BallPos, float AttackDir, FRng& Rng)
	{
		FAerialDuelResult Res;

		// 1) Keeper aerial interception check if ball enters 6-yard claim envelope
		if (GK && DistBallToGK <= 2.35f && BallPos.Z >= 1.65f && BallPos.Z <= 2.95f && std::fabs(BallPos.X - AttackDir * YSim::PitchHalfX) <= 7.8f)
		{
			const FDrillRatings KR = ComputeDrillRatings(*GK);
			const float ClaimProb = ClampF((KR.GKAerialSkill - 42.f) / 72.f - (DistBallToGK - 0.8f) * 0.22f, 0.08f, 0.82f);
			const float PunchProb = ClampF((KR.GKAerialSkill - 30.f) / 85.f, 0.15f, 0.90f);
			const float Roll = Rng.Next01();
			if (Roll < ClaimProb * 0.62f)
			{
				Res.Outcome = EAerialOutcome::GKClaim;
				Res.WinnerIdx = GKIdx;
				Res.WinnerScore = KR.GKAerialSkill;
				return Res;
			}
			else if (Roll < ClaimProb * 0.62f + PunchProb * 0.50f)
			{
				Res.Outcome = EAerialOutcome::GKPunch;
				Res.WinnerIdx = GKIdx;
				Res.WinnerScore = KR.GKAerialSkill;
				const float SideOut = (BallPos.Y >= 0.f ? 1.f : -1.f);
				Res.ExitVel = Vec3(-AttackDir * Rng.Range(11.f, 16.f), SideOut * Rng.Range(7.f, 12.f), Rng.Range(4.8f, 7.2f));
				Res.ExitSpin = { 0.f, 4.f, SideOut * 5.f };
				return Res;
			}
		}

		// 2) Outfield aerial duel score
		const FDrillRatings AR = ComputeDrillRatings(Attacker);
		const FDrillRatings DR = ComputeDrillRatings(Defender);
		const float AScore = (AttackerIdx >= 0) ? (AR.AerialDuelSkill * (0.85f + 0.30f * AttTiming) * AttFatigueMul + Rng.Range(-7.f, 7.f)) : -100.f;
		const float DScore = (DefenderIdx >= 0) ? (DR.ClearanceSkill * (0.86f + 0.30f * DefTiming) * DefFatigueMul + Rng.Range(-7.f, 7.f)) : -100.f;

		if (AScore >= DScore && AttackerIdx >= 0)
		{
			Res.WinnerIdx = AttackerIdx;
			Res.LoserIdx = DefenderIdx;
			Res.WinnerScore = AScore;
			Res.LoserScore = DScore;
			const float DistToGoal = std::fabs(AttackDir * YSim::PitchHalfX - BallPos.X);
			// Very wide/near-post ball often flicked on; central/6-yard ball attacked directly at goal
			if (std::fabs(BallPos.Y) > 6.5f && Rng.Next01() < 0.45f)
			{
				Res.Outcome = EAerialOutcome::AttackFlickOn;
				Res.ExitVel = Vec3(AttackDir * Rng.Range(4.f, 8.f), (BallPos.Y > 0.f ? -1.f : 1.f) * Rng.Range(6.f, 10.f), Rng.Range(1.8f, 3.6f));
			}
			else
			{
				Res.Outcome = EAerialOutcome::AttackHeaderShot;
				const float AimCornerY = (Rng.Next01() < 0.5f ? -1.f : 1.f) * Rng.Range(1.6f, 3.35f + (100.f - Attacker.Heading) * 0.025f);
				const float AimZ = ClampF(Rng.Range(0.35f, 2.35f + (100.f - Attacker.Heading) * 0.015f), 0.25f, 2.95f);
				const Vec3 GoalTarget(AttackDir * YSim::PitchHalfX, AimCornerY, AimZ);
				const float Speed = ClampF(12.5f + (Attacker.Heading / 100.f) * 6.5f + (Attacker.Strength / 100.f) * 2.5f, 12.f, 22.f);
				const float T = ClampF(DistToGoal / std::max(10.f, Speed) * 1.12f, 0.26f, 0.95f);
				Res.ExitVel = PlanAeroFlight(GoalTarget - BallPos, { 0.f, 3.5f, 0.f }, T, Speed * 1.05f);
			}
		}
		else if (DefenderIdx >= 0)
		{
			Res.WinnerIdx = DefenderIdx;
			Res.LoserIdx = AttackerIdx;
			Res.WinnerScore = DScore;
			Res.LoserScore = AScore;
			const float SideOut = (BallPos.Y >= 0.f ? 1.f : -1.f);
			const float ClearPower = ClampF(0.75f + (DR.ClearanceSkill / 100.f) * 0.55f, 0.72f, 1.32f);
			if (BallPos.Z >= 1.15f)
			{
				Res.Outcome = EAerialOutcome::DefHeaderClear;
				Res.ExitVel = Vec3(-AttackDir * Rng.Range(13.f, 19.f) * ClearPower, SideOut * Rng.Range(5.f, 12.f), Rng.Range(5.5f, 8.8f));
			}
			else
			{
				Res.Outcome = EAerialOutcome::DefFootClear;
				Res.ExitVel = Vec3(-AttackDir * Rng.Range(18.f, 26.f) * ClearPower, SideOut * Rng.Range(7.f, 15.f), Rng.Range(7.0f, 11.5f));
			}
			Res.ExitSpin = { 0.f, -5.f, SideOut * 3.f };
		}
		return Res;
	}
}
