#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KronenfallFootprints.generated.h"

class UInstancedStaticMeshComponent;
class AKronenfallWorldData;

/** Ground material class that decides which footprint look is used. */
UENUM(BlueprintType)
enum class EKFFootSurface : uint8
{
	Dirt,
	Snow
};

/**
 * Footprints in mud and snow.
 *
 * Two instanced mesh pools of a textured quad (engine plane, material M_KFFootprint for dirt paths /
 * meadows and M_KFFootprintSnow for the snow zone above the world snow line). The character calls
 * AddFootprint every step; the pool is a ring buffer, so old prints vanish as new ones appear.
 * Prints are skipped while swimming, climbing or crawling.
 */
UCLASS()
class KRONENFALL_API AKronenfallFootprints : public AActor
{
	GENERATED_BODY()

public:
	AKronenfallFootprints();

	virtual void BeginPlay() override;

	/** Drops a footprint; FootLoc is the point on the ground, Yaw the walking direction. */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|Spuren")
	void AddFootprint(const FVector& FootLoc, float Yaw, bool bLeftFoot);

	/** Ground class at Loc: snow above the world snow line, dirt everywhere else. */
	UFUNCTION(BlueprintPure, Category = "Kronenfall|Spuren")
	EKFFootSurface SurfaceAt(const FVector& Loc) const;

	static AKronenfallFootprints* Find(const UWorld* World);

	/** Instances per pool (ring buffer). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Spuren")
	int32 PoolSize = 200;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Kronenfall|Spuren")
	TObjectPtr<UInstancedStaticMeshComponent> DirtPrints;

	UPROPERTY(VisibleAnywhere, Category = "Kronenfall|Spuren")
	TObjectPtr<UInstancedStaticMeshComponent> SnowPrints;

	TWeakObjectPtr<AKronenfallWorldData> WorldData;
	int32 NextDirt = 0;
	int32 NextSnow = 0;
	int32 CountDirt = 0;
	int32 CountSnow = 0;
};
