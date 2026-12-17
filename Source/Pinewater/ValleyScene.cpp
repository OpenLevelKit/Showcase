#include "ValleyScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "OpenWaterDomain.h"
#include "PineView.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace Pinewater
{
namespace
{
FVector LightValley(UWorld* World)
{
    auto* Air = World->SpawnActor<ASkyAtmosphere>()->GetComponent();
    Air->SetSkyLuminanceFactor(FLinearColor(1.7f, 2.3f, 2.9f));
    auto* Sky = World->SpawnActor<ASkyLight>()->GetLightComponent();
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SourceType = SLS_SpecifiedCubemap;
    Sky->SetCubemap(Load<UTextureCube>(TEXT("/Game/WaterLab/Scans/monbachtal_riverbank")));
    Sky->SetIntensity(1.17f);

    auto* Sun = CastChecked<UDirectionalLightComponent>(World->SpawnActor<ADirectionalLight>()->GetLightComponent());
    Sun->SetMobility(EComponentMobility::Movable);
    Sun->SetAtmosphereSunLight(true);
    Sun->SetWorldRotation(FRotator(-32, 56, 0));
    Sun->SetLightColor(FLinearColor(1.0f, 0.82f, 0.59f));
    Sun->SetLightSourceAngle(1.7f);
    Sun->SetIntensity(6.4f);

    auto* Mist = World->SpawnActor<AExponentialHeightFog>()->GetComponent();
    Mist->SetFogDensity(0.025f);
    Mist->SetFogMaxOpacity(0.92f);
    Mist->SetFogHeightFalloff(0.12f);
    Mist->SetFogInscatteringColor(FLinearColor(0.34f, 0.48f, 0.59f));
    Sky->RecaptureSky();
    return Sun->GetForwardVector();
}

constexpr float LengthMetres = 48;
constexpr float FallLine = 0.072f;

void WithWater(bool bSuccess, const TCHAR* Action)
{
    if (!bSuccess)
        UE_LOG(LogTemp, Fatal, TEXT("Pinewater could not configure %s"), Action);
}
} // namespace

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

    const FVector Sun = LightValley(World);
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
    Water->BedMaterial = Load<UMaterialInterface>(TEXT("/Game/WaterLab/Materials/M_river_small_rocks"));
    WithWater(Water->LoadTerrain(Columns, Dx, 0, Bed, Rows), TEXT("terrain"));
    // Source and drain in L/s. Each uses the same smooth footprint in metres.
    for (float U : {FallLine, 1 - FallLine})
    {
        const float V = 0.5 + Channel((U - 0.5) * LengthMetres * 100) / (Rows * Dx * 100);
        WithWater(Water->SetWaterDischarge(U, V, 1.7f, U < 0.5f ? 3300.f : -3300.f), TEXT("flow"));
    }
    WithWater(Water->SetWaterOptics(FLinearColor(0.012f, 0.0033f, 0.0039f),
        FLinearColor(0.00017f, 0.0012f, 0.00135f)), TEXT("water optics"));
    WithWater(Water->SetWindWaves(0.014f), TEXT("wind"));
    if (!bPortable)
    {
        Water->SetWaterCaustics(Sun, 0.72f);
        WithWater(Water->AdvanceResident(0), TEXT("GPU surface"));
    }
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
