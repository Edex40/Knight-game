#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KronenfallCombatTestRunner.generated.h"

class AKronenfallCharacter;
class AKronenfallTrainingDummy;

/**
 * Headless smoke test for the server-authoritative combat kit.
 * Started by the GameMode when the process is launched with -KFCombatTest.
 * It spawns two isolated test knights plus a dummy, runs real GAS abilities and
 * writes KF_TEST PASS/FAIL lines to the log, then exits the process.
 */
UCLASS()
class AKronenfallCombatTestRunner : public AActor
{
	GENERATED_BODY()

public:
	AKronenfallCombatTestRunner();

	virtual void BeginPlay() override;

private:
	void SetStepTimer(FTimerHandle& Handle, void (AKronenfallCombatTestRunner::*Func)(), float Delay);
	void PlaceTestKnights();

	void StartTests();
	void StartLightTest();
	void CheckLight();

	void StartComboTest();
	void StartComboSecond();
	void StartComboThird();
	void CheckCombo();

	void StartBlockTest();
	void StartBlockedAttack();
	void CheckBlock();

	void StartParryTest();
	void StartParryBlock();
	void CheckParry();

	void StartHeavyTest();
	void CheckHeavy();

	void StartGuardBreakTest();
	void StartGuardBreakKick();
	void CheckGuardBreak();

	void StartDodgeTest();
	void StartDodge();
	void CheckDodge();

	void StartDummyTest();
	void CheckDummy();

	void StartCoverTest();
	void CheckCover();

	void StartLethalGuardTest();
	void StartLethalGuardKick();
	void CheckLethalGuard();

	void CheckFloat(const FString& Name, float Actual, float Expected, float Tolerance = 0.75f);
	void CheckBool(const FString& Name, bool bCondition, const FString& Detail = FString());
	void Finish();

	UPROPERTY()
	TObjectPtr<AKronenfallCharacter> Attacker;

	UPROPERTY()
	TObjectPtr<AKronenfallCharacter> Defender;

	UPROPERTY()
	TObjectPtr<AKronenfallTrainingDummy> TestDummy;

	UPROPERTY()
	TObjectPtr<AActor> TestBlocker;

	FTimerHandle MainTimer;
	FTimerHandle ActionTimer;
	FTimerHandle CheckTimer;

	int32 PassedChecks = 0;
	int32 FailedChecks = 0;
};
