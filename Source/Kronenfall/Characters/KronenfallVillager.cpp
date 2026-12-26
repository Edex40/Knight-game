#include "Characters/KronenfallVillager.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Weapon mounting on the knight-pack rig (17 bones, imported glTF; mesh space: +X = character left,
	// +Y = front, +Z = up). Offsets are in centimetres.
	constexpr float VillagerShieldScale = 0.80f;
	constexpr float VillagerSwordGripY = -36.0f;

	// Rotation whose Y axis is YAxis and Z axis is ZAxis.
	FQuat VillagerYZRotation(const FVector& YAxis, const FVector& ZAxis)
	{
		const FVector Y = YAxis.GetSafeNormal();
		const FVector Z = (ZAxis - Y * FVector::DotProduct(ZAxis, Y)).GetSafeNormal();
		return FRotationMatrix::MakeFromYZ(Y, Z).ToQuat();
	}
}

AKronenfallVillager::AKronenfallVillager()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetCanBeDamaged(false);
	SetNetCullDistanceSquared(FMath::Square(14000.f));

	GetCapsuleComponent()->InitCapsuleSize(38.f, 92.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bRunPhysicsWithNoController = true;
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0.f, 220.f, 0.f);
	Move->MaxWalkSpeed = 160.f;
	Move->MaxAcceleration = 900.f;
	Move->BrakingDecelerationWalking = 900.f;
	Move->MaxStepHeight = 45.f;
	Move->SetWalkableFloorAngle(46.f);
	Move->bCanWalkOffLedges = true;

	// Knight-pack models (vinish.dev, CC BY 4.0). Each import brings its own skeleton and clips.
	auto AddModel = [this](const TCHAR* Base, bool bInFemale, bool bShield)
	{
		const FString Root = FString::Printf(TEXT("/Game/Characters/Knights/%s/SkeletalMeshes/%s"), Base, Base);
		FVillagerKnightModel Model;
		Model.Mesh = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("%s.%s"), *Root, Base));
		Model.Idle = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%sIdle.%sIdle"), *Root, Base));
		Model.Walk = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%sWalk.%sWalk"), *Root, Base));
		Model.Run = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%sRun.%sRun"), *Root, Base));
		Model.bFemale = bInFemale;
		Model.bHasShield = bShield;
		Models.Add(MoveTemp(Model));
	};
	AddModel(TEXT("great-helm-knight"), false, true);
	AddModel(TEXT("chain-mail-knight"), false, true);
	AddModel(TEXT("plate-armour-knight"), false, false);
	AddModel(TEXT("black-knight"), false, true);
	AddModel(TEXT("knight-commander"), true, false);
	AddModel(TEXT("knight-errant"), true, false);
	AddModel(TEXT("lady-knight"), true, true);

	if (Models.Num() > 0 && Models[0].Mesh)
	{
		GetMesh()->SetSkeletalMeshAsset(Models[0].Mesh);
	}

	// The knight-pack glTF models face +Y after import, so yaw -90 makes them face the actor forward (+X).
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -92.f), FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetCollisionProfileName(TEXT("CharacterMesh"));
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	UStaticMesh* SwordMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Megascans/3D_Assets/Sword/SM_Sword.SM_Sword"));
	UStaticMesh* BodyMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/KiteShield/kite_shield_body1.kite_shield_body1"));
	UStaticMesh* TrimMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/KiteShield/kite_shield_metal_trim.kite_shield_metal_trim"));
	UStaticMesh* ClampsMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/KiteShield/kite_shield_clamps_and_bolts.kite_shield_clamps_and_bolts"));

	SwordInHand = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SwordInHand"));
	SwordInHand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SwordInHand->SetGenerateOverlapEvents(false);
	SwordInHand->SetStaticMesh(SwordMesh);

	ExtraShieldBody = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExtraShieldBody"));
	ExtraShieldBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExtraShieldBody->SetGenerateOverlapEvents(false);
	ExtraShieldBody->SetStaticMesh(BodyMesh);

	ExtraShieldTrim = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExtraShieldTrim"));
	ExtraShieldTrim->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExtraShieldTrim->SetGenerateOverlapEvents(false);
	ExtraShieldTrim->SetStaticMesh(TrimMesh);

	ExtraShieldClamps = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ExtraShieldClamps"));
	ExtraShieldClamps->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ExtraShieldClamps->SetGenerateOverlapEvents(false);
	ExtraShieldClamps->SetStaticMesh(ClampsMesh);

	DisplayName = TEXT("DORFBEWOHNER");
}

void AKronenfallVillager::ConfigureVillager(const FString& InName, float InWanderRadius, float InWalkSpeed, bool bInFemale, float InBodyScale, float InMinGroundZ, float InMaxGroundZ, int32 InModelIndex)
{
	DisplayName = InName;
	bFemale = bInFemale;
	ForcedModel = InModelIndex;
	BodyScale = FMath::Clamp(InBodyScale, 0.82f, 1.12f);
	WanderRadius = FMath::Max(120.f, InWanderRadius);
	MinGroundZ = InMinGroundZ;
	MaxGroundZ = InMaxGroundZ;
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->MaxWalkSpeed = FMath::Clamp(InWalkSpeed, 90.f, 260.f);
	}
	HomeLocation = GetActorLocation();
	IdleUntilTime = GetWorld() ? GetWorld()->GetTimeSeconds() + FMath::FRandRange(0.2f, 3.5f) : 0.f;
	ApplyIdentity();
}

void AKronenfallVillager::BeginPlay()
{
	Super::BeginPlay();
	ApplyIdentity();
	if (HasAuthority())
	{
		HomeLocation = GetActorLocation();
		StuckCheckLocation = HomeLocation;
	}
}

void AKronenfallVillager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AKronenfallVillager, DisplayName);
	DOREPLIFETIME(AKronenfallVillager, bFemale);
	DOREPLIFETIME(AKronenfallVillager, BodyScale);
	DOREPLIFETIME(AKronenfallVillager, ForcedModel);
}

void AKronenfallVillager::OnRep_Identity()
{
	ApplyIdentity();
}

void AKronenfallVillager::ApplyIdentity()
{
	SetActorScale3D(FVector(BodyScale));
	if (Models.Num() == 0)
	{
		return;
	}

	// Deterministic look from the replicated name and gender: server and clients pick the same model.
	// A forced model index (showcase / test) wins over the hash.
	int32 Pick = INDEX_NONE;
	if (Models.IsValidIndex(ForcedModel) && Models[ForcedModel].Mesh)
	{
		Pick = ForcedModel;
	}
	else
	{
		TArray<int32> Candidates;
		for (int32 Index = 0; Index < Models.Num(); ++Index)
		{
			if (Models[Index].bFemale == bFemale && Models[Index].Mesh)
			{
				Candidates.Add(Index);
			}
		}
		if (Candidates.Num() > 0)
		{
			Pick = Candidates[GetTypeHash(DisplayName) % static_cast<uint32>(Candidates.Num())];
		}
	}
	if (Pick == INDEX_NONE)
	{
		return;
	}
	ApplyModel(Pick);
}

void AKronenfallVillager::ApplyModel(int32 Index)
{
	if (!Models.IsValidIndex(Index))
	{
		return;
	}
	FVillagerKnightModel& Model = Models[Index];
	USkeletalMeshComponent* CharacterMesh = GetMesh();
	if (!CharacterMesh || !Model.Mesh)
	{
		return;
	}
	if (ActiveModel == Index && CharacterMesh->GetSkeletalMeshAsset() == Model.Mesh)
	{
		return;
	}

	ActiveModel = Index;
	CharacterMesh->SetSkeletalMeshAsset(Model.Mesh);
	CharacterMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	CharacterMesh->SetAnimInstanceClass(UAnimSingleNodeInstance::StaticClass());
	if (!Cast<UAnimSingleNodeInstance>(CharacterMesh->GetAnimInstance()))
	{
		CharacterMesh->InitAnim(true);
	}
	AnimState = 0;
	// Attach after the idle pose has been evaluated so the mounts are computed from real bone poses.
	GearAttachTime = GetWorld() ? GetWorld()->GetTimeSeconds() + 0.3f : 0.f;
	bGearDirty = true;

	if (UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(CharacterMesh->GetAnimInstance()))
	{
		if (Model.Idle)
		{
			SingleNode->SetAnimationAsset(Model.Idle, true, 1.f);
			SingleNode->SetPlaying(true);
			AnimState = 1;
		}
	}
}

void AKronenfallVillager::AttachGear(bool bHasBuiltInShield)
{
	USkeletalMeshComponent* CharacterMesh = GetMesh();
	if (!CharacterMesh)
	{
		return;
	}

	// The glTF import bakes its own bone axes, so the relative mounts are derived from bone
	// positions in mesh space: blend the weapon's wanted rest orientation with the actual bone frame.
	const FName HandR = CharacterMesh->GetBoneIndex(TEXT("Hand_R")) != INDEX_NONE ? FName(TEXT("Hand_R")) : FName(TEXT("hand_r"));
	const FName LowerR = CharacterMesh->GetBoneIndex(TEXT("LowerArm_R")) != INDEX_NONE ? FName(TEXT("LowerArm_R")) : FName(TEXT("lowerarm_r"));
	const FName LowerL = CharacterMesh->GetBoneIndex(TEXT("LowerArm_L")) != INDEX_NONE ? FName(TEXT("LowerArm_L")) : FName(TEXT("lowerarm_l"));
	const FName HandL = CharacterMesh->GetBoneIndex(TEXT("Hand_L")) != INDEX_NONE ? FName(TEXT("Hand_L")) : FName(TEXT("hand_l"));

	if (SwordInHand && CharacterMesh->GetBoneIndex(HandR) != INDEX_NONE)
	{
		const FTransform HandT = CharacterMesh->GetSocketTransform(HandR, RTS_Component);
		const FVector Wrist = HandT.GetLocation();
		FVector ArmDir(0.f, 0.f, -1.f);
		if (CharacterMesh->GetBoneIndex(LowerR) != INDEX_NONE)
		{
			ArmDir = (Wrist - CharacterMesh->GetSocketTransform(LowerR, RTS_Component).GetLocation()).GetSafeNormal();
		}
		const FVector Palm = Wrist + ArmDir * 9.f;
		// Blade forward and about 30 degrees down, flat of the blade sideways.
		const FQuat Desired = VillagerYZRotation(FVector(0.f, 0.86f, -0.51f), FVector(1.f, 0.f, 0.f));
		const FQuat RelRot = HandT.GetRotation().Inverse() * Desired;
		const FVector RelLoc = HandT.GetRotation().Inverse().RotateVector(Palm + FVector(0.f, 0.f, 1.f) - Wrist)
			- RelRot.RotateVector(FVector(0.f, VillagerSwordGripY, 0.f));
		SwordInHand->AttachToComponent(CharacterMesh, FAttachmentTransformRules::KeepRelativeTransform, HandR);
		SwordInHand->SetRelativeLocationAndRotation(RelLoc, RelRot);
		SwordInHand->SetRelativeScale3D(FVector(1.f));
		SwordInHand->SetVisibility(true);
	}

	UStaticMeshComponent* ShieldParts[] = {ExtraShieldBody, ExtraShieldTrim, ExtraShieldClamps};
	const bool bShowExtraShield = !bHasBuiltInShield;
	if (CharacterMesh->GetBoneIndex(LowerL) == INDEX_NONE)
	{
		for (UStaticMeshComponent* Part : ShieldParts)
		{
			if (Part)
			{
				Part->SetVisibility(false);
			}
		}
		return;
	}

	// Shield strapped to the left forearm: top towards the elbow, painted face away from the body.
	const FTransform ForeT = CharacterMesh->GetSocketTransform(LowerL, RTS_Component);
	const FVector Elbow = ForeT.GetLocation();
	FVector ArmPoint = Elbow + FVector(0.f, 0.f, -18.f);
	FVector ToElbow(0.f, 0.f, 1.f);
	if (CharacterMesh->GetBoneIndex(HandL) != INDEX_NONE)
	{
		const FVector Wrist = CharacterMesh->GetSocketTransform(HandL, RTS_Component).GetLocation();
		ToElbow = (Elbow - Wrist).GetSafeNormal();
		ArmPoint = FMath::Lerp(Elbow, Wrist, 0.35f);
	}
	// The knight-pack glTF meshes face +Y in mesh space (see the yaw -90 above), so the painted face
	// of the shield points along +Y, not along +X.
	const FVector FaceAxis(0.f, 1.f, 0.f);
	FVector Out = FaceAxis - ToElbow * FVector::DotProduct(FaceAxis, ToElbow);
	if (!Out.Normalize())
	{
		Out = FaceAxis;
	}
	const FQuat Desired = VillagerYZRotation(Out, ToElbow);
	const FQuat RelRot = ForeT.GetRotation().Inverse() * Desired;
	const FVector Center = ArmPoint + Out * 5.f + ToElbow * 5.f;
	const FVector RelLoc = ForeT.GetRotation().Inverse().RotateVector(Center - Elbow);
	for (UStaticMeshComponent* Part : ShieldParts)
	{
		if (!Part)
		{
			continue;
		}
		Part->AttachToComponent(CharacterMesh, FAttachmentTransformRules::KeepRelativeTransform, LowerL);
		Part->SetRelativeLocationAndRotation(RelLoc, RelRot);
		Part->SetRelativeScale3D(FVector(VillagerShieldScale));
		Part->SetVisibility(bShowExtraShield);
	}
}

void AKronenfallVillager::UpdateVillagerAnim()
{
	USkeletalMeshComponent* CharacterMesh = GetMesh();
	if (!CharacterMesh || !Models.IsValidIndex(ActiveModel) || GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	UAnimSingleNodeInstance* SingleNode = Cast<UAnimSingleNodeInstance>(CharacterMesh->GetAnimInstance());
	const FVillagerKnightModel& Model = Models[ActiveModel];
	if (!SingleNode || !Model.Idle)
	{
		return;
	}
	if (bGearDirty && GetWorld() && GetWorld()->GetTimeSeconds() >= GearAttachTime)
	{
		bGearDirty = false;
		AttachGear(Model.bHasShield);
	}

	const float Speed = GetVelocity().Size2D();
	uint8 Desired = 1;
	float Rate = 1.f;
	UAnimSequence* Seq = Model.Idle;
	if (Speed > 230.f)
	{
		Desired = 3;
		Seq = Model.Run ? Model.Run : Model.Idle;
		Rate = FMath::Clamp(Speed / 300.f, 0.8f, 1.5f);
	}
	else if (Speed > 18.f)
	{
		Desired = 2;
		Seq = Model.Walk ? Model.Walk : Model.Idle;
		Rate = FMath::Clamp(Speed / 125.f, 0.7f, 1.5f);
	}

	if (AnimState != Desired)
	{
		AnimState = Desired;
		SingleNode->SetAnimationAsset(Seq, true, Rate);
		SingleNode->SetPosition(0.f, false);
		SingleNode->SetPlaying(true);
	}
	else if (Desired == 2 || Desired == 3)
	{
		SingleNode->SetPlayRate(Rate);
	}
}

bool AKronenfallVillager::FindGroundZ(const FVector2D& XY, float& OutZ) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const FVector Start(XY.X, XY.Y, HomeLocation.Z + 3500.f);
	const FVector End(XY.X, XY.Y, HomeLocation.Z - 4500.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KronenfallVillagerGround), false, this);
	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		return false;
	}
	if (Hit.ImpactNormal.Z < 0.86f)
	{
		return false;
	}
	if (Hit.ImpactPoint.Z < MinGroundZ || Hit.ImpactPoint.Z > MaxGroundZ)
	{
		return false;
	}
	OutZ = Hit.ImpactPoint.Z;
	return true;
}

void AKronenfallVillager::PickNewDestination()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (int32 Attempt = 0; Attempt < 10; ++Attempt)
	{
		const float Angle = FMath::FRandRange(0.f, 2.f * PI);
		const float Distance = FMath::Sqrt(FMath::FRand()) * WanderRadius;
		const FVector2D Candidate(HomeLocation.X + FMath::Cos(Angle) * Distance, HomeLocation.Y + FMath::Sin(Angle) * Distance);

		float GroundZ = 0.f;
		if (!FindGroundZ(Candidate, GroundZ))
		{
			continue;
		}
		const FVector CurrentLocation = GetActorLocation();
		if (FVector2D::DistSquared(Candidate, FVector2D(CurrentLocation.X, CurrentLocation.Y)) < FMath::Square(180.f))
		{
			continue;
		}

		Destination = FVector(Candidate.X, Candidate.Y, GroundZ);
		bWalking = true;
		StuckTime = 0.f;
		StuckCheckLocation = GetActorLocation();
		return;
	}

	IdleUntilTime = World->GetTimeSeconds() + FMath::FRandRange(1.0f, 2.5f);
}

void AKronenfallVillager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UpdateVillagerAnim();

	UWorld* World = GetWorld();
	if (!HasAuthority() || !World)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();

	if (!bWalking)
	{
		if (Now >= IdleUntilTime)
		{
			PickNewDestination();
		}
		return;
	}

	const FVector Location = GetActorLocation();
	FVector ToDestination = Destination - Location;
	ToDestination.Z = 0.f;
	const float Distance = ToDestination.Size();
	if (Distance < 70.f)
	{
		bWalking = false;
		IdleUntilTime = Now + FMath::FRandRange(2.2f, 6.5f);
		return;
	}

	StuckTime += DeltaSeconds;
	if (StuckTime > 1.6f)
	{
		if (FVector::DistSquared2D(Location, StuckCheckLocation) < FMath::Square(30.f))
		{
			bWalking = false;
			IdleUntilTime = Now + FMath::FRandRange(0.4f, 1.2f);
			return;
		}
		StuckCheckLocation = Location;
		StuckTime = 0.f;
	}

	AddMovementInput(ToDestination / Distance, 1.f);
}
