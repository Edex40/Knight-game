#include "Combat/KronenfallCombatTestRunner.h"
#include "AbilitySystem/KronenfallGameplayEffects.h"
#include "AbilitySystemComponent.h"
#include "Characters/KronenfallCharacter.h"
#include "Kronenfall.h"
#include "KronenfallGameplayTags.h"
#include "World/KronenfallTrainingDummy.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

namespace
{
	const FVector TestAttackerLocation(0.f, -1300.f, 93.f);
	const FVector TestDefenderLocation(180.f, -1300.f, 93.f);
	const FVector TestDummyLocation(300.f, -1500.f, 93.f);
	const FVector TestFarAway(-1700.f, -1700.f, 93.f);
}

AKronenfallCombatTestRunner::AKronenfallCombatTestRunner()
{
	PrimaryActorTick.bCanEverTick = false;
}

void AKronenfallCombatTestRunner::BeginPlay()
{
	Super::BeginPlay();
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartTests, 1.2f);
}

void AKronenfallCombatTestRunner::SetStepTimer(FTimerHandle& Handle, void (AKronenfallCombatTestRunner::*Func)(), float Delay)
{
	GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, Func), Delay, false);
}

void AKronenfallCombatTestRunner::PlaceTestKnights()
{
	if (!Attacker || !Defender)
	{
		return;
	}

	Attacker->ResetForTest();
	Defender->ResetForTest();
	if (UCharacterMovementComponent* AttackerMove = Attacker->GetCharacterMovement())
	{
		AttackerMove->StopMovementImmediately();
	}
	if (UCharacterMovementComponent* DefenderMove = Defender->GetCharacterMovement())
	{
		DefenderMove->StopMovementImmediately();
	}
	Attacker->SetActorLocationAndRotation(TestAttackerLocation, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	Defender->SetActorLocationAndRotation(TestDefenderLocation, FRotator(0.f, 180.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Attacker->SetActorRotation(FRotator::ZeroRotator);
	Defender->SetActorRotation(FRotator(0.f, 180.f, 0.f));
}

void AKronenfallCombatTestRunner::CheckFloat(const FString& Name, float Actual, float Expected, float Tolerance)
{
	const bool bOk = FMath::Abs(Actual - Expected) <= Tolerance;
	if (bOk) { ++PassedChecks; } else { ++FailedChecks; }
	UE_LOG(LogKronenfall, Display, TEXT("KF_TEST %s  %s  actual=%.2f expected=%.2f tol=%.2f"),
		bOk ? TEXT("PASS") : TEXT("FAIL"), *Name, Actual, Expected, Tolerance);
}

void AKronenfallCombatTestRunner::CheckBool(const FString& Name, bool bCondition, const FString& Detail)
{
	if (bCondition) { ++PassedChecks; } else { ++FailedChecks; }
	UE_LOG(LogKronenfall, Display, TEXT("KF_TEST %s  %s%s%s"),
		bCondition ? TEXT("PASS") : TEXT("FAIL"), *Name,
		Detail.IsEmpty() ? TEXT("") : TEXT("  "), *Detail);
}

void AKronenfallCombatTestRunner::StartTests()
{
	UWorld* World = GetWorld();
	if (!World || !World->GetAuthGameMode())
	{
		return;
	}

	Attacker = World->SpawnActor<AKronenfallCharacter>(
		AKronenfallCharacter::StaticClass(), TestAttackerLocation, FRotator::ZeroRotator);
	Defender = World->SpawnActor<AKronenfallCharacter>(
		AKronenfallCharacter::StaticClass(), TestDefenderLocation, FRotator(0.f, 180.f, 0.f));
	TestDummy = World->SpawnActor<AKronenfallTrainingDummy>(
		AKronenfallTrainingDummy::StaticClass(), TestDummyLocation, FRotator::ZeroRotator);

	CheckBool(TEXT("Setup: test actors spawned"), Attacker != nullptr && Defender != nullptr && TestDummy != nullptr);
	if (!Attacker || !Defender || !TestDummy)
	{
		Finish();
		return;
	}

	UE_LOG(LogKronenfall, Display, TEXT("KF_TEST ---- Combat smoke test started ----"));
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartLightTest, 0.3f);
}

// ---- 1. Single light hit ------------------------------------------------------------------------

void AKronenfallCombatTestRunner::StartLightTest()
{
	PlaceTestKnights();
	const bool bActivated = Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack);
	CheckBool(TEXT("Light: ability activated"), bActivated);
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckLight, 0.45f);
}

void AKronenfallCombatTestRunner::CheckLight()
{
	CheckFloat(TEXT("Light: defender health"), Defender->GetHealth(), 88.f);
	CheckFloat(TEXT("Light: attacker stamina"), Attacker->GetStamina(), 88.f);
	CheckBool(TEXT("Light: defender not blocking"), !Defender->IsBlocking());
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartComboTest, 0.25f);
}

// ---- 2. Three-step light combo ------------------------------------------------------------------

void AKronenfallCombatTestRunner::StartComboTest()
{
	PlaceTestKnights();
	CheckBool(TEXT("Combo: step 1 activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	// Hit 1 lands at 0.32 s, the combo window is open from 0.36 s to 0.58 s.
	SetStepTimer(ActionTimer, &AKronenfallCombatTestRunner::StartComboSecond, 0.40f);
}

void AKronenfallCombatTestRunner::StartComboSecond()
{
	CheckFloat(TEXT("Combo: step 1 damage"), Defender->GetHealth(), 88.f);
	CheckFloat(TEXT("Combo: stamina after step 1"), Attacker->GetStamina(), 88.f);

	// Keep the knocked-back defender in reach so this step isolates combo chaining.
	Defender->SetActorLocationAndRotation(TestDefenderLocation, FRotator(0.f, 180.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	CheckBool(TEXT("Combo: step 2 activated in window"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	SetStepTimer(ActionTimer, &AKronenfallCombatTestRunner::StartComboThird, 0.40f);
}

void AKronenfallCombatTestRunner::StartComboThird()
{
	CheckFloat(TEXT("Combo: step 2 damage"), Defender->GetHealth(), 76.f);
	CheckFloat(TEXT("Combo: stamina after step 2"), Attacker->GetStamina(), 76.f);

	Defender->SetActorLocationAndRotation(TestDefenderLocation, FRotator(0.f, 180.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	CheckBool(TEXT("Combo: step 3 activated in window"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckCombo, 0.45f);
}

void AKronenfallCombatTestRunner::CheckCombo()
{
	CheckFloat(TEXT("Combo: step 3 damage (3 x 12)"), Defender->GetHealth(), 64.f);
	CheckFloat(TEXT("Combo: stamina after step 3"), Attacker->GetStamina(), 64.f);
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartBlockTest, 0.25f);
}

// ---- 3. Normal block after the parry window -----------------------------------------------------

void AKronenfallCombatTestRunner::StartBlockTest()
{
	PlaceTestKnights();
	Defender->SetBlockingOnServer(true);
	CheckBool(TEXT("Block: guard raised"), Defender->IsBlocking());
	// Hit lands 0.67 s after the block starts, well after the 0.22 s parry window.
	SetStepTimer(ActionTimer, &AKronenfallCombatTestRunner::StartBlockedAttack, 0.35f);
}

void AKronenfallCombatTestRunner::StartBlockedAttack()
{
	CheckBool(TEXT("Block: parry window closed before hit"), !Defender->IsInParryWindow());
	CheckBool(TEXT("Block: attack activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckBlock, 0.45f);
}

void AKronenfallCombatTestRunner::CheckBlock()
{
	CheckFloat(TEXT("Block: chip damage (12 * 0.15)"), Defender->GetHealth(), 98.2f);
	CheckFloat(TEXT("Block: stamina cost"), Defender->GetStamina(), 88.f);
	CheckFloat(TEXT("Block: attacker stamina"), Attacker->GetStamina(), 88.f);
	CheckBool(TEXT("Block: guard still raised"), Defender->IsBlocking());
	CheckBool(TEXT("Block: attacker not staggered"), !Attacker->IsStaggered());

	Defender->SetBlockingOnServer(false);
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartParryTest, 0.25f);
}

// ---- 4. Parry -----------------------------------------------------------------------------------

void AKronenfallCombatTestRunner::StartParryTest()
{
	PlaceTestKnights();
	// Start at 50 stamina so the +15 parry reward is directly measurable.
	Defender->SpendStamina(50.f);
	CheckBool(TEXT("Parry: setup stamina 50"), FMath::IsNearlyEqual(Defender->GetStamina(), 50.f, 0.5f));
	CheckBool(TEXT("Parry: attack activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	// Hit lands 0.32 s after the attack. Raising the guard at 0.16 s puts the hit inside the 0.22 s window.
	SetStepTimer(ActionTimer, &AKronenfallCombatTestRunner::StartParryBlock, 0.16f);
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckParry, 0.48f);
}

void AKronenfallCombatTestRunner::StartParryBlock()
{
	Defender->SetBlockingOnServer(true);
}

void AKronenfallCombatTestRunner::CheckParry()
{
	CheckFloat(TEXT("Parry: defender takes no damage"), Defender->GetHealth(), 100.f);
	CheckFloat(TEXT("Parry: defender stamina 50 + 15 reward"), Defender->GetStamina(), 65.f);
	CheckBool(TEXT("Parry: attacker staggered"), Attacker->IsStaggered());
	CheckBool(TEXT("Parry: attacker cannot act while staggered"),
		!Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	CheckFloat(TEXT("Parry: attacker paid 12 stamina"), Attacker->GetStamina(), 88.f);
	// Attacker stagger lasts 1.2 s from the hit; wait until it has expired.
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartHeavyTest, 1.35f);
}

// ---- 5. Heavy attack ----------------------------------------------------------------------------

void AKronenfallCombatTestRunner::StartHeavyTest()
{
	PlaceTestKnights();
	CheckBool(TEXT("Heavy: ability activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_HeavyAttack));
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckHeavy, 0.80f);
}

void AKronenfallCombatTestRunner::CheckHeavy()
{
	CheckFloat(TEXT("Heavy: defender health"), Defender->GetHealth(), 70.f);
	CheckFloat(TEXT("Heavy: attacker stamina"), Attacker->GetStamina(), 72.f);
	CheckBool(TEXT("Heavy: defender staggered"), Defender->IsStaggered());
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartGuardBreakTest, 0.20f);
}

// ---- 6. Guard break by kick ---------------------------------------------------------------------

void AKronenfallCombatTestRunner::StartGuardBreakTest()
{
	PlaceTestKnights();
	Defender->SpendStamina(80.f);  // leaves 20 stamina, Kick guard cost is 35
	CheckBool(TEXT("GuardBreak: setup stamina 20"), FMath::IsNearlyEqual(Defender->GetStamina(), 20.f, 0.5f));
	Defender->SetBlockingOnServer(true);
	CheckBool(TEXT("GuardBreak: guard raised"), Defender->IsBlocking());
	// Kick starts at 0.30 s (parry window over) and lands 0.32 s later.
	SetStepTimer(ActionTimer, &AKronenfallCombatTestRunner::StartGuardBreakKick, 0.30f);
}

void AKronenfallCombatTestRunner::StartGuardBreakKick()
{
	CheckBool(TEXT("GuardBreak: parry window closed before hit"), !Defender->IsInParryWindow());
	CheckBool(TEXT("GuardBreak: kick activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_Kick));
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckGuardBreak, 0.45f);
}

void AKronenfallCombatTestRunner::CheckGuardBreak()
{
	CheckFloat(TEXT("GuardBreak: damage 8 * 0.6"), Defender->GetHealth(), 95.2f);
	CheckFloat(TEXT("GuardBreak: stamina drained"), Defender->GetStamina(), 0.f);
	CheckBool(TEXT("GuardBreak: guard broken"), !Defender->IsBlocking());
	CheckBool(TEXT("GuardBreak: defender staggered"), Defender->IsStaggered());
	CheckFloat(TEXT("GuardBreak: attacker stamina"), Attacker->GetStamina(), 78.f);
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartDodgeTest, 0.20f);
}

// ---- 7. Dodge i-frames --------------------------------------------------------------------------

void AKronenfallCombatTestRunner::StartDodgeTest()
{
	PlaceTestKnights();
	CheckBool(TEXT("Dodge: attack activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	// Hit lands at 0.32 s; dodge starts at 0.18 s and lasts 0.32 s -> hit arrives during i-frames.
	SetStepTimer(ActionTimer, &AKronenfallCombatTestRunner::StartDodge, 0.18f);
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckDodge, 0.40f);
}

void AKronenfallCombatTestRunner::StartDodge()
{
	const bool bActivated = Defender->ActivateCombatAbilityOnServer(KronenfallTags::Ability_Dodge);
	CheckBool(TEXT("Dodge: ability activated"), bActivated);
}

void AKronenfallCombatTestRunner::CheckDodge()
{
	CheckFloat(TEXT("Dodge: no damage during i-frames"), Defender->GetHealth(), 100.f);
	CheckFloat(TEXT("Dodge: defender paid 20 stamina"), Defender->GetStamina(), 80.f);
	CheckBool(TEXT("Dodge: defender dodging"), Defender->IsDodging());
	CheckFloat(TEXT("Dodge: attacker stamina"), Attacker->GetStamina(), 88.f);
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartDummyTest, 0.50f);
}

// ---- 8. Dummy takes a hit -----------------------------------------------------------------------

void AKronenfallCombatTestRunner::StartDummyTest()
{
	PlaceTestKnights();
	Defender->SetActorLocation(TestFarAway, false, nullptr, ETeleportType::TeleportPhysics);
	Attacker->SetActorLocationAndRotation(FVector(TestDummyLocation.X - 180.f, TestDummyLocation.Y, 93.f), FRotator(0.f, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Attacker->SetActorRotation(FRotator::ZeroRotator);
	CheckBool(TEXT("Dummy: ability activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckDummy, 0.45f);
}

void AKronenfallCombatTestRunner::CheckDummy()
{
	CheckFloat(TEXT("Dummy: health after one light hit"), TestDummy->GetHealth(), 88.f);
	CheckFloat(TEXT("Dummy: attacker stamina"), Attacker->GetStamina(), 88.f);
	CheckBool(TEXT("Dummy: still alive for follow-up hits"), !TestDummy->IsDefeated());
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartCoverTest, 0.25f);
}

// ---- 9. Static cover blocks melee hits ----------------------------------------------------------

void AKronenfallCombatTestRunner::StartCoverTest()
{
	PlaceTestKnights();

	// 140 cm tall, 50 cm deep blocker between both knights (attacker at x=0, defender at x=180).
	if (UWorld* World = GetWorld())
	{
		AStaticMeshActor* Blocker = World->SpawnActor<AStaticMeshActor>(
			AStaticMeshActor::StaticClass(),
			FTransform(FRotator::ZeroRotator, FVector(90.f, -1300.f, 70.f), FVector(0.5f, 1.6f, 1.4f)));
		if (Blocker)
		{
			if (UStaticMeshComponent* Comp = Blocker->GetStaticMeshComponent())
			{
				Comp->SetMobility(EComponentMobility::Movable);
				Comp->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
				Comp->SetCollisionProfileName(TEXT("BlockAll"));
			}
			TestBlocker = Blocker;
		}
	}

	CheckBool(TEXT("Cover: test blocker spawned"), TestBlocker != nullptr);
	CheckBool(TEXT("Cover: attack activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack));
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckCover, 0.45f);
}

void AKronenfallCombatTestRunner::CheckCover()
{
	CheckFloat(TEXT("Cover: defender protected by static geometry"), Defender->GetHealth(), 100.f);
	CheckFloat(TEXT("Cover: attacker still paid stamina"), Attacker->GetStamina(), 88.f);

	if (TestBlocker)
	{
		TestBlocker->Destroy();
		TestBlocker = nullptr;
	}
	SetStepTimer(MainTimer, &AKronenfallCombatTestRunner::StartLethalGuardTest, 0.25f);
}

// ---- 10. Lethal guard break ---------------------------------------------------------------------

void AKronenfallCombatTestRunner::StartLethalGuardTest()
{
	PlaceTestKnights();
	// Drop the defender to 4 health so the 4.8 guard-break damage of a kick is lethal.
	KronenfallApplyDamage(Defender->GetAbilitySystemComponent(), Defender->GetAbilitySystemComponent(), 96.f, Defender);
	CheckFloat(TEXT("Lethal guard: defender at 4 health"), Defender->GetHealth(), 4.f);
	Defender->SpendStamina(80.f);
	Defender->SetBlockingOnServer(true);
	CheckBool(TEXT("Lethal guard: guard raised at 20 stamina"), Defender->IsBlocking());
	SetStepTimer(ActionTimer, &AKronenfallCombatTestRunner::StartLethalGuardKick, 0.30f);
}

void AKronenfallCombatTestRunner::StartLethalGuardKick()
{
	CheckBool(TEXT("Lethal guard: parry window closed before hit"), !Defender->IsInParryWindow());
	CheckBool(TEXT("Lethal guard: kick activated"), Attacker->ActivateCombatAbilityOnServer(KronenfallTags::Ability_Kick));
	SetStepTimer(CheckTimer, &AKronenfallCombatTestRunner::CheckLethalGuard, 0.45f);
}

void AKronenfallCombatTestRunner::CheckLethalGuard()
{
	CheckBool(TEXT("Lethal guard: guard break kills the defender"), Defender->IsDead());
	CheckFloat(TEXT("Lethal guard: stamina drained"), Defender->GetStamina(), 0.f);
	CheckBool(TEXT("Lethal guard: guard cleared on death"), !Defender->IsBlocking());
	CheckBool(TEXT("Lethal guard: staggered cleared on death"), !Defender->IsStaggered());
	Finish();
}

void AKronenfallCombatTestRunner::Finish()
{
	const int32 Total = PassedChecks + FailedChecks;
	const bool bAllPassed = FailedChecks == 0 && Total > 0;
	UE_LOG(LogKronenfall, Display, TEXT("KF_TEST_RESULT %s  passed=%d failed=%d total=%d"),
		bAllPassed ? TEXT("PASS") : TEXT("FAIL"), PassedChecks, FailedChecks, Total);

	FPlatformMisc::RequestExit(false);
}
