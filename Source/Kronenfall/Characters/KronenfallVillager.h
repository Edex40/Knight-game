#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "KronenfallVillager.generated.h"

class USkeletalMesh;
class UAnimSequence;
class UStaticMeshComponent;

/** One knight-pack look for the villagers (mesh plus its idle/walk/run clips). */
USTRUCT()
struct FVillagerKnightModel
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<USkeletalMesh> Mesh = nullptr;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Idle = nullptr;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Walk = nullptr;

	UPROPERTY()
	TObjectPtr<UAnimSequence> Run = nullptr;

	bool bFemale = false;
	bool bHasShield = false;
};

/**
 * Ambient villager NPC for the open world map. Server-simulated wandering around a home point,
 * replicated movement, no combat and no interaction. Uses one of seven rigged knight-pack
 * characters ("Knights" by vinish.dev, CC BY 4.0), each with a drawn sword in the right hand
 * and a shield on the left arm. Idle/walk/run clips play on a single node animation instance.
 */
UCLASS()
class KRONENFALL_API AKronenfallVillager : public ACharacter
{
	GENERATED_BODY()

public:
	AKronenfallVillager();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// InModelIndex >= 0 forces one of the seven looks (0 great-helm, 1 chain-mail, 2 plate-armour, 3 black,
	// 4 knight-commander, 5 knight-errant, 6 lady-knight); -1 picks the look from the name hash.
	void ConfigureVillager(const FString& InName, float InWanderRadius, float InWalkSpeed, bool bInFemale, float InBodyScale, float InMinGroundZ, float InMaxGroundZ, int32 InModelIndex = -1);

	FString GetDisplayName() const { return DisplayName; }

protected:
	void PickNewDestination();
	bool FindGroundZ(const FVector2D& XY, float& OutZ) const;
	void ApplyIdentity();
	void ApplyModel(int32 Index);
	void AttachGear(bool bHasBuiltInShield);
	void UpdateVillagerAnim();

	UFUNCTION()
	void OnRep_Identity();

	UPROPERTY()
	TArray<FVillagerKnightModel> Models;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SwordInHand;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ExtraShieldBody;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ExtraShieldTrim;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> ExtraShieldClamps;

	UPROPERTY(ReplicatedUsing = OnRep_Identity)
	FString DisplayName;

	UPROPERTY(ReplicatedUsing = OnRep_Identity)
	bool bFemale = false;

	UPROPERTY(ReplicatedUsing = OnRep_Identity)
	float BodyScale = 1.f;

	UPROPERTY(ReplicatedUsing = OnRep_Identity)
	int32 ForcedModel = -1;

	int32 ActiveModel = -1;
	uint8 AnimState = 0;
	bool bGearDirty = false;
	float GearAttachTime = 0.f;

	// Server-only wander state.
	FVector HomeLocation = FVector::ZeroVector;
	FVector Destination = FVector::ZeroVector;
	FVector StuckCheckLocation = FVector::ZeroVector;
	float WanderRadius = 500.f;
	float MinGroundZ = -150.f;
	float MaxGroundZ = 4000.f;
	float IdleUntilTime = 0.f;
	float StuckTime = 0.f;
	bool bWalking = false;
};
