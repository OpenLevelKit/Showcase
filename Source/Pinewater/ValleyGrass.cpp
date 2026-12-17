#include "ValleyScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OpenFootpathField.h"
#include "OpenImpostorMath.h"

namespace Pinewater
{
void FValley::BuildGrasses()
{
    Grass = NewObject<UOpenGrassComponent>(Landscape);
    Grass->RegisterComponent();
    FOpenGrassPlot Plot;
    Plot.Center = FVector(-5100, 0, 0);
    Plot.Cells = FIntPoint(384, 288);
    Plot.SpacingCm = 66;
    Plot.EnterPixels = 33;
    Plot.LeavePixels = 39;
    const bool Planted = Grass->PlantOnSurface(Plot, [this](FIntPoint Cell, FVector& P, float& Scale)
    {
        // Use the actual bank triangles. Leave open water, the boulder and steep edges bare.
        const double X = P.X, Y = P.Y;
        P.Z = Grade(X,Y);
        if (P.Z < 58 || FVector2D::Distance(FVector2D(P), FTrails::Rock()) < 185) return false;
        const double Tilt = FMath::Max(FMath::Abs(P.Z-Grade(X+34,Y)), FMath::Abs(P.Z-Grade(X,Y+34)));
        if (Tilt > 14) return false;

        // Feather the perimeter and let clusters change height along the valley.
        const double R = FMath::Square((X+5100)/12500.) + FMath::Square(Y/9400.);
        const double Patch = FMath::PerlinNoise2D(FVector2D(X,Y)*.0023);
        const double Cover = (1-FMath::SmoothStep(.68,1.06,R)) * FMath::Clamp(.94+Patch*.42,.35,1.);
        const auto Key = uint32(Cell.X + Cell.Y * 4096);
        if (OpenGrass::Unit(Key+2711) > Cover) return false;
        const bool bFork = FTrails::Crosses(X, Y, 125);
        Scale *= float(FMath::Clamp((bFork ? .73 : .94) + .48*Patch,.54,1.38));
        P.Z -= 1 + Tilt * .24;
        return true;
    });
    if (!Planted || !Trails.Field->BindMaterial(Grass->GetGrassMaterial(false)) ||
        !Trails.Field->BindMaterial(Grass->GetGrassMaterial(true)))
        UE_LOG(LogTemp, Fatal, TEXT("Could not plant or bind valley grass"));

    const auto Population = Grass->GetGrassCounts();
    UE_LOG(LogTemp, Display, TEXT("Pinewater grass %d roots on %d tiles"), Population.Roots, Population.Tiles);
}

void FValley::UpdateGrass(int32 ScreenWidth)
{
    const auto Eye = Camera->GetActorLocation();
    const float Fov = Camera->GetCameraComponent()->FieldOfView;
    if (ScreenWidth == GrassWidth && GrassFov == Fov && GrassDetail == LastDetail &&
        GrassEye.Equals(Eye, 32.)) return;
    if (!Grass->UpdateWithPolicy(Eye, Fov, ScreenWidth, GrassDetail, OpenImpostor::UseImpostor))
        UE_LOG(LogTemp, Fatal, TEXT("Could not update meadow detail"));
    if (GrassWidth == 0)
    {
        const auto Counts = Grass->GetGrassCounts();
        UE_LOG(LogTemp, Display, TEXT("Initial meadow %d tufts %d cards at %d pixels"), Counts.Tufts, Counts.Cards, ScreenWidth);
    }
    GrassWidth = ScreenWidth;
    GrassFov = Fov;
    LastDetail = GrassDetail;
    GrassEye = Eye;
}

void FValley::SetGrassWind(float Amount)
{
    for (bool bCard : {false,true})
        Grass->GetGrassMaterial(bCard)->SetScalarParameterValue(TEXT("Wind"), Amount);
}
} // namespace Pinewater
