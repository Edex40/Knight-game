#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "KronenfallWingedFoe.generated.h"

class UAnimSequence;
class AKronenfallCharacter;

/**
 * Rare winged enemy of the open world: a wyvern ("Wyvern" by vinish.dev, CC BY 4.0).
 * Server-simulated flight: it circles its home crag, roars and dives at a nearby knight.
 * Knights can hit it with the normal melee sweep (see UKronenfallMeleeAttackAbility); after
 * enough damage it drops. Replicated health feeds the HUD bar.
 */
UCLASS()
class KRONENFALL_API AKronenfallWingedFoe : public ACharacter
{
	GENERATED_BODY()

public:
	AKronenfallWingedFoe();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void ConfigureFoe(const FString& InName, float InBodyScale, float InHomeRadius, const FVector& InGroundCenter);
	void ReceiveHit(AKronenfallCharacter* Attacker, float Damage, const FVector& HitLocation, const FVector& Forward);

	bool IsDead() const { return bDead; }
	float GetHealth() const { return Health; }
	void SetHeldForTest(bool bHeld) { bHeldForTest = bHeld; }
	bool IsAggro() const { return State != 0; }
	float GetHealthFraction() const { return MaxHealth > 0.f ? FMath::Clamp(Health / MaxHealth, 0.f, 1.f) : 0.f; }
	float GetBarHeight() const { return 265.f; }
	FString GetDisplayName() const { return DisplayName; }

protected:
	UFUNCTION()
	void OnRep_Visual();

	void SetupSingleNodeAnim();
	void ApplyVisual(uint8 InState);
	void SetVisual(uint8 InState);
	void PickTarget();
	void StartAttack();
	void Die(AKronenfallCharacter* Attacker);

	UPROPERTY()
	TObjectPtr<UAnimSequence> AnimIdle;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AnimFly;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AnimAttack;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AnimRoar;

	UPROPERTY(Replicated)
	FString DisplayName;

	UPROPERTY(Replicated)
	float Health = 150.f;

	UPROPERTY(Replicated)
	float MaxHealth = 150.f;

	// 0 idle, 1 fly, 2 attack, 3 roar, 4 dead
	UPROPERTY(ReplicatedUsing = OnRep_Visual)
	uint8 VisualState = 0;

	UPROPERTY(Replicated)
	bool bDead = false;

	TWeakObjectPtr<AKronenfallCharacter> Target;
	FVector HomeCenter = FVector::ZeroVector;
	float HomeRadius = 1300.f;
	float OrbitAngle = 0.f;
	float OrbitDir = 1.f;
	float OrbitSpeed = 0.16f;
	float BobTime = 0.f;
	float TargetSearchCooldown = 0.f;
	float AttackCooldown = 0.f;
	float StateElapsed = 0.f;
	float DeathElapsed = 0.f;
	bool bHitDone = false;
	bool bRoared = false;
	bool bHeldForTest = false;

	// 0 patrol, 1 chase, 2 roar, 3 attack, 4 dead
	uint8 State = 0;
};
