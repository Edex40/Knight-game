#include "KronenfallPlayerController.h"
#include "KronenfallGameMode.h"
#include "Engine/World.h"
#include "TimerManager.h"

AKronenfallPlayerController::AKronenfallPlayerController()
{
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
}

void AKronenfallPlayerController::ClientShowCombatMessage_Implementation(const FString& Message, FLinearColor Color, float Duration)
{
	CombatMessage = Message;
	CombatMessageColor = Color;
	CombatMessageEndTime = GetWorld() ? GetWorld()->GetTimeSeconds() + FMath::Max(0.1f, Duration) : 0.f;
}

void AKronenfallPlayerController::GetCombatMessage(FString& OutMessage, FLinearColor& OutColor, float& OutAlpha) const
{
	OutMessage.Empty();
	OutColor = CombatMessageColor;
	OutAlpha = 0.f;

	if (!GetWorld() || CombatMessage.IsEmpty())
	{
		return;
	}

	const float Remaining = CombatMessageEndTime - GetWorld()->GetTimeSeconds();
	if (Remaining <= 0.f)
	{
		return;
	}

	OutMessage = CombatMessage;
	OutAlpha = FMath::Clamp(Remaining / 0.3f, 0.f, 1.f);
	OutColor.A = 1.f;
}

void AKronenfallPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (HasAuthority() && InPawn)
	{
		InPawn->OnDestroyed.AddDynamic(this, &AKronenfallPlayerController::HandlePawnDestroyed);
	}
}

void AKronenfallPlayerController::HandlePawnDestroyed(AActor* DestroyedActor)
{
	if (!HasAuthority())
	{
		return;
	}

	GetWorld()->GetTimerManager().SetTimer(RespawnTimerHandle, this, &AKronenfallPlayerController::RespawnPlayer, 1.6f, false);
}

void AKronenfallPlayerController::RespawnPlayer()
{
	if (!HasAuthority())
	{
		return;
	}

	if (AKronenfallGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AKronenfallGameMode>() : nullptr)
	{
		GameMode->RestartPlayer(this);
	}
}
