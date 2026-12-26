#include "World/KronenfallInstanceGroup.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

AKronenfallInstanceGroup::AKronenfallInstanceGroup()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	Instances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Instances"));
	RootComponent = Instances;
	Instances->SetMobility(EComponentMobility::Static);
	Instances->SetCollisionProfileName(TEXT("NoCollision"));
	Instances->SetGenerateOverlapEvents(false);
	Instances->bDisableCollision = true;
}

void AKronenfallInstanceGroup::BuildInstances(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, bool bWiggle, bool bCastShadow, bool bBlocking, float CullStartDist, float CullEndDist, float WpoDisableDistance)
{
	if (!Instances || !Mesh || Transforms.Num() == 0)
	{
		return;
	}

	Instances->SetStaticMesh(Mesh);
	Instances->SetCollisionProfileName(bBlocking ? TEXT("BlockAll") : TEXT("NoCollision"));
	Instances->SetGenerateOverlapEvents(false);
	Instances->SetCastShadow(bCastShadow);
	Instances->bDisableCollision = !bBlocking;

	// Far-away instances of this group are dropped per instance: less shading, less shadow work.
	if (CullEndDist > 0.f)
	{
		const float Start = CullStartDist > 0.f ? FMath::Min(CullStartDist, CullEndDist) : CullEndDist * 0.85f;
		Instances->SetCullDistances(FMath::RoundToInt(Start), FMath::RoundToInt(CullEndDist));
	}
	// Wind sway (world position offset) only near the camera: far instances render without WPO, so
	// cached virtual shadow pages and Lumen surface caches stay valid instead of being redrawn.
	if (WpoDisableDistance > 0.f)
	{
		Instances->SetWorldPositionOffsetDisableDistance(FMath::RoundToInt(WpoDisableDistance));
	}
	Instances->AddInstances(Transforms, false, false, false);

	bWiggleOnPlayer = bWiggle;
	BaseTransforms = Transforms;
	Cells.Reset();
	ActiveWiggles.Reset();

	BoundsMin = FVector2D(TNumericLimits<float>::Max(), TNumericLimits<float>::Max());
	BoundsMax = FVector2D(TNumericLimits<float>::Lowest(), TNumericLimits<float>::Lowest());
	for (int32 Index = 0; Index < BaseTransforms.Num(); ++Index)
	{
		const FVector Loc = BaseTransforms[Index].GetLocation();
		BoundsMin = FVector2D::Min(BoundsMin, FVector2D(Loc.X, Loc.Y));
		BoundsMax = FVector2D::Max(BoundsMax, FVector2D(Loc.X, Loc.Y));
		if (bWiggle)
		{
			const int32 Key = MakeCellKey(FMath::FloorToInt(Loc.X / WiggleCellSize), FMath::FloorToInt(Loc.Y / WiggleCellSize));
			Cells.FindOrAdd(Key).Add(Index);
		}
	}

	SetActorTickEnabled(bWiggle);
}

void AKronenfallInstanceGroup::MakeCollisionOnly()
{
	if (!Instances)
	{
		return;
	}
	// Hidden in game only removes the component from rendering; the BlockAll collision stays active.
	Instances->SetHiddenInGame(true);
	Instances->SetCastShadow(false);
	Instances->SetReceivesDecals(false);
	Instances->bAffectDistanceFieldLighting = false;
	Instances->bAffectDynamicIndirectLighting = false;
	Instances->bUseAsOccluder = false;
	Instances->SetCanEverAffectNavigation(false);
}

void AKronenfallInstanceGroup::SetWiggleShape(float Radius, float HeightRange, float AngleDeg, float CellSize)
{
	WiggleRadius = FMath::Max(1.f, Radius);
	WiggleHeight = FMath::Max(1.f, HeightRange);
	WiggleAngleDeg = AngleDeg;
	WiggleCellSize = FMath::Max(50.f, CellSize);
	RebuildWiggleCells();
}

void AKronenfallInstanceGroup::RebuildWiggleCells()
{
	Cells.Reset();
	ActiveWiggles.Reset();
	if (!bWiggleOnPlayer)
	{
		return;
	}
	for (int32 Index = 0; Index < BaseTransforms.Num(); ++Index)
	{
		const FVector Loc = BaseTransforms[Index].GetLocation();
		const int32 Key = MakeCellKey(FMath::FloorToInt(Loc.X / WiggleCellSize), FMath::FloorToInt(Loc.Y / WiggleCellSize));
		Cells.FindOrAdd(Key).Add(Index);
	}
}

void AKronenfallInstanceGroup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bWiggleOnPlayer || !Instances || BaseTransforms.Num() == 0)
	{
		return;
	}

	// Bush groups are split into map cells: cells far away from the player do nothing.
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}
	const FVector PlayerLoc = Pawn->GetActorLocation();
	const bool bInRange = PlayerLoc.X > BoundsMin.X - WiggleRadius && PlayerLoc.X < BoundsMax.X + WiggleRadius
		&& PlayerLoc.Y > BoundsMin.Y - WiggleRadius && PlayerLoc.Y < BoundsMax.Y + WiggleRadius;
	if (!bInRange && ActiveWiggles.Num() == 0)
	{
		return;
	}

	Clock += DeltaSeconds;
	UpdateWiggles(DeltaSeconds, Clock);
}

void AKronenfallInstanceGroup::UpdateWiggles(float DeltaSeconds, float Now)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn)
	{
		return;
	}

	const FVector PlayerLoc = Pawn->GetActorLocation();
	const int32 CX = FMath::FloorToInt(PlayerLoc.X / WiggleCellSize);
	const int32 CY = FMath::FloorToInt(PlayerLoc.Y / WiggleCellSize);
	const float RadiusSq = WiggleRadius * WiggleRadius;
	// Bushes only react when the player actually walks (or runs) through them, not when standing still.
	const bool bWalking = Pawn->GetVelocity().SizeSquared2D() > FMath::Square(40.f);

	// Start a wiggle for every bush near the moving player.
	for (int32 DX = -1; DX <= 1 && bWalking; ++DX)
	{
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			const TArray<int32>* List = Cells.Find(MakeCellKey(CX + DX, CY + DY));
			if (!List)
			{
				continue;
			}
			for (int32 Index : *List)
			{
				if (ActiveWiggles.Contains(Index))
				{
					continue;
				}
				const FVector Loc = BaseTransforms[Index].GetLocation();
				if (FVector::DistSquared2D(Loc, PlayerLoc) < RadiusSq && FMath::Abs(Loc.Z - PlayerLoc.Z) < WiggleHeight)
				{
					FWiggleState State;
					State.Amplitude = 0.f;
					State.Phase = FMath::Fmod(static_cast<float>(Index) * 1.618f, 6.283f);
					ActiveWiggles.Add(Index, State);
				}
			}
		}
	}

	if (ActiveWiggles.Num() == 0)
	{
		return;
	}

	bool bChanged = false;
	for (auto It = ActiveWiggles.CreateIterator(); It; ++It)
	{
		const int32 Index = It.Key();
		if (!BaseTransforms.IsValidIndex(Index))
		{
			It.RemoveCurrent();
			continue;
		}

		FWiggleState& State = It.Value();
		const FTransform& Base = BaseTransforms[Index];
		const FVector Loc = Base.GetLocation();
		const float Dist = FVector::Dist2D(Loc, PlayerLoc);
		const bool bInTouch = bWalking && Dist < WiggleRadius && FMath::Abs(Loc.Z - PlayerLoc.Z) < WiggleHeight;
		const float Target = bInTouch ? (1.f - Dist / WiggleRadius) : 0.f;
		State.Amplitude = FMath::FInterpTo(State.Amplitude, Target, DeltaSeconds, Target > State.Amplitude ? 12.f : 5.f);

		if (Target <= 0.f && State.Amplitude < 0.02f)
		{
			Instances->UpdateInstanceTransform(Index, Base, false, true, false);
			bChanged = true;
			It.RemoveCurrent();
			continue;
		}

		FVector Dir = Loc - PlayerLoc;
		Dir.Z = 0.f;
		Dir = Dir.GetSafeNormal();
		if (Dir.IsNearlyZero())
		{
			Dir = FVector(1.f, 0.f, 0.f);
		}
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
		const float Wobble = 0.55f + 0.45f * FMath::Sin(Now * 14.f + State.Phase);
		const float Angle = FMath::DegreesToRadians(WiggleAngleDeg * State.Amplitude * Wobble);
		FTransform Tilted = Base;
		Tilted.SetRotation(FQuat(Axis, Angle) * Base.GetRotation());
		Instances->UpdateInstanceTransform(Index, Tilted, false, true, false);
		bChanged = true;
	}

	if (bChanged)
	{
		Instances->MarkRenderStateDirty();
	}
}
