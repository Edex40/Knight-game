#include "Characters/KronenfallWingedFoe.h"
#include "Characters/KronenfallCharacter.h"
#include "Combat/KronenfallCombatTypes.h"
#include "Kronenfall.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"

namespace
{
	constexpr float FoeAggroRange = 3600.f;
	constexpr float FoeLoseRange = 7500.f;
	constexpr float FoeAttackDamage = 12.f;
	constexpr float FoeAttackHitTime = 0.55f;
	constexpr float FoeAttackDuration = 1.25f;
	constexpr float FoeAttackRange = 900.f;
	constexpr float FoeAttackCooldown = 2.6f;
}

AKronenfallWingedFoe::AKronenfallWingedFoe()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetCanBeDamaged(false);
	SetNetCullDistanceSquared(FMath::Square(24000.f));

	GetCapsuleComponent()->InitCapsuleSize(85.f, 70.f);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->DefaultLandMovementMode = MOVE_Flying;
	Move->bRunPhysicsWithNoController = true;
	Move->MaxFlySpeed = 480.f;
	Move->MaxAcceleration = 1400.f;
	// Velocity is steered directly in Tick, so no braking or acceleration is wanted from the movement component.
	Move->BrakingDecelerationFlying = 0.f;
	Move->bOrientRotationToMovement = false;
	Move->bUseControllerDesiredRotation = false;

	USkeletalMesh* WyvernMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Wyvern/wyvern/SkeletalMeshes/wyvern.wyvern"));
	if (WyvernMesh)
	{
		GetMesh()->SetSkeletalMeshAsset(WyvernMesh);
	}
	// Imported glTF character: faces -Y, so yaw +90 faces +X. Half scale gives a ~4.4 m wingspan.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -100.f), FRotator(0.f, 90.f, 0.f));
	GetMesh()->SetRelativeScale3D(FVector(0.5f));
	GetMesh()->SetCollisionProfileName(TEXT("NoCollision"));
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	AnimIdle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Wyvern/wyvern/SkeletalMeshes/wyvernIdle.wyvernIdle"));
	AnimFly = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Wyvern/wyvern/SkeletalMeshes/wyvernFly.wyvernFly"));
	AnimAttack = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Wyvern/wyvern/SkeletalMeshes/wyvernAttack.wyvernAttack"));
	AnimRoar = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Wyvern/wyvern/SkeletalMeshes/wyvernRoar.wyvernRoar"));

	DisplayName = TEXT("WYVERN");
}

void AKronenfallWingedFoe::BeginPlay()
{
	Super::BeginPlay();
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->SetMovementMode(MOVE_Flying);
	}
	SetupSingleNodeAnim();
	ApplyVisual(VisualState);
}

void AKronenfallWingedFoe::SetupSingleNodeAnim()
{
	USkeletalMeshComponent* M = GetMesh();
	if (!M)
	{
		return;
	}
	M->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	M->SetAnimInstanceClass(UAnimSingleNodeInstance::StaticClass());
	if (!Cast<UAnimSingleNodeInstance>(M->GetAnimInstance()))
	{
		M->InitAnim(true);
	}
}

void AKronenfallWingedFoe::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AKronenfallWingedFoe, DisplayName);
	DOREPLIFETIME(AKronenfallWingedFoe, Health);
	DOREPLIFETIME(AKronenfallWingedFoe, MaxHealth);
	DOREPLIFETIME(AKronenfallWingedFoe, VisualState);
	DOREPLIFETIME(AKronenfallWingedFoe, bDead);
}

void AKronenfallWingedFoe::OnRep_Visual()
{
	ApplyVisual(VisualState);
}

void AKronenfallWingedFoe::ApplyVisual(uint8 InState)
{
	UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(GetMesh() ? GetMesh()->GetAnimInstance() : nullptr);
	if (!SingleNode)
	{
		return;
	}

	UAnimSequence* Seq = AnimFly;
	bool bLoop = true;
	float Rate = 1.25f;
	switch (InState)
	{
	case 0: Seq = AnimIdle; bLoop = true; Rate = 1.f; break;
	case 1: Seq = AnimFly; bLoop = true; Rate = 1.25f; break;
	case 2: Seq = AnimAttack; bLoop = false; Rate = 1.f; break;
	case 3: Seq = AnimRoar; bLoop = false; Rate = 1.6f; break;
	case 4:
		SingleNode->SetPlaying(false);
		return;
	default: break;
	}
	if (!Seq)
	{
		return;
	}
	SingleNode->SetAnimationAsset(Seq, bLoop, Rate);
	SingleNode->SetPosition(0.f, false);
	SingleNode->SetPlaying(true);
}

void AKronenfallWingedFoe::SetVisual(uint8 InState)
{
	VisualState = InState;
	ApplyVisual(InState);
}

void AKronenfallWingedFoe::ConfigureFoe(const FString& InName, float InBodyScale, float InHomeRadius, const FVector& InGroundCenter)
{
	DisplayName = InName;
	HomeRadius = FMath::Clamp(InHomeRadius, 400.f, 2600.f);
	HomeCenter = InGroundCenter;
	OrbitAngle = FMath::FRandRange(0.f, 2.f * PI);
	OrbitDir = FMath::RandBool() ? 1.f : -1.f;
	if (GetMesh() && InBodyScale > 0.f)
	{
		GetMesh()->SetRelativeScale3D(FVector(InBodyScale));
	}
	SetActorLocation(HomeCenter + FVector(0.f, 0.f, 540.f));
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->Velocity = FVector::ZeroVector;
	}
}

void AKronenfallWingedFoe::PickTarget()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	AKronenfallCharacter* Best = nullptr;
	float BestDistSq = FMath::Square(FoeAggroRange);
	const FVector Loc = GetActorLocation();
	for (TActorIterator<AKronenfallCharacter> It(World); It; ++It)
	{
		AKronenfallCharacter* Candidate = *It;
		if (!Candidate || Candidate->IsDead())
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(Candidate->GetActorLocation(), Loc);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Candidate;
		}
	}
	if (Best)
	{
		Target = Best;
	}
}

void AKronenfallWingedFoe::StartAttack()
{
	State = 3;
	StateElapsed = 0.f;
	bHitDone = false;
	SetVisual(2);
}

void AKronenfallWingedFoe::ReceiveHit(AKronenfallCharacter* Attacker, float Damage, const FVector& HitLocation, const FVector& Forward)
{
	if (!HasAuthority() || bDead || Damage <= 0.f)
	{
		return;
	}

	Health = FMath::Max(0.f, Health - Damage);
	if (Attacker)
	{
		Attacker->ShowOwnerMessage(FString::Printf(TEXT("TREFFER -%d"), FMath::RoundToInt(Damage)), FLinearColor(1.f, 0.85f, 0.35f), 0.8f);
		Target = Attacker;
		if (State == 0)
		{
			// Hit while patrolling: chase the attacker and switch to the fly clip.
			State = 1;
			StateElapsed = 0.f;
			bRoared = false;
			SetVisual(1);
		}
	}
	if (!Forward.IsNearlyZero())
	{
		AddActorWorldOffset(Forward.GetSafeNormal2D() * FMath::Clamp(Damage * 1.2f, 4.f, 28.f), true);
	}

	if (Health <= 0.f)
	{
		Die(Attacker);
	}
}

void AKronenfallWingedFoe::Die(AKronenfallCharacter* Attacker)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	Health = 0.f;
	State = 4;
	StateElapsed = 0.f;
	DeathElapsed = 0.f;
	SetVisual(4);

	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->DisableMovement();
	}
	if (Attacker)
	{
		Attacker->ShowOwnerMessage(TEXT("WYVERN BESIEGT"), FLinearColor(1.f, 0.8f, 0.3f), 2.2f);
	}
	SetLifeSpan(6.f);
	UE_LOG(LogKronenfall, Log, TEXT("Winged foe '%s' defeated."), *GetName());
}

void AKronenfallWingedFoe::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!World || !Move)
	{
		return;
	}

	// Clients only tumble the body after a replicated death; everything else is server driven.
	if (!HasAuthority())
	{
		if (bDead)
		{
			DeathElapsed += DeltaSeconds;
			if (DeathElapsed < 2.4f)
			{
				if (USkeletalMeshComponent* M = GetMesh())
				{
					M->AddLocalRotation(FRotator(0.f, 140.f * DeltaSeconds, 0.f));
				}
			}
		}
		return;
	}

	AttackCooldown = FMath::Max(0.f, AttackCooldown - DeltaSeconds);
	TargetSearchCooldown -= DeltaSeconds;
	StateElapsed += DeltaSeconds;
	BobTime += DeltaSeconds;

	if (bDead)
	{
		DeathElapsed += DeltaSeconds;
		if (DeathElapsed < 2.4f)
		{
			AddActorWorldOffset(FVector(0.f, 0.f, -330.f * DeltaSeconds), false);
		}
		return;
	}

	if (bHeldForTest)
	{
		// Automated fight test: stay where the test placed the wyvern.
		Move->Velocity = FVector::ZeroVector;
		return;
	}

	const FVector Loc = GetActorLocation();

	if (!Target.IsValid() || Target->IsDead())
	{
		Target = nullptr;
	}
	if (TargetSearchCooldown <= 0.f)
	{
		TargetSearchCooldown = 0.35f;
		PickTarget();
	}

	FVector Anchor = Loc;

	if (State == 0)
	{
		// Patrol: wide ring around the home crag with a slow height bob.
		OrbitAngle += OrbitSpeed * OrbitDir * DeltaSeconds;
		const FVector Ring = HomeCenter + FVector(FMath::Cos(OrbitAngle), FMath::Sin(OrbitAngle), 0.f) * HomeRadius;
		Anchor = Ring + FVector(0.f, 0.f, 540.f + FMath::Sin(BobTime * 0.9f) * 45.f);
		if (Target.IsValid())
		{
			State = 1;
			StateElapsed = 0.f;
			bRoared = false;
			SetVisual(1);
		}
	}
	else
	{
		AKronenfallCharacter* T = Target.Get();
		if (!T || T->IsDead() || FVector::Dist(T->GetActorLocation(), Loc) > FoeLoseRange)
		{
			State = 0;
			StateElapsed = 0.f;
			Target = nullptr;
			SetVisual(0);
		}
		else
		{
			const FVector TLoc = T->GetActorLocation();
			OrbitAngle += 0.5f * DeltaSeconds;
			const FVector Around = TLoc + FVector(FMath::Cos(OrbitAngle + PI), FMath::Sin(OrbitAngle + PI), 0.f) * 470.f;

			if (State == 1)
			{
				Anchor = Around + FVector(0.f, 0.f, 430.f + FMath::Sin(BobTime * 1.2f) * 35.f);
				if (!bRoared && FVector::Dist2D(TLoc, Loc) < 2600.f)
				{
					bRoared = true;
					State = 2;
					StateElapsed = 0.f;
					SetVisual(3);
				}
				else if (AttackCooldown <= 0.f && FVector::Dist2D(TLoc, Loc) < FoeAttackRange && (Loc.Z - TLoc.Z) < 560.f)
				{
					StartAttack();
				}
			}
			else if (State == 2)
			{
				Anchor = Around + FVector(0.f, 0.f, 440.f);
				if (StateElapsed >= 1.5f)
				{
					State = 1;
					StateElapsed = 0.f;
					SetVisual(1);
				}
			}
			else if (State == 3)
			{
				// Dive at the knight, pass low enough to be struck, then climb back to the hover ring.
				const FVector ToTarget = (TLoc - Loc).GetSafeNormal2D();
				Anchor = TLoc - ToTarget * 70.f + FVector(0.f, 0.f, 95.f);
				if (!ToTarget.IsNearlyZero())
				{
					SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, ToTarget.Rotation().Yaw, 0.f), DeltaSeconds, 6.f));
				}
				if (!bHitDone && StateElapsed >= FoeAttackHitTime)
				{
					bHitDone = true;
					if (FVector::Dist2D(TLoc, Loc) < 430.f && FMath::Abs(Loc.Z - TLoc.Z) < 330.f)
					{
						const EKronenfallHitResult Result = T->ReceiveCharacterHit(
							nullptr, FoeAttackDamage, 0.f, TLoc + FVector(0.f, 0.f, 20.f), ToTarget * 260.f + FVector(0.f, 0.f, 45.f), false);
						if (Result == EKronenfallHitResult::Damage)
						{
							T->ShowOwnerMessage(TEXT("WYVERN -12"), FLinearColor(1.f, 0.45f, 0.15f), 0.9f);
						}
					}
				}
				if (StateElapsed >= FoeAttackDuration)
				{
					AttackCooldown = FoeAttackCooldown;
					State = 1;
					StateElapsed = 0.f;
					SetVisual(1);
				}
			}
		}
	}

	// Dive attacks accelerate harder than the cruise flight so the wyvern reaches the knight in time.
	const bool bDiving = State == 3;
	const float FlySpeed = bDiving ? Move->MaxFlySpeed * 1.9f : Move->MaxFlySpeed;
	const FVector Delta = Anchor - Loc;
	const float Dist = Delta.Size();
	const FVector DesiredVel = Dist > 1.f ? (Delta / Dist) * FMath::Clamp(Dist / 140.f, 0.f, 1.f) * FlySpeed : FVector::ZeroVector;
	Move->Velocity = FMath::VInterpTo(Move->Velocity, DesiredVel, DeltaSeconds, bDiving ? 8.f : 2.4f);

	if (!bDiving)
	{
		const FVector Planar = Move->Velocity;
		if (Planar.Size2D() > 80.f)
		{
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, Planar.Rotation().Yaw, 0.f), DeltaSeconds, 3.f));
		}
	}
}
