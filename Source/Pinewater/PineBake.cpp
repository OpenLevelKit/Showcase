#include "PineView.h"

#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

namespace Pinewater
{
// The offline capture uses the same pivot, radius, mesh and alpha-tested
// materials as the near trees. Store linear premultiplied color in sRGB.
bool BakePines(UWorld* World)
{
    const FPine Pine;
    FAssetCompilingManager::Get().FinishAllCompilation();
    AActor* Owner = World->SpawnActor<AActor>();
    auto* Mesh = NewObject<UStaticMeshComponent>(Owner);
    Owner->SetRootComponent(Mesh);
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(Pine.Mesh);
    Mesh->SetMaterial(0, Pine.Bark);
    Mesh->SetMaterial(1, Pine.Twigs);
    Mesh->SetForceDisableNanite(true);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->RegisterComponent();
    Pine.Bark->EnsureIsComplete();
    Pine.Twigs->EnsureIsComplete();
    FAssetCompilingManager::Get().FinishAllCompilation();

    constexpr int32 Samples = 4;
    constexpr int32 Width = Tile * Samples;
    constexpr int32 Extent = Side * Tile;
    auto* Target = NewObject<UTextureRenderTarget2D>(Owner);
    Target->ClearColor = FLinearColor(0, 0, 0, 1);
    Target->InitCustomFormat(Width, Width, PF_FloatRGBA, true);
    Target->UpdateResourceImmediate(true);
    const auto Bounds = Pine.Mesh->GetBounds();
    auto* Camera = NewObject<USceneCaptureComponent2D>(Owner);
    Camera->ProjectionType = ECameraProjectionMode::Orthographic;
    Camera->OrthoWidth = 2 * Bounds.SphereRadius * Tile / (Tile - 2 * Gutter - 1);
    Camera->bCaptureEveryFrame = false;
    Camera->bCaptureOnMovement = false;
    Camera->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
    Camera->ShowOnlyComponent(Mesh);
    Camera->TextureTarget = Target;
    Camera->ShowFlags.SetAtmosphere(false);
    Camera->ShowFlags.SetFog(false);
    Camera->ShowFlags.SetAntiAliasing(false);
    Camera->ShowFlags.SetPostProcessing(false);
    Camera->RegisterComponent();

    TArray<FColor> Atlas;
    Atlas.SetNumZeroed(Extent * Extent);
    TArray<FFloat16Color> Source, Coverage;
    auto Capture = [&](ESceneCaptureSource Mode, TArray<FFloat16Color>& Pixels)
    {
        Camera->CaptureSource = Mode;
        Camera->CaptureScene();
        return Target->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(
            Pixels, FReadSurfaceDataFlags(RCM_MinMax)) && Pixels.Num() == Width * Width;
    };
    for (int32 I = 0; I < Side * Side; ++I)
    {
        FFrame View = FFrame::Capture(I);
        const auto Rotation = FRotationMatrix::MakeFromXY(-View.Observer, View.Right).Rotator();
        Camera->SetWorldLocationAndRotation(Bounds.Origin + View.Observer * Bounds.SphereRadius * 4, Rotation);
        // Base color is lighting-independent, with coverage read separately
        // to distinguish opaque dark bark from the empty background.
        if (!Capture(SCS_BaseColor, Source) || !Capture(SCS_SceneColorHDR, Coverage))
            return false;
        int32 Covered = 0;
        int32 Foliage = 0;
        for (int32 Y = 0; Y < Tile; ++Y)
        for (int32 X = 0; X < Tile; ++X)
        {
            FLinearColor Sum = FLinearColor::Transparent;
            for (int32 J = 0; J < Samples; ++J)
            for (int32 K = 0; K < Samples; ++K)
            {
                const int32 Index = (Y * Samples + J) * Width + X * Samples + K;
                const auto& C = Source[Index];
                // The scene color capture stores inverse opacity.
                if (Coverage[Index].A.GetFloat() < 0.5f)
                    Sum += FLinearColor(C.R.GetFloat(), C.G.GetFloat(), C.B.GetFloat(), 1);
            }
            const FColor Color = (Sum / float(Samples * Samples)).ToFColorSRGB();
            Atlas[(I / Side * Tile + Y) * Extent + I % Side * Tile + X] = Color;
            if (Color.A)
                ++Covered;
            if (Color.G > Color.R + 3 && Color.G > Color.B + 3)
                ++Foliage;
        }
        if (Covered < 100 || Covered > Tile * Tile / 2 || Foliage < 25)
        {
            UE_LOG(LogTemp, Error, TEXT("Pine bake invalid frame %d pixels %d green %d"), I, Covered, Foliage);
            return false;
        }
    }
    // Generate the texture from memory. It needs no external import path.
    const FString Name(TEXT("/Game/Pinewater/T_PineAtlas"));
    UPackage* Package = CreatePackage(*Name);
    Package->FullyLoad();
    UTexture2D* Texture = NewObject<UTexture2D>(Package, TEXT("T_PineAtlas"), RF_Public | RF_Standalone);
    Texture->Source.Init(Extent, Extent, 1, 1, TSF_BGRA8, reinterpret_cast<const uint8*>(Atlas.GetData()));
    Texture->SRGB = true;
    Texture->NeverStream = true;
    Texture->CompressionSettings = TC_Default;
    Texture->PostEditChange();
    FAssetCompilingManager::Get().FinishAllCompilation();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    const FString Filename = FPackageName::LongPackageNameToFilename(Name, FPackageName::GetAssetPackageExtension());
    if (!UPackage::SavePackage(Package, Texture, *Filename, Args))
        return false;
    UE_LOG(LogTemp, Display, TEXT("Pine bake %d views at %d. Radius %.2f height %.2f"),
           Side * Side, Tile, Bounds.SphereRadius, Bounds.BoxExtent.Z * 2);
    return true;
}
} // namespace Pinewater
#endif
