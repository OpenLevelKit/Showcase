#include "ValleyScene.h"

#include "Algo/BinarySearch.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "PineView.h"
#include "ProceduralMeshComponent.h"

namespace Pinewater
{
namespace
{
struct FBoulder { double X, Y, Radius, Height; };
constexpr FBoulder Shoals[] = {
    {961, -260, 105, 99}, {783, -120, 87, 115}, {680, -270, 82, 111}, {272, 390, 135, 183},
    {-315, -265, 112, 144}, {-380, -142, 73, 102}, {-970, 104, 144, 176}, {-1150, 234, 84, 117},
    {-1520, -272, 90, 128}, {-1790, -420, 130, 146}, {85, -30, 68, 115}
};

double Noise(double X, double Y)
{
    return FMath::PerlinNoise2D(FVector2D(X, Y));
}

double GridPoint(double T)
{
    // Spend most vertices near the water, stretching out to the skyline.
    return T * (3550 + T * T * (17600 + 86300 * FMath::Pow(T, 6.0)));
}

struct FProp
{
    UInstancedStaticMeshComponent* Batch;
    FVector Bounds;
    FProp(AActor* Owner, const FString& Name, UMaterialInterface* Material, bool bFallback)
    {
        auto* Shape = Load<UStaticMesh>(*(TEXT("/Game/WaterLab/Scans/SM_") + Name));
        Bounds = Shape->GetBounds().BoxExtent;
        Batch = NewObject<UInstancedStaticMeshComponent>(Owner);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCanEverAffectNavigation(false);
        Batch->SetStaticMesh(Shape);
        Batch->SetMaterial(0, Material);
        Batch->SetForceDisableNanite(bFallback);
    }
};
} // namespace

double Channel(double X)
{
    return 230 * FMath::Sin(X * 0.00171) - 98 * FMath::Sin(X * 0.0037);
}

double Ground(double X, double Y)
{
    const double Bank = FMath::Abs(Y - Channel(X)) - 610 - 89 * FMath::Cos(0.0027 * X);
    const double Margin = FMath::Max(Bank, FMath::Abs(X) - 2230);
    const double Bed = -98 + 26 * Noise(X * 0.004, Y * 0.004) + 9 * Noise(X * 0.012, Y * 0.012);
    const double Relief = Noise(X * 0.00063, Y * 0.00063);
    double Z = FMath::Max(Bed, 0.48 * FMath::Min(Margin, 130.) + 18 * Relief);
    if (Margin > 0)
    {
        // Bound fine relief independently of distance. Large ridges use
        // longer wavelengths as the terrain grid becomes coarser.
        const double Shore = FMath::Min(Margin, 1400.);
        const double Hills = FMath::Min(Margin, 18500.);
        Z += Shore * (0.064 * Relief + 0.023 * Noise(X * 0.0021, Y * 0.0021));
        Z += Hills * (0.093 + 0.080 * Noise(X * 0.00018, Y * 0.00018));
        const double Ridge = FMath::SmoothStep(14300., 61100., Margin);
        const double Crest = 0.118 + 0.116 * Noise(X * 0.000047, Y * 0.000054) + 0.026 * Noise(X * 0.00013, Y * 0.00013);
        Z += Ridge * Margin * Crest;
    }
    if (Margin <= 0)
    {
        for (const auto& B : Shoals)
        {
            const double R2 = (FMath::Square(X - B.X) + FMath::Square(Y - B.Y)) / FMath::Square(B.Radius);
            // Obstruct the current with a low shelf inside the boulder.
            // A full-height copy of the rock would poke gravel through its sides.
            if (R2 < 1 && Z < 4)
                Z = FMath::Min(4., Z + B.Height * (1 - R2));
        }
    }
    return Z;
}

// Plant on the actual rendered triangle, even where a distant cell spans
// several metres. Evaluating the continuous noise here could leave floating roots.
double FValley::Grade(double X, double Y) const
{
    const int32 N = BankAxis.Num();
    const int32 I = FMath::Clamp(Algo::UpperBound(BankAxis, X) - 1, 0, N - 2);
    const int32 J = FMath::Clamp(Algo::UpperBound(BankAxis, Y) - 1, 0, N - 2);
    const double U = (X - BankAxis[I]) / (BankAxis[I + 1] - BankAxis[I]);
    const double V = (Y - BankAxis[J]) / (BankAxis[J + 1] - BankAxis[J]);
    const int32 K = J * N + I;
    const double Base = BankHeight[K], Diagonal = BankHeight[K + N + 1];
    const double Z = U < V ? Base * (1 - V) + BankHeight[K + N] * (V - U) + Diagonal * U
                           : Base * (1 - U) + BankHeight[K + 1] * (U - V) + Diagonal * V;
    return Z;
}

void FValley::BuildLandscape()
{
    constexpr int32 N = 247;
    for (int32 I = 0; I < N; ++I)
        BankAxis.Add(GridPoint(2.0 * I / (N - 1) - 1));
    TArray<FVector> Points, Normals;
    TArray<FVector2D> UV;
    TArray<FColor> Tint;
    TArray<int32> Indices;
    for (int32 J = 0; J < N; ++J)
    for (int32 I = 0; I < N; ++I)
    {
        const double X = BankAxis[I], Y = BankAxis[J];
        const double H = Ground(X, Y);
        // Keep the separate gravel bed visible beneath the wet surface.
        const bool bChannel = FMath::Abs(X) < 2100 && FMath::Abs(Y - Channel(X)) < 490;
        const double Z = bChannel ? H - 155 : H - 55 + 62 * FMath::SmoothStep(0., 42., H);
        BankHeight.Add(Z);
        Points.Emplace(X, Y, Z);
        Normals.Add(FVector(Ground(X - 10, Y) - Ground(X + 10, Y),
            Ground(X, Y - 10) - Ground(X, Y + 10), 20).GetSafeNormal());
        UV.Emplace(X / 260, Y / 260);
        const float Moss = FMath::Clamp(0.57 + Noise(X * 0.0016, Y * 0.0016), 0., 1.);
        FLinearColor Color = FMath::Lerp(FLinearColor(0.065f, 0.047f, 0.026f),
            FLinearColor(0.021f, 0.058f, 0.015f), Moss);
        Color = FMath::Lerp(Color, FLinearColor(0.076f, 0.115f, 0.142f), float(FMath::SmoothStep(1500., 4350., H)));
        Color = FMath::Lerp(Color, FLinearColor(0.82f, 0.87f, 0.89f), float(FMath::SmoothStep(14400., 16800., H)));
        Tint.Add(Color.ToFColor(false));
        if (I && J)
        {
            const int32 K = J * N + I;
            Indices.Append({K - N - 1, K - 1, K, K, K - N, K - N - 1});
        }
    }
    auto* Hills = NewObject<UProceduralMeshComponent>(Landscape);
    Hills->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Hills->SetMaterial(0, Load<UMaterialInterface>(TEXT("/Game/Pinewater/M_Bank")));
    Hills->CreateMeshSection(0, Points, Indices, Normals, UV, Tint, {}, false);
    Hills->RegisterComponent();

    TArray<FProp> Stones, Ferns;
    for (int32 Set = 1; Set <= 2; ++Set)
    {
        const FString Base = FString::Printf(TEXT("rock_moss_set_0%d"), Set);
        auto* Mat = Load<UMaterialInterface>(*(TEXT("/Game/WaterLab/Materials/M_") + Base));
        for (int32 I = 0; I < 5 + Set; ++I)
            Stones.Emplace(Landscape, Base + TEXT("_") + FString::FromInt(I), Mat, bPortable);
    }
    auto* Frond = Load<UMaterialInterface>(TEXT("/Game/WaterLab/Materials/M_fern_02"));
    for (int32 I = 0; I < 4; ++I)
        Ferns.Emplace(Landscape, FString::Printf(TEXT("fern_02_%d"), I), Frond, bPortable);
    FRandomStream Dice(50342);
    auto Stone = [&](FVector P, double R, double Height)
    {
        const auto& Rock = Stones[Dice.RandRange(0, Stones.Num() - 1)];
        const FRotator Angle(5, Dice.FRandRange(0, 360), -7);
        const FVector Scale(R / Rock.Bounds.X, R * 0.83 / Rock.Bounds.Y, Height / Rock.Bounds.Z);
        Rock.Batch->AddInstance(FTransform(Angle, P, Scale));
    };
    for (const auto& B : Shoals)
        Stone(FVector(B.X, B.Y, -47), B.Radius * 1.13, B.Height - 36);
    for (int32 Bank : {-1, 1})
    for (int32 I = 0; I < 70; ++I)
    {
        const double X = -2500 + 73 * I + Dice.FRandRange(-42, 42);
        const double Y = Channel(X) + Bank * Dice.FRandRange(550, 940);
        const double R = Dice.FRandRange(41, 163);
        const double Z = Ground(X, Y);
        Stone(FVector(X, Y, Z - 25), R, R * 0.86);
        for (int32 J = 0; J < 3; ++J)
        {
            const double U = X + Dice.FRandRange(-90, 90);
            const double V = Y + Bank * Dice.FRandRange(5, 154);
            const double Size = Dice.FRandRange(1, 2.25);
            const FRotator Turn(9, Dice.FRandRange(0, 360), -5);
            const FVector Pos(U, V, FMath::Max(5., Ground(U, V)) + Size * 14);
            Ferns[Dice.RandRange(0, 3)].Batch->AddInstance(FTransform(Turn, Pos, FVector(Size)));
        }
    }
    for (int32 I = 0; I < 220; ++I)
    {
        const double X = Dice.FRandRange(-2100, 2100);
        const double Y = Channel(X) + Dice.FRandRange(-540, 540);
        const double R = Dice.FRandRange(10, 52);
        Stone(FVector(X, Y, Ground(X, Y) - 2), R, R * 0.54);
    }
    for (int32 I = -7; I <= 7; ++I)
    {
        const double R = Dice.FRandRange(110, 215);
        Stone(FVector(-2250, I * 138, 26), R, R * 0.7);
    }
    // Additional patches of bracken and granite rise beyond the stony waterline.
    for (int32 I = 0; I < 136; ++I)
    {
        const double X = Dice.FRandRange(-6700, 3350);
        const double Y = Dice.FRandRange(-3300, 3300);
        if (Ground(X, Y) < 53)
            continue;
        const double R = Dice.FRandRange(38, 176);
        Stone(FVector(X, Y, Grade(X, Y) - R * 0.4), R, R * 0.87);
        for (int32 J = 0; J < 7; ++J)
        {
            const double U = X + Dice.FRandRange(-240, 240);
            const double V = Y + Dice.FRandRange(-190, 190);
            if (Ground(U, V) < 48)
                continue;
            const double Size = Dice.FRandRange(2.1, 4.7);
            const FRotator Turn(-4, Dice.FRandRange(0, 360), 14);
            Ferns[Dice.RandRange(0, 3)].Batch->AddInstance(FTransform(Turn, FVector(U, V, Grade(U, V) + Size * 16), FVector(Size)));
        }
    }
    // Looser clusters along the clearing leave room for a path.
    for (int32 I = 0; I < 142; ++I)
    {
        const double X = Dice.FRandRange(-7010, -2660);
        const double Y = Dice.FRandRange(-2120, 2150);
        if (FMath::Abs(Y - Channel(X)) < 130 + 85 * Noise(X * 0.004, 0))
            continue;
        const double R = Dice.FRandRange(25, 104);
        if (I % 2 == 0)
            Stone(FVector(X, Y, Grade(X, Y) - R * 0.28), R, R * 0.71);
        for (int32 J = 0; J < 3; ++J)
        {
            const double U = X + Dice.FRandRange(-148, 148);
            const double V = Y + Dice.FRandRange(-120, 120);
            const double Size = Dice.FRandRange(0.92, 2.21);
            const FRotator Turn(6, Dice.FRandRange(0, 360), -5);
            const FVector Pos(U, V, Grade(U, V) + Size * 14);
            Ferns[Dice.RandRange(0, 3)].Batch->AddInstance(FTransform(Turn, Pos, FVector(Size)));
        }
    }
    BuildGrasses();
    FProp Wood(Landscape, TEXT("dead_tree_trunk_02_0"),
        Load<UMaterialInterface>(TEXT("/Game/WaterLab/Materials/M_dead_tree_trunk_02")), bPortable);
    Wood.Batch->AddInstance(FTransform(FRotator(7, 63, 12), FVector(-485, 525, 53), FVector(1.85, 1.45, 1.45)));
    Wood.Batch->RegisterComponent();
    for (const auto& Rock : Stones)
        Rock.Batch->RegisterComponent();
    for (const auto& Fern : Ferns)
        Fern.Batch->RegisterComponent();
}

void FValley::BuildGrasses()
{
    // One static, shadow-free section. Vary both coverage and color at the
    // scale of a patch, then use a few triangles for each tuft.
    FRandomStream Scatter(9861);
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> TexCoords;
    TArray<FColor> Colors;
    TArray<int32> Triangles;
    for (int32 I = 0; I < 18700; ++I)
    {
        const double X = Scatter.FRandRange(-6220, -2570);
        const double Y = Scatter.FRandRange(-2130, 2170);
        const double Edge = FMath::Abs(Y - Channel(X)) + Noise(X * 0.006, Y * 0.006) * 178;
        const float Patch = FMath::Clamp(0.61 + Noise(X * 0.003, Y * 0.003), 0., 1.);
        if (Edge < 110 || Scatter.FRand() > 0.3f + Patch)
            continue;
        const FVector Root(X, Y, Grade(X, Y) - 3);
        const double Size = Scatter.FRandRange(9, 35) * (0.49 + 0.82 * Patch);
        const auto Tip = FMath::Lerp(FLinearColor(0.12f, 0.22f, 0.053f),
                                    FLinearColor(0.39f, 0.36f, 0.11f), Patch * Scatter.FRand());
        for (int32 Blade = 0; Blade < 4; ++Blade)
        {
            const double Heading = Scatter.FRand() * UE_TWO_PI;
            const FVector Lean(FMath::Cos(Heading), FMath::Sin(Heading), 0);
            const FVector Base = Root + Lean * (Size * 0.44);
            const FVector Half = FVector(-Lean.Y, Lean.X, 0) * (Size * 0.083);
            const FVector Top = Base + (Lean * 0.54 + FVector(0, 0.19, 1)) * (Size * Scatter.FRandRange(0.71, 1.25));
            const int32 K = Vertices.Num();
            for (FVector Point : {Base - Half, Base + Half, Top})
            {
                Colors.Add((Point.Z > Base.Z ? Tip : Tip * 0.42f).ToFColor(false));
                Normals.Add((Lean * 0.6 + FVector::UpVector).GetSafeNormal());
                TexCoords.Emplace(Point.X / 130, Point.Y / 130);
                Vertices.Add(Point);
            }
            // Keep the lit side facing up with two-sided bank shading.
            Triangles.Append({K, K + 1, K + 2});
        }
    }
    auto* Clearing = NewObject<UProceduralMeshComponent>(Landscape);
    Clearing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Clearing->SetCastShadow(false);
    Clearing->SetMaterial(0, Load<UMaterialInterface>(TEXT("/Game/Pinewater/M_Bank")));
    Clearing->CreateMeshSection(0, Vertices, Triangles, Normals, TexCoords, Colors, {}, false);
    Clearing->RegisterComponent();
}
} // namespace Pinewater
