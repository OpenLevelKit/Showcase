#include "ValleyScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PineView.h"
#include "ProceduralMeshComponent.h"

namespace Pinewater
{
void FValley::BuildForest()
{
    const FPine Pine;
    NearTrees = NewObject<UInstancedStaticMeshComponent>(Landscape);
    NearTrees->SetStaticMesh(Pine.Mesh);
    NearTrees->SetMaterial(0, Pine.Bark);
    NearTrees->SetMaterial(1, Pine.Twigs);
    NearTrees->SetForceDisableNanite(bPortable);
    NearTrees->SetCanEverAffectNavigation(false);
    NearTrees->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    NearTrees->RegisterComponent();

    FarTrees = NewObject<UProceduralMeshComponent>(Landscape);
    FarTrees->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FarTrees->SetCastShadow(false);
    FarTrees->SetCanEverAffectNavigation(false);
    CardMaterial = UMaterialInstanceDynamic::Create(Load<UMaterialInterface>(TEXT("/Game/Pinewater/M_PineCard")), FarTrees);
    FarTrees->SetMaterial(0, CardMaterial);
    FarTrees->RegisterComponent();

    const auto Bounds = Pine.Mesh->GetBounds();
    FRandomStream Rand(98017);
    auto Plant = [&](double X, double Y, double Height)
    {
        // Move an obstructing trunk to the verge without rerolling the forest.
        if (FTrails::Crosses(X, Y, Height * .14 + 58))
            Y = (Y < 0 ? -1 : 1) * (850 + .19 * Height);
        // Give the overlook a clear sightline over the near treetops.
        if (X > -6020 && X < -2100 && Y > 0)
            Y = FMath::Max(Y, 826 + .86 * Height + 115 * FMath::Sin(X * .011));
        const double Scale = Height / (2 * Bounds.BoxExtent.Z);
        const FQuat Rotation(FVector::UpVector, Rand.FRand() * UE_TWO_PI);
        const FVector Center(X, Y, Grade(X, Y) + Height * 0.39);
        const FVector Origin = Center - Rotation.RotateVector(FVector(Bounds.Origin) * Scale);
        Trees.Add({FTransform(Rotation, Origin, FVector(Scale)), Center, Bounds.SphereRadius * Scale});
    };

    // Leave a clearing around the river. The outer bands extend up both slopes.
    for (int32 Bank : {-1, 1})
    {
        for (int32 I = 0; I < 34; ++I)
        {
            const double X = Rand.FRandRange(-5400, 2700);
            const double Y = Channel(X) + Bank * Rand.FRandRange(1180, 3600);
            Plant(X, Y, Rand.FRandRange(510, 1550));
        }
    }
    // Smaller growth between the main trunks and the banks.
    for (int32 I = 0; I < 230; ++I)
    {
        const double X = Rand.FRandRange(-8100, 2300);
        const double Y = Rand.FRandRange(-4300, 4300);
        if (Ground(X, Y) > 63)
            Plant(X, Y, Rand.FRandRange(128, 465));
    }
    for (int32 I = 0; I < 980; ++I)
    {
        const double X = Rand.FRandRange(-28500, -3300);
        const double Y = Rand.FRandRange(-11300, 11300);
        if (FMath::Abs(Y) < 650 && X > -5600)
            continue;
        Plant(X, Y, Rand.FRandRange(620, 1830));
    }
}

void FValley::SetHighlight(bool bEnabled)
{
    bHighlight = bEnabled;
    // Undo the camera exposure so this unlit colour looks the same in any weather.
    const float Amount = bEnabled ? FMath::Exp2(-Weather.Bias) : 0.f;
    Grass->GetGrassMaterial(true)->SetScalarParameterValue(TEXT("Highlight"), Amount);
    CardMaterial->SetScalarParameterValue(TEXT("Highlight"), Amount);
}

namespace
{
// Parallel transport keeps the three source orientations coherent as a
// tree approaches a pole. Project the whole quad, then clip the unit disk
// in the material, so rotated corners cannot expose an adjacent tile.
struct FTileProjection
{
    FVector2D Center, Right, Up;

    FTileProjection(const FFrame& View, int32 Index)
    {
        const FFrame Frame = FFrame::Capture(Index);
        const FVector Arc = (View.Observer + Frame.Observer) / (1 + (View.Observer | Frame.Observer));
        auto Project = [&](const FVector& Axis)
        {
            const FVector Rotated = Axis - Arc * (Axis | Frame.Observer);
            return FVector2D(Rotated | Frame.Right, -(Rotated | Frame.Up));
        };
        OpenImpostor::UV Low, High;
        verify(OpenImpostor::AtlasUV(Side, Index, Tile, Gutter, {0, 0}, Low));
        verify(OpenImpostor::AtlasUV(Side, Index, Tile, Gutter, {1, 1}, High));
        Center = FVector2D((Low.U + High.U) * 0.5, (Low.V + High.V) * 0.5);
        const double Span = (High.U - Low.U) * 0.5;
        Right = Project(View.Right) * Span;
        Up = Project(View.Up) * Span;
    }
};

struct FCards
{
    TArray<FVector> Points, Normals;
    TArray<FVector2D> UV[4];
    TArray<FColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Indices;

    void Add(const FTree& Tree, const FFrame& View, const OpenImpostor::Blend& Blend)
    {
        const FTileProjection Frames[] = {
            {View, Blend.Index[0]}, {View, Blend.Index[1]}, {View, Blend.Index[2]}
        };
        const FQuat Rotation = Tree.Pose.GetRotation();
        const FVector Right = Rotation.RotateVector(View.Right);
        const FVector Up = Rotation.RotateVector(View.Up);
        const FVector Front = Rotation.RotateVector(View.Observer);
        const int32 Weight0 = FMath::RoundToInt(255 * Blend.Weight[0]);
        const int32 Weight1 = FMath::Min(255 - Weight0, FMath::RoundToInt(255 * Blend.Weight[1]));
        const int32 Base = Points.Num();
        for (int32 Y : {-1, 1})
        for (int32 X : {-1, 1})
        {
            Points.Add(Tree.Center + (Right * X + Up * Y) * Tree.Radius);
            Normals.Add((Front + FVector::UpVector * 0.42 + Right * X * 0.68).GetSafeNormal());
            Tangents.Add(FProcMeshTangent(Right, false));
            for (int32 I = 0; I < 3; ++I)
                UV[I].Add(Frames[I].Center + Frames[I].Right * X + Frames[I].Up * Y);
            UV[3].Emplace(X, Y);
            Colors.Emplace(Weight0, Weight1, 255 - Weight0 - Weight1, 255);
        }
        Indices.Append({Base, Base + 1, Base + 2, Base + 2, Base + 1, Base + 3});
    }
};
} // namespace

void FValley::UpdateForest(int32 ScreenWidth)
{
    const FVector Eye = Camera->GetActorLocation();
    const float Fov = Camera->GetCameraComponent()->FieldOfView;
    if (ScreenWidth == Width && Fov == LastFov && Eye.Equals(LastEye, 1.0))
        return;
    const bool bFirst = LastFov == 0;
    Width = ScreenWidth;
    LastEye = Eye;
    LastFov = Fov;
    const double Scale = Width / FMath::Tan(FMath::DegreesToRadians(Fov * 0.5));
    FCards Batch;
    int32 Changed = 0;
    for (FTree& Tree : Trees)
    {
        // Project a sphere along the ray to its center. Keeping the measure
        // radial also makes a stationary camera pan independent of the LOD.
        const FVector Local = Tree.Pose.InverseTransformVectorNoScale(Eye - Tree.Center);
        const double D2 = Local.SizeSquared() - Tree.Radius * Tree.Radius;
        const double Diameter = D2 > 0 ? Tree.Radius * Scale / FMath::Sqrt(D2) : -1;
        OpenImpostor::Blend Blend;
        const bool bFar = OpenImpostor::UseImpostor(Diameter, 202, 235, Tree.bCard)
            && OpenImpostor::SelectFrames({Local.X, Local.Y, Local.Z}, Side, Layout, Blend);
        if (Tree.bCard != bFar)
            ++Changed;
        Tree.bCard = bFar;
        if (bFar)
            Batch.Add(Tree, FFrame(Local), Blend);
    }

    // Mesh transforms are static. Only rebuild their instance list on a transition.
    if (bFirst || Changed)
    {
        TArray<FTransform> Poses;
        for (const FTree& Tree : Trees)
            if (!Tree.bCard)
                Poses.Add(Tree.Pose);
        NearTrees->ClearInstances();
        NearTrees->AddInstances(Poses, false, false, false);
        if (!bFirst)
            Switches += Changed;
    }
    const int32 Count = Batch.Points.Num() / 4;
    if (bFirst || Count != Cards)
        FarTrees->CreateMeshSection(0, Batch.Points, Batch.Indices, Batch.Normals, Batch.UV[0],
            Batch.UV[1], Batch.UV[2], Batch.UV[3], Batch.Colors, Batch.Tangents, false);
    else
        FarTrees->UpdateMeshSection(0, Batch.Points, Batch.Normals, Batch.UV[0], Batch.UV[1], Batch.UV[2],
            Batch.UV[3], Batch.Colors, Batch.Tangents);
    Cards = Count;
}
} // namespace Pinewater
