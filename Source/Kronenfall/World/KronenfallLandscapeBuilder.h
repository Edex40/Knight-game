#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "KronenfallLandscapeBuilder.generated.h"

class ALandscape;
class UMaterialInterface;
class UWorld;

/**
 * Editor helper for the open world map builder.
 * Python cannot create a Landscape actor because ALandscapeProxy::Import is C++ only.
 * The map builder script (Tools/build_world.py) calls these functions from the editor commandlet.
 */
UCLASS()
class KRONENFALL_API UKronenfallLandscapeBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Creates an ALandscape from a raw little-endian uint16 heightmap (row = Y, column = X, 0..65535, 32768 = Z 0). */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|Landscape")
	static ALandscape* CreateLandscapeFromHeightmapFile(UWorld* World, const FString& FilePath, int32 SizeX, int32 SizeY, int32 QuadsPerSection, int32 SectionsPerComponent, FVector Location, FVector Scale, UMaterialInterface* Material, int32 GridSizeInComponents);

	/** Creates an ALandscape from heights in centimetres relative to the landscape location (SizeX * SizeY values). */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|Landscape")
	static ALandscape* CreateLandscapeFromHeights(UWorld* World, const TArray<float>& HeightsCm, int32 SizeX, int32 SizeY, int32 QuadsPerSection, int32 SectionsPerComponent, FVector Location, FVector Scale, UMaterialInterface* Material, int32 GridSizeInComponents);

	/** Returns the terrain height (world Z) below the given XY, or 0 and bValid=false when no landscape is hit. */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|Landscape")
	static float GetLandscapeHeightAt(ALandscape* Landscape, FVector WorldLocation, bool& bValid);

	/**
	 * Editor tool: loads World Partition external actor packages (Content/__ExternalActors__) directly and writes
	 * every StaticMeshActor (mesh path, transform, bounds) as one JSON object per line.
	 * Used once by the asset extraction script to read the Quixel sample village; not used at runtime.
	 */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|World")
	static int32 DumpExternalActorPackagesToJson(const FString& Directory, const FString& PackageRoot, const FString& OutFile, const FString& MustContain);

	/** Editor tool: writes class names of all objects inside one package to a text file. */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|World")
	static FString DescribePackageObjects(const FString& PackageName);
};
