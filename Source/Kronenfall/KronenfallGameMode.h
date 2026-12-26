#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "KronenfallGameMode.generated.h"

class AKronenfallArena;
class AKronenfallBotCharacter;
class AKronenfallVillager;
class AKronenfallWingedFoe;
class APlayerStart;

/**
 * GameMode for Kronenfall. Two worlds share the same rules:
 * - "Der Hof" (arena): builds the 40 x 40 m greybox arena at runtime, spawns player starts,
 *   training dummies and one AI knight. With -KFCombatTest it starts the headless combat smoke test.
 * - "Das Tal der Krone" (open world, /Game/Maps/KronenfallTal): the terrain, water, buildings,
 *   vegetation and PlayerStart actors are authored in the map; the GameMode spawns the ambient
 *   villagers at the NPC marker points and uses the placed player starts.
 */
UCLASS()
class AKronenfallGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKronenfallGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;

	bool IsOpenWorldMode() const { return bOpenWorldMode; }

protected:
	void BuildWorld();
	void BuildOpenWorld();
	void CollectOpenWorldPlayerStarts();
	void SpawnPlayerStarts();
	void SpawnDummies();
	void SpawnBot();
	void SpawnVillagers();
	void SpawnWingedFoes();
	void SpawnVillagerShowcase();
	void StartWyvernTest();
	void TickWyvernTest();
	void ApplyPerfCvars();
	void FinishPerfRun(float Now);
	void RespawnBot();

	UFUNCTION()
	void HandleBotDestroyed(AActor* DestroyedActor);

	UPROPERTY()
	TObjectPtr<AKronenfallArena> Arena;

	UPROPERTY()
	TObjectPtr<AKronenfallBotCharacter> ActiveBot;

	UPROPERTY()
	TArray<TObjectPtr<APlayerStart>> PlayerStarts;

	UPROPERTY()
	TArray<TObjectPtr<AKronenfallVillager>> Villagers;

	UPROPERTY()
	TArray<TObjectPtr<AKronenfallWingedFoe>> WingedFoes;

	TArray<FTransform> SpawnTransforms;
	int32 PlayerStartCursor = 0;
	int32 ForcedStartIndex = -1;
	FRotator FrozenRotation = FRotator::ZeroRotator;
	bool bStillMode = false;
	bool bCloseupMode = false;
	float StillYawOffset = 0.f;
	bool bWorldBuilt = false;
	bool bCombatTestMode = false;
	bool bOpenWorldMode = false;
	FTimerHandle BotRespawnTimerHandle;
	FTimerHandle WyvernTestTimerHandle;
	TWeakObjectPtr<AKronenfallWingedFoe> TestFoe;
	int32 WyvernTestHits = 0;
	float WyvernTestNextAttack = 0.f;
	int32 WyvernTestStage = 0;
	float WyvernTestStageTime = 0.f;
	float WyvernTestStartHealth = -1.f;
	float WyvernTestBiteDamage = -1.f;

	// -KFPerf: frame-time measurement (see README); -KFCvar="name=value;..." applies console variables before it.
	bool bPerfMode = false;
	bool bPerfCvarsApplied = false;
	float PerfSettle = 8.f;
	float PerfDuration = 10.f;
	float PerfStartTime = -1.f;
	float PerfDoneTime = -1.f;
	FString PerfCvars;
	TArray<float> PerfFrameMs;
};
