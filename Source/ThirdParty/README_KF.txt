Kronenfall third-party C++ libraries (Source/ThirdParty)
=========================================================
All modules are UBT External modules (type ModuleType.External): add the module name to
PrivateDependencyModuleNames / PublicDependencyModuleNames of the consuming module (Kronenfall.Build.cs).
Headers come from the module's include path; Windows x64 static libs (MSVC, /MD, /O2, C++17, Release)
live in lib/Win64. Wrappers must include third-party headers after CoreMinimal and around
THIRD_PARTY_INCLUDES_START / THIRD_PARTY_INCLUDES_END.

1) FastNoiseLite  (module "FastNoiseLite", header only, MIT)
   #include "FastNoiseLite.h"
   FastNoiseLite n;
   n.SetNoiseType(FastNoiseLite::NoiseType_Perlin);   // or NoiseType_OpenSimplex2, ...
   n.SetSeed(1337);
   n.SetFrequency(0.01f);
   float v = n.GetNoise(x, y);        // 2D, result about -1..1
   float w = n.GetNoise(x, y, z);     // 3D
   Smoke: "FastNoiseLite getnoise(0.5,0.5)=0.00999 getnoise(12.25,7.5)=0.16923"

2) MeshOpt  (module "MeshOpt", lib MeshOpt.lib, MIT)
   #include "meshoptimizer.h"
   // Simplest: 10x10 quad grid (121 verts float[3], 600 indices) -> 198 indices.
   float err = 0.f;
   size_t n = meshopt_simplify(dst_indices, src_indices, src_index_count, vertex_positions,
                               vertex_count, sizeof(float) * 3, target_index_count, target_error,
                               0 /*options*/, &err);
   meshopt_optimizeVertexCache(dst_indices, dst_indices, n, vertex_count);
   meshopt_optimizeVertexFetch(vertices, dst_indices, n, vertices, vertex_count, vertex_stride);
   Smoke: "MeshOpt in=600 out=198 err=0.03306"
   Other useful calls: meshopt_generateVertexRemap, meshopt_generateShadowIndexBuffer.

3) Ozz  (module "Ozz", lib ozz.lib = base + animation runtime + animation offline, MIT)
   Headers: "ozz/animation/offline/raw_skeleton.h", ".../skeleton_builder.h", ".../raw_animation.h",
   ".../animation_builder.h", "ozz/animation/runtime/skeleton.h", ".../animation.h", ".../sampling_job.h",
   ".../local_to_model_job.h", "ozz/base/maths/simd_math.h", "ozz/base/maths/soa_transform.h",
   "ozz/base/span.h", "ozz/base/memory/unique_ptr.h"
   using namespace ozz::animation; using namespace ozz::animation::offline;
   // Skeleton: joints carry a name, parent-relative bind translation/rotation/scale.
   RawSkeleton raw; raw.roots.resize(1); raw.roots[0] = joint; raw.roots[0].children = { ... };
   SkeletonBuilder sb; ozz::unique_ptr<Skeleton> skel = sb(raw);         // int skel->num_joints()
   // Animation: tracks are indexed like skeleton joints (depth-first order); NO track names.
   // Keyframes are local-space values. Channels without keys sample as 0/identity/1 (SamplingJob does
   // not read the skeleton), so key translations for joints that move.
   RawAnimation anim; anim.duration = 1.f; anim.tracks.resize(skel->num_joints());
   RawAnimation::RotationKey rk; rk.time = t; rk.value = ozz::math::Quaternion::FromAxisAngle(axis, radians);
   anim.tracks[joint_index].rotations.push_back(rk);
   RawAnimation::TranslationKey tk; tk.time = t; tk.value = ozz::math::Float3(x, y, z);
   AnimationBuilder ab; ozz::unique_ptr<Animation> animation = ab(anim);  // ab.SetOptimizeRotation(true) etc.
   // Sampling (SOA): locals[soa_index] holds joints 4*i..4*i+3 in lanes x,y,z,w.
   std::vector<ozz::math::SoaTransform> locals(skel->num_soa_joints());
   SamplingJob::Context ctx(skel->num_soa_joints());   // ctx must outlive sampling; ctx.Resize(...) to reuse
   SamplingJob job; job.animation = animation.get(); job.context = &ctx; job.ratio = 0.f..1.f;
   job.output = ozz::make_span(locals); job.Run();
   float qx = ozz::math::GetY(locals[i / 4].rotation.x);  // lane Y for joint 4*i+1, etc.
   // Model space: LocalToModelJob ltm; ltm.skeleton, ltm.input (locals), ltm.output (Float4x4 per joint); ltm.Run();
   Smoke: "Ozz sample ratio=0.5 upperarm quat=(0.1951 -0.0000 -0.0000 0.9808) angle=0.3926 rad model1=(-0.0000 0.0000 1.0000) model2_z=1.9239"
   Notes: quaternion interpolation is slerp: a 45 degree key at t=1 sampled at ratio 0.5 gives 22.5 degrees.
   Track/joint order in the runtime skeleton is depth-first pre-order (root, children...).

4) Jolt  (module "Jolt", lib Jolt.lib, headers under include/Jolt/..., MIT)
   No extra compile definitions needed in callers (Core.h auto-detects JPH_PLATFORM_WINDOWS /
   JPH_COMPILER_MSVC / SSE2 baseline on MSVC x64; the lib was built the same way, without /arch:AVX).
   #include <Jolt/Jolt.h> + RegisterTypes.h, Core/Factory.h, Core/TempAllocator.h, Core/JobSystemThreadPool.h,
   Physics/PhysicsSystem.h, Physics/Collision/Shape/{BoxShape,SphereShape}.h,
   Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h,
   Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h,
   Physics/Collision/ObjectLayerPairFilterTable.h, Physics/Body/BodyCreationSettings.h
   using namespace JPH; using namespace JPH::literals;
   RegisterDefaultAllocator();
   JPH::Trace = MyTraceFn;  Factory::sInstance = new Factory();  RegisterTypes();
   TempAllocatorImpl temp(4 * 1024 * 1024);
   JobSystemThreadPool jobs(cMaxPhysicsJobs, cMaxPhysicsBarriers, 1);   // or pass nullptr JobSystem? no: ThreadPool
   BroadPhaseLayerInterfaceTable bpTable(2, 2);
   bpTable.MapObjectToBroadPhaseLayer(Layers::NON_MOVING, BroadPhaseLayers::NON_MOVING);
   bpTable.MapObjectToBroadPhaseLayer(Layers::MOVING, BroadPhaseLayers::MOVING);
   ObjectLayerPairFilterTable objPair(2);
   objPair.EnableCollision(Layers::MOVING, Layers::NON_MOVING); objPair.EnableCollision(Layers::MOVING, Layers::MOVING);
   ObjectVsBroadPhaseLayerFilterTable objVsBp(bpTable, 2, objPair, 2);
   PhysicsSystem physics;
   physics.Init(1024 /*max bodies*/, 0, 1024 /*body pairs*/, 1024 /*constraints*/, bpTable, objVsBp, objPair);
   BodyInterface& bi = physics.GetBodyInterface();
   BodyID floor = bi.CreateAndAddBody(BodyCreationSettings(new BoxShape(Vec3(50, 1, 50)), RVec3(0.0_r, -1.0_r, 0.0_r),
                                        Quat::sIdentity(), EMotionType::Static, Layers::NON_MOVING), EActivation::DontActivate);
   BodyID ball = bi.CreateAndAddBody(BodyCreationSettings(new SphereShape(0.5f), RVec3(0.0_r, 4.0_r, 0.0_r),
                                       Quat::sIdentity(), EMotionType::Dynamic, Layers::MOVING), EActivation::Activate);
   Vec3 pos = bi.GetPosition(ball); bi.SetLinearVelocity(ball, Vec3(...));
   physics.Update(1.0f / 60.0f, 1, &temp, &jobs);           // step
   bi.RemoveBody(id); bi.DestroyBody(id);
   UnregisterTypes(); delete Factory::sInstance; Factory::sInstance = nullptr;
   Shapes created with "new" are reference counted (RefTarget); body settings take a RefConst<Shape>.
   Smoke: "Jolt sphere final y=0.4800 (expected resting height 0.5) bodies=2"
   NOTE: init/unregister once per process (static once-flag). Keep TempAllocatorImpl and JobSystem alive while
   PhysicsSystem is used. Finalization order: destroy physics system before UnregisterTypes().

Build / scratch
---------------
Libraries were compiled with MSVC 14.44 (VS 2022 Build Tools) via References/vendor/smoke/build_libs.bat
(Jolt: build_rest.bat); smoke test sources and logs are in References/vendor/smoke/.
Licenses: LICENSE.txt next to each module.
