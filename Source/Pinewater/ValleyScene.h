#pragma once

#include "CoreMinimal.h"
#include "ValleyTrails.h"

class ACameraActor;
class AOpenWaterDomain;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

namespace Pinewater
{
// Positions in centimeters. Keep this single land function shared by the
// water bed, bank dressing, trees and any future shoreline feature.
double Channel(double X);
double Ground(double X, double Y);

struct FTree
{
    FTransform Pose;
    FVector Center;
    double Radius;
    bool bCard = false;
};

struct FValley
{
    UWorld* World = nullptr;
    AActor* Landscape = nullptr;
    AOpenWaterDomain* Water = nullptr;
    ACameraActor* Camera = nullptr;
    UInstancedStaticMeshComponent* NearTrees = nullptr;
    UProceduralMeshComponent* FarTrees = nullptr;
    UMaterialInstanceDynamic* CardMaterial = nullptr;
    FTrails Trails;
    TArray<FTree> Trees;
    TArray<double> BankAxis, BankHeight;
    double Grade(double X, double Y) const;
    bool bPortable = false;
    bool bHighlight = false;
    int32 Cards = 0;
    int32 Switches = 0;
    int32 Width = 0;
    FVector LastEye = FVector::ZeroVector;
    float LastFov = 0;

    void Build(UWorld* InWorld, APlayerController* Player);
    void BuildForest();
    void BuildLandscape();
    void BuildGrasses();
    void UpdateForest(int32 ScreenWidth);
    void SetHighlight(bool bEnabled);
    void Pulse();
    void Step(float Seconds);
};
} // namespace Pinewater
