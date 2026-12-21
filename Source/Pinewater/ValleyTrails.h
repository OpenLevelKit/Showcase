#pragma once

#include "CoreMinimal.h"

class AOpenFootpathField;
class UMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

namespace Pinewater
{
struct FValley;

// Two ground-projected lanes of eight walkers. The field is the only wear model.
struct FTrails
{
    static constexpr int32 Party = 8;
    static constexpr int32 Steps = 88;
    static FVector2D Rock();
    static bool Crosses(double X, double Y, double Margin);

    AOpenFootpathField* Field = nullptr;
    UMaterialInstanceDynamic* Bank = nullptr;
    TArray<FVector> Walks[2][Party];
    TArray<FVector> Route;
    TArray<FVector> Walkers;
    int32 Side = 0;
    int32 StepIndex = INDEX_NONE;
    double Clock = 0;
    bool bShowRoute = false;
    bool bGrow = false;
    bool bWorn = false;
    double Rest = 0, Age = 0;

    void Build(const FValley& Valley);
    void Bind(UMeshComponent* Mesh, UMaterialInterface* Base);
    void SetWetness(float Amount);
    void Reset(bool bSeed);
    void Start(int32 Fork);
    bool Step(float Seconds);
    void Regrow();
    void Recover(float Seconds);
    void ToggleRoute();
    void Refresh();
    bool IsWalking() const { return StepIndex != INDEX_NONE; }
    float Trips(int32 Fork) const;
    int32 ChosenFork() const;
};
} // namespace Pinewater
