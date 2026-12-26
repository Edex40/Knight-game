#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "KronenfallAnimBuilder.generated.h"

/**
 * Self-authored knight animations, baked with ozz-animation.
 *
 * The clips are written in C++ as keyframes of character-space joint rotations relative to the
 * skeleton's reference pose (see Tools/../Source/Kronenfall/Animation/KronenfallAnimBuilder.cpp).
 * BakeKnightClips turns every clip into an ozz::animation::offline::RawAnimation, builds it with the
 * ozz AnimationBuilder, samples it at 30 fps with the ozz runtime SamplingJob and writes the result
 * into standard UE AnimSequence assets /Game/Characters/DarkKnight/Animations/A_KF_<Name>.
 * The pack clips (A_Knight_*) are only kept as fallback.
 */
UCLASS()
class KRONENFALL_API UKronenfallAnimBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Bakes all A_KF_* AnimSequences into /Game/Characters/DarkKnight/Animations and saves them. */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|Animation")
	static FString BakeKnightClips();

	/** Names (without A_KF_ prefix) of the clips that BakeKnightClips creates. */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|Animation")
	static TArray<FString> KnightClipNames();
};
