#include "KronenfallGameMode.h"
#include "AI/KronenfallBotController.h"
#include "Characters/KronenfallBotCharacter.h"
#include "Characters/KronenfallCharacter.h"
#include "Characters/KronenfallVillager.h"
#include "Characters/KronenfallWingedFoe.h"
#include "Combat/KronenfallCombatTestRunner.h"
#include "Kronenfall.h"
#include "KronenfallGameplayTags.h"
#include "KronenfallPlayerController.h"
#include "UI/KronenfallHUD.h"
#include "World/KronenfallArena.h"
#include "World/KronenfallTrainingDummy.h"
#include "World/KronenfallWeather.h"
#include "World/KronenfallFootprints.h"
#include "World/KronenfallEffects.h"
#include "World/KronenfallGrassField.h"
#include "AbilitySystemGlobals.h"
#include "Engine/Engine.h"
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

AKronenfallGameMode::AKronenfallGameMode()
{
	DefaultPawnClass = AKronenfallCharacter::StaticClass();
	PlayerControllerClass = AKronenfallPlayerController::StaticClass();
	HUDClass = AKronenfallHUD::StaticClass();
	bStartPlayersAsSpectators = false;
	// Tick runs the -KFPerf measurement (frame times, then exit).
	PrimaryActorTick.bCanEverTick = true;

	// Eight spawn points around the arena, each facing the center.
	const FVector2D SpawnPositions[] = {
		FVector2D(0.f, -1550.f),
		FVector2D(0.f, 1550.f),
		FVector2D(-1550.f, 0.f),
		FVector2D(1550.f, 0.f),
		FVector2D(-1100.f, -1100.f),
		FVector2D(-1100.f, 1100.f),
		FVector2D(1100.f, -1100.f),
		FVector2D(1100.f, 1100.f)
	};
	for (const FVector2D& Pos2D : SpawnPositions)
	{
		const FVector Pos(Pos2D.X, Pos2D.Y, 93.f);
		const FVector ToCenter = (-Pos).GetSafeNormal2D();
		const float Yaw = ToCenter.Rotation().Yaw;
		SpawnTransforms.Add(FTransform(FRotator(0.f, Yaw, 0.f), Pos));
	}
}

void AKronenfallGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// Decide the mode before StartPlay so ChoosePlayerStart never mixes arena and map starts.
	bCombatTestMode = FParse::Param(FCommandLine::Get(), TEXT("KFCombatTest"));
	bOpenWorldMode = !bCombatTestMode
		&& (MapName.Contains(TEXT("KronenfallTal")) || FParse::Param(FCommandLine::Get(), TEXT("KFOpenWorld")));

	// Optional -KFStart=N picks a fixed map PlayerStart and -KFStill freezes the player (screenshots).
	ForcedStartIndex = -1;
	FParse::Value(FCommandLine::Get(), TEXT("KFStart="), ForcedStartIndex);
	bStillMode = FParse::Param(FCommandLine::Get(), TEXT("KFStill"));
	bCloseupMode = FParse::Param(FCommandLine::Get(), TEXT("KFCloseup"));

	// -KFPerf measures the open world frame time for PerfDuration seconds after PerfSettle seconds
	// and exits. -KFCvar="name=value;name2=value2" sets console variables before measuring.
	bPerfMode = FParse::Param(FCommandLine::Get(), TEXT("KFPerf"));
	PerfSettle = 8.f;
	PerfDuration = 10.f;
	FParse::Value(FCommandLine::Get(), TEXT("KFPerfSettle="), PerfSettle);
	FParse::Value(FCommandLine::Get(), TEXT("KFPerfTime="), PerfDuration);
	PerfCvars.Reset();
	FParse::Value(FCommandLine::Get(), TEXT("KFCvar="), PerfCvars);
}

void AKronenfallGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const float Now = World->GetTimeSeconds();
	if (PerfDoneTime >= 0.f)
	{
		if (Now >= PerfDoneTime)
		{
			PerfDoneTime = -1.f;
			FGenericPlatformMisc::RequestExit(false);
		}
		return;
	}
	if (!bPerfMode || !bWorldBuilt || !bOpenWorldMode)
	{
		return;
	}
	if (PerfStartTime < 0.f)
	{
		PerfStartTime = Now;
	}
	const float SampleStart = PerfStartTime + PerfSettle;
	if (Now < SampleStart)
	{
		ApplyPerfCvars();
		return;
	}
	const float Dt = World->GetDeltaSeconds();
	if (Dt > 0.f)
	{
		PerfFrameMs.Add(Dt * 1000.f);
	}
	if (Now >= SampleStart + PerfDuration)
	{
		FinishPerfRun(Now);
	}
}

void AKronenfallGameMode::ApplyPerfCvars()
{
	if (bPerfCvarsApplied || PerfCvars.IsEmpty() || !GEngine || !GetWorld())
	{
		return;
	}
	bPerfCvarsApplied = true;
	TArray<FString> Parts;
	PerfCvars.ParseIntoArray(Parts, TEXT(";"), true);
	for (const FString& Part : Parts)
	{
		const FString Cmd = Part.Replace(TEXT("="), TEXT(" ")).TrimStartAndEnd();
		if (!Cmd.IsEmpty())
		{
			GEngine->Exec(GetWorld(), *Cmd);
			UE_LOG(LogKronenfall, Display, TEXT("KF_PERF cvar: %s"), *Cmd);
		}
	}
}

void AKronenfallGameMode::FinishPerfRun(float Now)
{
	const int32 Count = PerfFrameMs.Num();
	if (Count == 0)
	{
		UE_LOG(LogKronenfall, Display, TEXT("KF_PERF_RESULT start=%d avgFps=0 frames=0"), ForcedStartIndex);
	}
	else
	{
		TArray<float> Sorted = PerfFrameMs;
		Sorted.Sort();
		double Sum = 0.0;
		for (float Ms : PerfFrameMs)
		{
			Sum += Ms;
		}
		const float AvgMs = static_cast<float>(Sum / Count);
		// 1% low: mean of the slowest one percent of frames.
		const int32 WorstCount = FMath::Clamp(Count / 100, 1, Count);
		double WorstSum = 0.0;
		for (int32 Index = Count - WorstCount; Index < Count; ++Index)
		{
			WorstSum += Sorted[Index];
		}
		const float LowMs = static_cast<float>(WorstSum / WorstCount);
		const float MedMs = Sorted[Count / 2];
		UE_LOG(LogKronenfall, Display, TEXT("KF_PERF_RESULT start=%d avgFps=%.1f low1Fps=%.1f avgMs=%.2f low1Ms=%.2f medMs=%.2f maxMs=%.2f frames=%d cvars=[%s]"),
			ForcedStartIndex, 1000.f / AvgMs, 1000.f / LowMs, AvgMs, LowMs, MedMs, Sorted.Last(), Count, *PerfCvars);
	}
	bPerfMode = false;
	PerfDoneTime = Now + 0.5f;
}

void AKronenfallGameMode::StartPlay()
{
	// GAS global data (ability tasks, target data, cues) must exist once per process.
	UAbilitySystemGlobals::Get().InitGlobalData();

	Super::StartPlay();
	BuildWorld();
}

void AKronenfallGameMode::BuildWorld()
{
	if (bWorldBuilt || !HasAuthority())
	{
		return;
	}
	bWorldBuilt = true;

	if (bOpenWorldMode)
	{
		BuildOpenWorld();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		Arena = World->SpawnActor<AKronenfallArena>(AKronenfallArena::StaticClass(), FTransform::Identity);
	}

	SpawnPlayerStarts();
	SpawnDummies();

	if (bCombatTestMode)
	{
		GetWorld()->SpawnActor<AKronenfallCombatTestRunner>(AKronenfallCombatTestRunner::StaticClass(), FTransform::Identity);
	}
	else
	{
		SpawnBot();
	}
}

void AKronenfallGameMode::CollectOpenWorldPlayerStarts()
{
	UWorld* World = GetWorld();
	if (!World || PlayerStarts.Num() > 0)
	{
		return;
	}

	// Player starts are placed in the map by Tools/build_world.py (sorted by name for round-robin).
	TArray<APlayerStart*> FoundStarts;
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		if (*It)
		{
			FoundStarts.Add(*It);
		}
	}
	FoundStarts.Sort([](const APlayerStart& A, const APlayerStart& B)
	{
		return A.GetName() < B.GetName();
	});
	for (APlayerStart* Start : FoundStarts)
	{
		PlayerStarts.Add(Start);
	}
}

void AKronenfallGameMode::BuildOpenWorld()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const FString MapName = World->GetMapName();

	CollectOpenWorldPlayerStarts();
	PlayerStartCursor = 0;

	// Safety net if the map was not built with Tools/build_world.py: trace down at a few fallback points.
	if (PlayerStarts.Num() == 0)
	{
		const FVector2D FallbackPositions[] = {
			FVector2D(12000.f, -4500.f), FVector2D(-5500.f, -4500.f), FVector2D(-39000.f, -4500.f),
			FVector2D(400.f, 32000.f), FVector2D(-5200.f, -39000.f), FVector2D(32000.f, 28000.f)
		};
		for (const FVector2D& Pos2D : FallbackPositions)
		{
			FVector Pos(Pos2D.X, Pos2D.Y, 250.f);
			FHitResult Hit;
			if (World->LineTraceSingleByChannel(Hit, FVector(Pos2D.X, Pos2D.Y, 8000.f), FVector(Pos2D.X, Pos2D.Y, -8000.f), ECC_WorldStatic))
			{
				Pos.Z = Hit.ImpactPoint.Z + 110.f;
			}
			if (APlayerStart* Start = World->SpawnActor<APlayerStart>(APlayerStart::StaticClass(), Pos, FRotator::ZeroRotator))
			{
				PlayerStarts.Add(Start);
			}
		}
	}

	SpawnVillagers();
	SpawnWingedFoes();

	// Open-world extras: footprints, Effekseer/Jolt effects and rain (-KFWeather=clear disables rain;
	// -KFNoFx / -KFNoPrints / -KFNoWeather / -KFNoGrass switch single systems off for diagnosis).
	if (!FParse::Param(FCommandLine::Get(), TEXT("KFNoPrints")))
	{
		World->SpawnActor<AKronenfallFootprints>(AKronenfallFootprints::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("KFNoFx")))
	{
		World->SpawnActor<AKronenfallEffects>(AKronenfallEffects::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
	}
	if (!FParse::Param(FCommandLine::Get(), TEXT("KFNoWeather")))
	{
		if (AKronenfallWeather* Weather = World->SpawnActor<AKronenfallWeather>(AKronenfallWeather::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator))
		{
			FString WeatherMode;
			const bool bClear = FParse::Value(FCommandLine::Get(), TEXT("KFWeather="), WeatherMode) && WeatherMode.Equals(TEXT("clear"), ESearchCase::IgnoreCase);
			Weather->SetRaining(!bClear);
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("KFNoGrass")))
	{
		for (TActorIterator<class AKronenfallGrassField> It(World); It; ++It)
		{
			It->bEnabled = false;
		}
	}

	// Verification switches (not used in normal play):
	// -KFNPCtTest shows one villager per knight-pack look in front of start 0.
	// -KFWyvernTest runs a scripted melee fight against a held wyvern and logs KF_WYVERN_TEST_RESULT.
	if (FParse::Param(FCommandLine::Get(), TEXT("KFNPCtTest")))
	{
		SpawnVillagerShowcase();
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("KFWyvernTest")))
	{
		StartWyvernTest();
	}

	if (bStillMode)
	{
		// Keep the player at the chosen start for screenshots even if a gamepad/mouse sends drifting input.
		FTimerHandle StillHandle;
		World->GetTimerManager().SetTimer(StillHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (UWorld* W = GetWorld())
			{
				if (APlayerController* PC = W->GetFirstPlayerController())
				{
					PC->SetIgnoreMoveInput(true);
					PC->SetIgnoreLookInput(true);
					// -KFCloseup looks at the knight from the front (weapon/pose inspection).
					FRotator StillRotation = FrozenRotation;
					if (bCloseupMode)
					{
						StillRotation.Yaw += 180.f;
					}
					StillRotation.Yaw += StillYawOffset;
					PC->SetControlRotation(StillRotation);
					if (APawn* P = PC->GetPawn())
					{
						// The camera follows the control rotation, so the closeup only shows the front
						// when the pawn keeps its yaw instead of turning with the camera.
						if (bCloseupMode)
						{
							P->bUseControllerRotationYaw = false;
						}
						if (UCharacterMovementComponent* Move = P->FindComponentByClass<UCharacterMovementComponent>())
						{
							Move->StopMovementImmediately();
						}
					}
				}
			}
		}), 0.2f, true);
	}

	UE_LOG(LogKronenfall, Log, TEXT("Open world '%s' ready: %d player starts, %d villagers, %d winged foes."), *MapName, PlayerStarts.Num(), Villagers.Num(), WingedFoes.Num());
}

void AKronenfallGameMode::SpawnWingedFoes()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority())
	{
		return;
	}

	// Three rare wyverns circle remote crags far away from all villages (metres in map data).
	const FVector2D Spots[] = {
		FVector2D(700.f, 420.f),
		FVector2D(-650.f, 480.f),
		FVector2D(420.f, -680.f)
	};
	const TCHAR* Names[] = {TEXT("WYVERN"), TEXT("GRIMSKAR"), TEXT("STURMFLUG")};

	for (const FVector2D& Spot : Spots)
	{
		const FVector Ground(Spot.X * 100.f, Spot.Y * 100.f, 0.f);
		FHitResult Hit;
		FVector SpawnPos = Ground + FVector(0.f, 0.f, 300.f);
		if (World->LineTraceSingleByChannel(Hit, Ground + FVector(0.f, 0.f, 40000.f), Ground - FVector(0.f, 0.f, 2000.f), ECC_WorldStatic))
		{
			SpawnPos.Z = Hit.ImpactPoint.Z + 300.f;
		}
		const FVector GroundCenter(SpawnPos.X, SpawnPos.Y, SpawnPos.Z - 300.f);

		if (AKronenfallWingedFoe* Foe = World->SpawnActor<AKronenfallWingedFoe>(AKronenfallWingedFoe::StaticClass(), SpawnPos, FRotator::ZeroRotator))
		{
			const int32 Index = WingedFoes.Num();
			Foe->ConfigureFoe(Names[Index % UE_ARRAY_COUNT(Names)], 0.5f, 1300.f, GroundCenter);
			WingedFoes.Add(Foe);
		}
	}
	UE_LOG(LogKronenfall, Log, TEXT("Spawned %d winged foes."), WingedFoes.Num());
}

void AKronenfallGameMode::SpawnVillagers()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const TCHAR* FallbackNames[] = {
		TEXT("ANNA"), TEXT("BERTHOLD"), TEXT("GERTRUD"), TEXT("HEINRICH"), TEXT("IRMGARD"), TEXT("KONRAD"),
		TEXT("LIESEL"), TEXT("OTTO"), TEXT("WALBURGA"), TEXT("FRIEDRICH"), TEXT("MAGDA"), TEXT("LUKAS"),
		TEXT("ELSBETH"), TEXT("DIETRICH"), TEXT("HANNA"), TEXT("JAKOB"), TEXT("KLARA"), TEXT("MATTHIAS")
	};
	int32 NameIndex = 0;

	// NPC marker points are ATargetPoint actors in the map tagged "KronenfallNPC".
	// Optional tags: radius:<cm>, speed:<cm/s>, scale:<f>, minz:<cm>, maxz:<cm>, female, name:<text>.
	for (TActorIterator<ATargetPoint> It(World); It; ++It)
	{
		ATargetPoint* Point = *It;
		if (!Point)
		{
			continue;
		}

		bool bNpcPoint = false;
		bool bFemale = false;
		float Radius = 600.f;
		float Speed = 160.f;
		float Scale = 1.f;
		float MinZ = -155.f;
		float MaxZ = Point->GetActorLocation().Z + 1600.f;
		FString Name;

		for (const FName& TagName : Point->Tags)
		{
			const FString Tag = TagName.ToString();
			if (Tag == TEXT("KronenfallNPC")) { bNpcPoint = true; }
			else if (Tag.StartsWith(TEXT("radius:"))) { Radius = FCString::Atof(*Tag.Mid(7)); }
			else if (Tag.StartsWith(TEXT("speed:"))) { Speed = FCString::Atof(*Tag.Mid(6)); }
			else if (Tag.StartsWith(TEXT("scale:"))) { Scale = FCString::Atof(*Tag.Mid(6)); }
			else if (Tag.StartsWith(TEXT("minz:"))) { MinZ = FCString::Atof(*Tag.Mid(5)); }
			else if (Tag.StartsWith(TEXT("maxz:"))) { MaxZ = FCString::Atof(*Tag.Mid(5)); }
			else if (Tag == TEXT("female")) { bFemale = true; }
			else if (Tag.StartsWith(TEXT("name:"))) { Name = Tag.Mid(5); }
		}

		if (!bNpcPoint)
		{
			continue;
		}

		if (Name.IsEmpty())
		{
			Name = FallbackNames[NameIndex % UE_ARRAY_COUNT(FallbackNames)];
		}
		++NameIndex;

		const FVector SpawnPos = Point->GetActorLocation() + FVector(0.f, 0.f, 92.f * Scale + 4.f);
		const FRotator SpawnRot(0.f, FMath::FRandRange(0.f, 360.f), 0.f);
		if (AKronenfallVillager* Villager = World->SpawnActor<AKronenfallVillager>(AKronenfallVillager::StaticClass(), SpawnPos, SpawnRot))
		{
			Villager->ConfigureVillager(Name, Radius, Speed, bFemale, Scale, MinZ, MaxZ);
			Villagers.Add(Villager);
		}
	}
}

void AKronenfallGameMode::SpawnPlayerStarts()
{
	if (!HasAuthority() || !GetWorld() || PlayerStarts.Num() > 0)
	{
		return;
	}

	for (const FTransform& Transform : SpawnTransforms)
	{
		if (APlayerStart* Start = GetWorld()->SpawnActor<APlayerStart>(APlayerStart::StaticClass(), Transform))
		{
			PlayerStarts.Add(Start);
		}
	}
}

AActor* AKronenfallGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (!HasAuthority())
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}

	if (bOpenWorldMode)
	{
		// StartPlay restarts the first player before BuildOpenWorld runs: use the map starts right away.
		if (PlayerStarts.Num() == 0)
		{
			CollectOpenWorldPlayerStarts();
		}
		if (PlayerStarts.Num() > 0)
		{
			if (ForcedStartIndex >= 0)
			{
				APlayerStart* Forced = PlayerStarts[FMath::Clamp(ForcedStartIndex, 0, PlayerStarts.Num() - 1)].Get();
				FrozenRotation = IsValid(Forced) ? Forced->GetActorRotation() : FRotator::ZeroRotator;
				return Forced;
			}
			const int32 Index = PlayerStartCursor % PlayerStarts.Num();
			++PlayerStartCursor;
			return PlayerStarts[Index].Get();
		}
		return Super::ChoosePlayerStart_Implementation(Player);
	}

	if (PlayerStarts.Num() == 0)
	{
		SpawnPlayerStarts();
	}

	if (PlayerStarts.Num() > 0)
	{
		const int32 Index = PlayerStartCursor % PlayerStarts.Num();
		++PlayerStartCursor;
		return PlayerStarts[Index].Get();
	}

	return Super::ChoosePlayerStart_Implementation(Player);
}

void AKronenfallGameMode::SpawnDummies()
{
	if (!HasAuthority() || !GetWorld())
	{
		return;
	}

	GetWorld()->SpawnActor<AKronenfallTrainingDummy>(AKronenfallTrainingDummy::StaticClass(), FVector(-450.f, -350.f, 93.f), FRotator::ZeroRotator);
	GetWorld()->SpawnActor<AKronenfallTrainingDummy>(AKronenfallTrainingDummy::StaticClass(), FVector(-450.f, 350.f, 93.f), FRotator::ZeroRotator);
}

void AKronenfallGameMode::SpawnBot()
{
	if (!HasAuthority() || !GetWorld() || bCombatTestMode || ActiveBot)
	{
		return;
	}

	ActiveBot = GetWorld()->SpawnActor<AKronenfallBotCharacter>(
		AKronenfallBotCharacter::StaticClass(),
		FVector(750.f, 0.f, 96.f),
		FRotator(0.f, 180.f, 0.f));

	if (ActiveBot)
	{
		ActiveBot->SetDisplayName(TEXT("KI-RITTER"));
		ActiveBot->OnDestroyed.AddDynamic(this, &AKronenfallGameMode::HandleBotDestroyed);
		UE_LOG(LogKronenfall, Log, TEXT("Spawned AI knight %s."), *ActiveBot->GetName());
	}
}

void AKronenfallGameMode::HandleBotDestroyed(AActor* DestroyedActor)
{
	ActiveBot = nullptr;
	if (HasAuthority() && GetWorld())
	{
		GetWorld()->GetTimerManager().SetTimer(BotRespawnTimerHandle, this, &AKronenfallGameMode::RespawnBot, 2.5f, false);
	}
}

void AKronenfallGameMode::RespawnBot()
{
	SpawnBot();
}

void AKronenfallGameMode::SpawnVillagerShowcase()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || PlayerStarts.Num() == 0)
	{
		return;
	}
	APlayerStart* Start = PlayerStarts[0].Get();
	if (!IsValid(Start))
	{
		return;
	}
	const FRotator StartRot(0.f, Start->GetActorRotation().Yaw, 0.f);
	const FVector Forward = StartRot.Vector();
	const FVector Right = FRotationMatrix(StartRot).GetUnitAxis(EAxis::Y);
	// One slot per knight-pack look (model index = slot). The row sits ahead and a little to the
	// right; StillYawOffset turns the still camera to its centre so the knight hides nobody.
	const FString Names[] = {TEXT("BERTHOLD"), TEXT("HEINRICH"), TEXT("KONRAD"), TEXT("OTTO"), TEXT("ANNA"), TEXT("GERTRUD"), TEXT("LIESEL")};
	const bool bFemale[] = {false, false, false, false, true, true, true};
	constexpr float RowForward = 500.f;
	constexpr float RowRight = 110.f;
	constexpr float RowSpacing = 100.f;
	for (int32 i = 0; i < UE_ARRAY_COUNT(bFemale); ++i)
	{
		const FVector Base = Start->GetActorLocation() + Forward * RowForward + Right * (RowRight + (i - 3) * RowSpacing);
		float GroundZ = Base.Z - 92.f;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Base + FVector(0.f, 0.f, 600.f), Base - FVector(0.f, 0.f, 3000.f), ECC_WorldStatic))
		{
			GroundZ = Hit.ImpactPoint.Z;
		}
		const FVector Pos(Base.X, Base.Y, GroundZ + 96.f);
		const FRotator Rot(0.f, (Start->GetActorLocation() - Pos).Rotation().Yaw, 0.f);
		if (AKronenfallVillager* Villager = World->SpawnActor<AKronenfallVillager>(AKronenfallVillager::StaticClass(), Pos, Rot))
		{
			Villager->ConfigureVillager(Names[i], 60.f, 140.f, bFemale[i], 1.f, GroundZ - 300.f, GroundZ + 400.f, i);
			Villagers.Add(Villager);
		}
	}
	StillYawOffset = FMath::RadiansToDegrees(FMath::Atan2(RowRight, RowForward + 320.f));
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->SetControlRotation(FRotator(StartRot.Pitch, StartRot.Yaw + StillYawOffset, 0.f));
	}
}

void AKronenfallGameMode::StartWyvernTest()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || PlayerStarts.Num() == 0)
	{
		return;
	}
	APlayerStart* Start = PlayerStarts[0].Get();
	if (!IsValid(Start))
	{
		return;
	}
	const FRotator StartRot(0.f, Start->GetActorRotation().Yaw, 0.f);
	const FVector Forward = StartRot.Vector();
	const FVector Base = Start->GetActorLocation() + Forward * 1500.f;
	float GroundZ = Base.Z - 90.f;
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, Base + FVector(0.f, 0.f, 600.f), Base - FVector(0.f, 0.f, 5000.f), ECC_WorldStatic))
	{
		GroundZ = Hit.ImpactPoint.Z;
	}
	const FVector GroundCenter(Base.X, Base.Y, GroundZ);
	AKronenfallWingedFoe* Foe = World->SpawnActor<AKronenfallWingedFoe>(AKronenfallWingedFoe::StaticClass(), GroundCenter + FVector(0.f, 0.f, 300.f), FRotator::ZeroRotator);
	if (!Foe)
	{
		return;
	}
	Foe->ConfigureFoe(TEXT("WYVERN"), 0.5f, 700.f, GroundCenter);
	WingedFoes.Add(Foe);
	TestFoe = Foe;
	WyvernTestHits = 0;
	WyvernTestNextAttack = World->GetTimeSeconds() + 5.f;
	// Stage 0: leave the wyvern free so it notices the knight, dives and lands one hit (12 damage).
	// Stage 1: hold it in front of the knight and kill it with light swings.
	WyvernTestStage = 0;
	WyvernTestStageTime = World->GetTimeSeconds();
	WyvernTestStartHealth = -1.f;
	WyvernTestBiteDamage = -1.f;

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		PC->SetControlRotation(StartRot);
	}
	World->GetTimerManager().SetTimer(WyvernTestTimerHandle, this, &AKronenfallGameMode::TickWyvernTest, 0.2f, true);
	UE_LOG(LogKronenfall, Display, TEXT("KF_WYVERN_TEST start foe=%s"), *Foe->GetName());
}

void AKronenfallGameMode::TickWyvernTest()
{
	UWorld* World = GetWorld();
	AKronenfallWingedFoe* Foe = TestFoe.Get();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AKronenfallCharacter* Knight = PC ? Cast<AKronenfallCharacter>(PC->GetPawn()) : nullptr;
	if (!World || !Foe)
	{
		return;
	}
	if (!Knight || Knight->IsDead())
	{
		UE_LOG(LogKronenfall, Display, TEXT("KF_WYVERN_TEST_RESULT FAIL knightMissingOrDead stage=%d swings=%d foeHealth=%.0f"), WyvernTestStage, WyvernTestHits, Foe->GetHealth());
		World->GetTimerManager().ClearTimer(WyvernTestTimerHandle);
		return;
	}
	const float Now = World->GetTimeSeconds();

	if (WyvernTestStage == 0)
	{
		if (WyvernTestStartHealth < 0.f)
		{
			WyvernTestStartHealth = Knight->GetHealth();
		}
		const float Lost = WyvernTestStartHealth - Knight->GetHealth();
		if (Lost >= 11.f)
		{
			WyvernTestBiteDamage = Lost;
			UE_LOG(LogKronenfall, Display, TEXT("KF_WYVERN_TEST bite=OK damage=%.0f aggro=%d"), Lost, Foe->IsAggro() ? 1 : 0);
			Foe->SetHeldForTest(true);
			WyvernTestStage = 1;
			WyvernTestStageTime = Now + 1.2f;
		}
		else if (Now - WyvernTestStageTime > 20.f)
		{
			UE_LOG(LogKronenfall, Display, TEXT("KF_WYVERN_TEST_RESULT FAIL noBite aggro=%d foeHealth=%.0f"), Foe->IsAggro() ? 1 : 0, Foe->GetHealth());
			World->GetTimerManager().ClearTimer(WyvernTestTimerHandle);
		}
		return;
	}

	if (Foe->IsDead())
	{
		UE_LOG(LogKronenfall, Display, TEXT("KF_WYVERN_TEST_RESULT PASS swings=%d foeHealth=%.0f biteDamage=%.0f"), WyvernTestHits, Foe->GetHealth(), WyvernTestBiteDamage);
		World->GetTimerManager().ClearTimer(WyvernTestTimerHandle);
		return;
	}
	if (Now < FMath::Max(WyvernTestNextAttack, WyvernTestStageTime) || Knight->IsAttackingState() || Knight->IsInComboWindow())
	{
		return;
	}

	// Hold the wyvern 2.3 m in front of the knight at chest height, facing him, and swing.
	const FVector Forward = Knight->GetActorForwardVector();
	const FVector Fwd2D = FVector(Forward.X, Forward.Y, 0.f).GetSafeNormal();
	Foe->SetActorLocation(Knight->GetActorLocation() + Fwd2D * 230.f + FVector(0.f, 0.f, 15.f));
	Foe->SetActorRotation((-Fwd2D).Rotation());
	WyvernTestNextAttack = Now + 0.8f;
	Knight->RestoreStamina(100.f);
	const bool bStarted = Knight->ActivateCombatAbilityOnServer(KronenfallTags::Ability_LightAttack);
	++WyvernTestHits;
	UE_LOG(LogKronenfall, Display, TEXT("KF_WYVERN_TEST swing=%d started=%d foeHealth=%.0f"), WyvernTestHits, bStarted ? 1 : 0, Foe->GetHealth());
}
