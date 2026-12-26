#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KronenfallWorldData.generated.h"

/** Named 2D polyline in map metres (rivers, roads). */
USTRUCT(BlueprintType)
struct FKFPolyline
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	FString Name;

	/** Half width in metres (river bed / road corridor). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	float HalfWidthM = 11.f;

	/** Points [x, y] in map metres. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	TArray<FVector2D> PointsM;

	/** Distance from PosCm to the polyline centre in cm (huge when the list is empty). */
	float DistanceCm(const FVector2D& PosCm) const;
};

/** Oriented rectangle of a crop field in map metres. */
USTRUCT(BlueprintType)
struct FKFRectM
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	FVector2D CenterM = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	FVector2D SizeM = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	float YawDeg = 0.f;

	bool Contains(const FVector2D& PosCm, float MarginCm) const;
};

/**
 * Runtime data of the open world that the gameplay needs: water bodies (swimming, footprints, grass),
 * snow line (footprints), play area limit, roads and field rectangles (streamed grass keeps clear of
 * them). Placed in the map by Tools/build_world.py from Tools/world_data/world.json.
 */
UCLASS()
class KRONENFALL_API AKronenfallWorldData : public AActor
{
	GENERATED_BODY()

public:
	AKronenfallWorldData();

	/** Water surface height in cm (all lakes and rivers share one level). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	float WaterZCm = 800.f;

	/** Terrain height in cm above which the ground is snow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	float SnowZCm = 15200.f;

	/** Walkable half size of the map in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	float PlayHalfCm = 88000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	FVector2D LakeCenterM = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	float LakeRadiusXM = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	float LakeRadiusYM = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	float LakeYawDeg = 0.f;

	/** All rivers (water surface strips, world.json "rivers"). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	TArray<FKFPolyline> Rivers;

	/** Dirt roads; streamed grass keeps a margin around them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	TArray<FKFPolyline> Roads;

	/** Crop fields; streamed grass keeps out of them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	TArray<FKFRectM> Fields;

	/** Village / castle / bridge centres: X, Y in cm, Z = radius in cm. Streamed grass keeps out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall")
	TArray<FVector> Clearings;

	/** True when the XY position is on the lake or inside a river corridor (MarginCm widens it). */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|World")
	bool IsWater2D(const FVector2D& PosCm, float MarginCm = 0.f) const;

	/** True when PosCm lies inside a water body and deeper than MinDepthCm below the surface (terrain based). */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|World")
	bool IsSwimmableAt(const FVector& PosCm, float MinDepthCm = 110.f) const;

	bool IsInField(const FVector2D& PosCm, float MarginCm) const;
	bool IsOnRoad(const FVector2D& PosCm, float MarginCm) const;
	bool IsInClearing(const FVector2D& PosCm, float MarginCm) const;
	/** 1 inside the walkable play area, falling to 0 at the map border (for grass). */
	float PlayAreaFactor(const FVector2D& PosCm) const;

	/** Finds the world data actor in the level (nullptr when the map has none, e.g. the arena). */
	static AKronenfallWorldData* Find(const UWorld* World);
};
