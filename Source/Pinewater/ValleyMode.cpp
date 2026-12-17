#include "ValleyMode.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "OpenWaterDomain.h"
#include "PineView.h"
#include "UnrealClient.h"
#include "ValleyScene.h"

namespace
{
struct FStop
{
    FVector Eye, Target;
    float Fov;
};
const FStop Views[] = {
    {{1470, 49, 166}, {-950, -50, 93}, 62},
    {{-380, 90, 500}, {-8260, 405, 598}, 51},
    {{3410, 1790, 2130}, {-1680, 80, 365}, 62},
    {{-4390, 2170, 2940}, {-3630, 90, 180}, 69}
};

struct FControl
{
    FKey Key;
    const TCHAR* Text;
    const TCHAR* Active;
    float X, Width;
};
const FControl Controls[] = {
    {EKeys::One, TEXT("1   River"), nullptr, 327, 120},
    {EKeys::Two, TEXT("2   Pines"), nullptr, 455, 120},
    {EKeys::Three, TEXT("3   Lookout"), nullptr, 583, 138},
    {EKeys::Four, TEXT("4   Trails"), nullptr, 729, 110},
    {EKeys::SpaceBar, TEXT("Space   Glide"), TEXT("Space   Stop"), 847, 139},
    {EKeys::I, TEXT("I   Cards"), TEXT("I   Hide tint"), 994, 120},
    {EKeys::R, TEXT("R   Ripple"), nullptr, 1122, 111}
};
const FControl Traffic[] = {
    {EKeys::F, TEXT("F   Far +8"), nullptr, 303, 126},
    {EKeys::N, TEXT("N   Near +8"), nullptr, 437, 135},
    {EKeys::G, TEXT("G   Regrow"), nullptr, 580, 136},
    {EKeys::T, TEXT("T   Route"), TEXT("T   Hide route"), 724, 151},
    {EKeys::X, TEXT("X   Clear"), nullptr, 883, 111},
    {EKeys::B, TEXT("B   Reset"), nullptr, 1002, 112}
};
} // namespace

AValleyMode::AValleyMode()
{
    DefaultPawnClass = nullptr;
    HUDClass = AValleyHUD::StaticClass();
    PrimaryActorTick.bCanEverTick = true;
}

void AValleyMode::StartPlay()
{
    Super::StartPlay();
#if WITH_EDITOR
    bBake = !GIsEditor && FParse::Param(FCommandLine::Get(), TEXT("BakePines"));
    FString Run;
    FGuid Id;
    if (!GIsEditor && FParse::Value(FCommandLine::Get(), TEXT("ValleyCapture="), Run)
        && FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
    {
        CaptureDir = FPaths::ProjectSavedDir() / TEXT("Screenshots/Pinewater") / Run;
        IFileManager::Get().MakeDirectory(*CaptureDir, true);
    }
#endif
    Rail = FParse::Param(FCommandLine::Get(), TEXT("ValleyPines")) ? 1 :
        FParse::Param(FCommandLine::Get(), TEXT("ValleyLookout")) ? 2 : 0;
    bTrails = FParse::Param(FCommandLine::Get(), TEXT("ValleyTrails"));
}

void AValleyMode::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* Player = GetWorld()->GetFirstPlayerController();
    if (!Player || !Player->IsLocalPlayerController())
        return;
    int32 Width = 0, Height = 0;
    Player->GetViewportSize(Width, Height);
    if (Width <= 0 || Height <= 0)
        return;
    ++Frame;
#if WITH_EDITOR
    if (bBake)
    {
        if (Frame == 6)
            FPlatformMisc::RequestExitWithStatus(false, Pinewater::BakePines(GetWorld()) ? 0 : 1);
        return;
    }
#endif
    if (!Scene)
    {
        Scene = MakeShared<Pinewater::FValley>();
        Scene->Build(GetWorld(), Player);
        Player->bShowMouseCursor = CaptureDir.IsEmpty();
        Player->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false)
            .SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    }
    const float Seconds = CaptureDir.IsEmpty() ? FMath::Min(DeltaSeconds, 0.05f) : 1.f / 30;
    if (CaptureDir.IsEmpty())
        Interact(*Player, Seconds, Width, Height);
    else
        Capture();
    Position();
    Scene->UpdateForest(Width);
    if (!bPaused)
        Scene->Step(Seconds);
}

void AValleyMode::Position()
{
    const auto& A = Views[bTrails ? 3 : (Rail < 1 ? 0 : 1)];
    const auto& B = Views[bTrails ? 3 : (Rail < 1 ? 1 : 2)];
    const double T = FMath::SmoothStep(0.f, 1.f, Rail < 1 ? Rail : Rail - 1);
    const FVector Eye = FMath::Lerp(A.Eye, B.Eye, T);
    const FVector Target = FMath::Lerp(A.Target, B.Target, T);
    Scene->Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation() + Offset);
    Scene->Camera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(A.Fov, B.Fov, T) + Zoom);
}

void AValleyMode::Interact(APlayerController& Player, float Seconds, int32 Width, int32 Height)
{
    const auto Press = [&](FKey Key) { return Player.WasInputKeyJustPressed(Key); };
    const FVector2D Old = Mouse;
    if (!Player.GetMousePosition(Mouse.X, Mouse.Y))
        Mouse = FVector2D(-1, -1);
    const double Scale = Width / 1600.;
    Hover = INDEX_NONE;
    const auto Hit = [&](const FControl& Button, int32 Index, double Top)
    {
        if (bOverlay && Mouse.Y > Top && Mouse.Y < Top + 46 * Scale &&
            Mouse.X >= Button.X * Scale && Mouse.X < (Button.X + Button.Width) * Scale)
            Hover = Index;
        return Press(Button.Key) || (Hover == Index && Press(EKeys::LeftMouseButton));
    };
    for (int32 I = 0; I < UE_ARRAY_COUNT(Controls); ++I)
    {
        if (!Hit(Controls[I], I, Height - 67 * Scale)) continue;
        if (I < 4)
        {
            bTrails = I == 3;
            Rail = bTrails ? 1 : I;
            Direction = I == 2 ? -1 : 1;
            Zoom = 0;
            Offset = FRotator::ZeroRotator;
            bTour = false;
        }
        if (I == 4)
        {
            bTrails = false;
            bTour = !bTour;
        }
        if (I == 5)
            Scene->SetHighlight(!Scene->bHighlight);
        if (I == 6)
            Scene->Pulse();
    }
    if (bTrails)
    {
        auto& Paths = Scene->Trails;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Traffic); ++I)
        {
            if (!Hit(Traffic[I], UE_ARRAY_COUNT(Controls) + I, 21 * Scale)) continue;
            if (I < 2) { bPaused = false; Paths.Start(I); }
            if (I == 2) Paths.Regrow();
            if (I == 3) Paths.ToggleRoute();
            if (I == 4 || I == 5) Paths.Reset(I == 5);
        }
    }
    if (Press(EKeys::H))
        bOverlay = !bOverlay;
    if (Press(EKeys::P))
        bPaused = !bPaused;

    if (Player.IsInputKeyDown(EKeys::LeftMouseButton) && Mouse.X >= 0 && Old.X >= 0 &&
        (!bOverlay || (Mouse.Y < Height - 88 * Scale && (!bTrails || Mouse.Y > 88 * Scale))))
    {
        Offset.Yaw = FMath::Clamp(Offset.Yaw - (Mouse.X - Old.X) * 0.09 / Scale, -70., 70.);
        Offset.Pitch = FMath::Clamp(Offset.Pitch + (Mouse.Y - Old.Y) * 0.09 / Scale, -24., 25.);
    }
    Zoom = FMath::Clamp(Zoom + (Press(EKeys::MouseScrollDown) - Press(EKeys::MouseScrollUp)) * 4, -25.f, 20.f);
    const int32 Scrub = Player.IsInputKeyDown(EKeys::Right) - Player.IsInputKeyDown(EKeys::Left);
    if (Scrub) { bTour = false; bTrails = false; }
    Rail = FMath::Clamp(Rail + Seconds * (bTour ? Direction * 0.12f : Scrub * 0.36f), 0.f, 2.f);
    if (Rail <= 0 || Rail >= 2)
        Direction = Rail <= 0 ? 1 : -1;
}

void AValleyMode::Capture()
{
#if WITH_EDITOR
    auto Shot = [&](const TCHAR* Name)
    {
        const auto& Paths = Scene->Trails;
        if (bTrails)
            UE_LOG(LogTemp, Display, TEXT("Trail test %s far %.2f near %.2f selected %d party %d"),
                Name, Paths.Trips(0), Paths.Trips(1), Paths.ChosenFork(), Paths.Walkers.Num());
        const auto Stats = Scene->Water->GetWaterStats();
        UE_LOG(LogTemp, Display, TEXT("Pinewater: %s meshes %d cards %d switches %d water %.3f"),
            Name, Scene->Trees.Num() - Scene->Cards, Scene->Cards, Scene->Switches, Stats.ScheduledSeconds);
        FScreenshotRequest::RequestScreenshot(CaptureDir / Name + TEXT(".png"), false, false);
    };
    switch (Frame)
    {
        case 80: Shot(TEXT("RiverUI")); break;
        case 81: bOverlay = false; break;
        case 84: bPaused = true; Shot(TEXT("River")); break;
        case 85: Scene->SetHighlight(true); break;
        case 97: Shot(TEXT("RiverCards")); break;
        case 98: Scene->SetHighlight(false); Scene->Pulse(); bPaused = false; break;
        case 115: Shot(TEXT("Ripple")); break;
        case 116: Rail = 1; break;
        case 130: Shot(TEXT("Pines")); break;
        case 131: Scene->SetHighlight(true); break;
        case 146: Shot(TEXT("PinesCards")); break;
        case 147: Scene->SetHighlight(false); Rail = 2; break;
        case 174: Shot(TEXT("Lookout")); break;
        case 175: Scene->SetHighlight(true); break;
        case 190: Shot(TEXT("LookoutCards")); break;
        case 191: Scene->SetHighlight(false); bTrails = true; bOverlay = true; break;
        case 214: Shot(TEXT("TrailsUI")); break;
        case 215: bOverlay = false; break;
        case 220: Shot(TEXT("Trails")); break;
        case 221: Scene->SetHighlight(true); break;
        case 234: Shot(TEXT("TrailsCards")); break;
        case 235: Scene->SetHighlight(false); Scene->Trails.ToggleRoute(); break;
        case 249: Shot(TEXT("TrailFar")); break;
        case 250: Scene->Trails.ToggleRoute(); Scene->Trails.Regrow(); Scene->Trails.Regrow(); break;
        case 270: Shot(TEXT("TrailRegrown")); break;
        case 271: Scene->Trails.Start(1); break;
        case 330: Shot(TEXT("TrailWalk")); break;
        case 395: Scene->Trails.ToggleRoute(); break;
        case 403: Shot(TEXT("TrailNear")); break;
        case 404: Scene->Trails.ToggleRoute(); Scene->Trails.Reset(true); break;
        case 425: Shot(TEXT("TrailReset")); break;
        case 432: FPlatformMisc::RequestExit(false); break;
        default: break;
    }
#endif
}

void AValleyHUD::DrawHUD()
{
    Super::DrawHUD();
    if (Canvas)
        if (const auto* Mode = GetWorld()->GetAuthGameMode<AValleyMode>())
            Mode->Draw(*Canvas);
}

void AValleyMode::Draw(UCanvas& Canvas) const
{
    if (!Scene || Canvas.SizeX <= 0)
        return;
    const double S = Canvas.SizeX / 1600.;
    const double Y = Canvas.SizeY - 88 * S;
    auto Box = [&](double X, double Top, double Width, double Height, FLinearColor Color)
    {
        FCanvasTileItem Item(FVector2D(X * S, Y + Top * S), FVector2D(Width * S, Height * S), Color);
        Item.BlendMode = SE_BLEND_Translucent;
        Canvas.DrawItem(Item);
    };
    auto Label = [&](const FString& Text, double X, double Top, double Size, FLinearColor Color, bool Bold, bool Center = false)
    {
        const FSlateFontInfo Font(UEngine::GetMediumFont(), Size * S * 0.75, Bold ? TEXT("Bold") : TEXT("Regular"));
        FCanvasTextItem Item(FVector2D(X * S, Y + Top * S), FText::FromString(Text), Font, Color);
        Item.bCentreX = Center;
        Item.bCentreY = true;
        Canvas.DrawItem(Item);
    };
    const FLinearColor Ink = FColor(11, 29, 32);
    const FLinearColor Mint = FColor(136, 235, 190);
    const FLinearColor Warm = FColor(255, 184, 108);
    const FLinearColor Paper = FColor(238, 245, 239);
    const FLinearColor Soft = FColor(174, 202, 201);
    if (bTrails)
    {
        const auto& Paths = Scene->Trails;
        const auto Project = [&](FVector P) { return FVector2D(Canvas.Project(P + FVector(0, 0, 12))); };
        for (int32 Pass = 0; Pass < 2; ++Pass)
        for (int32 I = 1; I < Paths.Route.Num(); ++I)
        {
            FCanvasLineItem Item(Project(Paths.Route[I-1]), Project(Paths.Route[I]));
            Item.SetColor(Pass ? Mint : Ink);
            Item.LineThickness = (Pass ? 3 : 7) * S;
            Canvas.DrawItem(Item);
        }
        auto Mark = [&](FVector P, double R, FLinearColor Color)
        {
            const FVector2D Pixel = Project(P) / S;
            Box(Pixel.X-R-2, Pixel.Y-Y/S-R-2, 2*R+4, 2*R+4, Ink);
            Box(Pixel.X-R, Pixel.Y-Y/S-R, 2*R, 2*R, Color);
        };
        for (FVector P : Paths.Route) Mark(P, 3, Paper);
        for (FVector P : Paths.Walkers) Mark(P, 6, Warm);
        if (bOverlay)
        {
            const double Top = -Y / S;
            Box(0, Top, 1600, 88, Ink.CopyWithNewOpacity(.93f));
            Label(TEXT("Trail traffic"), 30, Top+31, 23, Paper, true);
            const FString Wear = FString::Printf(TEXT("Far %.1f    /    Near %.1f trips"), Paths.Trips(0), Paths.Trips(1));
            Label(Wear, 31, Top+60, 16, Mint, false);
            for (int32 I = 0; I < UE_ARRAY_COUNT(Traffic); ++I)
            {
                const auto& Button = Traffic[I];
                const bool Active = (Paths.IsWalking() && Paths.Side == I) || (I == 3 && Paths.bShowRoute);
                const bool Hot = Hover == int32(UE_ARRAY_COUNT(Controls)) + I;
                Box(Button.X, Top+21, Button.Width, 46, Active ? Mint : FLinearColor(Hot ? FColor(65,93,92) : FColor(37,59,63)));
                Label(Active && Button.Active ? Button.Active : Button.Text, Button.X + Button.Width*.5, Top+44, 17, Active ? Ink : Paper, true, true);
            }
            const auto* Status = Paths.IsWalking() ? TEXT("Walking to the river") :
                !Paths.bShowRoute ? TEXT("Send eight walkers along either fork") :
                Paths.Route.IsEmpty() ? TEXT("No connected route yet") :
                Paths.ChosenFork() == 0 ? TEXT("Selected the far fork") : TEXT("Selected the near fork");
            Label(Status, 1141, Top+31, 18, Paper, true);
            Label(TEXT("G advances 90 seconds of recovery"), 1141, Top+60, 16, Soft, false);
        }
    }
    if (!bOverlay) return;
    Box(0, 0, 1600, 88, Ink.CopyWithNewOpacity(0.94f));
    Box(0, 0, 1600, 2, Soft.CopyWithNewOpacity(0.24f));
    if (!bTrails) Box(0, 0, Rail * 800, 2, Mint);
    Label(TEXT("Pinewater Valley"), 30, 31, 25, Paper, true);
    Label(TEXT("OpenWater + OpenImpostor + OpenFootpaths"), 31, 60, 13, Mint, false);
    for (int32 I = 0; I < UE_ARRAY_COUNT(Controls); ++I)
    {
        const auto& Button = Controls[I];
        const bool On = I < 3 ? !bTrails && FMath::IsNearlyEqual(Rail, float(I), 0.02f) :
            I == 3 ? bTrails : I == 4 ? bTour : I == 5 && Scene->bHighlight;
        Box(Button.X, 21, Button.Width, 46, On ? (I == 5 ? Warm : Mint) :
            FLinearColor(Hover == I ? FColor(65, 93, 92) : FColor(37, 59, 63)));
        Label(On && Button.Active ? Button.Active : Button.Text, Button.X + Button.Width * 0.5,
            44, 17, On ? Ink : Paper, true, true);
    }
    Label(FString::Printf(TEXT("%d meshes    /    %d impostors"), Scene->Trees.Num() - Scene->Cards,
        Scene->Cards), 1255, 32, 18, Scene->bHighlight ? Warm : Paper, true);
    Label(bPaused ? TEXT("Paused    P   Resume") : TEXT("Drag to look    /    H   Hide controls"), 1255, 59, 15, Soft, false);
}
