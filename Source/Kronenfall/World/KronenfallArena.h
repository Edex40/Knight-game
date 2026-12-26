#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KronenfallArena.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UDirectionalLightComponent;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UExponentialHeightFogComponent;

/**
 * "Der Hof": runtime-built 40 x 40 m greybox arena with cover, pillars, sun, sky and fog.
 * Spawned once by the GameMode and replicated to all clients. No level asset setup needed
 * beyond an empty map.
 */
UCLASS()
class AKronenfallArena : public AActor
{
	GENERATED_BODY()

public:
	AKronenfallArena();

protected:
	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<UStaticMeshComponent> Floor;

	UPROPERTY(VisibleAnywhere, Category = "Arena")
	TObjectPtr<UStaticMeshComponent> CenterCircle;

	UPROPERTY(VisibleAnywhere, Category = "Lighting")
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere, Category = "Lighting")
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere, Category = "Lighting")
	TObjectPtr<USkyAtmosphereComponent> SkyAtmosphere;

	UPROPERTY(VisibleAnywhere, Category = "Lighting")
	TObjectPtr<UExponentialHeightFogComponent> HeightFog;

	UStaticMeshComponent* BuildBox(FName Name, const FVector& Location, const FVector& Scale, UStaticMesh* Mesh, UMaterialInterface* Material, bool bCollision = true);
};
