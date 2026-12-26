#include "World/KronenfallArena.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AKronenfallArena::AKronenfallArena()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);

	ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> FloorMatFinder(TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray.MI_PrototypeGrid_Gray"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> WallMatFinder(TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray_02.MI_PrototypeGrid_Gray_02"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> DarkMatFinder(TEXT("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_TopDark.MI_PrototypeGrid_TopDark"));
	ConstructorHelpers::FObjectFinder<UMaterialInterface> BasicMatFinder(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	UStaticMesh* Cube = CubeFinder.Object;
	UMaterialInterface* FloorMat = FloorMatFinder.Succeeded() ? FloorMatFinder.Object : BasicMatFinder.Object;
	UMaterialInterface* WallMat = WallMatFinder.Succeeded() ? WallMatFinder.Object : BasicMatFinder.Object;
	UMaterialInterface* DarkMat = DarkMatFinder.Succeeded() ? DarkMatFinder.Object : BasicMatFinder.Object;

	// 40 x 40 m fighting floor, top surface at Z = 0.
	Floor = BuildBox(TEXT("Floor"), FVector(0.f, 0.f, -22.f), FVector(42.f, 42.f, 0.44f), Cube, FloorMat, true);
	CenterCircle = BuildBox(TEXT("CenterCircle"), FVector(0.f, 0.f, 1.f), FVector(9.f, 9.f, 0.02f), Cube, DarkMat, false);

	// Perimeter walls (320 cm high, 50 cm thick) at +/-2050 cm.
	BuildBox(TEXT("WallNorth"), FVector(0.f, 2050.f, 160.f), FVector(42.4f, 0.5f, 3.2f), Cube, WallMat, true);
	BuildBox(TEXT("WallSouth"), FVector(0.f, -2050.f, 160.f), FVector(42.4f, 0.5f, 3.2f), Cube, WallMat, true);
	BuildBox(TEXT("WallEast"), FVector(2050.f, 0.f, 160.f), FVector(0.5f, 42.4f, 3.2f), Cube, WallMat, true);
	BuildBox(TEXT("WallWest"), FVector(-2050.f, 0.f, 160.f), FVector(0.5f, 42.4f, 3.2f), Cube, WallMat, true);

	// Four corner pillars (cover + silhouette).
	BuildBox(TEXT("PillarNE"), FVector(1650.f, 1650.f, 230.f), FVector(1.8f, 1.8f, 4.6f), Cube, WallMat, true);
	BuildBox(TEXT("PillarNW"), FVector(-1650.f, 1650.f, 230.f), FVector(1.8f, 1.8f, 4.6f), Cube, WallMat, true);
	BuildBox(TEXT("PillarSE"), FVector(1650.f, -1650.f, 230.f), FVector(1.8f, 1.8f, 4.6f), Cube, WallMat, true);
	BuildBox(TEXT("PillarSW"), FVector(-1650.f, -1650.f, 230.f), FVector(1.8f, 1.8f, 4.6f), Cube, WallMat, true);

	// Low cover blocks (140 cm high, can be jumped on).
	BuildBox(TEXT("CoverNE"), FVector(800.f, 1000.f, 70.f), FVector(2.4f, 1.6f, 1.4f), Cube, DarkMat, true);
	BuildBox(TEXT("CoverNW"), FVector(-800.f, 1000.f, 70.f), FVector(2.4f, 1.6f, 1.4f), Cube, DarkMat, true);
	BuildBox(TEXT("CoverSE"), FVector(800.f, -1000.f, 70.f), FVector(2.4f, 1.6f, 1.4f), Cube, DarkMat, true);
	BuildBox(TEXT("CoverSW"), FVector(-800.f, -1000.f, 70.f), FVector(2.4f, 1.6f, 1.4f), Cube, DarkMat, true);

	// Two narrow central pylons.
	BuildBox(TEXT("PylonNorth"), FVector(0.f, 1400.f, 150.f), FVector(0.8f, 0.8f, 3.0f), Cube, DarkMat, true);
	BuildBox(TEXT("PylonSouth"), FVector(0.f, -1400.f, 150.f), FVector(0.8f, 0.8f, 3.0f), Cube, DarkMat, true);

	// Daylight: sun, sky atmosphere, real-time skylight and light haze.
	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetRelativeRotation(FRotator(-48.f, 35.f, 0.f));
	Sun->SetIntensity(7.0f);
	Sun->SetLightColor(FLinearColor(1.f, 0.93f, 0.82f));
	Sun->DynamicShadowDistanceMovableLight = 12000.f;
	Sun->bUseTemperature = false;

	SkyAtmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("SkyAtmosphere"));
	SkyAtmosphere->SetupAttachment(Root);
	SkyAtmosphere->SetMobility(EComponentMobility::Movable);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->bRealTimeCapture = true;
	SkyLight->SetIntensity(1.0f);

	HeightFog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("HeightFog"));
	HeightFog->SetupAttachment(Root);
	HeightFog->SetMobility(EComponentMobility::Movable);
	HeightFog->SetFogDensity(0.006f);
	HeightFog->SetFogHeightFalloff(0.2f);
}

UStaticMeshComponent* AKronenfallArena::BuildBox(FName Name, const FVector& Location, const FVector& Scale, UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollision)
{
	UStaticMeshComponent* Box = CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Box->SetupAttachment(Root);
	Box->SetStaticMesh(Mesh);
	Box->SetRelativeLocation(Location);
	Box->SetRelativeScale3D(Scale);
	Box->SetMobility(EComponentMobility::Static);
	if (Material)
	{
		Box->SetMaterial(0, Material);
	}
	Box->SetCollisionEnabled(bCollision ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	Box->SetGenerateOverlapEvents(false);
	return Box;
}
