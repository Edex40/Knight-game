#include "World/KronenfallWeather.h"
#include "Kronenfall.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AKronenfallWeather::AKronenfallWeather()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	RainUpper = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainUpper"));
	RainUpper->SetupAttachment(Root);
	RainLower = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RainLower"));
	RainLower->SetupAttachment(Root);

	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> RainMatFinder(TEXT("/Game/Kronenfall/Materials/M_KFRain.M_KFRain"));
	RainMaterial = RainMatFinder.Object;
	for (UInstancedStaticMeshComponent* Comp : {RainUpper.Get(), RainLower.Get()})
	{
		Comp->SetMobility(EComponentMobility::Movable);
		if (CubeFinder.Succeeded())
		{
			Comp->SetStaticMesh(CubeFinder.Object);
		}
		if (RainMaterial)
		{
			Comp->SetMaterial(0, RainMaterial);
		}
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->bDisableCollision = true;
		Comp->SetCastShadow(false);
		Comp->bAffectDistanceFieldLighting = false;
		Comp->bAffectDynamicIndirectLighting = false;
		Comp->bUseAsOccluder = false;
		Comp->SetReceivesDecals(false);
	}
}

void AKronenfallWeather::BeginPlay()
{
	Super::BeginPlay();
	BuildRain();

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			Sun = *It;
			if (ULightComponent* Light = It->GetLightComponent())
			{
				BaseSunIntensity = Light->Intensity;
			}
			break;
		}
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			Fog = *It;
			if (UExponentialHeightFogComponent* FogComp = It->GetComponent())
			{
				BaseFogDensity = FogComp->FogDensity;
			}
			break;
		}
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			Sky = *It;
			if (USkyLightComponent* SkyComp = It->GetLightComponent())
			{
				BaseSkyIntensity = SkyComp->Intensity;
			}
			break;
		}
	}
	ApplySkyMood();
}

void AKronenfallWeather::BuildRain()
{
	if (bRainBuilt)
	{
		return;
	}
	bRainBuilt = true;
	FRandomStream Rng(20261225);
	const float Half = AreaCm * 0.5f;
	for (int32 Layer = 0; Layer < 2; ++Layer)
	{
		UInstancedStaticMeshComponent* Comp = Layer == 0 ? RainUpper.Get() : RainLower.Get();
		if (!Comp)
		{
			continue;
		}
		Comp->ClearInstances();
		TArray<FTransform> Transforms;
		Transforms.Reserve(DropCount);
		for (int32 i = 0; i < DropCount; ++i)
		{
			const FVector Loc(Rng.FRandRange(-Half, Half), Rng.FRandRange(-Half, Half), Rng.FRandRange(0.f, TileHeightCm));
			// Wind slant; the streak is a 4.5 mm x 4.5 mm x ~45 cm cube.
			const FRotator Rot(Rng.FRandRange(7.f, 13.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-3.f, 3.f));
			const float Len = Rng.FRandRange(0.32f, 0.62f);
			Transforms.Emplace(Rot, Loc, FVector(0.0045f, 0.0045f, Len));
		}
		Comp->AddInstances(Transforms, false, true);
		Comp->SetVisibility(bRaining);
	}
}

void AKronenfallWeather::SetRaining(bool bNewRaining)
{
	bRaining = bNewRaining;
	BuildRain();
	for (UInstancedStaticMeshComponent* Comp : {RainUpper.Get(), RainLower.Get()})
	{
		if (Comp)
		{
			Comp->SetVisibility(bRaining);
		}
	}
	ApplySkyMood();
}

void AKronenfallWeather::ApplySkyMood()
{
	if (ADirectionalLight* SunActor = Sun.Get())
	{
		if (ULightComponent* Light = SunActor->GetLightComponent())
		{
			if (BaseSunIntensity >= 0.f)
			{
				Light->SetIntensity(bRaining ? BaseSunIntensity * 0.42f : BaseSunIntensity);
			}
		}
	}
	if (AExponentialHeightFog* FogActor = Fog.Get())
	{
		if (UExponentialHeightFogComponent* FogComp = FogActor->GetComponent())
		{
			if (BaseFogDensity >= 0.f)
			{
				FogComp->SetFogDensity(bRaining ? BaseFogDensity * 2.4f : BaseFogDensity);
			}
		}
	}
	if (ASkyLight* SkyActor = Sky.Get())
	{
		if (USkyLightComponent* SkyComp = SkyActor->GetLightComponent())
		{
			if (BaseSkyIntensity >= 0.f)
			{
				SkyComp->SetIntensity(bRaining ? BaseSkyIntensity * 0.72f : BaseSkyIntensity);
			}
		}
	}
}

void AKronenfallWeather::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || !bRaining)
	{
		return;
	}
	Elapsed += DeltaSeconds;

	FVector Focus = FVector::ZeroVector;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			Focus = PC->PlayerCameraManager->GetCameraLocation();
		}
		else if (APawn* Pawn = PC->GetPawn())
		{
			Focus = Pawn->GetActorLocation();
		}
	}

	const float Phase = FMath::Fmod(Elapsed * FallSpeed, TileHeightCm);
	// Upper tile: [Base, Base + TileHeight), lower tile: [Base - TileHeight, Base).
	const float Base = Focus.Z + 300.f - Phase;
	if (RainUpper)
	{
		RainUpper->SetWorldLocation(FVector(Focus.X, Focus.Y, Base));
	}
	if (RainLower)
	{
		RainLower->SetWorldLocation(FVector(Focus.X, Focus.Y, Base - TileHeightCm));
	}
}
