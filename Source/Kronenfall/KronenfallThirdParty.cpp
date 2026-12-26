#include "KronenfallThirdParty.h"
#include "Kronenfall.h"

#include "FastNoiseLite.h"
#include "meshoptimizer.h"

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

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>

#include "EffekseerSystemComponent.h"

namespace
{
	// Ozz: depth-first joint order of the test skeleton.
	ozz::animation::offline::RawSkeleton::Joint MakeOzzJoint(const char* Name, float Z)
	{
		ozz::animation::offline::RawSkeleton::Joint Joint;
		Joint.name = Name;
		Joint.transform.translation = ozz::math::Float3(0.f, 0.f, Z);
		Joint.transform.rotation = ozz::math::Quaternion::identity();
		Joint.transform.scale = ozz::math::Float3(1.f, 1.f, 1.f);
		return Joint;
	}

	FString OzzSelfTest()
	{
		using namespace ozz::animation;
		using namespace ozz::animation::offline;
		RawSkeleton Raw;
		Raw.roots.resize(1);
		Raw.roots[0] = MakeOzzJoint("root", 0.f);
		Raw.roots[0].children.resize(1);
		Raw.roots[0].children[0] = MakeOzzJoint("upperarm", 1.f);
		SkeletonBuilder SkeletonBuilder;
		ozz::unique_ptr<Skeleton> Skeleton = SkeletonBuilder(Raw);
		if (!Skeleton)
		{
			return TEXT("ozz=FAIL(skeleton)");
		}
		RawAnimation RawAnim;
		RawAnim.duration = 1.f;
		RawAnim.tracks.resize(2);
		RawAnimation::RotationKey K0;
		K0.time = 0.f;
		K0.value = ozz::math::Quaternion::identity();
		RawAnimation::RotationKey K1;
		K1.time = 1.f;
		K1.value = ozz::math::Quaternion::FromAxisAngle(ozz::math::Float3(1.f, 0.f, 0.f), 0.785398f);
		RawAnim.tracks[1].rotations.push_back(K0);
		RawAnim.tracks[1].rotations.push_back(K1);
		RawAnimation::TranslationKey T0;
		T0.time = 0.f;
		T0.value = ozz::math::Float3(0.f, 0.f, 0.f);
		RawAnimation::TranslationKey T1;
		T1.time = 1.f;
		T1.value = ozz::math::Float3(0.f, 0.f, 0.f);
		RawAnim.tracks[0].translations.push_back(T0);
		RawAnim.tracks[0].translations.push_back(T1);
		T0.value = ozz::math::Float3(0.f, 0.f, 1.f);
		T1.value = ozz::math::Float3(0.f, 0.f, 1.f);
		RawAnim.tracks[1].translations.push_back(T0);
		RawAnim.tracks[1].translations.push_back(T1);
		AnimationBuilder Builder;
		ozz::unique_ptr<Animation> Animation = Builder(RawAnim);
		if (!Animation)
		{
			return TEXT("ozz=FAIL(animation)");
		}
		TArray<ozz::math::SoaTransform> Locals;
		Locals.SetNumZeroed(Skeleton->num_soa_joints());
		SamplingJob::Context Context(Skeleton->num_joints());
		SamplingJob Job;
		Job.animation = Animation.get();
		Job.context = &Context;
		Job.ratio = 0.5f;
		Job.output = ozz::span<ozz::math::SoaTransform>(Locals.GetData(), static_cast<size_t>(Locals.Num()));
		if (!Job.Run())
		{
			return TEXT("ozz=FAIL(sample)");
		}
		const float Angle = 2.f * FMath::Acos(FMath::Min(1.f, ozz::math::GetY(Locals[0].rotation.w)));
		return FString::Printf(TEXT("ozz=OK(joints=%d sample=%.3frad)"), Skeleton->num_joints(), Angle);
	}

	FString JoltSelfTest()
	{
		using namespace JPH;
		using namespace JPH::literals;
		constexpr ObjectLayer NonMoving = 0;
		constexpr ObjectLayer Moving = 1;
		constexpr uint NumLayers = 2;
		constexpr BroadPhaseLayer BpNonMoving(0);
		constexpr BroadPhaseLayer BpMoving(1);

		RegisterDefaultAllocator();
		Factory::sInstance = new Factory();
		RegisterTypes();
		FString Result;
		{
			TempAllocatorImpl Temp(4 * 1024 * 1024);
			JobSystemThreadPool Jobs(cMaxPhysicsJobs, cMaxPhysicsBarriers, 1);
			BroadPhaseLayerInterfaceTable BpTable(NumLayers, NumLayers);
			BpTable.MapObjectToBroadPhaseLayer(NonMoving, BpNonMoving);
			BpTable.MapObjectToBroadPhaseLayer(Moving, BpMoving);
			ObjectLayerPairFilterTable ObjPair(NumLayers);
			ObjPair.EnableCollision(Moving, NonMoving);
			ObjectVsBroadPhaseLayerFilterTable ObjVsBp(BpTable, NumLayers, ObjPair, NumLayers);

			PhysicsSystem Physics;
			Physics.Init(512, 0, 512, 256, BpTable, ObjVsBp, ObjPair);
			BodyInterface& Bodies = Physics.GetBodyInterface();
			BoxShapeSettings FloorSettings(Vec3(50.f, 1.f, 50.f));
			FloorSettings.SetEmbedded();
			ShapeRefC FloorShape = FloorSettings.Create().Get();
			const BodyID Floor = Bodies.CreateAndAddBody(BodyCreationSettings(FloorShape, RVec3(0.0_r, -1.0_r, 0.0_r), Quat::sIdentity(), EMotionType::Static, NonMoving), EActivation::DontActivate);
			const BodyID Ball = Bodies.CreateAndAddBody(BodyCreationSettings(new SphereShape(0.5f), RVec3(0.0_r, 4.0_r, 0.0_r), Quat::sIdentity(), EMotionType::Dynamic, Moving), EActivation::Activate);
			for (int32 Step = 0; Step < 90; ++Step)
			{
				Physics.Update(1.0f / 60.0f, 1, &Temp, &Jobs);
			}
			const Vec3 Pos = Bodies.GetCenterOfMassPosition(Ball);
			Result = FString::Printf(TEXT("jolt=OK(sphereY=%.3f bodies=%u)"), Pos.GetY(), Physics.GetNumBodies());
			Bodies.RemoveBody(Ball);
			Bodies.RemoveBody(Floor);
			Bodies.DestroyBody(Ball);
			Bodies.DestroyBody(Floor);
		}
		UnregisterTypes();
		delete Factory::sInstance;
		Factory::sInstance = nullptr;
		return Result;
	}
}

FString UKronenfallThirdParty::Versions()
{
	return FString::Printf(TEXT("FastNoiseLite, meshoptimizer, ozz-animation, Jolt Physics, Effekseer 1.80.8 (EffekseerForUE plugin %s)"),
		*UEffekseerSystemComponent::StaticClass()->GetName());
}

FString UKronenfallThirdParty::SelfTest()
{
	// FastNoiseLite
	FastNoiseLite Noise;
	Noise.SetNoiseType(FastNoiseLite::NoiseType_Perlin);
	Noise.SetSeed(1337);
	Noise.SetFrequency(0.01f);
	const float NoiseValue = Noise.GetNoise(0.5f, 0.5f);

	// meshoptimizer: 10 x 10 quad grid (600 indices) simplified to 33 %.
	{
		const int32 N = 10;
		TArray<float> Verts;
		for (int32 Y = 0; Y <= N; ++Y)
		{
			for (int32 X = 0; X <= N; ++X)
			{
				Verts.Add(static_cast<float>(X));
				Verts.Add(static_cast<float>(Y));
				Verts.Add(0.1f * static_cast<float>((X * 7 + Y * 13) % 5));
			}
		}
		TArray<uint32> Indices;
		for (int32 Y = 0; Y < N; ++Y)
		{
			for (int32 X = 0; X < N; ++X)
			{
				const uint32 A = static_cast<uint32>(Y * (N + 1) + X);
				Indices.Append({A, A + 1, A + static_cast<uint32>(N + 1), A + 1, A + static_cast<uint32>(N + 2), A + static_cast<uint32>(N + 1)});
			}
		}
		TArray<uint32> Out;
		Out.SetNumZeroed(Indices.Num());
		float Error = 0.f;
		const size_t Count = meshopt_simplify(Out.GetData(), Indices.GetData(), static_cast<size_t>(Indices.Num()), Verts.GetData(),
			static_cast<size_t>((N + 1) * (N + 1)), sizeof(float) * 3, 200, 0.05f, 0, &Error);
		meshopt_optimizeVertexCache(Out.GetData(), Out.GetData(), Count, static_cast<size_t>((N + 1) * (N + 1)));
		return FString::Printf(TEXT("FastNoiseLite=OK(noise=%.4f) meshoptimizer=OK(%d->%d indices, err=%.4f) %s %s effekseer=OK(%s)"),
			NoiseValue, Indices.Num(), static_cast<int32>(Count), Error, *OzzSelfTest(), *JoltSelfTest(), *UEffekseerSystemComponent::StaticClass()->GetName());
	}
}
