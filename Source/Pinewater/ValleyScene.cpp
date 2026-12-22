#include "ValleyScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OpenWaterDomain.h"
#include "PineView.h"
#include "RenderUtils.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace Pinewater
{
namespace
{
constexpr float LengthMetres = 48;
constexpr float FallLine = 0.072f;

void WithWater(bool bSuccess, const TCHAR* Action)
{
    if (!bSuccess)
        UE_LOG(LogTemp, Fatal, TEXT("Pinewater could not configure %s"), Action);
}
} // namespace

UMaterialInterface* FValley::Submerged(const TCHAR* Path)
{
    auto* Material = Load<UMaterialInterface>(Path);
    if (!bPortable || !IsUsingSingleLayerWaterFallback(GetFeatureLevelShaderPlatform(World->GetFeatureLevel()))) return Material;
    return StreamBed.Add_GetRef(UMaterialInstanceDynamic::Create(Material, Landscape));
}

void FValley::SetStream(float Extinction, bool bScatter)
{
    // A clear forest stream with roughly 5 mg/L of dissolved organic carbon.
    // Leaf litter stains it, so blue fades first and the gravel shows amber.
    FOpenWaterConstituents Stream;
    Stream.Cdom440 = 1.5f;
    Stream.Particle550 = .5f;
    WithWater(Water->SetWaterConstituents(Stream), TEXT("water optics"));
    // The capture test needs the bed alone, so it removes the scattered light.
    if (!bScatter)
        WithWater(Water->SetWaterOptics((Water->Absorption+Water->Scattering)*Extinction, FLinearColor(0,0,0,0)), TEXT("test optics"));
    for (auto* Bed : StreamBed)
        Bed->SetVectorParameterValue(TEXT("WaterTintPerCm"), Water->Absorption+Water->Scattering);
}

void FValley::Build(UWorld* InWorld, APlayerController* Player)
{
    World = InWorld;
    Landscape = World->SpawnActor<AActor>();
    Camera = World->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    Player->bAutoManageActiveCameraTarget = false;
    Player->SetViewTarget(Camera);

    Water = World->SpawnActor<AOpenWaterDomain>();
    Water->bRunning = false;
    bPortable = FParse::Param(FCommandLine::Get(), TEXT("ValleyPortable")) || !Water->CanUseGPU(true);
    Water->bUseGPU = !bPortable;
    Water->bResidentSurface = !bPortable;
    if (bPortable)
        WithWater(Water->SetPortableSurface(true), TEXT("portable water"));

    Weather.Build(World, bPortable);
    BuildLandscape();
    BuildForest();
    const int32 Columns = bPortable ? 128 : 320;
    const int32 Rows = Columns * 5 / 8;
    const float Dx = LengthMetres / Columns;
    TArray<float> Bed;
    Bed.Reserve(Columns * Rows);
    for (int32 Y = 0; Y < Rows; ++Y)
    for (int32 X = 0; X < Columns; ++X)
    {
        const double U = (X + 0.5 - Columns * 0.5) * Dx * 100;
        const double V = (Y + 0.5 - Rows * 0.5) * Dx * 100;
        Bed.Add(0.01 * Ground(U, V));
    }
    Water->BedMaterial = Submerged(TEXT("/Game/WaterLab/Materials/M_river_small_rocks"));
    WithWater(Water->LoadTerrain(Columns, Dx, 0, Bed, Rows), TEXT("terrain"));
    // Source and drain in L/s. Each uses the same smooth footprint in metres.
    for (float U : {FallLine, 1 - FallLine})
    {
        const float V = 0.5 + Channel((U - 0.5) * LengthMetres * 100) / (Rows * Dx * 100);
        WithWater(Water->SetWaterDischarge(U, V, 1.7f, U < 0.5f ? 3300.f : -3300.f), TEXT("flow"));
    }
    SetStream();
    if (!bPortable) WithWater(Water->AdvanceResident(0), TEXT("GPU surface"));
#if WITH_EDITOR
    if (FApp::IsUnattended())
    {
        UMaterialInterface::SubmitRemainingJobsForWorld(World);
        FAssetCompilingManager::Get().FinishAllCompilation();
    }
#endif
    UE_LOG(LogTemp, Display, TEXT("Pinewater: OpenWater %dx%d %s, %d trees"),
           Columns, Rows, bPortable ? TEXT("portable") : TEXT("resident"), Trees.Num());
}

void FValley::Pulse()
{
    Water->AddWaterImpulse(0.61f, 0.51f, 1.5f, 3.5f);
}

void FValley::Step(float Seconds)
{
    // A small, explicit shoreline impulse marks the arrival of a walking party.
    if (Trails.Step(Seconds))
        Water->AddWaterImpulse(.074f, .568f, 1.45f, 3.f);
    if (bPortable)
        Water->AdvanceWater(Seconds);
    else
        Water->AdvanceResident(Seconds);
}
} // namespace Pinewater
