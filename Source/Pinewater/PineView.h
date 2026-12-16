#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "OpenImpostorMath.h"

namespace Pinewater
{
constexpr int32 Side = 16;
constexpr int32 Tile = 128;
constexpr int32 Gutter = 4;
constexpr auto Layout = OpenImpostor::Layout::FullSphere;

template <class T>
T* Load(const TCHAR* Path)
{
    T* Asset = LoadObject<T>(nullptr, Path);
    if (!Asset)
        UE_LOG(LogTemp, Fatal, TEXT("Missing Pinewater asset %s. Run Tools/assemble.py before building."), Path);
    return Asset;
}

struct FPine
{
    UStaticMesh* Mesh = Load<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_pine_sapling_small_0"));
    UMaterialInterface* Bark = Load<UMaterialInterface>(TEXT("/Game/WaterLab/Materials/M_pine_sapling_small_bark"));
    UMaterialInterface* Twigs = Load<UMaterialInterface>(TEXT("/Game/WaterLab/Materials/M_pine_sapling_small_twig"));
};

struct FFrame
{
    FVector Observer;
    FVector Right;
    FVector Up;

    explicit FFrame(FVector Direction)
    {
        Observer = Direction.GetSafeNormal();
        Right = (Observer ^ FVector::UpVector).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
        Up = Right ^ Observer;
    }

    static FFrame Capture(int32 Index)
    {
        OpenImpostor::Direction D;
        verify(OpenImpostor::CaptureDirection(Side, Index, Layout, D));
        return FFrame(FVector(D.X, D.Y, D.Z));
    }
};

#if WITH_EDITOR
bool BakePines(UWorld* World);
#endif
} // namespace Pinewater
