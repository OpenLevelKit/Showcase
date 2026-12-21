#include "ValleyTrails.h"

#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OpenFootpathField.h"
#include "ValleyScene.h"

namespace Pinewater
{
namespace
{
constexpr double BeginX = -5600, EndX = -2290;
constexpr float RadiusCm = 97;
constexpr int32 Spacing = 4;
constexpr int32 Duration = FTrails::Steps + (FTrails::Party - 1) * Spacing;

double CenterLine(double T)
{
    const double X = FMath::Lerp(BeginX, EndX, T);
    return .46 * Channel(X) + 136 * T - 34 + 53 * FMath::Sin(T * UE_TWO_PI);
}

double FootY(double T, int32 Side, double Offset = 0)
{
    const double Bend = FMath::Square(FMath::Sin(UE_PI * T));
    const double Width = 448 + 38 * FMath::Sin(UE_TWO_PI * T * 1.73) + Offset;
    return CenterLine(T) + (Side == 0 ? -Width : Width) * Bend;
}

void CheckTrail(bool bOk)
{
    if (!bOk) UE_LOG(LogTemp, Fatal, TEXT("Invalid Pinewater trail setup"));
}
}

FVector2D FTrails::Rock()
{
    return {(BeginX + EndX) * .5, CenterLine(.5)};
}

bool FTrails::Crosses(double X, double Y, double Margin)
{
    if (X < BeginX - Margin || X > EndX + Margin) return false;
    const double T = FMath::Clamp((X - BeginX) / (EndX - BeginX), 0., 1.);
    const double Distance = FMath::Min(FMath::Abs(Y - FootY(T, 0)), FMath::Abs(Y - FootY(T, 1)));
    return Distance < Margin + RadiusCm + 65;
}

void FTrails::Build(const FValley& Valley)
{
    const FTransform Anchor(FVector(-3920, 0, 0));
    Field = Valley.World->SpawnActorDeferred<AOpenFootpathField>(AOpenFootpathField::StaticClass(), Anchor);
    Field->InitialSettings.Resolution = {416, 208};
    Field->InitialSettings.HalfLifeSeconds = 30;
    Field->bAutomaticRegrowth = false;
    Field->RouteMinimumTrips = .65f;
    Field->FinishSpawning(Anchor);
    for (int32 Fork = 0; Fork < 2; ++Fork)
    for (int32 Lane = 0; Lane < Party; ++Lane)
    {
        auto& Points = Walks[Fork][Lane];
        Points.Reserve(Steps + 1);
        for (int32 K = 0; K <= Steps; ++K)
        {
            const double T = double(K) / Steps;
            const double X = FMath::Lerp(BeginX, EndX, T);
            const double Y = FootY(T, Fork, 48 * FMath::Sin(Lane * 2.4 + T * 3.7));
            Points.Emplace(X, Y, Valley.Grade(X, Y));
        }
    }
    Field->RouteStart = Walks[0][0][0] - Field->GetFieldCenter();
    Field->RouteEnd = Walks[0][0].Last() - Field->GetFieldCenter();
    Reset(true);
}

void FTrails::Bind(UMeshComponent* Mesh, UMaterialInterface* Base)
{
    Bank = Mesh->CreateDynamicMaterialInstance(0, Base);
    CheckTrail(Field->BindMaterial(Bank));
}

void FTrails::SetWetness(float Amount)
{
    Bank->SetScalarParameterValue(TEXT("WetBank"), Amount);
}

void FTrails::Reset(bool bSeed)
{
    StepIndex = INDEX_NONE;
    Walkers.Reset();
    bWorn = bSeed;
    Rest = bSeed ? 3 : 0;
    Age = 0;
    CheckTrail(Field->Configure(Field->InitialSettings));
    CheckTrail(Field->ExcludeDisk(FVector(Rock(), 0), 218));
    if (bSeed)
    {
        for (int32 I = 0; I < Party; ++I)
        {
            CheckTrail(Field->RecordWalk(Walks[0][I], RadiusCm, 3));
            CheckTrail(Field->RecordWalk(Walks[1][I], RadiusCm));
        }
    }
    Refresh();
}

void FTrails::Start(int32 Fork)
{
    if (IsWalking()) Step(Duration);
    bWorn = true;
    Side = Fork;
    Rest = 2;
    Age = 0;
    Clock = 0;
    StepIndex = 0;
    Walkers.Reset();
}

bool FTrails::Step(float Seconds)
{
    if (!IsWalking()) return false;
    Clock += Seconds * 30.;
    const int32 Target = FMath::Min(Duration, FMath::FloorToInt(Clock));
    if (Target == StepIndex) return false;
    Walkers.Reset();
    for (int32 Lane = 0; Lane < Party; ++Lane)
    {
        const auto& Path = Walks[Side][Lane];
        const int32 A = FMath::Max(0, StepIndex - Lane * Spacing);
        const int32 B = FMath::Min(Steps, Target - Lane * Spacing);
        // Consume every crossed step, even when a slow frame spans several.
        for (int32 K = A; K < B; ++K)
            CheckTrail(Field->RecordSegment(Path[K], Path[K+1], RadiusCm));
        if (B >= 0 && B < Steps) Walkers.Add(Path[B]);
    }
    StepIndex = Target;
    if (StepIndex < Duration) return false;
    StepIndex = INDEX_NONE;
    Refresh();
    return true;
}

void FTrails::Recover(float Seconds)
{
    if (!bGrow || !bWorn || IsWalking()) return;
    // Show one field half-life every five seconds. Collect deltas between texture uploads.
    Age += FMath::Max(0., Seconds - Rest);
    Rest = FMath::Max(0., Rest - Seconds);
    if (Age < .2) return;
    CheckTrail(Field->Regrow(Field->GetSettings().HalfLifeSeconds * Age / 5.));
    Age = 0;
    Refresh();
    if (FMath::Max(Trips(0), Trips(1)) < .025f) bWorn = false;
}

void FTrails::Regrow()
{
    if (IsWalking()) Step(Duration);
    CheckTrail(Field->Regrow(3 * Field->GetSettings().HalfLifeSeconds));
    Refresh();
}

void FTrails::ToggleRoute()
{
    bShowRoute = !bShowRoute;
    Refresh();
}

void FTrails::Refresh()
{
    if (bShowRoute)
        Route = Field->FindRoute(Walks[0][0][0], Walks[0][0].Last(), Field->RouteMinimumTrips);
    else
        Route.Reset();
}

float FTrails::Trips(int32 Fork) const
{
    FFootpathSample Sample;
    Field->SampleGround(FVector(Rock().X, FootY(.5, Fork), 0), Sample);
    return Sample.Trips;
}

int32 FTrails::ChosenFork() const
{
    if (Route.IsEmpty()) return INDEX_NONE;
    const FVector2D Obstacle = Rock();
    const FVector* Best = &Route[0];
    for (const auto& P : Route)
        if (FMath::Abs(P.X - Obstacle.X) < FMath::Abs(Best->X - Obstacle.X)) Best = &P;
    return Best->Y < Obstacle.Y ? 0 : 1;
}
} // namespace Pinewater
