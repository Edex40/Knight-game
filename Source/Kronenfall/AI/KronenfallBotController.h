#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Controller.h"
#include "KronenfallBotController.generated.h"

class AKronenfallBotCharacter;
class AKronenfallCharacter;

/**
 * Minimal server-side melee bot controller. No navmesh required: it moves directly
 * toward the nearest player, attacks with the shared GAS abilities and occasionally
 * raises its guard when the player is attacking.
 */
UCLASS()
class AKronenfallBotController : public AController
{
	GENERATED_BODY()

public:
	AKronenfallBotController();

	virtual void OnPossess(APawn* InPawn) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void PickTarget();

	TWeakObjectPtr<AKronenfallBotCharacter> Bot;
	TWeakObjectPtr<AKronenfallCharacter> Target;
	float NextTargetSearchTime = 0.f;
	float NextAttackTime = 0.f;
	float BlockUntilTime = 0.f;
	float NextBlockThinkTime = 0.f;
};
