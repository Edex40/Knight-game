#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "KronenfallPlayerController.generated.h"

/**
 * Player controller for Kronenfall. Shows combat feedback messages on the HUD
 * and respawns the knight after death.
 */
UCLASS()
class AKronenfallPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AKronenfallPlayerController();

	UFUNCTION(Client, Reliable)
	void ClientShowCombatMessage(const FString& Message, FLinearColor Color, float Duration);

	/** Returns the current message and its fade-out alpha (0..1). */
	void GetCombatMessage(FString& OutMessage, FLinearColor& OutColor, float& OutAlpha) const;

protected:
	virtual void OnPossess(APawn* InPawn) override;

	UFUNCTION()
	void HandlePawnDestroyed(AActor* DestroyedActor);

	void RespawnPlayer();

	FString CombatMessage;
	FLinearColor CombatMessageColor = FLinearColor::White;
	float CombatMessageEndTime = 0.f;
	FTimerHandle RespawnTimerHandle;
};
