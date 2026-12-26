#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KronenfallWeather.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class ADirectionalLight;
class AExponentialHeightFog;
class ASkyLight;

/**
 * Rain weather for the open world.
 *
 * The rain is one instanced mesh of thin streaks (engine cube, unlit translucent material M_KFRain)
 * in two stacked tiles around the camera. The tiles only move down every frame (fall speed modulo
 * tile height) and follow the camera in X/Y, so the whole rain costs 2 component moves and 0 instance
 * updates per frame. When rain is active the sun dims and the height fog gets denser.
 * Switch: -KFWeather=clear|rain on the command line (default: rain), or SetRaining(bool).
 */
UCLASS()
class KRONENFALL_API AKronenfallWeather : public AActor
{
	GENERATED_BODY()

public:
	AKronenfallWeather();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Enables or disables rain (visible streaks + overcast light/fog). */
	UFUNCTION(BlueprintCallable, Category = "Kronenfall|Wetter")
	void SetRaining(bool bNewRaining);

	UFUNCTION(BlueprintPure, Category = "Kronenfall|Wetter")
	bool IsRaining() const { return bRaining; }

	/** Streak instances per tile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Wetter")
	int32 DropCount = 1500;

	/** Edge length of the rain square around the camera in cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Wetter")
	float AreaCm = 3400.f;

	/** Height of one tile in cm; the lower tile is stacked below it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Wetter")
	float TileHeightCm = 1600.f;

	/** Fall speed in cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Wetter")
	float FallSpeed = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Kronenfall|Wetter")
	bool bRaining = true;

protected:
	void BuildRain();
	void ApplySkyMood();

	UPROPERTY(VisibleAnywhere, Category = "Kronenfall|Wetter")
	TObjectPtr<UInstancedStaticMeshComponent> RainUpper;

	UPROPERTY(VisibleAnywhere, Category = "Kronenfall|Wetter")
	TObjectPtr<UInstancedStaticMeshComponent> RainLower;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> RainMaterial;

	TWeakObjectPtr<ADirectionalLight> Sun;
	TWeakObjectPtr<AExponentialHeightFog> Fog;
	TWeakObjectPtr<ASkyLight> Sky;
	float BaseSunIntensity = -1.f;
	float BaseFogDensity = -1.f;
	float BaseSkyIntensity = -1.f;
	float Elapsed = 0.f;
	bool bRainBuilt = false;
};
