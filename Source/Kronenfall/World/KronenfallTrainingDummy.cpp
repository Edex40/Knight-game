#include "World/KronenfallTrainingDummy.h"
#include "AbilitySystem/KronenfallAttributeSet.h"
#include "AbilitySystem/KronenfallGameplayEffects.h"
#include "Characters/KronenfallCharacter.h"
#include "Kronenfall.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameplayEffectTypes.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AKronenfallTrainingDummy::AKronenfallTrainingDummy()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;

	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	SetRootComponent(Capsule);
	Capsule->InitCapsuleSize(40.f, 92.f);
	Capsule->SetCollisionObjectType(ECC_Pawn);
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Capsule->SetCollisionResponseToAllChannels(ECR_Block);
	Capsule->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderFinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	ConstructorHelpers::FObjectFinder<UStaticMesh> SphereFinder(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> DarkMatFinder(TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_TopDark.MI_PrototypeGrid_TopDark"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> GrayMatFinder(TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray.MI_PrototypeGrid_Gray"));

	auto SetupPart = [this](UStaticMeshComponent* Part, const FVector& Location, const FVector& Scale, UStaticMesh* Mesh, UMaterialInterface* Material)
	{
		Part->SetupAttachment(Capsule);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		if (Mesh)
		{
			Part->SetStaticMesh(Mesh);
		}
		if (Material)
		{
			Part->SetMaterial(0, Material);
		}
	};

	BasePlate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BasePlate"));
	Pole = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pole"));
	Torso = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Torso"));
	Arms = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Arms"));
	Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));

	UMaterialInterface* DarkMat = DarkMatFinder.Succeeded() ? DarkMatFinder.Object : BasicMatFinder.Object;
	UMaterialInterface* GrayMat = GrayMatFinder.Succeeded() ? GrayMatFinder.Object : BasicMatFinder.Object;

	SetupPart(BasePlate, FVector(0.f, 0.f, -82.f), FVector(0.9f, 0.9f, 0.14f), CubeFinder.Object, DarkMat);
	SetupPart(Pole, FVector(0.f, 0.f, -20.f), FVector(0.14f, 0.14f, 1.3f), CylinderFinder.Object, GrayMat);
	SetupPart(Torso, FVector(0.f, 0.f, 25.f), FVector(0.55f, 0.34f, 0.55f), CubeFinder.Object, DarkMat);
	SetupPart(Arms, FVector(0.f, 0.f, 42.f), FVector(1.5f, 0.18f, 0.18f), CubeFinder.Object, GrayMat);
	SetupPart(Head, FVector(0.f, 0.f, 70.f), FVector(0.42f, 0.42f, 0.42f), SphereFinder.Object, DarkMat);

	AbilitySystem = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystem"));
	AbilitySystem->SetIsReplicated(true);
	AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

	Attributes = CreateDefaultSubobject<UKronenfallAttributeSet>(TEXT("Attributes"));
}

UAbilitySystemComponent* AKronenfallTrainingDummy::GetAbilitySystemComponent() const
{
	return AbilitySystem;
}

void AKronenfallTrainingDummy::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AKronenfallTrainingDummy, ReplicatedHealth);
	DOREPLIFETIME(AKronenfallTrainingDummy, ReplicatedMaxHealth);
}

void AKronenfallTrainingDummy::BeginPlay()
{
	Super::BeginPlay();
	InitializeAbilitySystem();
}

void AKronenfallTrainingDummy::InitializeAbilitySystem()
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

	if (HasAuthority())
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UKronenfallAttributeSet::GetHealthAttribute())
			.AddUObject(this, &AKronenfallTrainingDummy::OnHealthChanged);
		ReplicatedHealth = Attributes->GetHealth();
		ReplicatedMaxHealth = Attributes->GetMaxHealth();
	}
}

float AKronenfallTrainingDummy::GetHealthFraction() const
{
	return ReplicatedMaxHealth > KINDA_SMALL_NUMBER
		? FMath::Clamp(ReplicatedHealth / ReplicatedMaxHealth, 0.f, 1.f)
		: 0.f;
}

void AKronenfallTrainingDummy::OnHealthChanged(const FOnAttributeChangeData& Data)
{
	if (HasAuthority())
	{
		ReplicatedHealth = Data.NewValue;
	}
}

void AKronenfallTrainingDummy::ReceiveHit(AKronenfallCharacter* Attacker, float Damage, const FVector& HitLocation, const FVector& Forward)
{
	if (!HasAuthority() || !AbilitySystem || ReplicatedHealth <= 0.f || Damage <= 0.f)
	{
		return;
	}

	UAbilitySystemComponent* AttackerASC = Attacker ? Attacker->GetAbilitySystemComponent() : nullptr;
	UAbilitySystemComponent* SourceASC = AttackerASC ? AttackerASC : AbilitySystem.Get();
	KronenfallApplyDamage(SourceASC, AbilitySystem, Damage, Attacker ? static_cast<AActor*>(Attacker) : static_cast<AActor*>(this));

	ReplicatedHealth = Attributes ? Attributes->GetHealth() : FMath::Max(0.f, ReplicatedHealth - Damage);
	const bool bDefeated = ReplicatedHealth <= 0.f;
	if (bDefeated)
	{
		ReplicatedHealth = 0.f;
		GetWorld()->GetTimerManager().SetTimer(ResetTimerHandle, this, &AKronenfallTrainingDummy::ResetDummy, 1.6f, false);
	}

	Multicast_HitFeedback(HitLocation, Damage, bDefeated);

	if (Attacker)
	{
		if (bDefeated)
		{
			Attacker->ShowOwnerMessage(TEXT("TRAININGSPUPPE ZERSTOERT"), FLinearColor(1.f, 0.82f, 0.35f), 1.2f);
		}
		else
		{
			Attacker->ShowOwnerMessage(FString::Printf(TEXT("TREFFER -%d"), FMath::RoundToInt(Damage)), FLinearColor(1.f, 0.85f, 0.35f), 0.8f);
		}
	}
}

void AKronenfallTrainingDummy::ResetDummy()
{
	if (!HasAuthority() || !AbilitySystem || !Attributes)
	{
		return;
	}

	AbilitySystem->SetNumericAttributeBase(UKronenfallAttributeSet::GetHealthAttribute(), Attributes->GetMaxHealth());
	ReplicatedHealth = Attributes->GetHealth();
	ReplicatedMaxHealth = Attributes->GetMaxHealth();
}

void AKronenfallTrainingDummy::Multicast_HitFeedback_Implementation(const FVector& HitLocation, float Damage, bool bDefeated)
{
	if (!Torso)
	{
		return;
	}

	Torso->SetRelativeRotation(FRotator(0.f, 0.f, bDefeated ? 30.f : 12.f));
	if (Arms)
	{
		Arms->SetRelativeRotation(FRotator(bDefeated ? 25.f : 8.f, 0.f, 0.f));
	}

	GetWorld()->GetTimerManager().SetTimer(
		WobbleTimerHandle,
		FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (Torso) Torso->SetRelativeRotation(FRotator::ZeroRotator);
			if (Arms) Arms->SetRelativeRotation(FRotator::ZeroRotator);
		}),
		0.18f,
		false);
}
