#include "World/KronenfallEffects.h"
#include "Kronenfall.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

#include "EffekseerSystemComponent.h"
#include "EffekseerEffect.h"
#include "EffekseerHandle.h"

#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayerInterfaceTable.h>
#include <Jolt/Physics/Collision/BroadPhase/ObjectVsBroadPhaseLayerFilterTable.h>
#include <Jolt/Physics/Collision/ObjectLayerPairFilterTable.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>

namespace
{
	struct FKFChipSlot
	{
		JPH::BodyID Id;
		float Age = 0.f;
		float FloorYM = 0.f;
		bool bActive = false;
	};

	void EnsureJoltRegistered()
	{
		static bool bRegistered = false;
		if (!bRegistered)
		{
			bRegistered = true;
			JPH::RegisterDefaultAllocator();
			JPH::Factory::sInstance = new JPH::Factory();
			JPH::RegisterTypes();
		}
	}
}

/** Jolt Physics world for the rock chips (UE coordinates are cm / Z-up, Jolt uses m / Y-up). */
struct FKFJoltChips
{
	JPH::BroadPhaseLayerInterfaceTable BpTable{2, 2};
	JPH::ObjectLayerPairFilterTable ObjPair{2};
	JPH::ObjectVsBroadPhaseLayerFilterTable ObjVsBp;
	JPH::PhysicsSystem Physics;
	JPH::TempAllocatorImpl Temp{2 * 1024 * 1024};
	JPH::JobSystemThreadPool Jobs{JPH::cMaxPhysicsJobs, JPH::cMaxPhysicsBarriers, 1};
	JPH::ShapeRefC ChipShape;
	TArray<FKFChipSlot> Slots;

	FKFJoltChips()
		: ObjVsBp(BpTable, 2, ObjPair, 2)
	{
		BpTable.MapObjectToBroadPhaseLayer(0, JPH::BroadPhaseLayer(0));
		BpTable.MapObjectToBroadPhaseLayer(1, JPH::BroadPhaseLayer(1));
		ObjPair.EnableCollision(1, 0);
		Physics.Init(128, 0, 128, 64, BpTable, ObjVsBp, ObjPair);
		JPH::BoxShapeSettings ShapeSettings(JPH::Vec3(0.055f, 0.034f, 0.045f));
		ShapeSettings.SetEmbedded();
		ChipShape = ShapeSettings.Create().Get();
	}

	void AddChip(const FVector& LocCm, const FVector& VelCm, float FloorZM, int32 SlotCount, int32& OutSlot)
	{
		using namespace JPH;
		using namespace JPH::literals;
		OutSlot = SlotCount;
		BodyInterface& Bodies = Physics.GetBodyInterface();
		for (int32 i = 0; i < Slots.Num(); ++i)
		{
			if (!Slots[i].bActive)
			{
				OutSlot = i;
				break;
			}
		}
		if (OutSlot >= Slots.Num())
		{
			Slots.SetNum(SlotCount);
		}
		FKFChipSlot& Slot = Slots[OutSlot];
		if (Slot.bActive && !Slot.Id.IsInvalid())
		{
			Bodies.RemoveBody(Slot.Id);
			Bodies.DestroyBody(Slot.Id);
		}
		BodyCreationSettings Settings(ChipShape, RVec3(LocCm.X * 0.01, LocCm.Z * 0.01, LocCm.Y * 0.01), Quat::sIdentity(), EMotionType::Dynamic, 1);
		Settings.mLinearVelocity = Vec3(static_cast<float>(VelCm.X) * 0.01f, static_cast<float>(VelCm.Z) * 0.01f, static_cast<float>(VelCm.Y) * 0.01f);
		Settings.mAngularVelocity = Vec3(FMath::FRandRange(-10.f, 10.f), FMath::FRandRange(-10.f, 10.f), FMath::FRandRange(-10.f, 10.f));
		Settings.mFriction = 0.7f;
		Settings.mRestitution = 0.25f;
		Slot.Id = Bodies.CreateAndAddBody(Settings, EActivation::Activate);
		Slot.Age = 0.f;
		Slot.FloorYM = FloorZM * 0.01f;
		Slot.bActive = true;
	}

	void Step(float Dt)
	{
		if (Slots.Num() == 0)
		{
			return;
		}
		Physics.Update(FMath::Clamp(Dt, 1.f / 240.f, 1.f / 30.f), 1, &Temp, &Jobs);
	}

	void RemoveChip(int32 Index)
	{
		FKFChipSlot& Slot = Slots[Index];
		if (Slot.bActive && !Slot.Id.IsInvalid())
		{
			JPH::BodyInterface& Bodies = Physics.GetBodyInterface();
			Bodies.RemoveBody(Slot.Id);
			Bodies.DestroyBody(Slot.Id);
		}
		Slot.bActive = false;
		Slot.Id = JPH::BodyID();
	}
};

AKronenfallEffects::AKronenfallEffects()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	ChipMesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("ChipMesh"));
	ChipMesh->SetupAttachment(Root);
	ChipMesh->SetMobility(EComponentMobility::Movable);
	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		ChipMesh->SetStaticMesh(CubeFinder.Object);
	}
	ConstructorHelpers::FObjectFinder<UMaterialInterface> ChipMatFinder(TEXT("/Game/Kronenfall/Materials/M_KFSpire.M_KFSpire"));
	if (ChipMatFinder.Succeeded())
	{
		ChipMesh->SetMaterial(0, ChipMatFinder.Object);
	}
	ChipMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChipMesh->SetGenerateOverlapEvents(false);
	ChipMesh->bDisableCollision = true;
	ChipMesh->SetCastShadow(false);
	ChipMesh->bUseAsOccluder = false;
	ChipMesh->bAffectDistanceFieldLighting = false;
	ChipMesh->SetReceivesDecals(false);
}

AKronenfallEffects::~AKronenfallEffects()
{
	delete Jolt;
	Jolt = nullptr;
}

void AKronenfallEffects::BeginPlay()
{
	Super::BeginPlay();

	// Pre-allocate the chip instance pool (collapsed at the origin).
	UE_LOG(LogKronenfall, Log, TEXT("Effects: BeginPlay"));
	ChipMesh->ClearInstances();
	TArray<FTransform> Pool;
	Pool.Init(FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, -5000.f), FVector(0.001f)), FMath::Max(1, ChipPool));
	ChipMesh->AddInstances(Pool, false, true);
	UE_LOG(LogKronenfall, Log, TEXT("Effects: chip pool ready"));

	// The Jolt world is created on the first chip burst (EnsureJolt), not at spawn.
}

void AKronenfallEffects::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Jolt)
	{
		for (int32 i = 0; i < Jolt->Slots.Num(); ++i)
		{
			if (Jolt->Slots[i].bActive)
			{
				Jolt->RemoveChip(i);
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AKronenfallEffects::EnsureEfk()
{
	if (bTriedEfk)
	{
		return;
	}
	bTriedEfk = true;
	UClass* SysClass = LoadClass<AActor>(nullptr, TEXT("/Effekseer/BluePrints/BP_EffekseerSystem.BP_EffekseerSystem_C"));
	if (!SysClass || !GetWorld())
	{
		UE_LOG(LogKronenfall, Warning, TEXT("Effekseer: BP_EffekseerSystem not found; effects are off."));
		return;
	}
	EfkActor = GetWorld()->SpawnActor<AActor>(SysClass, FVector::ZeroVector, FRotator::ZeroRotator);
	if (EfkActor)
	{
		TArray<UEffekseerSystemComponent*> Comps;
		EfkActor->GetComponents(Comps);
		if (Comps.Num() > 0)
		{
			Efk = Comps[0];
		}
	}
}

UEffekseerEffect* AKronenfallEffects::GetEffect(FName Effect)
{
	if (TObjectPtr<UEffekseerEffect>* Found = EffectCache.Find(Effect))
	{
		return *Found;
	}
	static const TMap<FName, FString> Paths = {
		{TEXT("sword_trail"), TEXT("/Game/Effekseer/sword_trail/Simple_Ribbon_Sword.Simple_Ribbon_Sword")},
		{TEXT("hit_sparks"), TEXT("/Game/Effekseer/hit_sparks/Simple_Turbulence_Fireworks.Simple_Turbulence_Fireworks")},
		{TEXT("shock_ring"), TEXT("/Game/Effekseer/shock_ring/Simple_Ring_Shape2.Simple_Ring_Shape2")},
		{TEXT("ring_plain"), TEXT("/Game/Effekseer/ring_plain/Simple_Ring_Shape1.Simple_Ring_Shape1")},
		{TEXT("splash"), TEXT("/Game/Effekseer/splash/Simple_SpawnMethod1.Simple_SpawnMethod1")},
		{TEXT("beam"), TEXT("/Game/Effekseer/beam/Laser01.Laser01")},
		{TEXT("aura"), TEXT("/Game/Effekseer/aura/Aura01.Aura01")}
	};
	const FString* Path = Paths.Find(Effect);
	UEffekseerEffect* Loaded = Path ? LoadObject<UEffekseerEffect>(nullptr, **Path) : nullptr;
	EffectCache.Add(Effect, Loaded);
	return Loaded;
}

void AKronenfallEffects::EnsureJolt()
{
	if (!Jolt)
	{
		EnsureJoltRegistered();
		UE_LOG(LogKronenfall, Log, TEXT("Effects: creating Jolt world"));
		Jolt = new FKFJoltChips();
		Jolt->Slots.SetNum(FMath::Max(1, ChipPool));
		UE_LOG(LogKronenfall, Log, TEXT("Effects: Jolt world ready (bodies=%u)"), Jolt->Physics.GetNumBodies());
	}
}

void AKronenfallEffects::SpawnChip(const FVector& Location, const FVector& VelocityCm, float FloorZM)
{
	EnsureJolt();
	if (!Jolt || !ChipMesh)
	{
		return;
	}
	int32 Slot = 0;
	Jolt->AddChip(Location, VelocityCm, FloorZM, FMath::Max(1, ChipPool), Slot);
	++ActiveChips;
}

AKronenfallEffects* AKronenfallEffects::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AKronenfallEffects> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void AKronenfallEffects::Play(const UWorld* World, FName Effect, const FVector& Location, float Scale, float YawDeg)
{
	AKronenfallEffects* Actor = Find(World);
	if (!Actor)
	{
		return;
	}
	Actor->EnsureEfk();
	UEffekseerSystemComponent* System = Actor->Efk.Get();
	UEffekseerEffect* Fx = Actor->GetEffect(Effect);
	if (!System || !Fx)
	{
		return;
	}
	FEffekseerHandle Handle = System->Play(Fx, Location);
	if (Handle.ID >= 0)
	{
		System->SetEffectScaling(Handle, FVector(Scale));
		System->SetEffectRotation(Handle, FQuat(FVector(0.f, 0.f, 1.f), FMath::DegreesToRadians(YawDeg)));
	}
}

void AKronenfallEffects::Chips(const UWorld* World, const FVector& Location, const FVector& Direction, int32 Count, bool bHeavy)
{
	AKronenfallEffects* Actor = Find(World);
	if (!Actor)
	{
		return;
	}
	const FVector Dir = Direction.GetSafeNormal2D();
	const FVector Right(-Dir.Y, Dir.X, 0.f);
	const int32 N = FMath::Clamp(Count, 1, 24);
	for (int32 i = 0; i < N; ++i)
	{
		const FVector Spread = (Dir * FMath::FRandRange(0.2f, 1.0f) + Right * FMath::FRandRange(-0.8f, 0.8f)) * (bHeavy ? 460.f : 260.f);
		const FVector Vel(Spread.X + FMath::FRandRange(-60.f, 60.f), Spread.Y + FMath::FRandRange(-60.f, 60.f), FMath::FRandRange(220.f, bHeavy ? 520.f : 380.f));
		const FVector Loc(Location.X + FMath::FRandRange(-18.f, 18.f), Location.Y + FMath::FRandRange(-18.f, 18.f), Location.Z + FMath::FRandRange(0.f, 14.f));
		Actor->SpawnChip(Loc, Vel, Location.Z - 100.f);
	}
}

void AKronenfallEffects::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Jolt || !ChipMesh)
	{
		return;
	}
	bool bAny = false;
	for (int32 i = 0; i < Jolt->Slots.Num(); ++i)
	{
		if (Jolt->Slots[i].bActive)
		{
			bAny = true;
			break;
		}
	}
	if (!bAny)
	{
		return;
	}
	Jolt->Step(DeltaSeconds);
	JPH::BodyInterface& Bodies = Jolt->Physics.GetBodyInterface();
	for (int32 i = 0; i < Jolt->Slots.Num(); ++i)
	{
		FKFChipSlot& Slot = Jolt->Slots[i];
		if (!Slot.bActive)
		{
			continue;
		}
		Slot.Age += DeltaSeconds;
		const JPH::RVec3 P = Bodies.GetPosition(Slot.Id);
		const JPH::Quat Q = Bodies.GetRotation(Slot.Id);
		const bool bBelowFloor = static_cast<float>(P.GetY()) < Slot.FloorYM;
		if (Slot.Age > 4.5f || bBelowFloor || static_cast<float>(P.GetY()) < -500.f)
		{
			Jolt->RemoveChip(i);
			ChipMesh->UpdateInstanceTransform(i, FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, -5000.f), FVector(0.001f)), true, false, true);
			continue;
		}
		// Jolt (m, Y-up) -> UE (cm, Z-up); mirrored quaternion components because Y and Z swap.
		const FVector LocCm(static_cast<float>(P.GetX()) * 100.f, static_cast<float>(P.GetZ()) * 100.f, static_cast<float>(P.GetY()) * 100.f);
		const FQuat Rot(-static_cast<float>(Q.GetX()), -static_cast<float>(Q.GetZ()), -static_cast<float>(Q.GetY()), static_cast<float>(Q.GetW()));
		// Cube 100 cm: chip is ~11 x 9 x 7 cm.
		ChipMesh->UpdateInstanceTransform(i, FTransform(Rot, LocCm, FVector(0.11f, 0.09f, 0.07f)), true, false, true);
	}
}
