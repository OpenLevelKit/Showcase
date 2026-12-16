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
    {{3410, 1790, 2130}, {-1680, 80, 365}, 62}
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
    {EKeys::SpaceBar, TEXT("Space   Glide"), TEXT("Space   Stop"), 741, 162},
    {EKeys::I, TEXT("I   Show cards"), TEXT("I   Hide tint"), 911, 169},
    {EKeys::R, TEXT("R   Ripple"), nullptr, 1088, 136}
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
    const auto& A = Views[Rail < 1 ? 0 : 1];
    const auto& B = Views[Rail < 1 ? 1 : 2];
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
    for (int32 I = 0; I < UE_ARRAY_COUNT(Controls); ++I)
    {
        const auto& Button = Controls[I];
        if (bOverlay && Mouse.Y > Height - 67 * Scale && Mouse.Y < Height - 21 * Scale
            && Mouse.X >= Button.X * Scale && Mouse.X < (Button.X + Button.Width) * Scale)
            Hover = I;
        if (!Press(Button.Key) && !(Hover == I && Press(EKeys::LeftMouseButton)))
            continue;
        if (I < 3)
        {
            Rail = I;
            Direction = I == 2 ? -1 : 1;
            Zoom = 0;
            Offset = FRotator::ZeroRotator;
            bTour = false;
        }
        if (I == 3)
            bTour = !bTour;
        if (I == 4)
            Scene->SetHighlight(!Scene->bHighlight);
        if (I == 5)
            Scene->Pulse();
    }
    if (Press(EKeys::H))
        bOverlay = !bOverlay;
    if (Press(EKeys::P))
        bPaused = !bPaused;

    if (Player.IsInputKeyDown(EKeys::LeftMouseButton) && Mouse.X >= 0 && Old.X >= 0 &&
        (!bOverlay || Mouse.Y < Height - 88 * Scale))
    {
        Offset.Yaw = FMath::Clamp(Offset.Yaw - (Mouse.X - Old.X) * 0.09 / Scale, -70., 70.);
        Offset.Pitch = FMath::Clamp(Offset.Pitch + (Mouse.Y - Old.Y) * 0.09 / Scale, -24., 25.);
    }
    Zoom = FMath::Clamp(Zoom + (Press(EKeys::MouseScrollDown) - Press(EKeys::MouseScrollUp)) * 4, -25.f, 20.f);
    const int32 Scrub = Player.IsInputKeyDown(EKeys::Right) - Player.IsInputKeyDown(EKeys::Left);
    if (Scrub)
        bTour = false;
    Rail = FMath::Clamp(Rail + Seconds * (bTour ? Direction * 0.12f : Scrub * 0.36f), 0.f, 2.f);
    if (Rail <= 0 || Rail >= 2)
        Direction = Rail <= 0 ? 1 : -1;
}

void AValleyMode::Capture()
{
#if WITH_EDITOR
    auto Shot = [&](const TCHAR* Name)
    {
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
        case 196: FPlatformMisc::RequestExit(false); break;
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
    if (!Scene || !bOverlay || Canvas.SizeX <= 0)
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
    Box(0, 0, 1600, 88, Ink.CopyWithNewOpacity(0.94f));
    Box(0, 0, 1600, 2, Soft.CopyWithNewOpacity(0.24f));
    Box(0, 0, Rail * 800, 2, Mint);
    Label(TEXT("Pinewater Valley"), 30, 31, 25, Paper, true);
    Label(TEXT("OpenWater   +   OpenImpostor"), 31, 60, 16, Mint, false);
    for (int32 I = 0; I < UE_ARRAY_COUNT(Controls); ++I)
    {
        const auto& Button = Controls[I];
        const bool On = I < 3 ? FMath::IsNearlyEqual(Rail, float(I), 0.02f) :
            I == 3 ? bTour : I == 4 && Scene->bHighlight;
        Box(Button.X, 21, Button.Width, 46, On ? (I == 4 ? Warm : Mint) :
            FLinearColor(Hover == I ? FColor(65, 93, 92) : FColor(37, 59, 63)));
        Label(On && Button.Active ? Button.Active : Button.Text, Button.X + Button.Width * 0.5,
            44, 17, On ? Ink : Paper, true, true);
    }
    Label(FString::Printf(TEXT("%d meshes    /    %d impostors"), Scene->Trees.Num() - Scene->Cards,
        Scene->Cards), 1255, 32, 18, Scene->bHighlight ? Warm : Paper, true);
    Label(bPaused ? TEXT("Water paused    P   Resume") : TEXT("Drag to look    /    H   Hide controls"), 1255, 59, 15, Soft, false);
}
