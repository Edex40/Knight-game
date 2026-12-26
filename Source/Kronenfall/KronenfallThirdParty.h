#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "KronenfallThirdParty.generated.h"

/**
 * Bundled third-party libraries of Kronenfall and a one-line smoke test for each:
 * FastNoiseLite (noise), meshoptimizer (mesh simplification), ozz-animation (animation runtime and
 * builder), Jolt Physics (rigid body simulation), Effekseer (particle effects).
 */
UCLASS()
class KRONENFALL_API UKronenfallThirdParty : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Runs a tiny self test of every bundled library and returns one line per result. */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall")
	static FString SelfTest();

	/** Static library versions compiled into this module. */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall")
	static FString Versions();
};
