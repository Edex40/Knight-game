#include "World/KronenfallFootprints.h"
#include "World/KronenfallWorldData.h"
#include "Kronenfall.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AKronenfallFootprints::AKronenfallFootprints()
{
	PrimaryActorTick.bCanEverTick = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	DirtPrints = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DirtPrints"));
	DirtPrints->SetupAttachment(Root);
	SnowPrints = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SnowPrints"));
	SnowPrints->SetupAttachment(Root);

	ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneFinder(TEXT("/Engine/BasicShapes/Plane.Plane"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> DirtMatFinder(TEXT("/Game/Kronenfall/Materials/M_KFFootprint.M_KFFootprint"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> SnowMatFinder(TEXT("/Game/Kronenfall/Materials/M_KFFootprintSnow.M_KFFootprintSnow"));

	UInstancedStaticMeshComponent* Comps[] = {DirtPrints.Get(), SnowPrints.Get()};
	UMaterialInterface* Mats[] = {DirtMatFinder.Object, SnowMatFinder.Object};
	for (int32 i = 0; i < 2; ++i)
	{
		UInstancedStaticMeshComponent* Comp = Comps[i];
		Comp->SetMobility(EComponentMobility::Movable);
		if (PlaneFinder.Succeeded())
		{
			Comp->SetStaticMesh(PlaneFinder.Object);
		}
		if (Mats[i])
		{
			Comp->SetMaterial(0, Mats[i]);
		}
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->bDisableCollision = true;
		Comp->SetCastShadow(false);
		Comp->bAffectDistanceFieldLighting = false;
		Comp->bAffectDynamicIndirectLighting = false;
		Comp->bUseAsOccluder = false;
		Comp->SetReceivesDecals(false);
		Comp->bNavigationRelevant = false;
	}
}

void AKronenfallFootprints::BeginPlay()
{
	Super::BeginPlay();
	WorldData = AKronenfallWorldData::Find(GetWorld());

	// Pre-allocate both pools; every instance starts collapsed at the origin (invisible).
	const FTransform Hidden(FRotator::ZeroRotator, FVector(0.f, 0.f, -5000.f), FVector(0.001f));
	TArray<FTransform> Pool;
	Pool.Init(Hidden, FMath::Max(1, PoolSize));
	for (UInstancedStaticMeshComponent* Comp : {DirtPrints.Get(), SnowPrints.Get()})
	{
		if (Comp)
		{
			Comp->ClearInstances();
			Comp->AddInstances(Pool, false, true);
		}
	}
}

EKFFootSurface AKronenfallFootprints::SurfaceAt(const FVector& Loc) const
{
	if (WorldData.IsValid() && Loc.Z > WorldData->SnowZCm)
	{
		return EKFFootSurface::Snow;
	}
	return EKFFootSurface::Dirt;
}

void AKronenfallFootprints::AddFootprint(const FVector& FootLoc, float Yaw, bool bLeftFoot)
{
	const EKFFootSurface Surface = SurfaceAt(FootLoc);
	UInstancedStaticMeshComponent* Comp = Surface == EKFFootSurface::Snow ? SnowPrints.Get() : DirtPrints.Get();
	if (!Comp)
	{
		return;
	}
	const int32 Pool = FMath::Max(1, PoolSize);
	int32& Next = Surface == EKFFootSurface::Snow ? NextSnow : NextDirt;
	int32& Count = Surface == EKFFootSurface::Snow ? CountSnow : CountDirt;

	// Lateral offset of the foot from the walking line: right = +Y at yaw 0.
	const float YawRad = FMath::DegreesToRadians(Yaw);
	const FVector Right(-FMath::Sin(YawRad), FMath::Cos(YawRad), 0.f);
	const FVector Side = Right * (bLeftFoot ? -10.f : 10.f);
	const FVector Loc = FootLoc + Side + FVector(0.f, 0.f, 1.4f);
	// Plane is 100 x 100 cm: 33 cm long (along the walking direction), 16 cm wide.
	const FTransform Print(FRotator(0.f, Yaw, 0.f), Loc, FVector(0.33f, 0.16f, 1.f));

	// bMarkRenderStateDirty must be true, otherwise the GPU instance buffer keeps the hidden pool transform.
	Comp->UpdateInstanceTransform(Next, Print, true, true, true);
	if (Count == 0)
	{
		UE_LOG(LogKronenfall, Log, TEXT("Footprints: first print placed (%s)"), Surface == EKFFootSurface::Snow ? TEXT("snow") : TEXT("dirt"));
	}
	Count = FMath::Min(Count + 1, Pool);
	Next = (Next + 1) % Pool;
}

AKronenfallFootprints* AKronenfallFootprints::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AKronenfallFootprints> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}
