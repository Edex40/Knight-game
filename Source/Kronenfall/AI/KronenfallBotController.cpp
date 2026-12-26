#include "AI/KronenfallBotController.h"
#include "Characters/KronenfallBotCharacter.h"
#include "Characters/KronenfallCharacter.h"
#include "KronenfallGameplayTags.h"
#include "Engine/World.h"
#include "EngineUtils.h"

AKronenfallBotController::AKronenfallBotController()
{
	PrimaryActorTick.bCanEverTick = true;
	bAttachToPawn = false;
}

void AKronenfallBotController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	Bot = Cast<AKronenfallBotCharacter>(InPawn);
	Target = nullptr;
	NextTargetSearchTime = 0.f;
	// Short grace period so a freshly spawned or respawned player can orient themselves.
	NextAttackTime = GetWorld() ? GetWorld()->GetTimeSeconds() + 3.0f : 0.f;
	BlockUntilTime = 0.f;
	NextBlockThinkTime = 0.f;
}

void AKronenfallBotController::PickTarget()
{
	Target = nullptr;
	AKronenfallBotCharacter* MyBot = Bot.Get();
	if (!MyBot)
	{
		return;
	}

	float BestDistanceSq = TNumericLimits<float>::Max();
	const FVector BotLocation = MyBot->GetActorLocation();
	for (TActorIterator<AKronenfallCharacter> It(GetWorld()); It; ++It)
	{
		AKronenfallCharacter* Candidate = *It;
		if (!Candidate || Candidate == MyBot || !Candidate->IsPlayerControlled() || Candidate->IsDead())
		{
			continue;
		}
		const float DistanceSq = FVector::DistSquared2D(BotLocation, Candidate->GetActorLocation());
		if (DistanceSq < BestDistanceSq)
		{
			BestDistanceSq = DistanceSq;
			Target = Candidate;
		}
	}
}

void AKronenfallBotController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AKronenfallBotCharacter* MyBot = Bot.Get();
	UWorld* World = GetWorld();
	if (!MyBot || !World || World->GetNetMode() == NM_Client || MyBot->IsDead())
	{
		return;
	}

	const float Now = World->GetTimeSeconds();

	if (!Target.IsValid() || Target->IsDead() || Now >= NextTargetSearchTime)
	{
		PickTarget();
		NextTargetSearchTime = Now + 1.5f;
	}

	AKronenfallCharacter* MyTarget = Target.Get();
	if (!MyTarget || MyTarget->IsDead())
	{
		if (BlockUntilTime > 0.f)
		{
			MyBot->SetBlockingOnServer(false);
			BlockUntilTime = 0.f;
		}
		return;
	}

	const FVector BotLocation = MyBot->GetActorLocation();
	FVector ToTarget = MyTarget->GetActorLocation() - BotLocation;
	ToTarget.Z = 0.f;
	const float Distance = ToTarget.Size();
	const FVector Direction = Distance > KINDA_SMALL_NUMBER ? ToTarget / Distance : MyBot->GetActorForwardVector();

	// Desired rotation is replicated by CharacterMovement, so clients see the bot facing its target.
	SetControlRotation(FRotator(0.f, Direction.Rotation().Yaw, 0.f));

	// Stay in guard until the block timer ends.
	if (BlockUntilTime > 0.f)
	{
		if (Now >= BlockUntilTime)
		{
			MyBot->SetBlockingOnServer(false);
			BlockUntilTime = 0.f;
			NextAttackTime = FMath::Max(NextAttackTime, Now + 0.2f);
		}
		else
		{
			return;
		}
	}

	// Reactive guard: if the player is swinging nearby, occasionally block.
	if (Now >= NextBlockThinkTime && Distance <= 280.f && MyTarget->IsAttackingState())
	{
		NextBlockThinkTime = Now + 0.35f;
		if (FMath::FRand() < 0.55f)
		{
			MyBot->SetBlockingOnServer(true);
			if (MyBot->IsBlocking())
			{
				BlockUntilTime = Now + 0.70f;
				return;
			}
		}
	}

	// Close distance / keep a comfortable striking gap.
	if (Distance > 165.f)
	{
		MyBot->AddMovementInput(Direction, 1.f);
	}
	else if (Distance < 105.f)
	{
		MyBot->AddMovementInput(-Direction, 0.6f);
	}

	// Attack decision.
	if (Distance <= 195.f && Now >= NextAttackTime && FVector::DotProduct(MyBot->GetActorForwardVector(), Direction) > 0.55f)
	{
		FGameplayTag AbilityTag = KronenfallTags::Ability_LightAttack;
		const float Roll = FMath::FRand();

		if (MyTarget->IsBlocking() && MyBot->HasEnoughStamina(22.f) && Roll < 0.65f)
		{
			AbilityTag = KronenfallTags::Ability_Kick;
		}
		else if (Roll < 0.22f && MyBot->HasEnoughStamina(28.f))
		{
			AbilityTag = KronenfallTags::Ability_HeavyAttack;
		}

		if (MyBot->ActivateCombatAbilityOnServer(AbilityTag))
		{
			NextAttackTime = Now + 1.5f + FMath::FRand() * 0.6f;
		}
		else
		{
			NextAttackTime = Now + 0.30f;
		}
	}
}
