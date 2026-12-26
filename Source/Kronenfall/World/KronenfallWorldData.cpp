#include "World/KronenfallWorldData.h"
#include "Engine/World.h"
#include "EngineUtils.h"

float FKFPolyline::DistanceCm(const FVector2D& PosCm) const
{
	if (PointsM.Num() == 0)
	{
		return TNumericLimits<float>::Max();
	}
	const FVector2D P = PosCm * 0.01f;
	float Best = TNumericLimits<float>::Max();
	if (PointsM.Num() == 1)
	{
		return FVector2D::Distance(P, PointsM[0]) * 100.f;
	}
	for (int32 Index = 0; Index + 1 < PointsM.Num(); ++Index)
	{
		const FVector2D A = PointsM[Index];
		const FVector2D B = PointsM[Index + 1];
		const FVector2D AB = B - A;
		const float LenSq = AB.SizeSquared();
		const float T = LenSq > KINDA_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / LenSq, 0.f, 1.f) : 0.f;
		const float Dist = FVector2D::Distance(P, A + AB * T);
		Best = FMath::Min(Best, Dist);
	}
	return Best * 100.f;
}

bool FKFRectM::Contains(const FVector2D& PosCm, float MarginCm) const
{
	const FVector2D Local = (PosCm * 0.01f - CenterM).GetRotated(-YawDeg);
	return FMath::Abs(Local.X) <= SizeM.X * 0.5f + MarginCm * 0.01f && FMath::Abs(Local.Y) <= SizeM.Y * 0.5f + MarginCm * 0.01f;
}

AKronenfallWorldData::AKronenfallWorldData()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

bool AKronenfallWorldData::IsWater2D(const FVector2D& PosCm, float MarginCm) const
{
	if (LakeRadiusXM > 0.f && LakeRadiusYM > 0.f)
	{
		const FVector2D Local = (PosCm * 0.01f - LakeCenterM).GetRotated(-LakeYawDeg);
		// The water plane is an ellipse scaled 1.26 around the shore radius.
		const FVector2D R(LakeRadiusXM * 1.26f + MarginCm * 0.01f, LakeRadiusYM * 1.26f + MarginCm * 0.01f);
		if (FMath::Square(Local.X / R.X) + FMath::Square(Local.Y / R.Y) <= 1.f)
		{
			return true;
		}
	}
	for (const FKFPolyline& River : Rivers)
	{
		// Water strips are 2 * half width + ~4 m wide and overlap at the joints.
		if (River.DistanceCm(PosCm) <= River.HalfWidthM * 209.f + MarginCm)
		{
			return true;
		}
	}
	return false;
}

bool AKronenfallWorldData::IsSwimmableAt(const FVector& PosCm, float MinDepthCm) const
{
	if (!IsWater2D(FVector2D(PosCm.X, PosCm.Y), 0.f))
	{
		return false;
	}
	// Player location is the capsule centre: if the feet are well below the water surface the
	// terrain must be low there (banks stay walkable because the feet are above the water).
	const float FeetZ = PosCm.Z - 92.f;
	return PosCm.Z < WaterZCm + 60.f && FeetZ < WaterZCm - MinDepthCm;
}

bool AKronenfallWorldData::IsInField(const FVector2D& PosCm, float MarginCm) const
{
	for (const FKFRectM& Field : Fields)
	{
		if (Field.Contains(PosCm, MarginCm))
		{
			return true;
		}
	}
	return false;
}

bool AKronenfallWorldData::IsOnRoad(const FVector2D& PosCm, float MarginCm) const
{
	for (const FKFPolyline& Road : Roads)
	{
		if (Road.DistanceCm(PosCm) <= Road.HalfWidthM * 100.f + MarginCm)
		{
			return true;
		}
	}
	return false;
}

bool AKronenfallWorldData::IsInClearing(const FVector2D& PosCm, float MarginCm) const
{
	for (const FVector& Circle : Clearings)
	{
		if (FVector2D::DistSquared(PosCm, FVector2D(Circle.X, Circle.Y)) <= FMath::Square(Circle.Z + MarginCm))
		{
			return true;
		}
	}
	return false;
}

float AKronenfallWorldData::PlayAreaFactor(const FVector2D& PosCm) const
{
	// Hard map border is half_m = 1008 m; the play area (880 m by default) fades in over 60 m.
	const float Limit = PlayHalfCm + 6000.f;
	const float Dist = FMath::Max(FMath::Abs(PosCm.X), FMath::Abs(PosCm.Y));
	return FMath::Clamp((Limit - Dist) / 6000.f, 0.f, 1.f);
}

AKronenfallWorldData* AKronenfallWorldData::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<AKronenfallWorldData> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}
