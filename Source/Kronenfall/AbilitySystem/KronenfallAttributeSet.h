#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "KronenfallAttributeSet.generated.h"

/**
 * GAS attribute set for every combat actor in Kronenfall.
 * Health and Stamina are server-authoritative and replicate through the ASC.
 */
UCLASS()
class UKronenfallAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UKronenfallAttributeSet();

	UPROPERTY(BlueprintReadOnly, Category = "Attributes", ReplicatedUsing = OnRep_Health)
	FGameplayAttributeData Health;

	UPROPERTY(BlueprintReadOnly, Category = "Attributes", ReplicatedUsing = OnRep_MaxHealth)
	FGameplayAttributeData MaxHealth;

	UPROPERTY(BlueprintReadOnly, Category = "Attributes", ReplicatedUsing = OnRep_Stamina)
	FGameplayAttributeData Stamina;

	UPROPERTY(BlueprintReadOnly, Category = "Attributes", ReplicatedUsing = OnRep_MaxStamina)
	FGameplayAttributeData MaxStamina;

	ATTRIBUTE_ACCESSORS_BASIC(UKronenfallAttributeSet, Health);
	ATTRIBUTE_ACCESSORS_BASIC(UKronenfallAttributeSet, MaxHealth);
	ATTRIBUTE_ACCESSORS_BASIC(UKronenfallAttributeSet, Stamina);
	ATTRIBUTE_ACCESSORS_BASIC(UKronenfallAttributeSet, MaxStamina);

	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION()
	void OnRep_Health(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_Stamina(const FGameplayAttributeData& OldValue);

	UFUNCTION()
	void OnRep_MaxStamina(const FGameplayAttributeData& OldValue);
};
