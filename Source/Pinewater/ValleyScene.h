#pragma once

#include "CoreMinimal.h"
#include "ValleyTrails.h"
#include "ValleyWeather.h"
#include "OpenGrassComponent.h"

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
// Cell is the grid spacing that will hold the result, in centimetres. Relief too fine for it fades out.
double Ground(double X, double Y, double Cell = 0);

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
    UOpenGrassComponent* Grass = nullptr;
    EGrassDetail GrassDetail = EGrassDetail::Adaptive;
    EGrassDetail LastDetail = EGrassDetail::Adaptive;
    FVector GrassEye = FVector::ZeroVector;
    int32 GrassWidth = 0;
    float GrassFov = 0;
    FTrails Trails;
    FValleyWeather Weather;
    TArray<FTree> Trees;
    TArray<double> BankAxis, BankHeight;
    // The components and the water own these. Used only when the renderer
    // falls back to water that cannot colour its own bed.
    TArray<UMaterialInstanceDynamic*> StreamBed;
    UMaterialInterface* Submerged(const TCHAR* Path);
    void SetStream(float Extinction = 1, bool bScatter = true);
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
    void UpdateGrass(int32 ScreenWidth);
    void SetGrassWind(float Amount);
    void UpdateForest(int32 ScreenWidth);
    void SetHighlight(bool bEnabled);
    void Pulse();
    void Step(float Seconds);
};
} // namespace Pinewater
