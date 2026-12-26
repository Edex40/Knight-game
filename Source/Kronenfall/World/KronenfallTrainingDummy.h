#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AbilitySystemInterface.h"
#include "KronenfallTrainingDummy.generated.h"

class UCapsuleComponent;
class UStaticMeshComponent;
class UAbilitySystemComponent;
class UKronenfallAttributeSet;
class AKronenfallCharacter;
struct FOnAttributeChangeData;

/**
 * Greybox training dummy with its own GAS ASC and AttributeSet.
 * It takes damage through GameplayEffects, refills its health after a short delay,
 * and replicates a simple health snapshot for the HUD.
 */
UCLASS()
class AKronenfallTrainingDummy : public AActor, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AKronenfallTrainingDummy();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	void ReceiveHit(AKronenfallCharacter* Attacker, float Damage, const FVector& HitLocation, const FVector& Forward);

	float GetHealth() const { return ReplicatedHealth; }
	float GetMaxHealth() const { return ReplicatedMaxHealth; }
	float GetHealthFraction() const;
	bool IsDefeated() const { return ReplicatedHealth <= 0.f; }
	FString GetDisplayName() const { return TEXT("TRAININGSPUPPE"); }

	UPROPERTY(Replicated)
	float ReplicatedHealth = 100.f;

	UPROPERTY(Replicated)
	float ReplicatedMaxHealth = 100.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> BasePlate;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Pole;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Torso;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Arms;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Head;

	UPROPERTY(VisibleAnywhere, Category = "GAS")
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<UKronenfallAttributeSet> Attributes;

	FTimerHandle ResetTimerHandle;
	FTimerHandle WobbleTimerHandle;

	void InitializeAbilitySystem();
	void OnHealthChanged(const FOnAttributeChangeData& Data);
	void ResetDummy();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_HitFeedback(const FVector& HitLocation, float Damage, bool bDefeated);
};
