#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KronenfallEffects.generated.h"

class UInstancedStaticMeshComponent;
class UEffekseerSystemComponent;
class UEffekseerEffect;
struct FKFJoltChips;

/**
 * Combat and world effects: Effekseer particle effects plus Jolt Physics rock-chip debris.
 *
 * - Play(): loads one of the Effekseer effects from /Game/Effekseer/<name>/ and starts it at a
 *   world position through the plugin's BP_EffekseerSystem actor (spawned lazily at the origin).
 * - Chips(): launches small rock chips with a Jolt Physics simulation (dynamic boxes, gravity,
 *   spin); the actor ticks the physics world and mirrors the chips into one instanced mesh.
 * The GameMode spawns this actor in the open world; Find() is used by the character.
 */
UCLASS()
class KRONENFALL_API AKronenfallEffects : public AActor
{
	GENERATED_BODY()

public:
	AKronenfallEffects();
	virtual ~AKronenfallEffects();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Plays an Effekseer effect by name (sword_trail, hit_sparks, shock_ring, ring_plain, splash, beam, aura). */
	static void Play(const UWorld* World, FName Effect, const FVector& Location, float Scale = 1.f, float YawDeg = 0.f);

	/** Launches Jolt Physics rock chips from Location, biased along Direction. */
	static void Chips(const UWorld* World, const FVector& Location, const FVector& Direction, int32 Count = 12, bool bHeavy = false);

	static AKronenfallEffects* Find(const UWorld* World);

	/** Chip pool size (max. bodies in the Jolt world). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Effekte")
	int32 ChipPool = 64;

protected:
	void EnsureEfk();
	UEffekseerEffect* GetEffect(FName Effect);
	void EnsureJolt();
	void SpawnChip(const FVector& Location, const FVector& VelocityCm, float FloorZM);

	UPROPERTY(VisibleAnywhere, Category = "Kronenfall|Effekte")
	TObjectPtr<UInstancedStaticMeshComponent> ChipMesh;

	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UEffekseerEffect>> EffectCache;

	UPROPERTY(Transient)
	TObjectPtr<AActor> EfkActor;

	TWeakObjectPtr<UEffekseerSystemComponent> Efk;
	FKFJoltChips* Jolt = nullptr;
	int32 NextChip = 0;
	int32 ActiveChips = 0;
	bool bTriedEfk = false;
};
