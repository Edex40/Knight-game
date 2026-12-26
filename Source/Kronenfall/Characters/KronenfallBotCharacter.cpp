#include "Characters/KronenfallBotCharacter.h"
#include "AI/KronenfallBotController.h"
#include "GameFramework/CharacterMovementComponent.h"

AKronenfallBotCharacter::AKronenfallBotCharacter()
{
	bBotControlled = true;
	DisplayName = TEXT("KI-RITTER");

	AIControllerClass = AKronenfallBotController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	// Bots face their movement / control rotation instead of the camera.
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 540.f, 0.f);
}
