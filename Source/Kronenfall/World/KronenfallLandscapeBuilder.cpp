#include "World/KronenfallLandscapeBuilder.h"
#include "Kronenfall.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "UObject/UObjectHash.h"
#include "UObject/UObjectIterator.h"
#include "Landscape.h"
#include "LandscapeDataAccess.h"
#include "LandscapeInfo.h"
#include "LandscapeProxy.h"
#include "LandscapeSubsystem.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"

namespace
{
#if WITH_EDITOR
	ALandscape* BuildLandscape(UWorld* World, TArray<uint16>&& StoredHeights, int32 SizeX, int32 SizeY, int32 QuadsPerSection, int32 SectionsPerComponent,
		const FVector& Location, const FVector& Scale, UMaterialInterface* Material, int32 GridSizeInComponents)
	{
		const int32 QuadsPerComponent = QuadsPerSection * SectionsPerComponent;
		const bool bValidSection = QuadsPerSection == 7 || QuadsPerSection == 15 || QuadsPerSection == 31 || QuadsPerSection == 63 || QuadsPerSection == 127 || QuadsPerSection == 255;
		if (!World || !bValidSection || (SectionsPerComponent != 1 && SectionsPerComponent != 2) || SizeX < 2 || SizeY < 2
			|| (SizeX - 1) % QuadsPerComponent != 0 || (SizeY - 1) % QuadsPerComponent != 0
			|| StoredHeights.Num() != SizeX * SizeY)
		{
			UE_LOG(LogKronenfall, Error, TEXT("Landscape builder: invalid arguments (%d x %d, %d quads, %d sections, %d heights)."),
				SizeX, SizeY, QuadsPerSection, SectionsPerComponent, StoredHeights.Num());
			return nullptr;
		}

		ALandscape* Landscape = World->SpawnActor<ALandscape>(Location, FRotator::ZeroRotator);
		if (!Landscape)
		{
			return nullptr;
		}

		Landscape->SetActorRelativeScale3D(Scale);

		TMap<FGuid, TArray<uint16>> HeightData;
		HeightData.Add(FGuid(), MoveTemp(StoredHeights));
		TMap<FGuid, TArray<FLandscapeImportLayerInfo>> LayerData;
		LayerData.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());

		Landscape->Import(FGuid::NewGuid(), 0, 0, SizeX - 1, SizeY - 1, SectionsPerComponent, QuadsPerSection, HeightData, TEXT(""), LayerData,
			ELandscapeImportAlphamapType::Layered, TArrayView<const FLandscapeLayer>());

		if (Material)
		{
			Landscape->LandscapeMaterial = Material;
			Landscape->UpdateAllComponentMaterialInstances();
		}

		if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo())
		{
			Info->UpdateLayerInfoMap(Landscape);
			if (GridSizeInComponents > 0)
			{
				if (ULandscapeSubsystem* Subsystem = World->GetSubsystem<ULandscapeSubsystem>())
				{
					if (Subsystem->IsGridBased())
					{
						Subsystem->ChangeGridSize(Info, GridSizeInComponents);
					}
				}
			}
		}

		return Landscape;
	}

	uint16 EncodeHeightCm(float HeightCm, float ScaleZ)
	{
		const float Local = HeightCm / FMath::Max(1.f, ScaleZ);
		return static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(Local / LANDSCAPE_ZSCALE + LandscapeDataAccess::MidValue), 0, 65535));
	}
#endif
}

ALandscape* UKronenfallLandscapeBuilder::CreateLandscapeFromHeightmapFile(UWorld* World, const FString& FilePath, int32 SizeX, int32 SizeY, int32 QuadsPerSection, int32 SectionsPerComponent, FVector Location, FVector Scale, UMaterialInterface* Material, int32 GridSizeInComponents)
{
#if WITH_EDITOR
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *FilePath) || Bytes.Num() != SizeX * SizeY * 2)
	{
		UE_LOG(LogKronenfall, Error, TEXT("Landscape builder: could not read heightmap '%s' (got %d bytes, expected %d)."), *FilePath, Bytes.Num(), SizeX * SizeY * 2);
		return nullptr;
	}

	TArray<uint16> StoredHeights;
	StoredHeights.SetNumUninitialized(SizeX * SizeY);
	for (int32 Index = 0; Index < StoredHeights.Num(); ++Index)
	{
		StoredHeights[Index] = static_cast<uint16>(Bytes[Index * 2] | (Bytes[Index * 2 + 1] << 8));
	}

	return BuildLandscape(World, MoveTemp(StoredHeights), SizeX, SizeY, QuadsPerSection, SectionsPerComponent, Location, Scale, Material, GridSizeInComponents);
#else
	return nullptr;
#endif
}

ALandscape* UKronenfallLandscapeBuilder::CreateLandscapeFromHeights(UWorld* World, const TArray<float>& HeightsCm, int32 SizeX, int32 SizeY, int32 QuadsPerSection, int32 SectionsPerComponent, FVector Location, FVector Scale, UMaterialInterface* Material, int32 GridSizeInComponents)
{
#if WITH_EDITOR
	if (HeightsCm.Num() != SizeX * SizeY)
	{
		UE_LOG(LogKronenfall, Error, TEXT("Landscape builder: height array size mismatch (%d vs %d x %d)."), HeightsCm.Num(), SizeX, SizeY);
		return nullptr;
	}

	TArray<uint16> StoredHeights;
	StoredHeights.SetNumUninitialized(HeightsCm.Num());
	for (int32 Index = 0; Index < HeightsCm.Num(); ++Index)
	{
		StoredHeights[Index] = EncodeHeightCm(HeightsCm[Index], Scale.Z);
	}

	return BuildLandscape(World, MoveTemp(StoredHeights), SizeX, SizeY, QuadsPerSection, SectionsPerComponent, Location, Scale, Material, GridSizeInComponents);
#else
	return nullptr;
#endif
}

float UKronenfallLandscapeBuilder::GetLandscapeHeightAt(ALandscape* Landscape, FVector WorldLocation, bool& bValid)
{
	const TOptional<float> Height = Landscape ? Landscape->GetHeightAtLocation(WorldLocation) : TOptional<float>();
	bValid = Height.IsSet();
	return Height.Get(0.f);
}

FString UKronenfallLandscapeBuilder::DescribePackageObjects(const FString& PackageName)
{
	UPackage* Package = LoadPackage(nullptr, *PackageName, LOAD_None | LOAD_NoWarn | LOAD_Quiet);
	if (!Package)
	{
		return TEXT("load failed");
	}
	FString Result;
	ForEachObjectWithPackage(Package, [&Result](UObject* Object)
	{
		Result += FString::Printf(TEXT("%s | outer=%s\n"), *Object->GetClass()->GetPathName(), Object->GetOuter() ? *Object->GetOuter()->GetName() : TEXT("None"));
		return true;
	}, true);
	return Result;
}

int32 UKronenfallLandscapeBuilder::DumpExternalActorPackagesToJson(const FString& Directory, const FString& PackageRoot, const FString& OutFile, const FString& MustContain)
{
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Directory, TEXT("*.uasset"), true, false);

	const FTCHARToUTF8 FilterUtf8(*MustContain);
	FString Output;
	int32 Written = 0;
	int32 Loaded = 0;

	for (const FString& File : Files)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			continue;
		}
		if (FilterUtf8.Length() > 0)
		{
			const int32 FilterLen = FilterUtf8.Length();
			bool bFound = false;
			for (int32 i = 0; i + FilterLen <= Bytes.Num(); ++i)
			{
				if (FMemory::Memcmp(Bytes.GetData() + i, FilterUtf8.Get(), FilterLen) == 0)
				{
					bFound = true;
					break;
				}
			}
			if (!bFound)
			{
				continue;
			}
		}

		FString Rel = File;
		FPaths::MakePathRelativeTo(Rel, *(Directory + TEXT("/")));
		Rel.RemoveFromEnd(TEXT(".uasset"));
		Rel.ReplaceInline(TEXT("\\"), TEXT("/"));
		const FString PackageName = PackageRoot / Rel;

		UPackage* Package = LoadPackage(nullptr, *PackageName, LOAD_None | LOAD_NoWarn | LOAD_Quiet);
		if (!Package)
		{
			continue;
		}
		++Loaded;

		ForEachObjectWithPackage(Package, [&Output, &Written](UObject* Object)
		{
			AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Object);
			if (!MeshActor)
			{
				return true;
			}
			UStaticMeshComponent* Comp = MeshActor->GetStaticMeshComponent();
			UStaticMesh* Mesh = Comp ? Comp->GetStaticMesh() : nullptr;
			if (!Mesh)
			{
				return true;
			}
			// The actor is not registered in a world, so read the stored relative transform from the root component.
			const USceneComponent* Root = MeshActor->GetRootComponent();
			const FVector Loc = Root ? Root->GetRelativeLocation() : FVector::ZeroVector;
			const FRotator Rot = Root ? Root->GetRelativeRotation() : FRotator::ZeroRotator;
			const FVector Scale = Root ? Root->GetRelativeScale3D() : FVector::OneVector;
			const FTransform Transform(Rot, Loc, Scale);
			const FBoxSphereBounds Bounds = Mesh->GetBounds().TransformBy(Transform);
			const FVector Ext = Bounds.BoxExtent;
			const FVector Org = Bounds.Origin;
			Output += FString::Printf(
				TEXT("{\"mesh\":\"%s\",\"label\":\"%s\",\"loc\":[%.2f,%.2f,%.2f],\"rot\":[%.3f,%.3f,%.3f],\"scale\":[%.4f,%.4f,%.4f],\"bounds\":[%.1f,%.1f,%.1f,%.1f,%.1f,%.1f],\"mob\":%d}\n"),
				*Mesh->GetPathName(), *MeshActor->GetActorLabel().ReplaceCharWithEscapedChar(),
				Loc.X, Loc.Y, Loc.Z, Rot.Pitch, Rot.Yaw, Rot.Roll, Scale.X, Scale.Y, Scale.Z,
				Org.X, Org.Y, Org.Z, Ext.X, Ext.Y, Ext.Z, Comp->Mobility == EComponentMobility::Static ? 0 : (Comp->Mobility == EComponentMobility::Stationary ? 1 : 2));
			++Written;
			return true;
		}, true);
	}

	Output += FString::Printf(TEXT("{\"summary\":true,\"files\":%d,\"loaded\":%d,\"static_meshes\":%d}\n"), Files.Num(), Loaded, Written);
	FFileHelper::SaveStringToFile(Output, *OutFile, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogKronenfall, Log, TEXT("External actor dump: files=%d loaded=%d static meshes=%d -> %s"), Files.Num(), Loaded, Written, *OutFile);
	return Written;
}
