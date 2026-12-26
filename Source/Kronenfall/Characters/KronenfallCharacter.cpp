#include "Characters/KronenfallCharacter.h"
#include "AbilitySystem/KronenfallAttributeSet.h"
#include "AbilitySystem/KronenfallDefenseAbilities.h"
#include "AbilitySystem/KronenfallGameplayEffects.h"
#include "AbilitySystem/KronenfallMeleeAttackAbility.h"
#include "KronenfallGameplayTags.h"
#include "KronenfallPlayerController.h"
#include "Kronenfall.h"
#include "World/KronenfallWorldData.h"
#include "World/KronenfallFootprints.h"
#include "World/KronenfallEffects.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	FORCEINLINE uint8 Flag(EKronenfallCombatFlags InFlag)
	{
		return static_cast<uint8>(InFlag);
	}

	// Shield mounting on the Dark Fantasy Knight rig (cm in the hand frame).
	constexpr float KFShieldScale = 0.60f;
	constexpr float KFShieldUp = 8.0f;       // shield centre offset towards the elbow
	constexpr float KFShieldOut = 5.0f;      // shield centre offset off the forearm

	// Builds a rotation whose Y axis is YAxis and Z axis is ZAxis (both normalised, near orthogonal).
	FQuat MakeYZRotation(const FVector& YAxis, const FVector& ZAxis)
	{
		const FVector Y = YAxis.GetSafeNormal();
		const FVector Z = (ZAxis - Y * FVector::DotProduct(ZAxis, Y)).GetSafeNormal();
		return FRotationMatrix::MakeFromYZ(Y, Z).ToQuat();
	}

	// Palm position, forearm axis (wrist to elbow) and back-of-hand normal from the left finger bones.
	bool ComputeLeftArmFrame(const USkeletalMeshComponent* Mesh, FVector& OutPalm, FVector& OutToElbow, FVector& OutBackOfHand)
	{
		static const FName ForeArm(TEXT("lowerarm_l"));
		static const FName Hand(TEXT("hand_l"));
		static const FName Idx(TEXT("index_01_l"));
		static const FName Mid(TEXT("middle_02_l"));
		static const FName Pnk(TEXT("pinky_01_l"));
		if (!Mesh || Mesh->GetBoneIndex(ForeArm) == INDEX_NONE || Mesh->GetBoneIndex(Hand) == INDEX_NONE
			|| Mesh->GetBoneIndex(Idx) == INDEX_NONE || Mesh->GetBoneIndex(Mid) == INDEX_NONE || Mesh->GetBoneIndex(Pnk) == INDEX_NONE)
		{
			return false;
		}
		const FVector Wrist = Mesh->GetSocketLocation(Hand);
		const FVector Elbow = Mesh->GetSocketLocation(ForeArm);
		const FVector Finger = (Mesh->GetSocketLocation(Mid) - Wrist).GetSafeNormal();
		const FVector Across = (Mesh->GetSocketLocation(Idx) - Mesh->GetSocketLocation(Pnk)).GetSafeNormal();
		const FVector ToElbow = (Elbow - Wrist).GetSafeNormal();
		if (Finger.IsNearlyZero() || Across.IsNearlyZero() || ToElbow.IsNearlyZero())
		{
			return false;
		}
		// Left hand: the palm normal is Across x Finger, so Finger x Across points out of the back of the hand.
		OutPalm = Wrist + Finger * 8.0f;
		OutToElbow = ToElbow;
		OutBackOfHand = FVector::CrossProduct(Finger, Across).GetSafeNormal();
		return true;
	}
}

AKronenfallCharacter::AKronenfallCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	DisplayName = TEXT("RITTER");

	GetCapsuleComponent()->InitCapsuleSize(40.f, 92.f);

	// Camera-facing third-person combat: the character turns with the controller yaw.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->bUseControllerDesiredRotation = false;
	Move->MaxWalkSpeed = 520.f;
	Move->MaxAcceleration = 2400.f;
	Move->BrakingDecelerationWalking = 1800.f;
	// Apex of ~184 cm: enough to jump onto the 140 cm cover blocks in the arena.
	Move->JumpZVelocity = 600.f;
	Move->AirControl = 0.3f;
	Move->GravityScale = 1.f;
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(46.f);
	// Crawling (C): the capsule shrinks to knee height and the character moves slowly.
	Move->NavAgentProps.bCanCrouch = true;
	Move->SetCrouchedHalfHeight(48.f);
	Move->MaxWalkSpeedCrouched = 125.f;
	Move->bCanWalkOffLedgesWhenCrouching = true;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 460.f;
	CameraBoom->SocketOffset = FVector(0.f, 45.f, 65.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->bEnableCameraRotationLag = true;
	CameraBoom->CameraLagSpeed = 14.f;
	CameraBoom->CameraRotationLagSpeed = 20.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	FollowCamera->FieldOfView = 92.f;

	// Hero mesh: "Dark Fantasy Knight" by Bento Pack. Plays its own clips through a single node
	// animation instance; the engine Mannequin Anim Blueprints stay unused here.
	ConstructorHelpers::FObjectFinder<USkeletalMesh> KnightMeshFinder(TEXT("/Game/Characters/DarkKnight/Character/SK_Knight.SK_Knight"));
	ConstructorHelpers::FObjectFinder<USkeletalMesh> SwordMeshFinder(TEXT("/Game/Characters/DarkKnight/Weapons/SK_Knight_Longsword.SK_Knight_Longsword"));

	if (KnightMeshFinder.Succeeded())
	{
		GetMesh()->SetSkeletalMeshAsset(KnightMeshFinder.Object);
	}

	// All clips are root-motion clips imported with the root locked to the first frame (in place).
	{
		const TCHAR* AnimDir = TEXT("/Game/Characters/DarkKnight/Animations/");
		auto LoadClip = [AnimDir](const TCHAR* Clip) -> UAnimSequence*
		{
			const FString Name = FString(TEXT("A_Knight_")) + Clip;
			ConstructorHelpers::FObjectFinder<UAnimSequence> Finder(*FString::Printf(TEXT("%s%s.%s"), AnimDir, *Name, *Name));
			return Finder.Object;
		};
		KnightIdle = LoadClip(TEXT("km_idle_combat"));
		KnightWalk = LoadClip(TEXT("walk_inplace"));
		KnightRun = LoadClip(TEXT("run_inplace"));
		KnightGuard = LoadClip(TEXT("km_guard_high_idle"));
		KnightBlock = LoadClip(TEXT("km_block"));
		KnightParry = LoadClip(TEXT("km_parry_riposte_sword"));
		KnightDodge = LoadClip(TEXT("km_dodge_back_inplace"));
		KnightHitLight = LoadClip(TEXT("hit_to_stomach"));
		KnightHitHeavy = LoadClip(TEXT("km_hit_front"));
		KnightKick = LoadClip(TEXT("front_kick_02"));
		KnightHeavyAttack = LoadClip(TEXT("km_attack_overhead"));
		KnightCombo.Add(LoadClip(TEXT("km_attack_slash")));
		KnightCombo.Add(LoadClip(TEXT("km_attack_thrust")));
		KnightCombo.Add(LoadClip(TEXT("km_spin_slash")));
	}

	// The FBX character faces +Y (the toes point along +Y), so yaw -90 makes it face the actor forward (+X).
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetCollisionProfileName(TEXT("CharacterMesh"));
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	// Longsword: skinned mesh on the body skeleton. It copies the body pose, so weapon_r carries it in every clip.
	SwordMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("SwordMesh"));
	SwordMesh->SetupAttachment(GetMesh());
	SwordMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SwordMesh->SetGenerateOverlapEvents(false);
	SwordMesh->SetSkeletalMeshAsset(SwordMeshFinder.Object);
	SwordMesh->bUseAttachParentBound = true;

	// Kite shield (Poly Haven, CC0) is strapped to the left forearm in BeginPlay.
	ConstructorHelpers::FObjectFinder<UStaticMesh> ShieldBodyFinder(TEXT("/Game/Props/KiteShield/kite_shield_body1.kite_shield_body1"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> ShieldTrimFinder(TEXT("/Game/Props/KiteShield/kite_shield_metal_trim.kite_shield_metal_trim"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> ShieldClampsFinder(TEXT("/Game/Props/KiteShield/kite_shield_clamps_and_bolts.kite_shield_clamps_and_bolts"));

	GuardShield = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GuardShield"));
	GuardShield->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GuardShield->SetGenerateOverlapEvents(false);
	GuardShield->SetStaticMesh(ShieldBodyFinder.Object);

	ShieldTrim = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldTrim"));
	ShieldTrim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldTrim->SetGenerateOverlapEvents(false);
	ShieldTrim->SetStaticMesh(ShieldTrimFinder.Object);

	ShieldClamps = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShieldClamps"));
	ShieldClamps->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShieldClamps->SetGenerateOverlapEvents(false);
	ShieldClamps->SetStaticMesh(ShieldClampsFinder.Object);

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	AbilitySystem->SetIsReplicated(true);
	AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	Attributes = CreateDefaultSubobject<UKronenfallAttributeSet>(TEXT("Attributes"));
}

UAbilitySystemComponent* AKronenfallCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AKronenfallCharacter::InitializeAbilitySystem()
{
	if (!AbilitySystem || !Attributes)
	{
		return;
	}

	if (!AbilitySystem->GetSpawnedAttributes().Contains(Attributes))
	{
		AbilitySystem->AddSpawnedAttribute(Attributes);
	}

	AbilitySystem->InitAbilityActorInfo(this, this);

	if (bAbilitySystemInitialized)
	{
		return;
	}
	bAbilitySystemInitialized = true;

	if (!HasAuthority())
	{
		return;
	}

	AbilitySystem->GetGameplayAttributeValueChangeDelegate(UKronenfallAttributeSet::GetHealthAttribute())
		.AddUObject(this, &AKronenfallCharacter::OnHealthAttributeChanged);
	AbilitySystem->GetGameplayAttributeValueChangeDelegate(UKronenfallAttributeSet::GetMaxHealthAttribute())
		.AddUObject(this, &AKronenfallCharacter::OnMaxHealthAttributeChanged);
	AbilitySystem->GetGameplayAttributeValueChangeDelegate(UKronenfallAttributeSet::GetStaminaAttribute())
		.AddUObject(this, &AKronenfallCharacter::OnStaminaAttributeChanged);

	if (!bAbilitiesGranted)
	{
		bAbilitiesGranted = true;
		AbilitySystem->GiveAbility(FGameplayAbilitySpec(UKronenfallLightAttackAbility::StaticClass(), 1, INDEX_NONE));
		AbilitySystem->GiveAbility(FGameplayAbilitySpec(UKronenfallHeavyAttackAbility::StaticClass(), 1, INDEX_NONE));
		AbilitySystem->GiveAbility(FGameplayAbilitySpec(UKronenfallKickAbility::StaticClass(), 1, INDEX_NONE));
		AbilitySystem->GiveAbility(FGameplayAbilitySpec(UKronenfallBlockAbility::StaticClass(), 1, INDEX_NONE));
		AbilitySystem->GiveAbility(FGameplayAbilitySpec(UKronenfallDodgeAbility::StaticClass(), 1, INDEX_NONE));
	}

	ReplicatedHealth = GetHealth();
	ReplicatedMaxHealth = GetMaxHealth();
	ReplicatedStamina = GetStamina();
	RefreshReplicatedFlags();
	RefreshVisualState();
}

void AKronenfallCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitializeAbilitySystem();
}

void AKronenfallCharacter::BeginPlay()
{
	Super::BeginPlay();
	InitializeAbilitySystem();
	WorldData = AKronenfallWorldData::Find(GetWorld());
	SetupKnightVisuals();
	RefreshVisualState();

	// Screenshot helper: -KFCloseup shortens the camera boom (the GameMode turns the view to the front).
	if (FParse::Param(FCommandLine::Get(), TEXT("KFCloseup")) && CameraBoom)
	{
		CameraBoom->TargetArmLength = 430.f;
		CameraBoom->SocketOffset = FVector(0.f, 0.f, 30.f);
	}

	// Screenshot helper: -KFPose=<light0|light1|light2|heavy|kick|dodge|parry|hit|stagger|block> [-KFHold=<s>]
	// plays one combat action 3 s after spawn and freezes the clip -KFHold seconds later (default 0.30 s).
	if (FParse::Param(FCommandLine::Get(), TEXT("KFStill")))
	{
		FString PoseName;
		if (FParse::Value(FCommandLine::Get(), TEXT("KFPose="), PoseName))
		{
			EKronenfallCombatAction PoseAction = EKronenfallCombatAction::None;
			uint8 PoseStep = 0;
			bool bPoseBlock = false;
			if (PoseName == TEXT("light0")) { PoseAction = EKronenfallCombatAction::Light; PoseStep = 0; }
			else if (PoseName == TEXT("light1")) { PoseAction = EKronenfallCombatAction::Light; PoseStep = 1; }
			else if (PoseName == TEXT("light2")) { PoseAction = EKronenfallCombatAction::Light; PoseStep = 2; }
			else if (PoseName == TEXT("heavy")) { PoseAction = EKronenfallCombatAction::Heavy; }
			else if (PoseName == TEXT("kick")) { PoseAction = EKronenfallCombatAction::Kick; }
			else if (PoseName == TEXT("dodge")) { PoseAction = EKronenfallCombatAction::Dodge; }
			else if (PoseName == TEXT("parry")) { PoseAction = EKronenfallCombatAction::Parry; }
			else if (PoseName == TEXT("hit")) { PoseAction = EKronenfallCombatAction::Hit; PoseStep = 0; }
			else if (PoseName == TEXT("stagger")) { PoseAction = EKronenfallCombatAction::Hit; PoseStep = 1; }
			else if (PoseName == TEXT("block")) { bPoseBlock = true; }
			const bool bLoopPose = PoseName == TEXT("idle") || PoseName == TEXT("walk") || PoseName == TEXT("run") || PoseName == TEXT("guard")
				|| PoseName == TEXT("swim") || PoseName == TEXT("climb") || PoseName == TEXT("crawl");
			if (PoseAction != EKronenfallCombatAction::None || bPoseBlock || bLoopPose)
			{
				float Hold = 0.30f;
				FParse::Value(FCommandLine::Get(), TEXT("KFHold="), Hold);
				FTimerHandle PoseTrigger;
				FTimerHandle PoseFreeze;
				GetWorld()->GetTimerManager().SetTimer(PoseTrigger, FTimerDelegate::CreateWeakLambda(this, [this, PoseAction, PoseStep, bPoseBlock, bLoopPose, PoseName]()
				{
					if (bPoseBlock) SetBlockingOnServer(true);
					else if (bLoopPose)
					{
						// Loop states of the self-authored clips, played long enough to freeze mid-cycle.
						UAnimSequence* Clip = nullptr;
						if (PoseName == TEXT("idle")) Clip = KnightIdle;
						else if (PoseName == TEXT("walk")) Clip = KnightWalk;
						else if (PoseName == TEXT("run")) Clip = KnightRun;
						else if (PoseName == TEXT("guard")) Clip = KnightGuard;
						else if (PoseName == TEXT("swim")) Clip = KnightSwim;
						else if (PoseName == TEXT("climb")) Clip = KnightClimb;
						else if (PoseName == TEXT("crawl")) { Crouch(); Clip = KnightCrawl; }
						if (Clip) PlayKnightClip(Clip, 0.f, 1.f, 4.f);
					}
					else PlayCombatAction(PoseAction, PoseStep);
				}), 3.0f, false);
				GetWorld()->GetTimerManager().SetTimer(PoseFreeze, FTimerDelegate::CreateWeakLambda(this, [this, PoseName]()
				{
					if (UAnimSingleNodeInstance* Node = Cast<UAnimSingleNodeInstance>(GetMesh() ? GetMesh()->GetAnimInstance() : nullptr))
					{
						Node->SetPlaying(false);
					}
					// Hold the frozen frame instead of falling back to the idle clip.
					KnightActionEndTime = GetWorld()->GetTimeSeconds() + 600.f;
					const FString ShotPath = FPaths::ProjectSavedDir() / TEXT("Shots") / (TEXT("pose_") + PoseName + TEXT(".png"));
					FTimerHandle ShotHandle;
					GetWorld()->GetTimerManager().SetTimer(ShotHandle, FTimerDelegate::CreateWeakLambda(this, [ShotPath]()
					{
						FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
					}), 0.25f, false);
				}), 3.0f + FMath::Max(0.05f, Hold), false);
			}
		}
	}

	// Footprint check: -KFAutoWalk=<seconds> walks forward (see Tick), turns the view back to the trail
	// and writes Saved/Shots/prints.png.
	float AutoWalkSeconds = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("KFAutoWalk="), AutoWalkSeconds) && AutoWalkSeconds > 0.1f)
	{
		FTimerHandle WalkStart;
		GetWorld()->GetTimerManager().SetTimer(WalkStart, FTimerDelegate::CreateWeakLambda(this, [this, AutoWalkSeconds]()
		{
			AutoWalkRemaining = AutoWalkSeconds;
			AutoWalkLogTimer = 0.f;
			FTimerHandle WalkStop;
			GetWorld()->GetTimerManager().SetTimer(WalkStop, FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				AutoWalkRemaining = 0.f;
				UCharacterMovementComponent* AutoMove = GetCharacterMovement();
				UE_LOG(LogKronenfall, Log, TEXT("AutoWalk: done pos=%s speed=%.0f grounded=%d"), *GetActorLocation().ToString(), GetVelocity().Size2D(), AutoMove && AutoMove->IsMovingOnGround() ? 1 : 0);
				if (APlayerController* PC = Cast<APlayerController>(GetController()))
				{
					FRotator R = PC->GetControlRotation();
					R.Yaw += 165.f;
					R.Pitch = -22.f;
					PC->SetControlRotation(R);
				}
				FTimerHandle ShotHandle;
				GetWorld()->GetTimerManager().SetTimer(ShotHandle, FTimerDelegate::CreateWeakLambda(this, [this]()
				{
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Shots") / TEXT("prints.png"), false, false);
				}), 1.2f, false);
			}), AutoWalkSeconds + 0.15f, false);
		}), 3.0f, false);
	}
}

void AKronenfallCharacter::SetupKnightVisuals()
{
	USkeletalMeshComponent* M = GetMesh();
	if (!M)
	{
		return;
	}

	// Character animations: the Dark Fantasy Knight pack clips loaded in the constructor (Idle, Walk, Run,
	// Guard, Block, Parry, Dodge, Hit, Kick, Heavy, combo).
	// The knight mesh uses a single node animation instance instead of a Mannequin Anim Blueprint.
	M->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	M->SetAnimInstanceClass(UAnimSingleNodeInstance::StaticClass());
	if (!Cast<UAnimSingleNodeInstance>(M->GetAnimInstance()))
	{
		M->InitAnim(true);
	}
	if (UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(M->GetAnimInstance()))
	{
		if (KnightIdle)
		{
			SingleNode->SetAnimationAsset(KnightIdle, true, 1.f);
			SingleNode->SetPlaying(true);
		}
	}
	if (SwordMesh)
	{
		SwordMesh->SetLeaderPoseComponent(M, true);
		SwordMesh->SetVisibility(true);
	}
	KnightAnimState = 1;
	AttachKnightEquipment();
}

void AKronenfallCharacter::AttachKnightEquipment()
{
	USkeletalMeshComponent* M = GetMesh();
	if (!M)
	{
		return;
	}

	// Shield: strapped to the left forearm, long axis up the arm, face out of the back of the hand.
	FName HandL(TEXT("hand_l"));
	FVector PalmL, ToElbow, BackOfHand;
	if (GuardShield && M->GetBoneIndex(HandL) != INDEX_NONE)
	{
		const FTransform HandT = M->GetSocketTransform(HandL, RTS_World);
		// The FBX armature gives the bones a uniform scale (S), so bone-space offsets and the
		// relative scale have to be divided by S to get the wanted world size.
		const float BoneScale = FMath::Max(1e-4f, HandT.GetScale3D().X);
		FQuat RelRot = FQuat::Identity;
		FVector RelPos = FVector(6.f, 0.f, 0.f) / BoneScale;
		if (ComputeLeftArmFrame(M, PalmL, ToElbow, BackOfHand))
		{
			RelRot = HandT.GetRotation().Inverse() * MakeYZRotation(BackOfHand, ToElbow);
			const FVector Center = PalmL + ToElbow * KFShieldUp + BackOfHand * KFShieldOut;
			RelPos = HandT.GetRotation().Inverse().RotateVector(Center - HandT.GetLocation()) / BoneScale;
		}
		UStaticMeshComponent* Parts[] = {GuardShield, ShieldTrim, ShieldClamps};
		for (UStaticMeshComponent* Part : Parts)
		{
			if (Part)
			{
				Part->AttachToComponent(M, FAttachmentTransformRules::KeepRelativeTransform, HandL);
				Part->SetRelativeLocationAndRotation(RelPos, RelRot);
				Part->SetRelativeScale3D(FVector(KFShieldScale / BoneScale));
			}
		}
	}
}

void AKronenfallCharacter::UpdateKnightVisual(float DeltaSeconds)
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(GetMesh() ? GetMesh()->GetAnimInstance() : nullptr);
	if (!SingleNode || !KnightIdle || IsDead())
	{
		return;
	}

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (Now < KnightActionEndTime)
	{
		return;
	}

	uint8 Desired = 1;
	float Rate = 1.f;
	UAnimSequence* Seq = KnightIdle;
	const float Speed = GetVelocity().Size2D();
	const bool bCrouched = GetCharacterMovement() && GetCharacterMovement()->IsCrouching();
	if (bSwimming && KnightSwim && bCustomClips)
	{
		Desired = 6;
		Seq = KnightSwim;
		Rate = FMath::Clamp(Speed / 115.f, 0.55f, 1.7f);
	}
	else if (bCrouched && KnightCrawl && bCustomClips)
	{
		Desired = 7;
		Seq = KnightCrawl;
		Rate = FMath::Clamp(Speed / 70.f, 0.25f, 1.45f);
	}
	else if (IsBlocking())
	{
		Desired = 4;
		Seq = KnightGuard;
		Rate = 1.f;
	}
	else if (Speed > (bCustomClips ? 285.f : 300.f))
	{
		Desired = 3;
		Seq = KnightRun ? KnightRun : KnightIdle;
		Rate = bCustomClips ? FMath::Clamp(Speed / 420.f, 0.75f, 2.0f) : FMath::Clamp(Speed / 240.f, 0.8f, 2.4f);
	}
	else if (Speed > 28.f)
	{
		Desired = 2;
		Seq = KnightWalk ? KnightWalk : KnightIdle;
		Rate = FMath::Clamp(Speed / 95.f, 0.8f, 2.2f);
	}

	if (!Seq)
	{
		return;
	}
	if (KnightAnimState != Desired)
	{
		KnightAnimState = Desired;
		SingleNode->SetAnimationAsset(Seq, true, Rate);
		SingleNode->SetPosition(0.f, false);
		SingleNode->SetPlaying(true);
	}
	else if (Desired == 2 || Desired == 3 || Desired == 6 || Desired == 7)
	{
		SingleNode->SetPlayRate(Rate);
	}
}

void AKronenfallCharacter::PlayKnightClip(UAnimSequence* Clip, float StartTime, float Rate, float Duration)
{
	UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(GetMesh() ? GetMesh()->GetAnimInstance() : nullptr);
	if (!SingleNode || !Clip || !GetWorld())
	{
		return;
	}
	// Starts inside the wind-up so the strike frame lands on the gameplay hit delay.
	SingleNode->SetAnimationAsset(Clip, false, Rate);
	SingleNode->SetPosition(StartTime, false);
	SingleNode->SetPlaying(true);
	KnightAnimState = 5;
	KnightActionEndTime = GetWorld()->GetTimeSeconds() + Duration;
}

void AKronenfallCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Runtime input assets live on the pawn. Remove the mapping context so respawns do not
	// accumulate stale contexts and actions in the local player's Enhanced Input subsystem.
	if (RuntimeMappingContext && AppliedInputSubsystem.IsValid())
	{
		AppliedInputSubsystem->RemoveMappingContext(RuntimeMappingContext);
		AppliedInputSubsystem.Reset();
	}

	Super::EndPlay(EndPlayReason);
}

void AKronenfallCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AKronenfallCharacter, DisplayName);
	DOREPLIFETIME(AKronenfallCharacter, ReplicatedHealth);
	DOREPLIFETIME(AKronenfallCharacter, ReplicatedMaxHealth);
	DOREPLIFETIME(AKronenfallCharacter, ReplicatedStamina);
	DOREPLIFETIME(AKronenfallCharacter, ReplicatedFlags);
	DOREPLIFETIME(AKronenfallCharacter, CombatAction);
	DOREPLIFETIME(AKronenfallCharacter, bClimbing);
	DOREPLIFETIME(AKronenfallCharacter, bSwimming);
	DOREPLIFETIME(AKronenfallCharacter, bSprinting);
}

// ------------------------------------------------------------------------------------------------
// Vitals
// ------------------------------------------------------------------------------------------------

float AKronenfallCharacter::GetHealth() const
{
	return Attributes ? Attributes->GetHealth() : ReplicatedHealth;
}

float AKronenfallCharacter::GetMaxHealth() const
{
	return Attributes ? Attributes->GetMaxHealth() : ReplicatedMaxHealth;
}

float AKronenfallCharacter::GetStamina() const
{
	return Attributes ? Attributes->GetStamina() : ReplicatedStamina;
}

float AKronenfallCharacter::GetMaxStamina() const
{
	return Attributes ? Attributes->GetMaxStamina() : 100.f;
}

float AKronenfallCharacter::GetHealthFraction() const
{
	return ReplicatedMaxHealth > KINDA_SMALL_NUMBER ? FMath::Clamp(ReplicatedHealth / ReplicatedMaxHealth, 0.f, 1.f) : 0.f;
}

float AKronenfallCharacter::GetStaminaFraction() const
{
	return FMath::Clamp(ReplicatedStamina / 100.f, 0.f, 1.f);
}

bool AKronenfallCharacter::IsDead() const
{
	return (ReplicatedFlags & Flag(EKronenfallCombatFlags::Dead)) != 0;
}

bool AKronenfallCharacter::IsBlocking() const
{
	return (ReplicatedFlags & Flag(EKronenfallCombatFlags::Blocking)) != 0;
}

bool AKronenfallCharacter::IsInParryWindow() const
{
	return (ReplicatedFlags & Flag(EKronenfallCombatFlags::ParryWindow)) != 0;
}

bool AKronenfallCharacter::IsDodging() const
{
	return (ReplicatedFlags & Flag(EKronenfallCombatFlags::Dodging)) != 0;
}

bool AKronenfallCharacter::IsAttackingState() const
{
	return (ReplicatedFlags & Flag(EKronenfallCombatFlags::Attacking)) != 0;
}

bool AKronenfallCharacter::IsInComboWindow() const
{
	return (ReplicatedFlags & Flag(EKronenfallCombatFlags::ComboWindow)) != 0;
}

bool AKronenfallCharacter::IsStaggered() const
{
	return (ReplicatedFlags & Flag(EKronenfallCombatFlags::Staggered)) != 0;
}

bool AKronenfallCharacter::HasEnoughStamina(float Amount) const
{
	return GetStamina() + 0.01f >= Amount;
}

bool AKronenfallCharacter::SpendStamina(float Amount)
{
	if (!HasAuthority() || !AbilitySystem || !Attributes)
	{
		return false;
	}
	if (Amount <= 0.f)
	{
		return true;
	}
	if (GetStamina() + 0.01f < Amount)
	{
		return false;
	}

	AbilitySystem->ApplyModToAttribute(UKronenfallAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, -Amount);
	ReplicatedStamina = GetStamina();
	LastStaminaSpendTime = GetWorld()->GetTimeSeconds();
	StaminaRegenAccumulator = 0.f;
	return true;
}

void AKronenfallCharacter::RestoreStamina(float Amount)
{
	if (!HasAuthority() || !AbilitySystem || !Attributes || Amount <= 0.f)
	{
		return;
	}
	AbilitySystem->ApplyModToAttribute(UKronenfallAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, Amount);
	ReplicatedStamina = GetStamina();
}

void AKronenfallCharacter::OnHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	if (!HasAuthority())
	{
		return;
	}

	ReplicatedHealth = Data.NewValue;
	if (Data.NewValue <= 0.f && !IsDead())
	{
		Die(PendingDeathImpulse);
	}
}

void AKronenfallCharacter::OnMaxHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	if (HasAuthority())
	{
		ReplicatedMaxHealth = Data.NewValue;
	}
}

void AKronenfallCharacter::OnStaminaAttributeChanged(const FOnAttributeChangeData& Data)
{
	if (HasAuthority())
	{
		ReplicatedStamina = Data.NewValue;
	}
}

// ------------------------------------------------------------------------------------------------
// State tags and replicated snapshot
// ------------------------------------------------------------------------------------------------

void AKronenfallCharacter::AddStateTag(FGameplayTag Tag)
{
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}
	if (!AbilitySystem->HasMatchingGameplayTag(Tag))
	{
		AbilitySystem->AddLooseGameplayTag(Tag, 1);
	}
	RefreshReplicatedFlags();
}

void AKronenfallCharacter::RemoveStateTag(FGameplayTag Tag)
{
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}
	if (AbilitySystem->HasMatchingGameplayTag(Tag))
	{
		AbilitySystem->RemoveLooseGameplayTag(Tag, 1);
	}
	RefreshReplicatedFlags();
}

bool AKronenfallCharacter::HasStateTag(FGameplayTag Tag) const
{
	return AbilitySystem && AbilitySystem->HasMatchingGameplayTag(Tag);
}

void AKronenfallCharacter::RefreshReplicatedFlags()
{
	if (!HasAuthority())
	{
		return;
	}

	uint8 NewFlags = 0;
	if (HasStateTag(KronenfallTags::State_Blocking)) NewFlags |= Flag(EKronenfallCombatFlags::Blocking);
	if (HasStateTag(KronenfallTags::State_ParryWindow)) NewFlags |= Flag(EKronenfallCombatFlags::ParryWindow);
	if (HasStateTag(KronenfallTags::State_Dodging)) NewFlags |= Flag(EKronenfallCombatFlags::Dodging);
	if (HasStateTag(KronenfallTags::State_Attacking)) NewFlags |= Flag(EKronenfallCombatFlags::Attacking);
	if (HasStateTag(KronenfallTags::State_ComboWindow)) NewFlags |= Flag(EKronenfallCombatFlags::ComboWindow);
	if (HasStateTag(KronenfallTags::State_Staggered)) NewFlags |= Flag(EKronenfallCombatFlags::Staggered);
	if (HasStateTag(KronenfallTags::State_Dead)) NewFlags |= Flag(EKronenfallCombatFlags::Dead);

	ReplicatedFlags = NewFlags;
	RefreshVisualState();
	UpdateMovementSpeedFromFlags();
}

void AKronenfallCharacter::RefreshVisualState()
{
	// Shield and sword are always carried while alive; the guard clips raise the shield.
	const bool bShowGear = !IsDead();
	UStaticMeshComponent* Gear[] = {GuardShield, ShieldTrim, ShieldClamps};
	for (UStaticMeshComponent* Part : Gear)
	{
		if (Part)
		{
			Part->SetVisibility(bShowGear);
		}
	}
	if (SwordMesh)
	{
		SwordMesh->SetVisibility(bShowGear);
	}
}

void AKronenfallCharacter::UpdateMovementSpeedFromFlags()
{
	if (!GetCharacterMovement())
	{
		return;
	}

	// Base run speed 400; holding Ctrl (sprint) raises it to 560.
	float Speed = bSprinting ? 560.f : 400.f;
	if (IsDead()) Speed = 0.f;
	else if (IsBlocking()) Speed = 185.f;
	else if (IsStaggered()) Speed = 115.f;
	else if (IsAttackingState()) Speed = 320.f;
	else if (IsInComboWindow()) Speed = 430.f;

	GetCharacterMovement()->MaxWalkSpeed = Speed;
}

void AKronenfallCharacter::OnRep_CombatVitals()
{
}

void AKronenfallCharacter::OnRep_CombatFlags()
{
	RefreshVisualState();
	UpdateMovementSpeedFromFlags();
}

void AKronenfallCharacter::OnRep_CombatAction()
{
	PlayCombatActionVisual();
}

// ------------------------------------------------------------------------------------------------
// Tick: stamina regeneration and guard break
// ------------------------------------------------------------------------------------------------

void AKronenfallCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (AutoWalkRemaining > 0.f)
	{
		AutoWalkRemaining -= DeltaSeconds;
		AddMovementInput(GetActorForwardVector(), 1.f, true);
		AutoWalkLogTimer -= DeltaSeconds;
		if (AutoWalkLogTimer <= 0.f)
		{
			AutoWalkLogTimer = 0.5f;
			UE_LOG(LogKronenfall, Log, TEXT("AutoWalk: speed=%.0f pos=%s pending=%s ignored=%d"), GetVelocity().Size2D(), *GetActorLocation().ToString(), *GetPendingMovementInputVector().ToString(), IsMoveInputIgnored() ? 1 : 0);
		}
	}

	UpdateClimb(DeltaSeconds);
	UpdateSwimming(DeltaSeconds);
	UpdateFootprints(DeltaSeconds);
	UpdateCameraKick(DeltaSeconds);

	// Crawling: keep the mesh on the ground while the capsule is crouched.
	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		if (UCapsuleComponent* Capsule = GetCapsuleComponent())
		{
			const float WantZ = -Capsule->GetScaledCapsuleHalfHeight();
			FVector Rel = MeshComp->GetRelativeLocation();
			if (FMath::Abs(Rel.Z - WantZ) > 0.6f)
			{
				Rel.Z = WantZ;
				MeshComp->SetRelativeLocation(Rel);
			}
		}
	}

	UpdateKnightVisual(DeltaSeconds);

	if (!HasAuthority() || IsDead() || !AbilitySystem || !Attributes)
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();

	if (!IsBlocking() && !HasStateTag(KronenfallTags::State_Dodging) && !HasStateTag(KronenfallTags::State_Attacking))
	{
		if (GetStamina() < GetMaxStamina() && (Now - LastStaminaSpendTime) >= StaminaRegenDelay)
		{
			StaminaRegenAccumulator += DeltaSeconds * StaminaRegenRate;
			if (StaminaRegenAccumulator >= 0.5f)
			{
				AbilitySystem->ApplyModToAttribute(UKronenfallAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, StaminaRegenAccumulator);
				ReplicatedStamina = GetStamina();
				StaminaRegenAccumulator = 0.f;
			}
		}
		else
		{
			StaminaRegenAccumulator = 0.f;
		}
	}
	else
	{
		StaminaRegenAccumulator = 0.f;
	}

	// Exhausted guard breaks: no permanent blocking at zero stamina.
	if (IsBlocking() && GetStamina() <= 0.5f)
	{
		CancelBlockOnServer();
		SetStaggered(1.1f);
		ShowOwnerMessage(TEXT("AUSDAUER LEER - DECKUNG BRICHT"), FLinearColor(1.f, 0.55f, 0.15f), 1.1f);
	}
}

// ------------------------------------------------------------------------------------------------
// Combat actions and server API
// ------------------------------------------------------------------------------------------------

uint8 AKronenfallCharacter::GetNextLightComboStep()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastLightAttackTime > ComboResetTime || LastLightComboStep >= 2)
	{
		LastLightComboStep = 0;
	}
	else
	{
		LastLightComboStep = LastLightComboStep + 1;
	}
	LastLightAttackTime = Now;
	return LastLightComboStep;
}

bool AKronenfallCharacter::ActivateCombatAbilityOnServer(FGameplayTag AbilityTag)
{
	if (!HasAuthority() || !AbilitySystem || IsDead() || !AbilityTag.IsValid())
	{
		return false;
	}
	// No attacks while swimming or hanging on a ledge.
	if (bSwimming || bClimbing)
	{
		return false;
	}

	// Pressing light attack inside the combo window cancels the previous swing cleanly
	// and starts the next combo step.
	if (AbilityTag == KronenfallTags::Ability_LightAttack && HasStateTag(KronenfallTags::State_ComboWindow))
	{
		CancelAttackAbilities();
	}

	FGameplayTagContainer AbilityTagContainer;
	AbilityTagContainer.AddTag(AbilityTag);
	const bool bActivated = AbilitySystem->TryActivateAbilitiesByTag(AbilityTagContainer, true);
	if (bActivated && bCustomClips)
	{
		// Step-in on the heavy slam and the spin finisher so the blows carry the knight forward.
		const FVector Fwd = GetActorForwardVector();
		if (AbilityTag == KronenfallTags::Ability_HeavyAttack)
		{
			LaunchCharacter(Fwd * 240.f, true, false);
		}
		else if (AbilityTag == KronenfallTags::Ability_LightAttack && LastLightComboStep >= 2)
		{
			LaunchCharacter(Fwd * 300.f, true, false);
		}
	}
	if (!bActivated)
	{
		UE_LOG(LogKronenfall, Verbose, TEXT("%s: ability %s was not activated (blocked or busy)"), *GetName(), *AbilityTag.ToString());
	}
	return bActivated;
}

void AKronenfallCharacter::SetBlockingOnServer(bool bWantsBlocking)
{
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}
	if (bSwimming || bClimbing)
	{
		return;
	}
	if (bWantsBlocking && GetCharacterMovement() && GetCharacterMovement()->IsCrouching())
	{
		UnCrouch();
	}

	if (bWantsBlocking)
	{
		if (IsDead() || HasStateTag(KronenfallTags::State_Blocking))
		{
			return;
		}
		if (!ActivateCombatAbilityOnServer(KronenfallTags::Ability_Block))
		{
			// Refused while attacking, dodging or staggered: keep the running clip.
			return;
		}
		// Raises the shield; once the clip is done the guard idle holds the shield up.
		PlayCombatAction(EKronenfallCombatAction::Block, 0);
	}
	else
	{
		CancelBlockOnServer();
	}
}

void AKronenfallCharacter::CancelBlockOnServer()
{
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}

	FGameplayTagContainer AbilityTagContainer;
	AbilityTagContainer.AddTag(KronenfallTags::Ability_Block);
	AbilitySystem->CancelAbilities(&AbilityTagContainer, nullptr, nullptr);

	if (HasStateTag(KronenfallTags::State_ParryWindow)) RemoveStateTag(KronenfallTags::State_ParryWindow);
	if (HasStateTag(KronenfallTags::State_Blocking)) RemoveStateTag(KronenfallTags::State_Blocking);

	RefreshReplicatedFlags();
}

void AKronenfallCharacter::CancelAttackAbilities()
{
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}

	FGameplayTagContainer AbilityTagContainer;
	AbilityTagContainer.AddTag(KronenfallTags::Ability_LightAttack);
	AbilityTagContainer.AddTag(KronenfallTags::Ability_HeavyAttack);
	AbilityTagContainer.AddTag(KronenfallTags::Ability_Kick);
	AbilitySystem->CancelAbilities(&AbilityTagContainer, nullptr, nullptr);

	if (HasStateTag(KronenfallTags::State_ComboWindow)) RemoveStateTag(KronenfallTags::State_ComboWindow);
	if (HasStateTag(KronenfallTags::State_Attacking)) RemoveStateTag(KronenfallTags::State_Attacking);

	RefreshReplicatedFlags();
}

void AKronenfallCharacter::CancelAllCombatAbilities()
{
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}

	FGameplayTagContainer AbilityTagContainer;
	AbilityTagContainer.AddTag(KronenfallTags::Ability_LightAttack);
	AbilityTagContainer.AddTag(KronenfallTags::Ability_HeavyAttack);
	AbilityTagContainer.AddTag(KronenfallTags::Ability_Kick);
	AbilityTagContainer.AddTag(KronenfallTags::Ability_Block);
	AbilityTagContainer.AddTag(KronenfallTags::Ability_Dodge);
	AbilitySystem->CancelAbilities(&AbilityTagContainer, nullptr, nullptr);

	// Safety net in case an ability ended in an unexpected order.
	const FGameplayTag TransientTags[] = {
		KronenfallTags::State_Attacking,
		KronenfallTags::State_ComboWindow,
		KronenfallTags::State_Blocking,
		KronenfallTags::State_ParryWindow,
		KronenfallTags::State_Dodging,
		KronenfallTags::State_Invulnerable,
		KronenfallTags::State_Staggered
	};
	for (const FGameplayTag& Tag : TransientTags)
	{
		if (HasStateTag(Tag))
		{
			AbilitySystem->RemoveLooseGameplayTag(Tag, 1);
		}
	}

	RefreshReplicatedFlags();
}

void AKronenfallCharacter::SetStaggered(float Duration)
{
	if (!HasAuthority() || IsDead())
	{
		return;
	}

	CancelAllCombatAbilities();
	AddStateTag(KronenfallTags::State_Staggered);
	PlayCombatAction(EKronenfallCombatAction::Hit, 1);

	GetWorld()->GetTimerManager().SetTimer(
		StaggerTimerHandle,
		this,
		&AKronenfallCharacter::ClearStaggered,
		FMath::Max(0.05f, Duration),
		false);
}

void AKronenfallCharacter::ClearStaggered()
{
	if (HasAuthority() && HasStateTag(KronenfallTags::State_Staggered))
	{
		RemoveStateTag(KronenfallTags::State_Staggered);
	}
}

void AKronenfallCharacter::ShowOwnerMessage(const FString& Message, const FLinearColor& Color, float Duration) const
{
	if (AKronenfallPlayerController* PC = Cast<AKronenfallPlayerController>(GetController()))
	{
		PC->ClientShowCombatMessage(Message, Color, Duration);
	}
}

// ------------------------------------------------------------------------------------------------
// Incoming hits
// ------------------------------------------------------------------------------------------------

EKronenfallHitResult AKronenfallCharacter::ReceiveCharacterHit(
	AKronenfallCharacter* Attacker,
	float RawDamage,
	float BlockStaminaCost,
	const FVector& HitLocation,
	const FVector& Impulse,
	bool bHeavy)
{
	if (!HasAuthority() || IsDead())
	{
		return EKronenfallHitResult::Invalid;
	}

	// Dodge i-frames and any other invulnerability beat blocking and damage.
	if (HasStateTag(KronenfallTags::State_Invulnerable) || HasStateTag(KronenfallTags::State_Dodging))
	{
		ShowOwnerMessage(TEXT("AUSGEWICHEN"), FLinearColor(0.35f, 0.9f, 0.95f), 0.9f);
		if (Attacker)
		{
			Attacker->ShowOwnerMessage(TEXT("AUSGEWICHEN"), FLinearColor(0.75f, 0.8f, 0.85f), 0.8f);
		}
		return EKronenfallHitResult::Dodged;
	}

	// Frontal guard check: only hits within the forward cone can be blocked or parried.
	if (HasStateTag(KronenfallTags::State_Blocking))
	{
		const FVector ToAttacker = Attacker
			? (Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D()
			: GetActorForwardVector();
		const float FacingDot = FVector::DotProduct(GetActorForwardVector(), ToAttacker);

		if (FacingDot >= 0.15f)
		{
			// Perfect parry inside the short window at the start of the block.
			if (HasStateTag(KronenfallTags::State_ParryWindow))
			{
				RestoreStamina(15.f);
				PlayCombatAction(EKronenfallCombatAction::Parry, 0);
				ShowOwnerMessage(TEXT("PARRY! +AUSDAUER"), FLinearColor(0.35f, 0.9f, 1.f), 1.25f);
				if (UWorld* World = GetWorld())
				{
					AKronenfallEffects::Play(World, TEXT("shock_ring"), HitLocation, 1.0f);
					AKronenfallEffects::Play(World, TEXT("hit_sparks"), HitLocation, 1.1f);
				}
				if (IsPlayerControlled()) AddCameraKick(-2.0f, 2.5f);
				if (Attacker)
				{
					Attacker->ShowOwnerMessage(TEXT("PARIERT!"), FLinearColor(1.f, 0.3f, 0.25f), 1.25f);
					if (Attacker->IsPlayerControlled()) Attacker->AddCameraKick(-3.0f, -3.0f);
					Attacker->SetStaggered(1.2f);
				}
				return EKronenfallHitResult::Parried;
			}

			// Normal block: chip damage and stamina cost. Too little stamina breaks the guard.
			if (GetStamina() + 0.01f >= BlockStaminaCost)
			{
				SpendStamina(BlockStaminaCost);
				ApplyHealthDamage(RawDamage * 0.15f, HitLocation, FVector::ZeroVector, Attacker);
				if (UWorld* World = GetWorld())
				{
					AKronenfallEffects::Play(World, TEXT("ring_plain"), HitLocation, 0.9f);
					AKronenfallEffects::Play(World, TEXT("hit_sparks"), HitLocation, 0.6f);
				}
				if (IsPlayerControlled()) AddCameraKick(-1.5f, 1.5f);
				ShowOwnerMessage(TEXT("GEBLOCKT"), FLinearColor(0.65f, 0.8f, 0.95f), 0.85f);
				if (Attacker)
				{
					Attacker->ShowOwnerMessage(TEXT("GEBLOCKT"), FLinearColor(0.65f, 0.8f, 0.95f), 0.85f);
				}
				return EKronenfallHitResult::Blocked;
			}

			// Guard break.
			SpendStamina(GetStamina());
			SetStaggered(1.4f);
			ApplyHealthDamage(RawDamage * 0.6f, HitLocation, Impulse * 0.6f, Attacker);
			if (UWorld* World = GetWorld())
			{
				AKronenfallEffects::Play(World, TEXT("shock_ring"), HitLocation, 1.2f);
				AKronenfallEffects::Play(World, TEXT("hit_sparks"), HitLocation, 1.3f);
			}
			if (IsPlayerControlled()) AddCameraKick(-4.0f, FMath::FRandRange(-3.f, 3.f));
			ShowOwnerMessage(TEXT("DECKUNG GEBROCHEN!"), FLinearColor(1.f, 0.5f, 0.15f), 1.3f);
			if (Attacker)
			{
				Attacker->ShowOwnerMessage(TEXT("DECKUNG GEBROCHEN!"), FLinearColor(1.f, 0.8f, 0.35f), 1.0f);
			}
			return EKronenfallHitResult::GuardBroken;
		}
	}

	// Clean hit: Effekseer sparks (+ shock ring and Jolt Physics rock chips on heavy blows).
	ApplyHealthDamage(RawDamage, HitLocation, Impulse, Attacker);
	if (UWorld* World = GetWorld())
	{
		const FVector FxLoc = HitLocation.IsNearlyZero() ? GetActorLocation() + FVector(0.f, 0.f, 30.f) : HitLocation;
		AKronenfallEffects::Play(World, TEXT("hit_sparks"), FxLoc, bHeavy ? 1.35f : 1.0f);
		if (bHeavy)
		{
			AKronenfallEffects::Play(World, TEXT("shock_ring"), FxLoc, 1.15f);
		}
		const FVector ChipDir = Impulse.IsNearlyZero() ? -GetActorForwardVector() : Impulse;
		AKronenfallEffects::Chips(World, FxLoc - FVector(0.f, 0.f, 24.f), ChipDir, bHeavy ? 16 : 8, bHeavy);
	}
	if (IsPlayerControlled()) AddCameraKick(bHeavy ? -5.0f : -2.5f, FMath::FRandRange(-2.5f, 2.5f));
	if (Attacker && Attacker != this && Attacker->IsPlayerControlled()) Attacker->AddCameraKick(bHeavy ? -4.0f : -1.8f, FMath::FRandRange(-1.5f, 1.5f));
	if (bHeavy && !IsDead())
	{
		SetStaggered(0.35f);
	}
	if (Attacker)
	{
		Attacker->ShowOwnerMessage(FString::Printf(TEXT("TREFFER -%d"), FMath::RoundToInt(RawDamage)), FLinearColor(1.f, 0.85f, 0.35f), 0.8f);
	}
	return EKronenfallHitResult::Damage;
}

void AKronenfallCharacter::ApplyHealthDamage(float RawDamage, const FVector& HitLocation, const FVector& Impulse, AKronenfallCharacter* Attacker)
{
	if (!HasAuthority() || !AbilitySystem || RawDamage <= 0.f)
	{
		return;
	}

	PendingDeathImpulse = Impulse;
	UAbilitySystemComponent* AttackerASC = Attacker ? Attacker->GetAbilitySystemComponent() : nullptr;
	UAbilitySystemComponent* SourceASC = AttackerASC ? AttackerASC : AbilitySystem.Get();
	KronenfallApplyDamage(SourceASC, AbilitySystem, RawDamage, Attacker ? static_cast<AActor*>(Attacker) : static_cast<AActor*>(this));

	if (!Impulse.IsNearlyZero() && !IsDead())
	{
		LaunchCharacter(Impulse, true, true);
	}

	// Flinch on a clean hit; a guard or an existing stagger keeps its own reaction.
	if (!IsDead() && !IsBlocking() && !IsStaggered())
	{
		PlayCombatAction(EKronenfallCombatAction::Hit, 0);
	}
}

void AKronenfallCharacter::Die(const FVector& Impulse)
{
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}
	if (HasStateTag(KronenfallTags::State_Dead))
	{
		return;
	}

	GetWorld()->GetTimerManager().ClearTimer(StaggerTimerHandle);
	AddStateTag(KronenfallTags::State_Dead);
	CancelAllCombatAbilities();
	bClimbing = false;
	bSwimming = false;
	bSprinting = false;

	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Multicast_OnDeath(Impulse);

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (AKronenfallPlayerController* KFPC = Cast<AKronenfallPlayerController>(PC))
		{
			KFPC->ClientShowCombatMessage(TEXT("BESIEGT"), FLinearColor(0.95f, 0.25f, 0.2f), 2.2f);
		}
	}

	UE_LOG(LogKronenfall, Log, TEXT("%s died."), *GetName());
	SetLifeSpan(2.0f);
}

void AKronenfallCharacter::Multicast_OnDeath_Implementation(const FVector& Impulse)
{
	for (UStaticMeshComponent* Part : {GuardShield.Get(), ShieldTrim.Get(), ShieldClamps.Get()})
	{
		if (Part)
		{
			Part->SetVisibility(false);
		}
	}
	if (SwordMesh)
	{
		SwordMesh->SetVisibility(false);
	}
	AKronenfallEffects::Play(GetWorld(), TEXT("shock_ring"), GetActorLocation(), 1.2f);

	if (USkeletalMeshComponent* CharacterMesh = GetMesh())
	{
		CharacterMesh->SetCollisionProfileName(TEXT("Ragdoll"));
		CharacterMesh->SetAllBodiesSimulatePhysics(true);
		CharacterMesh->SetSimulatePhysics(true);
		CharacterMesh->WakeAllRigidBodies();
		const float Mass = FMath::Max(1.f, CharacterMesh->GetMass());
		CharacterMesh->AddImpulse(Impulse.GetSafeNormal() * 180.f * Mass + FVector(0.f, 0.f, 120.f * Mass), NAME_None, true);
	}
}

void AKronenfallCharacter::ResetForTest()
{
	if (!HasAuthority() || !AbilitySystem || !Attributes)
	{
		return;
	}

	GetWorld()->GetTimerManager().ClearTimer(StaggerTimerHandle);
	CancelAllCombatAbilities();
	if (bClimbing)
	{
		bClimbing = false;
		if (GetCharacterMovement())
		{
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	}

	const FGameplayTag ResetTags[] = {
		KronenfallTags::State_Dead,
		KronenfallTags::State_Attacking,
		KronenfallTags::State_ComboWindow,
		KronenfallTags::State_Blocking,
		KronenfallTags::State_ParryWindow,
		KronenfallTags::State_Dodging,
		KronenfallTags::State_Staggered,
		KronenfallTags::State_Invulnerable
	};
	for (const FGameplayTag& Tag : ResetTags)
	{
		if (AbilitySystem->HasMatchingGameplayTag(Tag))
		{
			AbilitySystem->RemoveLooseGameplayTag(Tag, 1);
		}
	}

	AbilitySystem->SetNumericAttributeBase(UKronenfallAttributeSet::GetHealthAttribute(), Attributes->GetMaxHealth());
	AbilitySystem->SetNumericAttributeBase(UKronenfallAttributeSet::GetStaminaAttribute(), Attributes->GetMaxStamina());
	ReplicatedHealth = GetMaxHealth();
	ReplicatedStamina = GetStamina();
	ReplicatedMaxHealth = GetMaxHealth();

	LastLightComboStep = 0;
	LastLightAttackTime = -100.f;
	LastStaminaSpendTime = GetWorld()->GetTimeSeconds() - 100.f;
	StaminaRegenAccumulator = 0.f;
	PendingDeathImpulse = FVector::ZeroVector;
	CombatAction = FKronenfallCombatActionState();
	LastPlayedCombatActionSequence = 0;
	KnightActionEndTime = 0.f;
	KnightAnimState = 0;

	bSwimming = false;
	bSprinting = false;
	bSprintHeld = false;
	UnCrouch();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SetLifeSpan(0.f);

	RefreshReplicatedFlags();
	RefreshVisualState();
}

// ------------------------------------------------------------------------------------------------
// Visual combat actions
// ------------------------------------------------------------------------------------------------

void AKronenfallCharacter::PlayCombatAction(EKronenfallCombatAction Action, uint8 Step)
{
	if (!HasAuthority())
	{
		return;
	}

	CombatAction.Action = Action;
	CombatAction.Step = Step;
	CombatAction.Sequence++;
	PlayCombatActionVisual();
}

void AKronenfallCharacter::PlayCombatActionVisual()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		LastPlayedCombatActionSequence = CombatAction.Sequence;
		return;
	}
	if (CombatAction.Action == EKronenfallCombatAction::None || CombatAction.Sequence == 0)
	{
		return;
	}
	if (CombatAction.Sequence == LastPlayedCombatActionSequence)
	{
		return;
	}
	LastPlayedCombatActionSequence = CombatAction.Sequence;

	// Self-authored clips carry their own timing: the strike frame of every attack is authored at the
	// ability hit delay (Slash1/2 hit at 0.32 s, Slash3 spin at 0.44 s, Heavy slam at 0.62 s, Kick at
	// 0.32 s), so they play at rate 1. The pack clips (fallback) keep the fitted start/rate table.
	const bool bCustom = bCustomClips;
	UWorld* World = GetWorld();
	switch (CombatAction.Action)
	{
	case EKronenfallCombatAction::Light:
	{
		static const float Start[] = {0.35f, 0.40f, 0.40f};
		static const float Rate[] = {2.03f, 2.19f, 2.19f};
		static const float KfStart[] = {0.f, 0.f, 0.12f};
		static const float KfDur[] = {0.58f, 0.58f, 0.60f};
		const int32 Step = FMath::Clamp<int32>(CombatAction.Step, 0, FMath::Min<int32>(KnightCombo.Num(), 3) - 1);
		if (KnightCombo.IsValidIndex(Step))
		{
			PlayKnightClip(KnightCombo[Step], bCustom ? KfStart[Step] : Start[Step], bCustom ? 1.f : Rate[Step], bCustom ? KfDur[Step] : 0.58f);
		}
		if (bCustom && World)
		{
			AKronenfallEffects::Play(World, TEXT("sword_trail"), GetActorLocation() + GetActorForwardVector() * 80.f + FVector(0.f, 0.f, 30.f), 1.0f, GetActorRotation().Yaw);
			if (CombatAction.Step >= 2 && IsPlayerControlled())
			{
				AddCameraKick(-2.0f, 1.5f);
			}
		}
		break;
	}
	case EKronenfallCombatAction::Heavy:
		PlayKnightClip(KnightHeavyAttack, bCustom ? 0.f : 0.30f, bCustom ? 1.f : 2.10f, bCustom ? 0.95f : 0.96f);
		if (bCustom && World)
		{
			AKronenfallEffects::Play(World, TEXT("sword_trail"), GetActorLocation() + GetActorForwardVector() * 80.f + FVector(0.f, 0.f, 30.f), 1.25f, GetActorRotation().Yaw);
			if (IsPlayerControlled())
			{
				AddCameraKick(-3.0f, -2.0f);
			}
		}
		break;
	case EKronenfallCombatAction::Kick: PlayKnightClip(KnightKick, bCustom ? 0.f : 0.05f, bCustom ? 1.f : 1.31f, bCustom ? 0.55f : 0.60f); break;
	case EKronenfallCombatAction::Dodge: PlayKnightClip(KnightDodge, bCustom ? 0.f : 0.20f, bCustom ? 1.f : 2.60f, bCustom ? 0.50f : 0.50f); break;
	case EKronenfallCombatAction::Block: PlayKnightClip(KnightBlock, 0.f, bCustom ? 1.f : 2.00f, bCustom ? 0.30f : 0.55f); break;
	case EKronenfallCombatAction::Parry: PlayKnightClip(KnightParry, bCustom ? 0.f : 0.45f, bCustom ? 1.f : 1.80f, bCustom ? 0.55f : 0.70f); break;
	case EKronenfallCombatAction::Hit:
		if (CombatAction.Step >= 1)
		{
			PlayKnightClip(KnightHitHeavy, bCustom ? 0.f : 0.10f, bCustom ? 1.f : 1.50f, bCustom ? 0.80f : 0.85f);
		}
		else
		{
			PlayKnightClip(KnightHitLight, 0.f, bCustom ? 1.f : 1.80f, bCustom ? 0.40f : 0.50f);
		}
		break;
	default: return;
	}
}

// ------------------------------------------------------------------------------------------------
// Input
// ------------------------------------------------------------------------------------------------

void AKronenfallCharacter::CreateRuntimeInput()
{
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType ValueType) -> UInputAction*
	{
		UInputAction* Action = NewObject<UInputAction>(this, Name);
		Action->ValueType = ValueType;
		return Action;
	};

	MoveForwardAction = MakeAction(TEXT("IA_MoveForward"), EInputActionValueType::Axis1D);
	MoveRightAction = MakeAction(TEXT("IA_MoveRight"), EInputActionValueType::Axis1D);
	LookYawAction = MakeAction(TEXT("IA_LookYaw"), EInputActionValueType::Axis1D);
	LookPitchAction = MakeAction(TEXT("IA_LookPitch"), EInputActionValueType::Axis1D);
	JumpAction = MakeAction(TEXT("IA_Jump"), EInputActionValueType::Boolean);
	LightAttackAction = MakeAction(TEXT("IA_LightAttack"), EInputActionValueType::Boolean);
	HeavyAttackAction = MakeAction(TEXT("IA_HeavyAttack"), EInputActionValueType::Boolean);
	KickAction = MakeAction(TEXT("IA_Kick"), EInputActionValueType::Boolean);
	BlockAction = MakeAction(TEXT("IA_Block"), EInputActionValueType::Boolean);
	DodgeAction = MakeAction(TEXT("IA_Dodge"), EInputActionValueType::Boolean);
	CrawlAction = MakeAction(TEXT("IA_Crawl"), EInputActionValueType::Boolean);
	SprintAction = MakeAction(TEXT("IA_Sprint"), EInputActionValueType::Boolean);

	RuntimeMappingContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Kronenfall"));

	auto AddNegated = [this](UInputAction* Action, const FKey& Key)
	{
		FEnhancedActionKeyMapping& Mapping = RuntimeMappingContext->MapKey(Action, Key);
		UInputModifierNegate* Negate = NewObject<UInputModifierNegate>(RuntimeMappingContext);
		Mapping.Modifiers.Add(Negate);
	};

	// WASD movement (camera relative)
	RuntimeMappingContext->MapKey(MoveForwardAction, EKeys::W);
	AddNegated(MoveForwardAction, EKeys::S);
	RuntimeMappingContext->MapKey(MoveRightAction, EKeys::D);
	AddNegated(MoveRightAction, EKeys::A);

	// Mouse look
	RuntimeMappingContext->MapKey(LookYawAction, EKeys::MouseX);
	RuntimeMappingContext->MapKey(LookPitchAction, EKeys::MouseY);

	// Actions
	RuntimeMappingContext->MapKey(JumpAction, EKeys::SpaceBar);
	RuntimeMappingContext->MapKey(LightAttackAction, EKeys::LeftMouseButton);
	RuntimeMappingContext->MapKey(HeavyAttackAction, EKeys::Q);
	RuntimeMappingContext->MapKey(KickAction, EKeys::F);
	RuntimeMappingContext->MapKey(BlockAction, EKeys::RightMouseButton);
	RuntimeMappingContext->MapKey(DodgeAction, EKeys::LeftShift);
	RuntimeMappingContext->MapKey(CrawlAction, EKeys::C);
	RuntimeMappingContext->MapKey(SprintAction, EKeys::LeftControl);
}

void AKronenfallCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (!IsLocallyControlled() || bBotControlled)
	{
		return;
	}

	CreateRuntimeInput();

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput)
	{
		UE_LOG(LogKronenfall, Error, TEXT("Kronenfall: EnhancedInputComponent missing on %s."), *GetName());
		return;
	}

	EnhancedInput->BindAction(MoveForwardAction, ETriggerEvent::Triggered, this, &AKronenfallCharacter::Input_MoveForward);
	EnhancedInput->BindAction(MoveRightAction, ETriggerEvent::Triggered, this, &AKronenfallCharacter::Input_MoveRight);
	EnhancedInput->BindAction(LookYawAction, ETriggerEvent::Triggered, this, &AKronenfallCharacter::Input_LookYaw);
	EnhancedInput->BindAction(LookPitchAction, ETriggerEvent::Triggered, this, &AKronenfallCharacter::Input_LookPitch);

	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Started, this, &AKronenfallCharacter::Input_Jump);
	EnhancedInput->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

	EnhancedInput->BindAction(LightAttackAction, ETriggerEvent::Started, this, &AKronenfallCharacter::Input_LightAttack);
	EnhancedInput->BindAction(HeavyAttackAction, ETriggerEvent::Started, this, &AKronenfallCharacter::Input_HeavyAttack);
	EnhancedInput->BindAction(KickAction, ETriggerEvent::Started, this, &AKronenfallCharacter::Input_Kick);
	EnhancedInput->BindAction(BlockAction, ETriggerEvent::Started, this, &AKronenfallCharacter::Input_BlockStart);
	EnhancedInput->BindAction(BlockAction, ETriggerEvent::Completed, this, &AKronenfallCharacter::Input_BlockEnd);
	EnhancedInput->BindAction(DodgeAction, ETriggerEvent::Started, this, &AKronenfallCharacter::Input_Dodge);
	EnhancedInput->BindAction(CrawlAction, ETriggerEvent::Started, this, &AKronenfallCharacter::Input_Crawl);
	EnhancedInput->BindAction(SprintAction, ETriggerEvent::Started, this, &AKronenfallCharacter::Input_SprintStart);
	EnhancedInput->BindAction(SprintAction, ETriggerEvent::Completed, this, &AKronenfallCharacter::Input_SprintEnd);

	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (ULocalPlayer* LocalPlayer = PC->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer))
			{
				Subsystem->AddMappingContext(RuntimeMappingContext, 0);
				AppliedInputSubsystem = Subsystem;
			}
		}
	}
}

void AKronenfallCharacter::Input_MoveForward(const FInputActionValue& Value)
{
	DoMove(0.f, Value.Get<float>());
}

void AKronenfallCharacter::Input_MoveRight(const FInputActionValue& Value)
{
	DoMove(Value.Get<float>(), 0.f);
}

void AKronenfallCharacter::Input_LookYaw(const FInputActionValue& Value)
{
	if (Controller)
	{
		AddControllerYawInput(Value.Get<float>() * LookSensitivity);
	}
}

void AKronenfallCharacter::Input_LookPitch(const FInputActionValue& Value)
{
	if (Controller)
	{
		AddControllerPitchInput(Value.Get<float>() * LookSensitivity * PitchSign);
	}
}

void AKronenfallCharacter::DoMove(float Right, float Forward)
{
	if (!Controller)
	{
		return;
	}

	const FRotator ControlRotation = Controller->GetControlRotation();
	const FRotator YawRotation(0.f, ControlRotation.Yaw, 0.f);
	const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	if (bSwimming)
	{
		// Swimming: slower, horizontal only.
		AddMovementInput(ForwardDirection, Forward * 0.42f);
		AddMovementInput(RightDirection, Right * 0.42f);
		return;
	}
	if (bClimbing)
	{
		return;
	}

	AddMovementInput(ForwardDirection, Forward);
	AddMovementInput(RightDirection, Right);
}

void AKronenfallCharacter::Input_LightAttack()
{
	ServerRequestAbility(EKronenfallAbilityInput::LightAttack);
}

void AKronenfallCharacter::Input_HeavyAttack()
{
	ServerRequestAbility(EKronenfallAbilityInput::HeavyAttack);
}

void AKronenfallCharacter::Input_Kick()
{
	ServerRequestAbility(EKronenfallAbilityInput::Kick);
}

void AKronenfallCharacter::Input_Dodge()
{
	ServerRequestAbility(EKronenfallAbilityInput::Dodge);
}

namespace
{
	// Climb tuning: ledge heights the character can pull itself onto.
	constexpr float ClimbMinRise = 105.f;
	constexpr float ClimbMaxRise = 330.f;
	constexpr float ClimbWallMaxNormalZ = 0.55f;
	constexpr float ClimbLedgeProbeZ = 390.f;
	constexpr float ClimbLedgeProbeDown = 470.f;
	constexpr float ClimbLedgeInset = 12.f;
	constexpr float ClimbStartDelay = 0.f;
	constexpr float ClimbDurationBase = 0.42f;
	constexpr float ClimbDurationPerCm = 0.0011f;
	constexpr float ClimbDurationMin = 0.5f;
	constexpr float ClimbDurationMax = 0.85f;
	constexpr float ClimbPullPhase = 0.62f;
	constexpr float ClimbStepPhaseStart = 0.30f;
	constexpr float ClimbStandLift = 4.f;
}

void AKronenfallCharacter::Input_Jump()
{
	if (IsDead() || bClimbing)
	{
		return;
	}
	if (HasAuthority())
	{
		if (TryStartClimb(GetClimbYaw()))
		{
			return;
		}
		Jump();
		return;
	}
	// Client: ask the server to climb (the server repeats the traces with this yaw); jump locally for
	// responsiveness. If the server starts a climb, bClimbing and the server position take over.
	ServerRequestClimb(GetClimbYaw());
	Jump();
}

float AKronenfallCharacter::GetClimbYaw() const
{
	if (Controller)
	{
		return Controller->GetControlRotation().Yaw;
	}
	return GetActorRotation().Yaw;
}

void AKronenfallCharacter::ServerRequestClimb_Implementation(float LookYaw)
{
	TryStartClimb(LookYaw);
}

void AKronenfallCharacter::OnRep_bClimbing()
{
	if (bClimbing && GetCharacterMovement())
	{
		GetCharacterMovement()->StopMovementImmediately();
	}
}

bool AKronenfallCharacter::TryStartClimb(float LookYaw)
{
	if (!HasAuthority() || bClimbing || IsDead() || !GetWorld() || !GetCapsuleComponent() || !GetCharacterMovement())
	{
		return false;
	}
	if (GetCharacterMovement()->IsFalling())
	{
		return false;
	}

	const FVector Loc = GetActorLocation();
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float FeetZ = Loc.Z - HalfHeight;

	FVector Forward = FRotator(0.f, LookYaw, 0.f).Vector().GetSafeNormal2D();
	if (Forward.IsNearlyZero())
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(KronenfallClimb), false, this);

	// 1) Is there a wall directly in front of the chest?
	const FVector Chest(Loc.X, Loc.Y, FeetZ + 120.f);
	const FVector WallStart = Chest + Forward * (Radius + 4.f);
	FHitResult WallHit;
	if (!GetWorld()->LineTraceSingleByChannel(WallHit, WallStart, WallStart + Forward * (Radius + 65.f), ECC_Visibility, Params))
	{
		return false;
	}
	if (FMath::Abs(WallHit.ImpactNormal.Z) > ClimbWallMaxNormalZ || WallHit.ImpactPoint.Z > FeetZ + 300.f)
	{
		return false; // a floor or ceiling, not a wall
	}

	// 2) Find the top edge of the wall / rock in front of us.
	const FVector LedgeStart(WallHit.ImpactPoint.X + Forward.X * ClimbLedgeInset, WallHit.ImpactPoint.Y + Forward.Y * ClimbLedgeInset, FeetZ + ClimbLedgeProbeZ);
	FHitResult LedgeHit;
	if (!GetWorld()->LineTraceSingleByChannel(LedgeHit, LedgeStart, LedgeStart - FVector(0.f, 0.f, ClimbLedgeProbeDown), ECC_Visibility, Params))
	{
		return false;
	}
	if (LedgeHit.ImpactNormal.Z < ClimbWallMaxNormalZ)
	{
		return false; // not a standable top
	}

	const float LedgeZ = LedgeHit.ImpactPoint.Z;
	const float Rise = LedgeZ - FeetZ;
	if (Rise < ClimbMinRise || Rise > ClimbMaxRise)
	{
		return false; // too low (normal jump is enough) or too high to climb
	}

	// Stand on the ledge with the capsule fully on top (back edge a few cm inside the edge).
	const float TargetX = LedgeHit.ImpactPoint.X + Forward.X * (Radius + 8.f);
	const float TargetY = LedgeHit.ImpactPoint.Y + Forward.Y * (Radius + 8.f);

	// 3) Solid floor under the capsule centre (rejects thin rails, fences and rock spikes).
	FHitResult FloorHit;
	const FVector FloorStart(TargetX, TargetY, LedgeZ + HalfHeight + 12.f);
	if (!GetWorld()->LineTraceSingleByChannel(FloorHit, FloorStart, FloorStart - FVector(0.f, 0.f, HalfHeight + 70.f), ECC_Visibility, Params))
	{
		return false;
	}
	if (FloorHit.ImpactNormal.Z < ClimbWallMaxNormalZ || FloorHit.ImpactPoint.Z < LedgeZ - 25.f)
	{
		return false; // nothing to stand on beyond the edge
	}

	const FVector Target(TargetX, TargetY, FloorHit.ImpactPoint.Z + HalfHeight + ClimbStandLift);

	// 4) Head room above the landing spot?
	FHitResult ClearHit;
	if (GetWorld()->LineTraceSingleByChannel(ClearHit, Target + FVector(0.f, 0.f, -HalfHeight + 30.f), Target + FVector(0.f, 0.f, HalfHeight + 60.f), ECC_Visibility, Params))
	{
		return false;
	}
	// 5) The character capsule must fit on the landing spot.
	if (GetWorld()->OverlapBlockingTestByChannel(Target, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius * 0.9f, HalfHeight * 0.92f), Params))
	{
		return false;
	}

	bClimbing = true;
	ClimbElapsed = ClimbStartDelay;
	ClimbDuration = FMath::Clamp(ClimbDurationBase + Rise * ClimbDurationPerCm, ClimbDurationMin, ClimbDurationMax);
	ClimbStart = Loc;
	ClimbEnd = Target;

	// Pull-up animation: the self-authored climb loop runs while UpdateClimb moves the capsule.
	if (bCustomClips && KnightClimb)
	{
		PlayKnightClip(KnightClimb, 0.f, 1.3f, ClimbDuration + 0.25f);
		GetCharacterMovement()->StopMovementImmediately();
	}
	else
	{
		Jump();
		GetCharacterMovement()->StopMovementImmediately();
	}
	return true;
}

void AKronenfallCharacter::UpdateClimb(float DeltaSeconds)
{
	if (!bClimbing || !GetCharacterMovement() || !HasAuthority())
	{
		return;
	}
	if (IsDead())
	{
		bClimbing = false;
		return;
	}

	ClimbElapsed += DeltaSeconds;
	const float Alpha = FMath::Clamp(ClimbElapsed / ClimbDuration, 0.f, 1.f);
	// Pull up first, then step forward onto the ledge.
	const float UpAlpha = FMath::Clamp(Alpha / ClimbPullPhase, 0.f, 1.f);
	const float Curved = 1.f - FMath::Square(1.f - UpAlpha);
	const float FwdAlpha = FMath::SmoothStep(ClimbStepPhaseStart, 1.f, Alpha);

	FVector Pos;
	Pos.X = FMath::Lerp(ClimbStart.X, ClimbEnd.X, FwdAlpha);
	Pos.Y = FMath::Lerp(ClimbStart.Y, ClimbEnd.Y, FwdAlpha);
	Pos.Z = FMath::Lerp(ClimbStart.Z, ClimbEnd.Z, Curved);
	SetActorLocation(Pos, false, nullptr, ETeleportType::TeleportPhysics);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;

	if (Alpha >= 1.f)
	{
		bClimbing = false;
		SetActorLocation(ClimbEnd, false, nullptr, ETeleportType::TeleportPhysics);
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
}

void AKronenfallCharacter::Input_BlockStart()
{
	ServerSetBlocking(true);
}

void AKronenfallCharacter::Input_BlockEnd()
{
	ServerSetBlocking(false);
}

void AKronenfallCharacter::Input_SprintStart()
{
	bSprintHeld = true;
	ServerSetSprinting(true);
}

void AKronenfallCharacter::Input_SprintEnd()
{
	bSprintHeld = false;
	ServerSetSprinting(false);
}

void AKronenfallCharacter::ServerSetSprinting_Implementation(bool bWantsSprint)
{
	if (HasAuthority() && bSprinting != bWantsSprint)
	{
		bSprinting = bWantsSprint;
		UpdateMovementSpeedFromFlags();
	}
}

void AKronenfallCharacter::OnRep_bSprinting()
{
	UpdateMovementSpeedFromFlags();
}

void AKronenfallCharacter::ServerRequestAbility_Implementation(EKronenfallAbilityInput Ability)
{
	if (!HasAuthority())
	{
		return;
	}

	FGameplayTag AbilityTag;
	switch (Ability)
	{
	case EKronenfallAbilityInput::LightAttack: AbilityTag = KronenfallTags::Ability_LightAttack; break;
	case EKronenfallAbilityInput::HeavyAttack: AbilityTag = KronenfallTags::Ability_HeavyAttack; break;
	case EKronenfallAbilityInput::Kick: AbilityTag = KronenfallTags::Ability_Kick; break;
	case EKronenfallAbilityInput::Dodge: AbilityTag = KronenfallTags::Ability_Dodge; break;
	default: break;
	}

	if (AbilityTag.IsValid())
	{
		ActivateCombatAbilityOnServer(AbilityTag);
	}
}

void AKronenfallCharacter::ServerSetBlocking_Implementation(bool bWantsBlocking)
{
	if (HasAuthority())
	{
		SetBlockingOnServer(bWantsBlocking);
	}
}

// ------------------------------------------------------------------------------------------------
// Crawling, swimming, footprints, camera kick
// ------------------------------------------------------------------------------------------------

bool AKronenfallCharacter::IsCrawling() const
{
	return GetCharacterMovement() && GetCharacterMovement()->IsCrouching();
}

void AKronenfallCharacter::Input_Crawl()
{
	if (IsDead() || bClimbing || bSwimming)
	{
		return;
	}
	if (GetCharacterMovement() && GetCharacterMovement()->IsCrouching())
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void AKronenfallCharacter::OnRep_bSwimming()
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move)
	{
		return;
	}
	if (bSwimming)
	{
		Move->StopMovementImmediately();
		Move->SetMovementMode(MOVE_Flying);
		Move->MaxFlySpeed = 195.f;
		Move->BrakingDecelerationFlying = 800.f;
		if (IsCrouched()) UnCrouch();
	}
	else if (Move->MovementMode == MOVE_Flying)
	{
		Move->SetMovementMode(MOVE_Walking);
	}
}

void AKronenfallCharacter::UpdateSwimming(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || IsDead() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!Move || !Capsule || !WorldData.IsValid())
	{
		return;
	}
	const FVector Loc = GetActorLocation();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	// Deep water under the capsule centre (the helper expects the capsule centre, see WorldData).
	const bool bDeep = WorldData->IsSwimmableAt(Loc, 105.f) && !bClimbing && !IsDead();

	if (HasAuthority() && bSwimming != bDeep)
	{
		bSwimming = bDeep;
		OnRep_bSwimming();
		if (bSwimming)
		{
			AKronenfallEffects::Play(World, TEXT("splash"), FVector(Loc.X, Loc.Y, WorldData->WaterZCm), 1.3f, FMath::FRandRange(0.f, 360.f));
		}
	}

	if (bSwimming)
	{
		// Float with the shoulders at the water surface and keep the body level.
		const float TargetZ = WorldData->WaterZCm - HalfHeight + 64.f;
		if (HasAuthority())
		{
			FVector NewLoc = Loc;
			NewLoc.Z = FMath::FInterpTo(Loc.Z, TargetZ, DeltaSeconds, 6.f);
			SetActorLocation(NewLoc, false, nullptr, ETeleportType::TeleportPhysics);
			Move->Velocity.Z = 0.f;
		}
		SwimSplashTimer -= DeltaSeconds;
		if (SwimSplashTimer <= 0.f && GetVelocity().Size2D() > 55.f)
		{
			SwimSplashTimer = 0.42f;
			AKronenfallEffects::Play(World, TEXT("splash"), FVector(Loc.X + FMath::FRandRange(-25.f, 25.f), Loc.Y + FMath::FRandRange(-25.f, 25.f), WorldData->WaterZCm), 0.9f, FMath::FRandRange(0.f, 360.f));
		}
	}
}

void AKronenfallCharacter::UpdateFootprints(float DeltaSeconds)
{
	UWorld* World = GetWorld();
	if (!World || IsDead() || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UCharacterMovementComponent* Move = GetCharacterMovement();
	UCapsuleComponent* Capsule = GetCapsuleComponent();
	if (!Move || !Capsule)
	{
		return;
	}
	if (bClimbing || bSwimming || Move->IsCrouching() || !Move->IsMovingOnGround())
	{
		StepAccumulator = 0.f;
		return;
	}
	const float Speed = GetVelocity().Size2D();
	if (Speed < 70.f)
	{
		return;
	}
	AKronenfallFootprints* Prints = AKronenfallFootprints::Find(World);
	if (!Prints)
	{
		return;
	}
	StepAccumulator += Speed * DeltaSeconds;
	const float Stride = bCustomClips ? 80.f : 78.f;
	const FVector Loc = GetActorLocation();
	const float Yaw = GetActorRotation().Yaw;
	while (StepAccumulator >= Stride)
	{
		StepAccumulator -= Stride;
		bNextStepLeft = !bNextStepLeft;
		const FVector Feet(Loc.X, Loc.Y, Loc.Z - Capsule->GetScaledCapsuleHalfHeight());
		if (WorldData.IsValid() && WorldData->IsWater2D(FVector2D(Feet.X, Feet.Y), 25.f))
		{
			continue; // no prints in water
		}
		Prints->AddFootprint(Feet, Yaw, bNextStepLeft);
	}
}

void AKronenfallCharacter::AddCameraKick(float PitchDeg, float RollDeg)
{
	CameraKickPitch = PitchDeg;
	CameraKickRoll = RollDeg;
	CameraKickTime = 0.0001f;
}

void AKronenfallCharacter::UpdateCameraKick(float DeltaSeconds)
{
	if (!CameraBoom)
	{
		return;
	}
	if (CameraKickTime <= 0.f)
	{
		if (bCameraKickWasActive)
		{
			CameraBoom->SetRelativeRotation(FRotator::ZeroRotator);
			bCameraKickWasActive = false;
		}
		return;
	}
	CameraKickTime += DeltaSeconds;
	const float T = FMath::Clamp(CameraKickTime / 0.24f, 0.f, 1.f);
	const float Env = FMath::Square(1.f - T) * FMath::Sin(T * PI);
	CameraBoom->SetRelativeRotation(FRotator(CameraKickPitch * Env, 0.f, CameraKickRoll * Env));
	bCameraKickWasActive = true;
	if (T >= 1.f)
	{
		CameraKickTime = 0.f;
	}
}
