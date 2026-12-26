#include "World/KronenfallGrassField.h"
#include "World/KronenfallWorldData.h"
#include "World/KronenfallLandscapeBuilder.h"
#include "Kronenfall.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Landscape.h"

AKronenfallGrassField::AKronenfallGrassField()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = SceneRoot;

	MeadowNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
	MeadowNoise.SetSeed(4711);
	MeadowNoise.SetFrequency(0.022f);
	MeadowNoise.SetFractalType(FastNoiseLite::FractalType_FBm);
	MeadowNoise.SetFractalOctaves(3);
	MeadowNoise.SetFractalGain(0.45f);

	ClumpNoise.SetNoiseType(FastNoiseLite::NoiseType_OpenSimplex2);
	ClumpNoise.SetSeed(90210);
	ClumpNoise.SetFrequency(0.42f);
}

void AKronenfallGrassField::BeginPlay()
{
	Super::BeginPlay();
	WorldData = AKronenfallWorldData::Find(GetWorld());
	UWorld* World = GetWorld();
	if (World)
	{
		for (TActorIterator<ALandscape> It(World); It; ++It)
		{
			Landscape = *It;
			break;
		}
	}
	LastPlayerCell = FIntPoint(MIN_int32, MIN_int32);
}

float AKronenfallGrassField::GroundZ(const FVector2D& Pos, bool& bValid) const
{
	bValid = false;
	if (!Landscape.IsValid())
	{
		return 0.f;
	}
	return UKronenfallLandscapeBuilder::GetLandscapeHeightAt(Landscape.Get(), FVector(Pos.X, Pos.Y, 0.0), bValid);
}

void AKronenfallGrassField::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bEnabled || GrassMeshes.Num() == 0 || CellSize < 100.f || RadiusCells < 0)
	{
		return;
	}
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	const FVector Loc = Pawn->GetActorLocation();
	const FIntPoint PlayerCell(FMath::FloorToInt(Loc.X / CellSize), FMath::FloorToInt(Loc.Y / CellSize));
	if (PlayerCell != LastPlayerCell)
	{
		RefreshCells(PlayerCell);
	}
}

void AKronenfallGrassField::RefreshCells(const FIntPoint& PlayerCell)
{
	LastPlayerCell = PlayerCell;

	// Drop cells that left the square around the player.
	for (auto It = CellComponents.CreateIterator(); It; ++It)
	{
		const FIntPoint Cell = It.Key();
		if (FMath::Abs(Cell.X - PlayerCell.X) > RadiusCells || FMath::Abs(Cell.Y - PlayerCell.Y) > RadiusCells || !It.Value())
		{
			if (It.Value())
			{
				It.Value()->DestroyComponent();
			}
			It.RemoveCurrent();
		}
	}

	// Build the missing cells around the player.
	for (int32 DX = -RadiusCells; DX <= RadiusCells; ++DX)
	{
		for (int32 DY = -RadiusCells; DY <= RadiusCells; ++DY)
		{
			const FIntPoint Cell(PlayerCell.X + DX, PlayerCell.Y + DY);
			if (!CellComponents.Contains(Cell))
			{
				BuildCell(Cell);
			}
		}
	}
}

void AKronenfallGrassField::BuildCell(const FIntPoint& Cell)
{
	if (!Landscape.IsValid())
	{
		return;
	}
	const int32 MeshIndex = static_cast<int32>(HashCombine(GetTypeHash(Cell.X), GetTypeHash(Cell.Y)) % static_cast<uint32>(GrassMeshes.Num()));
	UStaticMesh* Mesh = GrassMeshes.IsValidIndex(MeshIndex) ? GrassMeshes[MeshIndex].Get() : nullptr;
	if (!Mesh)
	{
		return;
	}

	const float X0Cm = Cell.X * CellSize;
	const float Y0Cm = Cell.Y * CellSize;
	const FVector CellCenterCm(X0Cm + CellSize * 0.5f, Y0Cm + CellSize * 0.5f, 0.f);

	// Meadow noise: wide patches of lush and thin grass (0.25 .. 1.0).
	const float Meadow = FMath::Clamp(0.62f + 0.40f * MeadowNoise.GetNoise(CellCenterCm.X * 0.01f, CellCenterCm.Y * 0.01f), 0.25f, 1.f);
	const float AreaM2 = CellSize * CellSize * 0.0001f;
	const int32 Want = FMath::RoundToInt(AreaM2 * DensityPerM2 * Meadow);

	FRandomStream Rng(static_cast<int32>(HashCombine(GetTypeHash(Cell.X) * 73856093u, GetTypeHash(Cell.Y) * 19349663u)));

	TArray<FTransform> Transforms;
	Transforms.Reserve(Want);
	const float Half = CellSize * 0.5f;
	for (int32 Index = 0; Index < Want; ++Index)
	{
		const FVector2D P(X0Cm + Rng.FRandRange(0.f, CellSize), Y0Cm + Rng.FRandRange(0.f, CellSize));
		const float Yaw = Rng.FRandRange(0.f, 360.f);
		const float Scale = Rng.FRandRange(0.82f, 1.5f);

		// Thin clumps leave small natural gaps.
		if (ClumpNoise.GetNoise(P.X * 0.01f, P.Y * 0.01f) < -0.42f)
		{
			continue;
		}
		if (WorldData.IsValid())
		{
			if (WorldData->IsWater2D(P, 90.f) || WorldData->IsInField(P, 60.f) || WorldData->IsOnRoad(P, 140.f)
				|| WorldData->IsInClearing(P, 0.f) || WorldData->PlayAreaFactor(P) < 0.05f)
			{
				continue;
			}
		}

		bool bValid = false;
		const float Z = GroundZ(P, bValid);
		if (!bValid || Z > MaxGrassZCm)
		{
			continue;
		}
		if (WorldData.IsValid() && Z < WorldData->WaterZCm + 40.f)
		{
			continue;
		}
		// Slope check on four probes (cheap: the landscape height lookup is a grid sample).
		bool bOk = true;
		const float Probe = Half * 0.25f;
		const FVector2D Offsets[] = {FVector2D(Probe, 0), FVector2D(-Probe, 0), FVector2D(0, Probe), FVector2D(0, -Probe)};
		for (const FVector2D& Offset : Offsets)
		{
			bool bNeighborValid = false;
			const float Zn = GroundZ(P + Offset, bNeighborValid);
			if (!bNeighborValid || FMath::Abs(Zn - Z) > MaxSlope * Probe)
			{
				bOk = false;
				break;
			}
		}
		if (!bOk)
		{
			continue;
		}
		Transforms.Emplace(FRotator(0.f, Yaw, 0.f), FVector(P.X, P.Y, Z), FVector(Scale, Scale, Scale));
	}

	if (Transforms.Num() == 0)
	{
		return;
	}

	UInstancedStaticMeshComponent* Comp = NewObject<UInstancedStaticMeshComponent>(this);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetStaticMesh(Mesh);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCastShadow(false);
	Comp->bDisableCollision = true;
	Comp->bAffectDistanceFieldLighting = false;
	Comp->bAffectDynamicIndirectLighting = false;
	Comp->bUseAsOccluder = false;
	Comp->SetReceivesDecals(false);
	const float CullEnd = RadiusCells * CellSize + CellSize * 0.5f;
	Comp->SetCullDistances(FMath::RoundToInt(CullEnd * 0.88f), FMath::RoundToInt(CullEnd));
	Comp->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt(CullEnd * 0.6f));
	Comp->AddInstances(Transforms, false, false, false);
	AddInstanceComponent(Comp);
	Comp->RegisterComponent();
	Comp->AttachToComponent(SceneRoot, FAttachmentTransformRules::KeepRelativeTransform);

	CellComponents.Add(Cell, Comp);
	++BuiltCells;
	BuiltInstances += Transforms.Num();
	if (BuiltCells <= 8 || (BuiltCells % 25) == 0)
	{
		UE_LOG(LogKronenfall, Log, TEXT("Grass streaming: %d cells, %d instances in range (cell %d,%d density %.0f%% -> %d tufts)."),
			BuiltCells, BuiltInstances, Cell.X, Cell.Y, Meadow * 100.f, Transforms.Num());
	}
}
