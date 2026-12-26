#include "Animation/KronenfallAnimBuilder.h"
#include "Kronenfall.h"

#include "ozz/animation/offline/raw_skeleton.h"
#include "ozz/animation/offline/skeleton_builder.h"
#include "ozz/animation/offline/raw_animation.h"
#include "ozz/animation/offline/animation_builder.h"
#include "ozz/animation/runtime/skeleton.h"
#include "ozz/animation/runtime/animation.h"
#include "ozz/animation/runtime/sampling_job.h"
#include "ozz/base/maths/simd_math.h"
#include "ozz/base/maths/soa_transform.h"
#include "ozz/base/span.h"
#include "ozz/base/memory/unique_ptr.h"

#if WITH_EDITOR
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#endif

namespace KFAnimAuthor
{
	// All rotations are character-space deltas (degrees, Euler applied X then Y then Z) relative to the
	// skeleton reference pose, expressed in skeletal-mesh component space:
	//   X = character left, Y = character forward, Z = up.
	// Semantics of a positive delta:
	//   X: hanging limb swings forward / torso leans back    (negative: limb back / torso leans forward)
	//   Y: right limb moves out, left limb moves in           (torso leans toward +X)
	//   Z: turn to the right (clockwise from above)
	// PelvisOffset is in cm in the same space (X left, Y forward, Z up).
	using FPose = TMap<FName, FVector>;

	struct FKey
	{
		float Time = 0.f;
		FPose Pose;
		FVector Pelvis = FVector::ZeroVector;
	};

	struct FClip
	{
		FString Name;
		float Duration = 1.f;
		TArray<FKey> Keys;
	};

	void Add(FPose& P, const TCHAR* Bone, float X, float Y, float Z)
	{
		P.Add(FName(Bone), FVector(X, Y, Z));
	}

	void Mod(FPose& P, const TCHAR* Bone, float DX, float DY, float DZ)
	{
		FVector& V = P.FindOrAdd(FName(Bone));
		V += FVector(DX, DY, DZ);
	}

	FKey K(float Time, const FPose& Pose, FVector Pelvis = FVector::ZeroVector)
	{
		FKey Key;
		Key.Time = Time;
		Key.Pose = Pose;
		Key.Pelvis = Pelvis;
		return Key;
	}

	// Relaxed combat stance: left foot forward, right foot back, sword low on the right, shield in front.
	FPose Stance()
	{
		FPose P;
		Add(P, TEXT("pelvis"), 0, 0, 8);
		Add(P, TEXT("spine_01"), -3, 0, 3);
		Add(P, TEXT("spine_02"), -4, 0, 5);
		Add(P, TEXT("spine_03"), -3, 0, 4);
		Add(P, TEXT("neck_01"), 2, 0, -4);
		Add(P, TEXT("head"), 1, 0, -5);
		Add(P, TEXT("clavicle_r"), 0, 0, 4);
		Add(P, TEXT("upperarm_r"), 28, -6, 0);
		Add(P, TEXT("lowerarm_r"), 62, 0, 0);
		Add(P, TEXT("hand_r"), 0, -12, 0);
		Add(P, TEXT("clavicle_l"), 0, 4, 0);
		Add(P, TEXT("upperarm_l"), 38, 14, 0);
		Add(P, TEXT("lowerarm_l"), 66, -8, 0);
		Add(P, TEXT("hand_l"), -8, 0, 0);
		Add(P, TEXT("thigh_l"), 14, -4, 0);
		Add(P, TEXT("calf_l"), -16, 0, 0);
		Add(P, TEXT("foot_l"), 2, 0, 0);
		Add(P, TEXT("thigh_r"), -10, 4, 0);
		Add(P, TEXT("calf_r"), -12, 0, 0);
		Add(P, TEXT("foot_r"), 18, 0, 0);
		return P;
	}

	// Guard: shield braced high in front of the chest, sword cocked back for the counter, knees bent,
	// weight on the front (left) foot, back heel slightly raised.
	FPose Guard()
	{
		FPose P;
		Add(P, TEXT("pelvis"), 0, 0, 10);
		Add(P, TEXT("spine_01"), -5, 0, 4);
		Add(P, TEXT("spine_02"), -7, 0, 7);
		Add(P, TEXT("spine_03"), -4, 0, 5);
		Add(P, TEXT("neck_01"), 5, 0, -6);
		Add(P, TEXT("head"), 5, 0, -8);
		Add(P, TEXT("clavicle_l"), 4, 0, 0);
		Add(P, TEXT("upperarm_l"), 74, 24, 0);
		Add(P, TEXT("lowerarm_l"), 96, -10, 0);
		Add(P, TEXT("hand_l"), -8, 0, 0);
		Add(P, TEXT("clavicle_r"), 0, 0, 4);
		Add(P, TEXT("upperarm_r"), 12, -14, 0);
		Add(P, TEXT("lowerarm_r"), 94, 0, 0);
		Add(P, TEXT("hand_r"), 0, -18, 0);
		Add(P, TEXT("thigh_l"), 30, -5, 0);
		Add(P, TEXT("calf_l"), -46, 0, 0);
		Add(P, TEXT("foot_l"), 16, 0, 0);
		Add(P, TEXT("thigh_r"), -18, 5, 0);
		Add(P, TEXT("calf_r"), -22, 0, 0);
		Add(P, TEXT("foot_r"), 14, 0, 0);
		return P;
	}

	// Linear blend of two poses (T = 0 gives A, T = 1 gives B); bones missing on one side count as zero.
	FPose Mix(const FPose& A, const FPose& B, float T)
	{
		FPose Out;
		for (const TPair<FName, FVector>& Pair : A)
		{
			const FVector* Other = B.Find(Pair.Key);
			Out.Add(Pair.Key, FMath::Lerp(Pair.Value, Other ? *Other : FVector::ZeroVector, T));
		}
		for (const TPair<FName, FVector>& Pair : B)
		{
			if (!A.Contains(Pair.Key))
			{
				Out.Add(Pair.Key, Pair.Value * T);
			}
		}
		return Out;
	}

	// Leg geometry of the knight rig (cm). The rest pose stands with straight legs, so a bent leg
	// shortens the hip-to-ankle distance and the pelvis has to drop by the same amount.
	const float KFThighLen = 43.8f;
	const float KFCalfLen = 45.8f;

	float SupportLoss(float ThighX, float CalfX, float FootX)
	{
		const float A = FMath::DegreesToRadians(ThighX);
		const float B = FMath::DegreesToRadians(ThighX + CalfX);
		const float Loss = KFThighLen * (1.f - FMath::Cos(A)) + KFCalfLen * (1.f - FMath::Cos(B));
		// Toes pitched down: the heel lifts and the ankle rises about 9 cm on the ball of the foot.
		const float Net = ThighX + CalfX + FootX;
		const float Ankle = Net < 0.f ? 9.f * FMath::Sin(FMath::DegreesToRadians(FMath::Min(65.f, -Net))) : 0.f;
		return FMath::Max(0.f, Loss - Ankle);
	}

	// Pelvis height offset (cm, <= 0) that keeps the leg which reaches lowest on the ground.
	float GroundZ(const FPose& P)
	{
		const float L = SupportLoss(P.FindRef(FName(TEXT("thigh_l"))).X, P.FindRef(FName(TEXT("calf_l"))).X, P.FindRef(FName(TEXT("foot_l"))).X);
		const float R = SupportLoss(P.FindRef(FName(TEXT("thigh_r"))).X, P.FindRef(FName(TEXT("calf_r"))).X, P.FindRef(FName(TEXT("foot_r"))).X);
		return -FMath::Min(L, R);
	}

	// Pelvis offset in cm: left/right shift, forward/back shift, vertical from the leg pose + extra.
	FVector Pel(const FPose& P, float SideCm, float FwdCm, float ExtraZ = 0.f)
	{
		return FVector(SideCm, FwdCm, GroundZ(P) + ExtraZ);
	}

	// Key of a cyclic profile: phase 0..1 and three angles.
	struct FCycleKey
	{
		float P;
		float A, B, C;
	};

	// Linear interpolation on a cyclic key table (first key at phase 0, last key below 1).
	void EvalCycle(const TArray<FCycleKey>& Table, float P, float& A, float& B, float& C)
	{
		P -= FMath::FloorToFloat(P);
		const int32 N = Table.Num();
		for (int32 i = 0; i < N; ++i)
		{
			const FCycleKey& K0 = Table[i];
			const FCycleKey& K1 = Table[(i + 1) % N];
			const float End = (i + 1 == N) ? K1.P + 1.f : K1.P;
			if (P >= K0.P && P <= End)
			{
				const float T = (P - K0.P) / FMath::Max(1e-4f, End - K0.P);
				A = FMath::Lerp(K0.A, K1.A, T);
				B = FMath::Lerp(K0.B, K1.B, T);
				C = FMath::Lerp(K0.C, K1.C, T);
				return;
			}
		}
		A = Table[0].A;
		B = Table[0].B;
		C = Table[0].C;
	}

	void SetLeg(FPose& P, const TCHAR* Thigh, const TCHAR* Calf, const TCHAR* Foot, float T, float C, float F, float OutY)
	{
		Add(P, Thigh, T, OutY, 0);
		Add(P, Calf, C, 0, 0);
		Add(P, Foot, F, 0, 0);
	}

	float Phase(int32 Step, int32 Steps)
	{
		return 2.f * PI * static_cast<float>(Step) / static_cast<float>(Steps);
	}

	inline float Pos(float V) { return FMath::Max(0.f, V); }

	TArray<FClip> BuildClips()
	{
		TArray<FClip> Clips;

		// ---------------------------------------------------------------- idle
		{
			FClip C; C.Name = TEXT("Idle"); C.Duration = 2.f;
			FPose P0 = Stance();
			FPose P1 = Stance();
			Mod(P1, TEXT("spine_02"), 1.4f, 0, 0);
			Mod(P1, TEXT("upperarm_r"), 1.6f, 0, 0);
			Mod(P1, TEXT("lowerarm_r"), 1.4f, 0, 0);
			Mod(P1, TEXT("upperarm_l"), 1.4f, 0, 0);
			Mod(P1, TEXT("lowerarm_l"), 1.0f, 0, 0);
			FPose P2 = Stance();
			Mod(P2, TEXT("spine_02"), 0.4f, 0, 0);
			C.Keys = {
				K(0.f, P0, Pel(P0, 0, 0)),
				K(0.5f, P1, Pel(P1, 0, 0, 0.5f)),
				K(1.0f, P2, Pel(P2, 0, 0)),
				K(1.5f, P1, Pel(P1, 0, 0, 0.5f)),
				K(2.0f, P0, Pel(P0, 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- walk (loop, 2 steps)
		{
			FClip C; C.Name = TEXT("Walk"); C.Duration = 0.9f;
			const int32 N = 8;
			for (int32 i = 0; i <= N; ++i)
			{
				const float Ph = Phase(i, N);
				const float S = FMath::Sin(Ph);
				FPose P = Stance();
				Mod(P, TEXT("thigh_l"), 26.f * S, 0, 0);
				Mod(P, TEXT("thigh_r"), -26.f * S, 0, 0);
				Mod(P, TEXT("calf_l"), -24.f * Pos(FMath::Sin(Ph - 1.2f)), 0, 0);
				Mod(P, TEXT("calf_r"), -24.f * Pos(-FMath::Sin(Ph - 1.2f)), 0, 0);
				Mod(P, TEXT("foot_l"), -7.f * S, 0, 0);
				Mod(P, TEXT("foot_r"), 7.f * S, 0, 0);
				Mod(P, TEXT("upperarm_l"), -5.f * S, 0, 0);
				Mod(P, TEXT("lowerarm_l"), -3.f * S, 0, 0);
				Mod(P, TEXT("upperarm_r"), -9.f * S, 0, 0);
				Mod(P, TEXT("lowerarm_r"), 4.f * S, 0, 0);
				Mod(P, TEXT("spine_02"), 0, 0, 4.f * S);
				Mod(P, TEXT("spine_03"), 0, 0, 3.f * S);
				Mod(P, TEXT("pelvis"), 0, 0, -4.f * S);
				C.Keys.Add(K(C.Duration * i / N, P, Pel(P, 0, 0, 0.6f * FMath::Cos(2.f * Ph) - 0.6f)));
			}
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- run (loop, 2 strides)
		{
			FClip C; C.Name = TEXT("Run"); C.Duration = 0.66f;
			const int32 N = 12;
			// One leg cycle (phase, thigh, calf, foot): heel contact at phase 0, deep knee bend under
			// the body, push-off on the ball, heel kicks up behind, knee drives forward again.
			const TArray<FCycleKey> Leg = {
				{0.00f,  28,  -26,   4},   // contact, heel first, knee slightly bent
				{0.10f,  18,  -46,  28},   // absorb, foot flat, deepest knee bend
				{0.22f,   2,  -36,  34},   // mid stance over the foot
				{0.34f, -18,  -10,  -4},   // push-off on the ball
				{0.48f,   8, -108, -10},   // heel kicks up behind
				{0.66f,  58,  -96,   0},   // knee drives forward
				{0.84f,  52,  -52,   4},   // reach: shin unfolds for the next contact
			};
			for (int32 i = 0; i <= N; ++i)
			{
				const float P = static_cast<float>(i) / static_cast<float>(N);
				const float S = FMath::Sin(2.f * PI * P);
				const float Cs = FMath::Cos(2.f * PI * P);
				float LT, LC, LF, RT, RC, RF;
				EvalCycle(Leg, P, LT, LC, LF);
				EvalCycle(Leg, P + 0.5f, RT, RC, RF);
				FPose Po;
				Add(Po, TEXT("pelvis"), 0, -3.f * S, 7.f * S);
				Add(Po, TEXT("spine_01"), -6, 0, -3.f * S);
				Add(Po, TEXT("spine_02"), -7, 0, -9.f * S);
				Add(Po, TEXT("spine_03"), -4, 0, -5.f * S);
				Add(Po, TEXT("neck_01"), 8, 0, 5.f * S);
				Add(Po, TEXT("head"), 7, 0, 5.f * S);
				Add(Po, TEXT("clavicle_r"), 0, 0, 3);
				Add(Po, TEXT("upperarm_r"), 16.f + 20.f * Cs, -8, 0);
				Add(Po, TEXT("lowerarm_r"), 74.f - 10.f * Cs, 0, 0);
				Add(Po, TEXT("hand_r"), 0, -12, -4);
				Add(Po, TEXT("clavicle_l"), 0, 0, -2);
				Add(Po, TEXT("upperarm_l"), 34.f - 8.f * Cs, 16, 0);
				Add(Po, TEXT("lowerarm_l"), 84.f + 6.f * Cs, -8, 0);
				Add(Po, TEXT("hand_l"), -8, 0, 0);
				SetLeg(Po, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), LT, LC, LF, -4.f);
				SetLeg(Po, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), RT, RC, RF, 4.f);
				const float Bob = -5.2f - 2.9f * FMath::Cos(4.f * PI * (P - 0.14f));
				C.Keys.Add(K(C.Duration * P, Po, FVector(0.8f * S, 0, Bob)));
			}
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- sprint (loop, 2 strides)
		{
			FClip C; C.Name = TEXT("Sprint"); C.Duration = 0.5f;
			const int32 N = 10;
			// Longer stride, deeper knee bend, heel kicks right up to the hip, strong lean.
			const TArray<FCycleKey> Leg = {
				{0.00f,  34,  -30,   4},   // contact
				{0.10f,  22,  -54,  32},   // absorb
				{0.20f,   4,  -40,  36},   // mid stance
				{0.32f, -24,  -12,  -6},   // push-off
				{0.46f,  10, -118, -12},   // heel to the hip
				{0.64f,  74, -100,   0},   // knee drive
				{0.82f,  62,  -56,   2},   // reach
			};
			for (int32 i = 0; i <= N; ++i)
			{
				const float P = static_cast<float>(i) / static_cast<float>(N);
				const float S = FMath::Sin(2.f * PI * P);
				const float Cs = FMath::Cos(2.f * PI * P);
				float LT, LC, LF, RT, RC, RF;
				EvalCycle(Leg, P, LT, LC, LF);
				EvalCycle(Leg, P + 0.5f, RT, RC, RF);
				FPose Po;
				Add(Po, TEXT("pelvis"), 0, -4.f * S, 10.f * S);
				Add(Po, TEXT("spine_01"), -9, 0, -4.f * S);
				Add(Po, TEXT("spine_02"), -10, 0, -11.f * S);
				Add(Po, TEXT("spine_03"), -5, 0, -6.f * S);
				Add(Po, TEXT("neck_01"), 10, 0, 5.f * S);
				Add(Po, TEXT("head"), 8, 0, 5.f * S);
				Add(Po, TEXT("clavicle_r"), 0, 0, 4);
				Add(Po, TEXT("upperarm_r"), -22.f + 26.f * Cs, -10, 0);
				Add(Po, TEXT("lowerarm_r"), 62.f - 16.f * Cs, 0, 0);
				Add(Po, TEXT("hand_r"), 0, -14, -4);
				Add(Po, TEXT("clavicle_l"), 0, 0, -3);
				Add(Po, TEXT("upperarm_l"), 40.f - 14.f * Cs, 26, 0);
				Add(Po, TEXT("lowerarm_l"), 96.f + 8.f * Cs, -10, 0);
				Add(Po, TEXT("hand_l"), -8, 0, 0);
				SetLeg(Po, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), LT, LC, LF, -4.f);
				SetLeg(Po, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), RT, RC, RF, 4.f);
				const float Bob = -6.0f - 3.2f * FMath::Cos(4.f * PI * (P - 0.12f));
				C.Keys.Add(K(C.Duration * P, Po, FVector(0.8f * S, 0, Bob)));
			}
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- block (snap the shield up)
		{
			FClip C; C.Name = TEXT("Block"); C.Duration = 0.30f;
			FPose Ant = Stance();
			Add(Ant, TEXT("upperarm_l"), 32, 12, 0);
			Add(Ant, TEXT("lowerarm_l"), 58, -6, 0);
			Mod(Ant, TEXT("spine_02"), 0, 0, 5);
			FPose G = Guard();
			FPose Rise = Mix(G, Stance(), 0.3f);
			FPose Snap = Guard();
			Mod(Snap, TEXT("spine_01"), -1.5f, 0, 0);
			Mod(Snap, TEXT("lowerarm_l"), 3.f, 0, 0);
			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, -0.5f)),
				K(0.06f, Ant, Pel(Ant, 0, -1.5f, -1.f)),
				K(0.18f, Rise, Pel(Rise, 0.5f, 0.5f, 0.f)),
				K(0.30f, Snap, Pel(Snap, 0.5f, 1.f, -0.5f))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- guard loop (shield held)
		{
			FClip C; C.Name = TEXT("Guard"); C.Duration = 1.6f;
			FPose G0 = Guard();
			FPose G1 = Guard();
			Mod(G1, TEXT("spine_01"), 1.2f, 0, 0);
			Mod(G1, TEXT("spine_02"), 1.0f, 0, 0);
			Mod(G1, TEXT("lowerarm_l"), 1.6f, 0, 0);
			Mod(G1, TEXT("upperarm_l"), 1.0f, 0, 0);
			Mod(G1, TEXT("lowerarm_r"), 1.4f, 0, 0);
			Mod(G1, TEXT("head"), -1.0f, 0, 0);
			FPose G2 = Guard();
			Mod(G2, TEXT("spine_02"), 0.4f, 0, 0);
			Mod(G2, TEXT("upperarm_r"), 0.8f, 0, 0);
			FPose G3 = Guard();
			Mod(G3, TEXT("spine_01"), -0.8f, 0, 0);
			Mod(G3, TEXT("lowerarm_l"), -1.2f, 0, 0);
			Mod(G3, TEXT("lowerarm_r"), -1.0f, 0, 0);
			C.Keys = {
				K(0.f, G0, Pel(G0, 0.5f, 1.f, -0.5f)),
				K(0.4f, G1, Pel(G1, 0.8f, 0.8f, -0.1f)),
				K(0.8f, G2, Pel(G2, 0.5f, 1.0f, -0.7f)),
				K(1.2f, G3, Pel(G3, 0.2f, 1.2f, -0.9f)),
				K(1.6f, G0, Pel(G0, 0.5f, 1.f, -0.5f))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- slash 1: diagonal cut right-high to left-low (hit at 0.32)
		{
			FClip C; C.Name = TEXT("Slash1"); C.Duration = 0.58f;
			FPose W = Stance();
			Add(W, TEXT("pelvis"), 0, 0, 18);
			Add(W, TEXT("spine_01"), 2, 0, 6);
			Add(W, TEXT("spine_02"), 2, 0, 22);
			Add(W, TEXT("spine_03"), 0, 0, 13);
			Add(W, TEXT("neck_01"), 0, 0, -16);
			Add(W, TEXT("head"), 0, 0, -16);
			Add(W, TEXT("upperarm_r"), 36, 58, 0);
			Add(W, TEXT("lowerarm_r"), 44, 0, 0);
			Add(W, TEXT("hand_r"), 0, -16, 0);
			Add(W, TEXT("upperarm_l"), 46, 12, 0);
			Add(W, TEXT("lowerarm_l"), 70, -8, 0);
			SetLeg(W, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 10, -14, 4, -4);
			SetLeg(W, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -14, -18, 18, 4);

			FPose H = Stance();
			Add(H, TEXT("pelvis"), 0, 0, -10);
			Add(H, TEXT("spine_01"), -3, 0, -8);
			Add(H, TEXT("spine_02"), -8, 0, -26);
			Add(H, TEXT("spine_03"), -3, 0, -12);
			Add(H, TEXT("neck_01"), 2, 0, 16);
			Add(H, TEXT("head"), 4, 0, 18);
			// The sword blade sits at right angles to the forearm (blade up when the forearm is level).
			// Flexing the wrist by about -50 lays the blade along the swing so it cuts forward-left.
			Add(H, TEXT("upperarm_r"), 74, -18, 0);
			Add(H, TEXT("lowerarm_r"), 14, 0, 0);
			Add(H, TEXT("hand_r"), -52, -14, -6);
			Add(H, TEXT("upperarm_l"), 30, 18, 0);
			Add(H, TEXT("lowerarm_l"), 70, -8, 0);
			SetLeg(H, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 36, -44, 10, -4);
			SetLeg(H, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -22, -20, 26, 4);

			FPose F = H;
			Add(F, TEXT("pelvis"), 0, 0, -14);
			Add(F, TEXT("spine_01"), -4, 0, -10);
			Add(F, TEXT("spine_02"), -10, 0, -34);
			Add(F, TEXT("spine_03"), -4, 0, -14);
			Add(F, TEXT("neck_01"), 2, 0, 20);
			Add(F, TEXT("head"), 4, 0, 20);
			Add(F, TEXT("upperarm_r"), 58, -4, 0);
			Add(F, TEXT("lowerarm_r"), 30, 0, 0);
			Add(F, TEXT("hand_r"), -42, -12, -8);
			Add(F, TEXT("upperarm_l"), 26, 14, 0);
			Add(F, TEXT("lowerarm_l"), 64, -8, 0);
			SetLeg(F, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 38, -50, 12, -4);
			SetLeg(F, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -24, -18, 28, 4);

			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, 0)),
				K(0.13f, W, Pel(W, -2, -3)),
				K(0.32f, H, Pel(H, 2, 8, -1.f)),
				K(0.44f, F, Pel(F, 3, 10, -1.f)),
				K(0.58f, Stance(), Pel(Stance(), 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- slash 2: backhand cut left to right (hit at 0.32)
		{
			FClip C; C.Name = TEXT("Slash2"); C.Duration = 0.58f;
			FPose W = Stance();
			Add(W, TEXT("pelvis"), 0, 0, -14);
			Add(W, TEXT("spine_01"), -3, 0, -4);
			Add(W, TEXT("spine_02"), -6, 0, -24);
			Add(W, TEXT("spine_03"), 0, 0, -10);
			Add(W, TEXT("neck_01"), 0, 0, 14);
			Add(W, TEXT("head"), 0, 0, 16);
			Add(W, TEXT("upperarm_r"), 54, -48, 0);
			Add(W, TEXT("lowerarm_r"), 62, 0, 0);
			Add(W, TEXT("hand_r"), -46, -10, 10);
			Add(W, TEXT("upperarm_l"), 34, 10, 0);
			Add(W, TEXT("lowerarm_l"), 70, -8, 0);
			SetLeg(W, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 12, -16, 6, -4);
			SetLeg(W, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -10, -20, 22, 4);

			FPose H = Stance();
			Add(H, TEXT("pelvis"), 0, 0, 12);
			Add(H, TEXT("spine_01"), -3, 0, 6);
			Add(H, TEXT("spine_02"), -8, 0, 28);
			Add(H, TEXT("spine_03"), -2, 0, 12);
			Add(H, TEXT("neck_01"), 0, 0, -14);
			Add(H, TEXT("head"), 2, 0, -16);
			Add(H, TEXT("upperarm_r"), 76, 44, 0);
			Add(H, TEXT("lowerarm_r"), 12, 0, 0);
			Add(H, TEXT("hand_r"), -56, -14, 0);
			Add(H, TEXT("upperarm_l"), 18, -6, 0);
			Add(H, TEXT("lowerarm_l"), 40, 0, 0);
			SetLeg(H, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 30, -36, 8, -4);
			SetLeg(H, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -18, -26, 26, 4);

			FPose F = H;
			Add(F, TEXT("pelvis"), 0, 0, 14);
			Add(F, TEXT("spine_02"), -9, 0, 36);
			Add(F, TEXT("spine_03"), -2, 0, 14);
			Add(F, TEXT("neck_01"), 0, 0, -18);
			Add(F, TEXT("head"), 2, 0, -18);
			Add(F, TEXT("upperarm_r"), 58, 66, 0);
			Add(F, TEXT("lowerarm_r"), 26, 0, 0);
			Add(F, TEXT("hand_r"), -46, -12, 0);
			SetLeg(F, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 32, -40, 10, -4);
			SetLeg(F, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -20, -24, 28, 4);

			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, 0)),
				K(0.13f, W, Pel(W, 2, -2)),
				K(0.32f, H, Pel(H, -2, 7, -1.f)),
				K(0.44f, F, Pel(F, -2, 8, -1.f)),
				K(0.58f, Stance(), Pel(Stance(), 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- slash 3: spinning finisher (hit at 0.44)
		{
			FClip C; C.Name = TEXT("Slash3"); C.Duration = 0.72f;
			// The whole spin keeps turning the same way (pelvis yaw goes 26 -> -352 = one full turn
			// from the +8 stance yaw); -352 and +8 are the same orientation, so the settle does not
			// unwind the turn.
			FPose Coil = Stance();
			Add(Coil, TEXT("pelvis"), 0, 0, 26);
			Add(Coil, TEXT("spine_01"), 0, 0, 8);
			Add(Coil, TEXT("spine_02"), 0, 0, 20);
			Add(Coil, TEXT("spine_03"), 0, 0, 12);
			Add(Coil, TEXT("neck_01"), 0, 0, -18);
			Add(Coil, TEXT("head"), 0, 0, -16);
			Add(Coil, TEXT("upperarm_r"), 26, 74, 0);
			Add(Coil, TEXT("lowerarm_r"), 26, 0, 0);
			Add(Coil, TEXT("hand_r"), 0, -14, 0);
			Add(Coil, TEXT("upperarm_l"), 44, 16, 0);
			Add(Coil, TEXT("lowerarm_l"), 76, -8, 0);
			SetLeg(Coil, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 16, -22, 6, -4);
			SetLeg(Coil, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -12, -18, 22, 4);

			auto Spin = [](float YawAbs, float Squat)
			{
				FPose P;
				Add(P, TEXT("pelvis"), 0, 0, YawAbs);
				Add(P, TEXT("spine_01"), -3, 0, 0);
				Add(P, TEXT("spine_02"), -8, 0, -8);
				Add(P, TEXT("spine_03"), -3, 0, -4);
				Add(P, TEXT("neck_01"), 3, 0, 6);
				Add(P, TEXT("head"), 3, 0, 6);
				Add(P, TEXT("upperarm_r"), 22, 82, 0);
				Add(P, TEXT("lowerarm_r"), 8, 0, 0);
				Add(P, TEXT("hand_r"), -58, -10, 0);
				Add(P, TEXT("upperarm_l"), 40, 24, 0);
				Add(P, TEXT("lowerarm_l"), 88, -10, 0);
				Add(P, TEXT("hand_l"), -8, 0, 0);
				SetLeg(P, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 22, -32, 10, -4.f - Squat);
				SetLeg(P, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -8, -32, 40, 4.f + Squat);
				return P;
			};

			FPose End = Stance();
			Add(End, TEXT("pelvis"), 0, 0, -352);
			Add(End, TEXT("spine_02"), -10, 0, -14);
			Add(End, TEXT("upperarm_r"), 40, 0, 0);
			Add(End, TEXT("lowerarm_r"), 36, 0, 0);
			Add(End, TEXT("hand_r"), -40, -14, 0);
			SetLeg(End, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 26, -34, 10, -4);
			SetLeg(End, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -12, -22, 26, 4);

			FPose Settle = Stance();
			Add(Settle, TEXT("pelvis"), 0, 0, -352);

			const FPose S1 = Spin(-52.f, 2.f);
			const FPose S2 = Spin(-142.f, 2.f);
			const FPose S3 = Spin(-232.f, 2.f);
			const FPose S4 = Spin(-312.f, 2.f);

			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, 0)),
				K(0.12f, Coil, Pel(Coil, -2, -2)),
				K(0.20f, S1, Pel(S1, 0, 3)),
				K(0.28f, S2, Pel(S2, 0, 3)),
				K(0.36f, S3, Pel(S3, 0, 3)),
				K(0.44f, S4, Pel(S4, 0, 4, -1.f)),
				K(0.51f, End, Pel(End, 1, 5, -2.f)),
				K(0.62f, Settle, Pel(Settle, 0.5f, 2, -0.5f)),
				K(0.72f, Stance(), Pel(Stance(), 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- heavy: two-handed overhead slam (hit at 0.62)
		{
			FClip C; C.Name = TEXT("Heavy"); C.Duration = 0.95f;
			FPose G = Stance();
			Add(G, TEXT("upperarm_r"), 44, 4, 0);
			Add(G, TEXT("lowerarm_r"), 84, 0, 0);
			Add(G, TEXT("hand_r"), 0, -14, 0);
			Add(G, TEXT("upperarm_l"), 50, 42, 0);
			Add(G, TEXT("lowerarm_l"), 96, -8, 0);
			Mod(G, TEXT("spine_02"), -4, 0, 0);
			SetLeg(G, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 18, -26, 8, -4);
			SetLeg(G, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -12, -20, 22, 4);

			FPose R = Stance();
			Add(R, TEXT("spine_01"), 5, 0, 0);
			Add(R, TEXT("spine_02"), 10, 0, 2);
			Add(R, TEXT("spine_03"), 7, 0, 0);
			Add(R, TEXT("neck_01"), 4, 0, 0);
			Add(R, TEXT("head"), 6, 0, 0);
			Add(R, TEXT("upperarm_r"), 135, 8, 0);
			Add(R, TEXT("lowerarm_r"), 22, 0, 0);
			Add(R, TEXT("hand_r"), -65, -10, 0);
			Add(R, TEXT("upperarm_l"), 132, 30, 0);
			Add(R, TEXT("lowerarm_l"), 34, -4, 0);
			Add(R, TEXT("hand_l"), -40, 0, 0);
			SetLeg(R, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 14, -16, 2, -4);
			SetLeg(R, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -10, -12, 14, 4);

			FPose Pk = R;
			Add(Pk, TEXT("spine_01"), 6, 0, 0);
			Add(Pk, TEXT("spine_02"), 14, 0, 2);
			Add(Pk, TEXT("spine_03"), 9, 0, 0);
			Add(Pk, TEXT("head"), 8, 0, 0);
			Add(Pk, TEXT("upperarm_r"), 142, 8, 0);
			Add(Pk, TEXT("lowerarm_r"), 28, 0, 0);
			Add(Pk, TEXT("hand_r"), -70, -10, 0);
			Add(Pk, TEXT("upperarm_l"), 140, 32, 0);
			Add(Pk, TEXT("lowerarm_l"), 38, -4, 0);
			Add(Pk, TEXT("hand_l"), -40, 0, 0);

			FPose D = Stance();
			Add(D, TEXT("spine_01"), -4, 0, 0);
			Add(D, TEXT("spine_02"), -8, 0, 0);
			Add(D, TEXT("spine_03"), -2, 0, 0);
			Add(D, TEXT("head"), -6, 0, 0);
			Add(D, TEXT("upperarm_r"), 104, 6, 0);
			Add(D, TEXT("lowerarm_r"), 24, 0, 0);
			Add(D, TEXT("hand_r"), -58, -8, 0);
			Add(D, TEXT("upperarm_l"), 102, 30, 0);
			Add(D, TEXT("lowerarm_l"), 28, -4, 0);
			SetLeg(D, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 26, -34, 8, -4);
			SetLeg(D, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -14, -24, 24, 4);

			FPose S = Stance();
			Add(S, TEXT("spine_01"), -10, 0, 0);
			Add(S, TEXT("spine_02"), -22, 0, 0);
			Add(S, TEXT("spine_03"), -12, 0, 0);
			Add(S, TEXT("neck_01"), 6, 0, 0);
			Add(S, TEXT("head"), -2, 0, 0);
			Add(S, TEXT("upperarm_r"), 86, 6, 0);
			Add(S, TEXT("lowerarm_r"), 6, 0, 0);
			Add(S, TEXT("hand_r"), -70, -8, 0);
			Add(S, TEXT("upperarm_l"), 86, 28, 0);
			Add(S, TEXT("lowerarm_l"), 10, -4, 0);
			Add(S, TEXT("hand_l"), -40, 0, 0);
			SetLeg(S, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 38, -50, 12, -4);
			SetLeg(S, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -10, -34, 34, 4);

			FPose Hd = S;
			Mod(Hd, TEXT("spine_02"), -2, 0, 0);
			Add(Hd, TEXT("upperarm_r"), 80, 6, 0);
			Add(Hd, TEXT("lowerarm_r"), 8, 0, 0);
			Add(Hd, TEXT("upperarm_l"), 80, 28, 0);
			Add(Hd, TEXT("lowerarm_l"), 12, -4, 0);

			FPose Rc = Stance();
			Add(Rc, TEXT("spine_01"), -4, 0, 0);
			Add(Rc, TEXT("spine_02"), -8, 0, 0);
			Add(Rc, TEXT("upperarm_r"), 44, 0, 0);
			Add(Rc, TEXT("lowerarm_r"), 52, 0, 0);
			Add(Rc, TEXT("hand_r"), -30, -10, 0);
			Add(Rc, TEXT("upperarm_l"), 54, 26, 0);
			Add(Rc, TEXT("lowerarm_l"), 68, -6, 0);
			SetLeg(Rc, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 22, -30, 8, -4);
			SetLeg(Rc, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -10, -20, 20, 4);

			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, 0)),
				K(0.10f, G, Pel(G, 0, 2, -0.5f)),
				K(0.25f, R, Pel(R, 0, -3, 1.f)),
				K(0.37f, Pk, Pel(Pk, 0, -5, 2.f)),
				K(0.50f, D, Pel(D, 0, 5, -4.f)),
				K(0.62f, S, Pel(S, 0, 12, -2.f)),
				K(0.74f, Hd, Pel(Hd, 0, 12, -2.f)),
				K(0.86f, Rc, Pel(Rc, 0, 5, 0.f)),
				K(0.95f, Stance(), Pel(Stance(), 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- kick: right front kick (hit at 0.32)
		{
			FClip C; C.Name = TEXT("Kick"); C.Duration = 0.55f;
			FPose Ch = Stance();
			Add(Ch, TEXT("pelvis"), 0, 0, 14);
			Add(Ch, TEXT("spine_01"), 4, 0, 0);
			Add(Ch, TEXT("spine_02"), 6, 0, -4);
			Add(Ch, TEXT("neck_01"), 0, 0, -6);
			Add(Ch, TEXT("head"), 0, 0, -6);
			Add(Ch, TEXT("upperarm_l"), 34, 14, 0);
			Add(Ch, TEXT("lowerarm_l"), 76, -8, 0);
			Add(Ch, TEXT("upperarm_r"), 16, -12, 0);
			Add(Ch, TEXT("lowerarm_r"), 70, 0, 0);
			SetLeg(Ch, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), 68, -98, -8, 2);
			SetLeg(Ch, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 10, -26, 16, -4);

			FPose Ex = Stance();
			Add(Ex, TEXT("pelvis"), 0, 0, 10);
			Add(Ex, TEXT("spine_01"), 6, 0, 0);
			Add(Ex, TEXT("spine_02"), 12, 0, -6);
			Add(Ex, TEXT("spine_03"), 4, 0, 0);
			Add(Ex, TEXT("neck_01"), 0, 0, -4);
			Add(Ex, TEXT("head"), 0, 0, -4);
			Add(Ex, TEXT("upperarm_l"), 10, -12, 0);
			Add(Ex, TEXT("lowerarm_l"), 34, -6, 0);
			Add(Ex, TEXT("hand_l"), -6, 0, 0);
			Add(Ex, TEXT("upperarm_r"), -16, 8, 0);
			Add(Ex, TEXT("lowerarm_r"), 46, 0, 0);
			SetLeg(Ex, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), 92, -6, -24, 2);
			SetLeg(Ex, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 4, -18, 18, -4);

			FPose Rt = Stance();
			Add(Rt, TEXT("pelvis"), 0, 0, 12);
			Add(Rt, TEXT("spine_01"), 3, 0, 0);
			Add(Rt, TEXT("spine_02"), 6, 0, -4);
			Add(Rt, TEXT("upperarm_l"), 26, 8, 0);
			Add(Rt, TEXT("lowerarm_l"), 62, -8, 0);
			Add(Rt, TEXT("upperarm_r"), 4, -8, 0);
			Add(Rt, TEXT("lowerarm_r"), 64, 0, 0);
			SetLeg(Rt, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), 58, -92, -6, 2);
			SetLeg(Rt, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 8, -22, 16, -4);

			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, 0)),
				K(0.10f, Ch, Pel(Ch, 2, -1)),
				K(0.32f, Ex, Pel(Ex, 3, -2)),
				K(0.42f, Rt, Pel(Rt, 2, -1)),
				K(0.55f, Stance(), Pel(Stance(), 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- dodge (quick crouch hop)
		{
			FClip C; C.Name = TEXT("Dodge"); C.Duration = 0.5f;
			FPose D1 = Stance();
			Mod(D1, TEXT("spine_01"), -8, 0, 0);
			Mod(D1, TEXT("spine_02"), -14, 0, 0);
			Mod(D1, TEXT("upperarm_l"), 14, 8, 0);
			Mod(D1, TEXT("lowerarm_l"), 16, 0, 0);
			Mod(D1, TEXT("upperarm_r"), 26, -4, 0);
			Mod(D1, TEXT("lowerarm_r"), 20, 0, 0);
			Mod(D1, TEXT("thigh_l"), 16, 0, 0);
			Mod(D1, TEXT("calf_l"), -30, 0, 0);
			Mod(D1, TEXT("thigh_r"), 10, 0, 0);
			Mod(D1, TEXT("calf_r"), -26, 0, 0);
			FPose D2 = Stance();
			Mod(D2, TEXT("spine_02"), -12, 0, 0);
			Mod(D2, TEXT("upperarm_l"), 12, 6, 0);
			Mod(D2, TEXT("lowerarm_l"), 12, 0, 0);
			Mod(D2, TEXT("upperarm_r"), 22, -4, 0);
			Mod(D2, TEXT("lowerarm_r"), 16, 0, 0);
			Mod(D2, TEXT("thigh_l"), 12, 0, 0);
			Mod(D2, TEXT("calf_l"), -24, 0, 0);
			Mod(D2, TEXT("thigh_r"), 6, 0, 0);
			Mod(D2, TEXT("calf_r"), -20, 0, 0);
			FPose D3 = Stance();
			Mod(D3, TEXT("spine_02"), -6, 0, 0);
			Mod(D3, TEXT("thigh_l"), 6, 0, 0);
			Mod(D3, TEXT("calf_l"), -12, 0, 0);
			Mod(D3, TEXT("thigh_r"), 2, 0, 0);
			Mod(D3, TEXT("calf_r"), -10, 0, 0);
			Mod(D3, TEXT("upperarm_r"), 8, 0, 0);
			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, 0)),
				K(0.10f, D1, Pel(D1, 0, -8, -2.f)),
				K(0.24f, D2, Pel(D2, 0, -6, -1.f)),
				K(0.38f, D3, Pel(D3, 0, -2, 0.f)),
				K(0.50f, Stance(), Pel(Stance(), 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- hit (light flinch)
		{
			FClip C; C.Name = TEXT("Hit"); C.Duration = 0.4f;
			FPose F1 = Stance();
			Mod(F1, TEXT("spine_01"), 8, 0, 0);
			Mod(F1, TEXT("spine_02"), 14, 0, -10);
			Mod(F1, TEXT("spine_03"), 8, 0, 0);
			Mod(F1, TEXT("neck_01"), 8, 0, 0);
			Mod(F1, TEXT("head"), 14, 0, 8);
			Mod(F1, TEXT("upperarm_l"), -12, -18, 0);
			Mod(F1, TEXT("lowerarm_l"), -16, 0, 0);
			Mod(F1, TEXT("upperarm_r"), -10, 18, 0);
			Mod(F1, TEXT("lowerarm_r"), -10, 0, 0);
			Mod(F1, TEXT("thigh_l"), 6, 0, 0);
			Mod(F1, TEXT("calf_l"), -8, 0, 0);
			Mod(F1, TEXT("thigh_r"), 4, 0, 0);
			Mod(F1, TEXT("calf_r"), -8, 0, 0);
			FPose F2 = Stance();
			Mod(F2, TEXT("spine_02"), 6, 0, -4);
			Mod(F2, TEXT("head"), 5, 0, 0);
			Mod(F2, TEXT("upperarm_l"), -4, -6, 0);
			Mod(F2, TEXT("upperarm_r"), -4, 6, 0);
			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, 0)),
				K(0.07f, F1, Pel(F1, 0, -5, -2.f)),
				K(0.20f, F2, Pel(F2, 0, -2, -0.5f)),
				K(0.40f, Stance(), Pel(Stance(), 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- stagger (heavy flinch)
		{
			FClip C; C.Name = TEXT("Stagger"); C.Duration = 0.8f;
			FPose S1 = Stance();
			Mod(S1, TEXT("spine_01"), 10, 0, 0);
			Mod(S1, TEXT("spine_02"), 22, 0, -14);
			Mod(S1, TEXT("spine_03"), 10, 0, 0);
			Mod(S1, TEXT("neck_01"), 10, 0, 0);
			Mod(S1, TEXT("head"), 18, 0, 0);
			Mod(S1, TEXT("upperarm_l"), -16, -24, 0);
			Mod(S1, TEXT("lowerarm_l"), -24, 0, 0);
			Mod(S1, TEXT("upperarm_r"), -12, 26, 0);
			Mod(S1, TEXT("lowerarm_r"), -22, 0, 0);
			Mod(S1, TEXT("thigh_l"), 14, 0, 0);
			Mod(S1, TEXT("calf_l"), -22, 0, 0);
			Mod(S1, TEXT("thigh_r"), -6, 0, 0);
			Mod(S1, TEXT("calf_r"), -16, 0, 0);
			FPose S2 = Stance();
			Mod(S2, TEXT("spine_01"), -6, 0, 0);
			Mod(S2, TEXT("spine_02"), -10, 0, 6);
			Mod(S2, TEXT("head"), -8, 0, 0);
			Mod(S2, TEXT("upperarm_l"), -2, -6, 0);
			Mod(S2, TEXT("lowerarm_l"), -12, 0, 0);
			Mod(S2, TEXT("upperarm_r"), 8, 2, 0);
			Mod(S2, TEXT("lowerarm_r"), -10, 0, 0);
			Mod(S2, TEXT("thigh_l"), 18, 0, 0);
			Mod(S2, TEXT("calf_l"), -30, 0, 0);
			Mod(S2, TEXT("thigh_r"), 4, 0, 0);
			Mod(S2, TEXT("calf_r"), -24, 0, 0);
			FPose S3 = Stance();
			Mod(S3, TEXT("spine_02"), -4, 0, 2);
			Mod(S3, TEXT("thigh_l"), 8, 0, 0);
			Mod(S3, TEXT("calf_l"), -14, 0, 0);
			Mod(S3, TEXT("thigh_r"), -2, 0, 0);
			Mod(S3, TEXT("calf_r"), -10, 0, 0);
			Mod(S3, TEXT("upperarm_r"), 6, 0, 0);
			C.Keys = {
				K(0.f, Stance(), Pel(Stance(), 0, 0)),
				K(0.10f, S1, Pel(S1, 0, -9, -3.f)),
				K(0.30f, S2, Pel(S2, 0, -12, -4.f)),
				K(0.55f, S3, Pel(S3, 0, -4, -1.f)),
				K(0.80f, Stance(), Pel(Stance(), 0, 0))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- parry: shield punch and sweep out of the guard (starts in Guard)
		{
			FClip C; C.Name = TEXT("Parry"); C.Duration = 0.55f;
			FPose Pu = Guard();
			Add(Pu, TEXT("pelvis"), 0, 0, 14);
			Add(Pu, TEXT("spine_01"), -6, 0, 6);
			Add(Pu, TEXT("spine_02"), -9, 0, 12);
			Add(Pu, TEXT("spine_03"), -4, 0, 8);
			Add(Pu, TEXT("neck_01"), 5, 0, -12);
			Add(Pu, TEXT("head"), 5, 0, -14);
			Add(Pu, TEXT("upperarm_l"), 86, 30, 0);
			Add(Pu, TEXT("lowerarm_l"), 72, -10, 0);
			Add(Pu, TEXT("hand_l"), -4, 0, 0);
			Add(Pu, TEXT("upperarm_r"), 8, -18, 0);
			Add(Pu, TEXT("lowerarm_r"), 102, 0, 0);
			Add(Pu, TEXT("hand_r"), 0, -22, 0);
			SetLeg(Pu, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), 34, -50, 16, -5);
			SetLeg(Pu, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), -18, -24, 16, 5);

			FPose Sw = Guard();
			Add(Sw, TEXT("pelvis"), 0, 0, 10);
			Add(Sw, TEXT("spine_02"), -6, 0, 2);
			Add(Sw, TEXT("upperarm_l"), 78, 6, 0);
			Add(Sw, TEXT("lowerarm_l"), 88, -10, 0);
			Add(Sw, TEXT("upperarm_r"), 12, -14, 0);
			Add(Sw, TEXT("lowerarm_r"), 96, 0, 0);

			FPose Settle = Mix(Guard(), Sw, 0.25f);
			C.Keys = {
				K(0.f, Guard(), Pel(Guard(), 0.5f, 1.f, -0.5f)),
				K(0.08f, Pu, Pel(Pu, 1, 4)),
				K(0.20f, Sw, Pel(Sw, 0, 2)),
				K(0.36f, Settle, Pel(Settle, 0.5f, 1.5f, 0)),
				K(0.55f, Guard(), Pel(Guard(), 0.5f, 1.f, -0.5f))
			};
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- swim (loop, prone breaststroke)
		{
			FClip C; C.Name = TEXT("Swim"); C.Duration = 1.1f;
			const int32 N = 8;
			for (int32 i = 0; i <= N; ++i)
			{
				const float Ph = Phase(i, N);
				const float Cs = FMath::Cos(Ph);
				const float Sn = FMath::Sin(Ph);
				FPose P;
				Add(P, TEXT("pelvis"), -76, 4.f * Sn, 0);
				Add(P, TEXT("spine_01"), 6, 0, 0);
				Add(P, TEXT("spine_02"), 8, 0, 0);
				Add(P, TEXT("spine_03"), 10, 0, 0);
				Add(P, TEXT("neck_01"), 28, 0, 0);
				Add(P, TEXT("head"), 26, 0, 0);
				Add(P, TEXT("upperarm_l"), 158.f + 18.f * Cs, 26.f + 38.f * Sn, 0);
				Add(P, TEXT("upperarm_r"), 158.f + 18.f * Cs, -(26.f + 38.f * Sn), 0);
				Add(P, TEXT("lowerarm_l"), 14.f - 24.f * Sn, 0, 0);
				Add(P, TEXT("lowerarm_r"), 14.f - 24.f * Sn, 0, 0);
				Add(P, TEXT("hand_l"), -10, 0, 0);
				Add(P, TEXT("hand_r"), -10, 0, 0);
				Add(P, TEXT("thigh_l"), -6.f + 16.f * FMath::Sin(2.f * Ph), 0, 0);
				Add(P, TEXT("thigh_r"), -6.f - 16.f * FMath::Sin(2.f * Ph), 0, 0);
				Add(P, TEXT("calf_l"), -6.f + 12.f * FMath::Sin(2.f * Ph + 0.8f), 0, 0);
				Add(P, TEXT("calf_r"), -6.f - 12.f * FMath::Sin(2.f * Ph + 0.8f), 0, 0);
				Add(P, TEXT("foot_l"), -28, 0, 0);
				Add(P, TEXT("foot_r"), -28, 0, 0);
				C.Keys.Add(K(C.Duration * i / N, P, FVector(0, 18, -50.f + 2.f * FMath::Sin(2.f * Ph))));
			}
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- climb (loop, wall climb)
		{
			FClip C; C.Name = TEXT("Climb"); C.Duration = 0.8f;
			const int32 N = 8;
			for (int32 i = 0; i <= N; ++i)
			{
				const float Ph = Phase(i, N);
				const float Sn = FMath::Sin(Ph);
				FPose P;
				Add(P, TEXT("pelvis"), 0, 0, -6.f * Sn);
				Add(P, TEXT("spine_01"), -4, 0, 0);
				Add(P, TEXT("spine_02"), -5, 0, 8.f * Sn);
				Add(P, TEXT("spine_03"), -5, 0, 4.f * Sn);
				Add(P, TEXT("neck_01"), 6, 0, 0);
				Add(P, TEXT("head"), 10, 0, 0);
				Add(P, TEXT("upperarm_l"), 138.f + 32.f * Sn, 10, 0);
				Add(P, TEXT("lowerarm_l"), 48.f - 22.f * Sn, 0, 0);
				Add(P, TEXT("hand_l"), -20, 0, 0);
				Add(P, TEXT("upperarm_r"), 138.f - 32.f * Sn, -10, 0);
				Add(P, TEXT("lowerarm_r"), 48.f + 22.f * Sn, 0, 0);
				Add(P, TEXT("hand_r"), -20, 0, 0);
				Add(P, TEXT("thigh_l"), 42.f - 28.f * Sn, 14, 0);
				Add(P, TEXT("calf_l"), -72.f + 22.f * Sn, 0, 0);
				Add(P, TEXT("foot_l"), -12, 0, 0);
				Add(P, TEXT("thigh_r"), 42.f + 28.f * Sn, -14, 0);
				Add(P, TEXT("calf_r"), -72.f - 22.f * Sn, 0, 0);
				Add(P, TEXT("foot_r"), -12, 0, 0);
				C.Keys.Add(K(C.Duration * i / N, P, FVector(0, 6, -4.f + 2.f * FMath::Sin(2.f * Ph))));
			}
			Clips.Add(MoveTemp(C));
		}

		// ---------------------------------------------------------------- crawl (loop, on hands and knees)
		{
			FClip C; C.Name = TEXT("Crawl"); C.Duration = 0.96f;
			const int32 N = 12;
			// Pelvis pitched forward so the spine lies almost horizontal (chest slightly higher than
			// the hips); shoulder chain angle is TorsoPitch + Spine = -81 degrees from vertical.
			const float TorsoPitch = -85.f;
			// Arm cycle (phase, upper arm, lower arm): hand planted ahead at phase 0, sweeps back under
			// the shoulder while it carries the weight, then lifts with a folded elbow and reaches
			// forward again.
			const TArray<FCycleKey> Arm = {
				{0.00f, 102,   6, 0},   // planted ahead, elbow almost straight
				{0.14f,  80,   8, 0},   // weight rolls over the hand
				{0.28f,  64,  12, 0},   // arm vertical under the shoulder
				{0.42f,  50,  14, 0},   // pushing back
				{0.52f,  46,  42, 0},   // hand lifts, elbow folds
				{0.64f,  68,  74, 0},   // swing under the chest
				{0.78f,  94,  46, 0},   // reaching forward
				{0.90f, 104,  18, 0}
			};
			// Leg cycle (phase, thigh, calf, foot): knee under the hip at phase 0 with the shin flat
			// behind; the knee slides back, lifts, comes forward and is set down ahead again.
			const TArray<FCycleKey> Leg = {
				{0.00f,  93, -100, -44},  // knee forward under the hip, shin flat
				{0.25f,  73,  -78, -44},  // shin dragged back
				{0.46f,  81,  -66, -28},  // knee lifts
				{0.62f, 108,  -98, -22},  // knee swings forward, lifted
				{0.78f, 113, -122, -28},  // knee set down ahead
				{0.90f, 103, -110, -40}
			};
			for (int32 i = 0; i <= N; ++i)
			{
				const float P = static_cast<float>(i) / static_cast<float>(N);
				const float S = FMath::Sin(2.f * PI * P);
				const float S2 = FMath::Sin(4.f * PI * P);
				float LU, LL, Dummy, RU, RL, RT, RC, RF, LT, LC, LF;
				EvalCycle(Arm, P, LU, LL, Dummy);          // left arm in phase with the right leg
				EvalCycle(Arm, P + 0.5f, RU, RL, Dummy);   // right arm in phase with the left leg
				EvalCycle(Leg, P, RT, RC, RF);             // right leg forward at phase 0
				EvalCycle(Leg, P + 0.5f, LT, LC, LF);      // left leg half a cycle later

				FPose Po;
				Add(Po, TEXT("pelvis"), TorsoPitch, 2.5f * S, -6.f * S);
				Add(Po, TEXT("spine_01"), 0, 0, 1.5f * S);
				Add(Po, TEXT("spine_02"), 2, 0, 5.f * S);
				Add(Po, TEXT("spine_03"), 2, 0, 3.f * S);
				Add(Po, TEXT("neck_01"), 42, 0, -2.f * S);
				Add(Po, TEXT("head"), 36, 0, -2.f * S);
				Add(Po, TEXT("clavicle_l"), 0, 0, -4);
				Add(Po, TEXT("upperarm_l"), LU, 10, 0);
				Add(Po, TEXT("lowerarm_l"), LL, 0, 0);
				Add(Po, TEXT("hand_l"), -34, 0, 0);
				Add(Po, TEXT("clavicle_r"), 0, 0, 4);
				Add(Po, TEXT("upperarm_r"), RU, -10, 0);
				Add(Po, TEXT("lowerarm_r"), RL, 0, 0);
				Add(Po, TEXT("hand_r"), -34, 0, 0);
				SetLeg(Po, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), LT, LC, LF, -7.f);
				SetLeg(Po, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), RT, RC, RF, 7.f);
				C.Keys.Add(K(C.Duration * P, Po, FVector(2.0f * S, 4, -52.f + 1.2f * S2)));
			}
			Clips.Add(MoveTemp(C));
		}

		return Clips;
	}
}
TArray<FString> UKronenfallAnimBuilder::KnightClipNames()
{
	TArray<FString> Names;
	for (const KFAnimAuthor::FClip& C : KFAnimAuthor::BuildClips())
	{
		Names.Add(C.Name);
	}
	return Names;
}

#if WITH_EDITOR
namespace
{
	FQuat DeltaToQuat(const FVector& D)
	{
		const FQuat Qx(FVector(1, 0, 0), FMath::DegreesToRadians(D.X));
		const FQuat Qy(FVector(0, 1, 0), FMath::DegreesToRadians(D.Y));
		const FQuat Qz(FVector(0, 0, 1), FMath::DegreesToRadians(D.Z));
		return Qz * Qy * Qx;
	}

	float SoaLane(const ozz::math::SimdFloat4& V, int32 Lane)
	{
		switch (Lane)
		{
		case 0: return ozz::math::GetX(V);
		case 1: return ozz::math::GetY(V);
		case 2: return ozz::math::GetZ(V);
		default: return ozz::math::GetW(V);
		}
	}

	struct FRefRig
	{
		TArray<FString> Names;
		TArray<FName> FNames;
		TArray<int32> Parents;
		TArray<FTransform> L0;     // local reference transforms
		TArray<FTransform> W0;     // character-space reference transforms
		TArray<TArray<int32>> Children;
		TArray<int32> DfsToUe;     // ozz runtime joint index -> UE bone index
		TArray<int32> UeToDfs;
		int32 Pelvis = INDEX_NONE;
	};

	void SolvePose(const FRefRig& Rig, const KFAnimAuthor::FPose& Pose, const FVector& PelvisOff, TArray<FTransform>& OutLocal, TArray<FQuat>& OutChain)
	{
		const int32 Num = Rig.Names.Num();
		OutLocal.SetNum(Num);
		OutChain.SetNum(Num);
		for (int32 i = 0; i < Num; ++i)
		{
			const int32 Par = Rig.Parents[i];
			const FVector* D = Pose.Find(Rig.FNames[i]);
			const FQuat Dq = D ? DeltaToQuat(*D) : FQuat::Identity;
			const FQuat Chain = (Par >= 0 ? OutChain[Par] : FQuat::Identity) * Dq;
			OutChain[i] = Chain;
			const FQuat ParentRestRot = Par >= 0 ? Rig.W0[Par].GetRotation() : FQuat::Identity;
			FQuat LocalRot = (ParentRestRot.Inverse() * Dq * ParentRestRot) * Rig.L0[i].GetRotation();
			OutLocal[i].SetRotation(LocalRot.GetNormalized());
			FVector LocalTrans = Rig.L0[i].GetTranslation();
			if (i == Rig.Pelvis)
			{
				// Authoring offsets are in cm; the UE skeleton reference pose and the anim data model store metres.
				LocalTrans += ParentRestRot.Inverse().RotateVector(PelvisOff * 0.01f);
			}
			OutLocal[i].SetTranslation(LocalTrans);
			OutLocal[i].SetScale3D(Rig.L0[i].GetScale3D());
		}
	}

	void BuildOzzJoint(const FRefRig& Rig, int32 Ue, ozz::animation::offline::RawSkeleton::Joint& Out)
	{
		const FTransform& L = Rig.L0[Ue];
		Out.name = TCHAR_TO_UTF8(*Rig.Names[Ue]);
		const FVector T = L.GetTranslation();
		const FQuat Q = L.GetRotation();
		const FVector S = L.GetScale3D();
		Out.transform.translation = ozz::math::Float3(static_cast<float>(T.X), static_cast<float>(T.Y), static_cast<float>(T.Z));
		Out.transform.rotation = ozz::math::Quaternion(static_cast<float>(Q.X), static_cast<float>(Q.Y), static_cast<float>(Q.Z), static_cast<float>(Q.W));
		Out.transform.scale = ozz::math::Float3(static_cast<float>(S.X), static_cast<float>(S.Y), static_cast<float>(S.Z));
		Out.children.resize(Rig.Children[Ue].Num());
		for (int32 c = 0; c < Rig.Children[Ue].Num(); ++c)
		{
			BuildOzzJoint(Rig, Rig.Children[Ue][c], Out.children[c]);
		}
	}
}
#endif

FString UKronenfallAnimBuilder::BakeKnightClips()
{
#if WITH_EDITOR
	using namespace ozz::animation;
	using namespace ozz::animation::offline;

	USkeleton* Skeleton = LoadObject<USkeleton>(nullptr, TEXT("/Game/Characters/DarkKnight/Character/SK_Knight_Skeleton.SK_Knight_Skeleton"));
	if (!Skeleton)
	{
		return TEXT("FAIL skeleton missing");
	}
	USkeletalMesh* PreviewMesh = Skeleton->GetPreviewMesh();
	if (!PreviewMesh)
	{
		PreviewMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/DarkKnight/Character/SK_Knight.SK_Knight"));
	}

	const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
	FRefRig Rig;
	const int32 Num = Ref.GetNum();
	Rig.Names.SetNum(Num);
	Rig.FNames.SetNum(Num);
	Rig.Parents.SetNum(Num);
	Rig.L0 = Ref.GetRefBonePose();
	Rig.W0.SetNum(Num);
	Rig.Children.SetNum(Num);
	for (int32 i = 0; i < Num; ++i)
	{
		Rig.Names[i] = Ref.GetBoneName(i).ToString();
		Rig.FNames[i] = Ref.GetBoneName(i);
		Rig.Parents[i] = Ref.GetParentIndex(i);
		if (Rig.Parents[i] >= 0)
		{
			Rig.Children[Rig.Parents[i]].Add(i);
		}
		if (Rig.Names[i] == TEXT("pelvis"))
		{
			Rig.Pelvis = i;
		}
	}
	for (int32 i = 0; i < Num; ++i)
	{
		// UE's FTransform A * B applies A first, then B (rotation = B.Rot * A.Rot), so the local rest transform
		// must be the left operand here. With "parent * local" the rest rotations come out reversed and the
		// poses rotate around the wrong axes.
		Rig.W0[i] = Rig.Parents[i] >= 0 ? Rig.L0[i] * Rig.W0[Rig.Parents[i]] : Rig.L0[i];
	}
	for (int32 i = 0; i < Num; ++i)
	{
		const FVector P0 = Rig.W0[i].GetTranslation() * 100.f;
		FString ChildInfo = TEXT("-");
		if (Rig.Children[i].Num() > 0)
		{
			const int32 C0 = Rig.Children[i][0];
			const FVector Off = (Rig.W0[C0].GetTranslation() - Rig.W0[i].GetTranslation()) * 100.f;
			ChildInfo = FString::Printf(TEXT("%s off=(%.1f %.1f %.1f)"), *Rig.Names[C0], Off.X, Off.Y, Off.Z);
		}
		UE_LOG(LogKronenfall, Display, TEXT("KF_RIG %s par=%s pos=(%.1f %.1f %.1f) %s"), *Rig.Names[i], Rig.Parents[i] >= 0 ? *Rig.Names[Rig.Parents[i]] : TEXT("-"), P0.X, P0.Y, P0.Z, *ChildInfo);
	}
	for (int32 i = 0; i < Num; ++i)
	{
		// UE's FTransform A * B applies A first, then B (rotation = B.Rot * A.Rot), so the local rest transform
		// must be the left operand here. With "parent * local" the rest rotations come out reversed and the
		// poses rotate around the wrong axes.
		Rig.W0[i] = Rig.Parents[i] >= 0 ? Rig.L0[i] * Rig.W0[Rig.Parents[i]] : Rig.L0[i];
	}
	// ozz joint order = depth-first pre-order over the UE hierarchy.
	TFunction<void(int32)> Visit = [&](int32 b)
	{
		Rig.UeToDfs[b] = Rig.DfsToUe.Num();
		Rig.DfsToUe.Add(b);
		for (int32 c : Rig.Children[b])
		{
			Visit(c);
		}
	};
	Rig.UeToDfs.Init(INDEX_NONE, Num);
	for (int32 i = 0; i < Num; ++i)
	{
		if (Rig.Parents[i] < 0)
		{
			Visit(i);
		}
	}
	if (Rig.Pelvis == INDEX_NONE)
	{
		return TEXT("FAIL pelvis missing");
	}

	// ozz reference skeleton.
	RawSkeleton RawSkel;
	TArray<int32> Roots;
	for (int32 i = 0; i < Num; ++i)
	{
		if (Rig.Parents[i] < 0)
		{
			Roots.Add(i);
		}
	}
	RawSkel.roots.resize(Roots.Num());
	for (int32 r = 0; r < Roots.Num(); ++r)
	{
		BuildOzzJoint(Rig, Roots[r], RawSkel.roots[r]);
	}
	SkeletonBuilder SkeletonBuilder;
	ozz::unique_ptr<ozz::animation::Skeleton> OzzSkel = SkeletonBuilder(RawSkel);
	if (!OzzSkel || OzzSkel->num_joints() != Num)
	{
		return FString::Printf(TEXT("FAIL ozz skeleton (%d joints vs %d)"), OzzSkel ? OzzSkel->num_joints() : -1, Num);
	}

	const TArray<KFAnimAuthor::FClip> Clips = KFAnimAuthor::BuildClips();
	const float Fps = 30.f;
	TArray<FString> Parts;
	int32 OkCount = 0;

	for (const KFAnimAuthor::FClip& Clip : Clips)
	{
		const FString AssetName = TEXT("A_KF_") + Clip.Name;
		const FString PackageName = TEXT("/Game/Characters/DarkKnight/Animations/") + AssetName;
		const float End = FMath::Max(0.01f, Clip.Duration);
		const float LastTime = End - 0.0005f;

		// 1) authored keys -> local space -> ozz RawAnimation
		RawAnimation RawAnim;
		RawAnim.duration = End;
		RawAnim.tracks.resize(Num);
		TArray<FTransform> Local;
		TArray<FQuat> Chain;
		for (const KFAnimAuthor::FKey& Key : Clip.Keys)
		{
			SolvePose(Rig, Key.Pose, Key.Pelvis, Local, Chain);
			const float T = FMath::Clamp(Key.Time, 0.f, LastTime);
			for (int32 J = 0; J < Num; ++J)
			{
				const int32 Ue = Rig.DfsToUe[J];
				const FTransform& L = Local[Ue];
				const FVector Tr = L.GetTranslation();
				const FQuat Q = L.GetRotation();
				RawAnimation::TranslationKey TK;
				TK.time = T;
				TK.value = ozz::math::Float3(static_cast<float>(Tr.X), static_cast<float>(Tr.Y), static_cast<float>(Tr.Z));
				RawAnim.tracks[J].translations.push_back(TK);
				RawAnimation::RotationKey RK;
				RK.time = T;
				RK.value = ozz::math::Quaternion(static_cast<float>(Q.X), static_cast<float>(Q.Y), static_cast<float>(Q.Z), static_cast<float>(Q.W));
				RawAnim.tracks[J].rotations.push_back(RK);
				// Scale stays at the reference value: key it once, constant.
				if (RawAnim.tracks[J].scales.empty())
				{
					const FVector S = L.GetScale3D();
					RawAnimation::ScaleKey SK;
					SK.time = 0.f;
					SK.value = ozz::math::Float3(static_cast<float>(S.X), static_cast<float>(S.Y), static_cast<float>(S.Z));
					RawAnim.tracks[J].scales.push_back(SK);
				}
			}
		}
		if (!RawAnim.Validate())
		{
			Parts.Add(FString::Printf(TEXT("%s=FAIL(raw)"), *Clip.Name));
			continue;
		}

		// 2) build the compressed ozz animation
		AnimationBuilder Builder;
		ozz::unique_ptr<Animation> OzzAnim = Builder(RawAnim);
		if (!OzzAnim)
		{
			Parts.Add(FString::Printf(TEXT("%s=FAIL(build)"), *Clip.Name));
			continue;
		}

		// 3) sample at 30 fps through the ozz runtime SamplingJob
		const int32 NumFrames = FMath::Max(1, FMath::RoundToInt(End * Fps));
		TArray<TArray<FVector>> Pos;
		TArray<TArray<FQuat>> Rot;
		Pos.SetNum(Num);
		Rot.SetNum(Num);
		TArray<ozz::math::SoaTransform> Locals;
		Locals.SetNumZeroed(OzzSkel->num_soa_joints());
		SamplingJob::Context Context(OzzSkel->num_joints());
		bool bSampleOk = true;
		for (int32 f = 0; f <= NumFrames; ++f)
		{
			SamplingJob Job;
			Job.animation = OzzAnim.get();
			Job.context = &Context;
			Job.ratio = static_cast<float>(f) / static_cast<float>(NumFrames);
			Job.output = ozz::span<ozz::math::SoaTransform>(Locals.GetData(), static_cast<size_t>(Locals.Num()));
			if (!Job.Run())
			{
				bSampleOk = false;
				break;
			}
			for (int32 J = 0; J < Num; ++J)
			{
				const int32 Ue = Rig.DfsToUe[J];
				const ozz::math::SoaTransform& S = Locals[J / 4];
				const int32 Lane = J % 4;
				Pos[Ue].Add(FVector(SoaLane(S.translation.x, Lane), SoaLane(S.translation.y, Lane), SoaLane(S.translation.z, Lane)));
				FQuat Q(SoaLane(S.rotation.x, Lane), SoaLane(S.rotation.y, Lane), SoaLane(S.rotation.z, Lane), SoaLane(S.rotation.w, Lane));
				Q.Normalize();
				Rot[Ue].Add(Q);
			}
		}
		if (!bSampleOk)
		{
			Parts.Add(FString::Printf(TEXT("%s=FAIL(sample)"), *Clip.Name));
			continue;
		}

		// 4) write the UE AnimSequence. A file from an earlier bake is deleted first: CreatePackage on an
		// existing asset yields a partially loaded package that SavePackage refuses to write.
		const FString FileName = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		IFileManager::Get().Delete(*FileName, false, true, true);
		UPackage* Package = CreatePackage(*PackageName);
		if (!Package)
		{
			Parts.Add(FString::Printf(TEXT("%s=FAIL(package)"), *Clip.Name));
			continue;
		}
		UAnimSequence* Seq = NewObject<UAnimSequence>(Package, FName(*AssetName), RF_Public | RF_Standalone);
		if (!Seq)
		{
			Parts.Add(FString::Printf(TEXT("%s=FAIL(object)"), *Clip.Name));
			continue;
		}
		Seq->SetSkeleton(Skeleton);
		if (PreviewMesh)
		{
			Seq->SetPreviewMesh(PreviewMesh);
		}
		IAnimationDataController& Controller = Seq->GetController();
		Controller.InitializeModel();
		Controller.OpenBracket(FText::FromString(TEXT("Kronenfall ozz bake")), false);
		// Explicit frame count: SetPlayLength(seconds) truncates fractional frames, which leaves the model
		// with fewer keys than the sampled arrays and makes SetBoneTrackKeys drop the tracks.
		Controller.SetFrameRate(FFrameRate(30, 1), false);
		Controller.SetNumberOfFrames(FFrameNumber(NumFrames), false);
		bool bKeysOk = true;
		for (int32 i = 0; i < Num; ++i)
		{
			TArray<FVector> Scale;
			Scale.Init(Rig.L0[i].GetScale3D(), Pos[i].Num());
			bKeysOk &= Controller.AddBoneCurve(Rig.FNames[i], false);
			bKeysOk &= Controller.SetBoneTrackKeys(Rig.FNames[i], Pos[i], Rot[i], Scale, false);
		}
		Controller.NotifyPopulated();
		Controller.CloseBracket(false);
		// Read back the model dimensions before compression/saving. (UE 5.8 keeps the bone curve data in a
		// transform provider, so FBoneAnimationTrack::InternalTrackData is not a usable readback here.)
		bool bModelOk = false;
		FString ModelInfo = TEXT("no model");
		if (const IAnimationDataModel* CheckModel = Seq->GetDataModel())
		{
			ModelInfo = FString::Printf(TEXT("frames=%d/%d tracks=%d/%d keys=%d/%d"), CheckModel->GetNumberOfFrames(), NumFrames, CheckModel->GetNumBoneTracks(), Num, CheckModel->GetNumberOfKeys(), NumFrames + 1);
			bModelOk = CheckModel->GetNumberOfFrames() == NumFrames && CheckModel->GetNumBoneTracks() == Num && CheckModel->GetNumberOfKeys() == NumFrames + 1;
		}
		if (!bModelOk)
		{
			Parts.Add(FString::Printf(TEXT("%s=FAIL(keys=%d %s)"), *Clip.Name, bKeysOk ? 1 : 0, *ModelInfo));
			continue;
		}
		Seq->RefreshCacheData();
		Seq->PostEditChange();
		// Builds the compressed runtime data (what AnimSingleNode plays); without it the asset crashes at play time.
		Seq->CacheDerivedDataForCurrentPlatform();
		Seq->MarkPackageDirty();

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Seq, *FileName, SaveArgs);
		if (!bSaved || !bKeysOk)
		{
			Parts.Add(FString::Printf(TEXT("%s=FAIL(save=%d keys=%d)"), *Clip.Name, bSaved ? 1 : 0, bKeysOk ? 1 : 0));
			continue;
		}
		++OkCount;
		Parts.Add(FString::Printf(TEXT("%s=%.2fs/%df"), *Clip.Name, End, NumFrames + 1));
	}
	return FString::Printf(TEXT("baked=%d/%d [%s]"), OkCount, Clips.Num(), *FString::Join(Parts, TEXT(" ")));
#else
	return TEXT("bake requires editor build");
#endif
}
