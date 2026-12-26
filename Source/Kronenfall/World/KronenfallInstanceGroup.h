#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KronenfallInstanceGroup.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

/**
 * One instanced mesh group (InstancedStaticMesh) for the open world and the settlements:
 * grass, crops, bushes, rocks, trees, cliffs, walls, building parts and water strips are stored as
 * instances instead of thousands of actors. All foliage meshes are Nanite meshes, so a plain ISM
 * with the engine's GPU instance culling and LODs is used; the HISM cluster tree is not built.
 * Large groups are split into map cells by Tools/build_world.py, so whole cells behind the camera
 * are skipped. Distance culling and the wind (world position offset) cut-off are set per group so
 * far instances cost neither shading nor shadow-map pages. Groups flagged bWiggleOnPlayer (bushes
 * and tree crowns) tilt away from the player and wobble back when the player walks through them.
 * Groups marked collision-only (tree trunks) keep their BlockAll collision without being rendered.
 */
UCLASS()
class KRONENFALL_API AKronenfallInstanceGroup : public AActor
{
	GENERATED_BODY()

public:
	AKronenfallInstanceGroup();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Kronenfall")
	TObjectPtr<UInstancedStaticMeshComponent> Instances;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	bool bWiggleOnPlayer = false;

	/**
	 * Fills the ISM with world-space transforms. Call once after spawning the actor.
	 * CullStartDist/CullEndDist: per-instance fade/cull distance in cm (0 = never cull).
	 * WpoDisableDistance: beyond this distance the material's wind sway (world position offset) is
	 * skipped, so far foliage keeps cached shadows and stays still (0 = keep WPO at all distances).
	 */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall")
	void BuildInstances(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, bool bWiggle, bool bCastShadow, bool bBlocking, float CullStartDist, float CullEndDist, float WpoDisableDistance);

	/**
	 * Keeps the BlockAll collision of the instances but stops all rendering (invisible tree trunk
	 * hitboxes). The instances stay in the physics scene; nothing is drawn or shadowed.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall")
	void MakeCollisionOnly();

	/**
	 * Shape of the player-proximity wiggle: Radius in cm, HeightRange in cm (vertical reach around the
	 * instance base), AngleDeg tilt at full touch, CellSize in cm (spatial hash for fast lookups).
	 */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall")
	void SetWiggleShape(float Radius, float HeightRange, float AngleDeg, float CellSize);

	virtual void Tick(float DeltaSeconds) override;

private:
	struct FWiggleState
	{
		float Amplitude = 0.f;
		float Phase = 0.f;
	};

	void UpdateWiggles(float DeltaSeconds, float Now);
	void RebuildWiggleCells();

	TArray<FTransform> BaseTransforms;
	TMap<int32, TArray<int32>> Cells;
	TMap<int32, FWiggleState> ActiveWiggles;
	FVector2D BoundsMin = FVector2D::ZeroVector;
	FVector2D BoundsMax = FVector2D::ZeroVector;
	float WiggleCellSize = 200.f;
	float WiggleRadius = 175.f;
	float WiggleHeight = 220.f;
	float WiggleAngleDeg = 17.f;
	float Clock = 0.f;

	static int32 MakeCellKey(int32 X, int32 Y) { return (X + 8192) * 16384 + (Y + 8192); }
};
