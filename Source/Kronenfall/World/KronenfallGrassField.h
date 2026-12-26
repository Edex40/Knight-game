#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FastNoiseLite.h"
#include "KronenfallGrassField.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class AKronenfallWorldData;
class ALandscape;

/**
 * Streamed meadow grass around the player ("only draw what you can see").
 *
 * The static grass groups in the map cover the middle distance up to about 90 m. This actor keeps a
 * square of grass cells around the player (default 5 cells of 10 m in every direction, i.e. 55 m) and
 * rebuilds a cell only when the player walks into a new cell. Every cell is one InstancedStaticMesh
 * component of one grass mesh (mesh picked per cell), so the whole cell is frustum-culled and
 * distance-culled by the engine. Density is shaped by FastNoiseLite (meadow patches and clumps); water,
 * crop fields, roads, clearings, steep faces and the snow zone stay bare, exactly like the static grass.
 */
UCLASS()
class KRONENFALL_API AKronenfallGrassField : public AActor
{
	GENERATED_BODY()

public:
	AKronenfallGrassField();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Grass meshes to scatter (filled by Tools/build_world.py from placements.json). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Gras")
	TArray<TObjectPtr<UStaticMesh>> GrassMeshes;

	/** Cell edge length in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Gras")
	float CellSize = 1000.f;

	/** Number of cells around the player cell in every direction (5 -> 11 x 11 cells). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Gras")
	int32 RadiusCells = 5;

	/** Grass tufts per square metre at full meadow density. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Gras")
	float DensityPerM2 = 1.9f;

	/** No streamed grass above this terrain height in cm (alpine zone). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Gras")
	float MaxGrassZCm = 12800.f;

	/** Maximum terrain slope (rise over run) that still gets grass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Gras")
	float MaxSlope = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Gras")
	bool bEnabled = true;

protected:
	void RefreshCells(const FIntPoint& PlayerCell);
	void BuildCell(const FIntPoint& Cell);
	float GroundZ(const FVector2D& Pos, bool& bValid) const;

private:
	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(Transient)
	TMap<FIntPoint, TObjectPtr<UInstancedStaticMeshComponent>> CellComponents;

	TWeakObjectPtr<AKronenfallWorldData> WorldData;
	TWeakObjectPtr<ALandscape> Landscape;

	FastNoiseLite MeadowNoise;
	FastNoiseLite ClumpNoise;

	FIntPoint LastPlayerCell = FIntPoint(MIN_int32, MIN_int32);
	int32 BuiltCells = 0;
	int32 BuiltInstances = 0;
};
