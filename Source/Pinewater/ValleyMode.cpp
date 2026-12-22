#include "ValleyMode.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "OpenCloudSky.h"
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
    {{-4390, 2170, 2940}, {-3630, 90, 180}, 69},
    {{-5910, 585, 824}, {-2750, -75, 135}, 71},
    {{1840, 182, 324}, {-3400, -1280, 1090}, 87}
};

struct FControl
{
    FKey Key;
    const TCHAR* Text;
    const TCHAR* Active;
    float X, Width;
};
const FControl Controls[] = {
    {EKeys::One, TEXT("1   River"), nullptr, 251, 105},
    {EKeys::Two, TEXT("2   Pines"), nullptr, 364, 104},
    {EKeys::Three, TEXT("3   Lookout"), nullptr, 476, 124},
    {EKeys::Four, TEXT("4   Trails"), nullptr, 608, 105},
    {EKeys::Five, TEXT("5   Meadow"), nullptr, 721, 119},
    {EKeys::Six, TEXT("6   Weather"), nullptr, 848, 124},
    {EKeys::SpaceBar, TEXT("Space   Glide"), TEXT("Space   Stop"), 980, 135},
    {EKeys::I, TEXT("I   Cards"), TEXT("I   Hide tint"), 1123, 115},
    {EKeys::R, TEXT("R   Ripple"), nullptr, 1246, 109}
};
const FControl Skies[] = {
    {EKeys::D, TEXT("D   Day"), nullptr, 300, 95},
    {EKeys::W, TEXT("W   Rain"), nullptr, 402, 103},
    {EKeys::F, TEXT("F   Play storm"), nullptr, 512, 142},
    {EKeys::S, TEXT("S   Sunset"), nullptr, 661, 117},
    {EKeys::N, TEXT("N   Night"), nullptr, 785, 107},
    {EKeys::M, TEXT("M   Deck"), nullptr, 1017, 103},
    {EKeys::C, TEXT("C   Broken"), nullptr, 899, 111},
    {EKeys::E, TEXT("E   Shelter"), TEXT("E   Step out"), 1127, 133},
    {EKeys::G, TEXT("G   Fog"), nullptr, 1267, 93}
};
const FControl Traffic[] = {
    {EKeys::F, TEXT("F   Far +8"), nullptr, 303, 126},
    {EKeys::N, TEXT("N   Near +8"), nullptr, 437, 135},
    {EKeys::G, TEXT("G   Regrow"), nullptr, 580, 136},
    {EKeys::T, TEXT("T   Route"), TEXT("T   Hide route"), 724, 151},
    {EKeys::X, TEXT("X   Clear"), nullptr, 883, 111},
    {EKeys::B, TEXT("B   Reset"), nullptr, 1002, 112},
    {EKeys::A, TEXT("A   Grow"), TEXT("A   Growing"), 1122, 132},
    {EKeys::L, TEXT("L   Adaptive"), TEXT("L   All cards"), 1262, 138}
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
    if (FParse::Param(FCommandLine::Get(), TEXT("ValleyTrails"))) FixedView = 3;
    if (FParse::Param(FCommandLine::Get(), TEXT("ValleyMeadow"))) FixedView = 4;
    if (FParse::Param(FCommandLine::Get(), TEXT("ValleyWeather")) ||
        FParse::Param(FCommandLine::Get(), TEXT("ValleyFog")) ||
        FParse::Param(FCommandLine::Get(), TEXT("ValleyBroken"))) FixedView = 5;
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
        Scene->Trails.bGrow = FixedView == 4;
        if (IsWeatherView())
        {
            if (FParse::Param(FCommandLine::Get(), TEXT("ValleyFog"))) Scene->Weather.ToggleFog();
            else Scene->Weather.Select(FParse::Param(FCommandLine::Get(), TEXT("ValleyBroken")) ?
                Pinewater::ESky::Broken : Pinewater::ESky::Rain);
        }
#if WITH_EDITOR
        Scene->Weather.bStillGrass = !CaptureDir.IsEmpty();
        if (!CaptureDir.IsEmpty()) Scene->Weather.MeterLux(GetWorld());
        if (FParse::Param(FCommandLine::Get(), TEXT("GrassBlades")))
            Scene->GrassDetail = EGrassDetail::Blades;
        if (FParse::Param(FCommandLine::Get(), TEXT("GrassStudy")))
        {
            bOverlay = false;
            Scene->Trails.bGrow = false;
        }
#endif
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
    Scene->UpdateGrass(Width);
    Scene->Weather.Update(*Scene, Seconds, bPaused);
    if (!bPaused)
    {
        Scene->Step(Seconds);
        if (IsPathView()) Scene->Trails.Recover(CaptureDir.IsEmpty() ? DeltaSeconds : Seconds);
    }
}

void AValleyMode::Position()
{
    const auto& A = Views[HasFixedView() ? FixedView : (Rail < 1 ? 0 : 1)];
    const auto& B = Views[HasFixedView() ? FixedView : (Rail < 1 ? 1 : 2)];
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
        if (I < UE_ARRAY_COUNT(Views))
        {
            FixedView = I >= 3 ? I : INDEX_NONE;
            Scene->Trails.bGrow = I == 4;
            if (IsWeatherView() && Scene->Weather.View == Pinewater::ESky::Day && !Scene->Weather.HasFog())
                Scene->Weather.Select(Pinewater::ESky::Rain);
            Rail = HasFixedView() ? 1 : I;
            Direction = I == 2 ? -1 : 1;
            Zoom = 0;
            Offset = FRotator::ZeroRotator;
            bTour = false;
        }
        if (Controls[I].Key == EKeys::SpaceBar)
        {
            FixedView = INDEX_NONE;
            bTour = !bTour;
        }
        if (Controls[I].Key == EKeys::I) Scene->SetHighlight(!Scene->bHighlight);
        if (Controls[I].Key == EKeys::R) Scene->Pulse();
    }
    if (IsWeatherView())
    {
        auto& Weather = Scene->Weather;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Skies); ++I)
        {
            if (!Hit(Skies[I], UE_ARRAY_COUNT(Controls)+I, 21*Scale)) continue;
            if (Skies[I].Key == EKeys::E) Weather.bShelter = !Weather.bShelter;
            else if (Skies[I].Key == EKeys::G) Weather.ToggleFog();
            else { bPaused = false; Weather.Select(Pinewater::ESky(I)); }
        }
    }
    if (IsPathView())
    {
        auto& Paths = Scene->Trails;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Traffic); ++I)
        {
            if (!Hit(Traffic[I], UE_ARRAY_COUNT(Controls) + I, 21 * Scale)) continue;
            if (I < 2) { bPaused = false; Paths.Start(I); }
            if (I == 2) Paths.Regrow();
            if (I == 3) Paths.ToggleRoute();
            if (I == 4 || I == 5) Paths.Reset(I == 5);
            if (I == 6) { bPaused = false; Paths.bGrow = !Paths.bGrow; }
            if (I == 7) Scene->GrassDetail = Scene->GrassDetail == EGrassDetail::Adaptive
                ? EGrassDetail::Impostors : EGrassDetail::Adaptive;
        }
    }
    if (Press(EKeys::H))
        bOverlay = !bOverlay;
    if (Press(EKeys::P))
        bPaused = !bPaused;

    if (Player.IsInputKeyDown(EKeys::LeftMouseButton) && Mouse.X >= 0 && Old.X >= 0 &&
        (!bOverlay || (Mouse.Y < Height - 88 * Scale && (!HasFixedView() || Mouse.Y > 88 * Scale))))
    {
        Offset.Yaw = FMath::Clamp(Offset.Yaw - (Mouse.X - Old.X) * 0.09 / Scale, -70., 70.);
        Offset.Pitch = FMath::Clamp(Offset.Pitch + (Mouse.Y - Old.Y) * 0.09 / Scale, -24., 25.);
    }
    Zoom = FMath::Clamp(Zoom + (Press(EKeys::MouseScrollDown) - Press(EKeys::MouseScrollUp)) * 4, -25.f, 20.f);
    const int32 Scrub = Player.IsInputKeyDown(EKeys::Right) - Player.IsInputKeyDown(EKeys::Left);
    if (Scrub) { bTour = false; FixedView = INDEX_NONE; }
    Rail = FMath::Clamp(Rail + Seconds * (bTour ? Direction * 0.12f : Scrub * 0.36f), 0.f, 2.f);
    if (Rail <= 0 || Rail >= 2)
        Direction = Rail <= 0 ? 1 : -1;
}

void AValleyMode::Capture()
{
#if WITH_EDITOR
    auto Shot = [&](const TCHAR* Name)
    {
        const auto G = Scene->Grass->GetGrassCounts();
        UE_LOG(LogTemp, Display, TEXT("Grass test %s tufts %d cards %d tiles %d"), Name, G.Tufts, G.Cards, G.Tiles);
        const auto& Paths = Scene->Trails;
        if (IsWeatherView())
        {
            auto& W = Scene->Weather;
            UE_LOG(LogTemp, Display, TEXT("Exposure %s earth %d lux %.4f card %.4f bias %.4f"),
                Name, W.Sky->UsesEarthLighting(), W.GroundLux, W.MeterLux(GetWorld()), W.Bias);
            UE_LOG(LogTemp, Display, TEXT("Sky test %s rate %.2f caught %.4f remainder %.8f outdoor %d hour %.2f clock %.2f"),
                Name, W.Rate, W.DepositedLitres, W.Gauge.remainderMm, !W.bShelter, W.SolarHour, W.WeatherSeconds);
            UE_LOG(LogTemp, Display, TEXT("River light %s fog %d transmission %.7f caustics %.7f sunVisible %d"),
                Name, W.HasFog(), W.LiquidSun*W.CloudSun, Scene->Water->CausticStrength, W.Sky->Sun->IsVisible());
        }
        if (IsPathView())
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
        case 191: Scene->SetHighlight(false); FixedView = 3; bOverlay = true; break;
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
        case 426: FixedView = 4; bOverlay = true; break;
        case 458: Shot(TEXT("MeadowUI")); break;
        case 459: bOverlay = false; break;
        case 467: Shot(TEXT("Meadow")); break;
        case 468: Scene->SetHighlight(true); break;
        case 483: Shot(TEXT("MeadowTint")); break;
        case 484: Scene->SetHighlight(false); Scene->GrassDetail = EGrassDetail::Blades; break;
        case 505: Shot(TEXT("MeadowBlades")); break;
        case 506: Scene->GrassDetail = EGrassDetail::Impostors; break;
        case 528: Shot(TEXT("MeadowCards")); break;
        case 529: Scene->Trails.Regrow(); Scene->Trails.Regrow(); break;
        case 552: Shot(TEXT("MeadowCardGrowth")); break;
        case 553:
            Scene->Trails.Reset(true);
            Scene->Trails.bGrow = true;
            Scene->GrassDetail = EGrassDetail::Adaptive;
            break;
        case 967: Shot(TEXT("MeadowRecovery")); break;
        case 974:
            FixedView = 5;
            Scene->Trails.bGrow = false;
            Scene->Weather.Select(Pinewater::ESky::Day);
            break;
        case 1024: Shot(TEXT("WeatherDay")); break;
        case 1025: Scene->Weather.Select(Pinewater::ESky::Rain); bOverlay = true; break;
        case 1077: Shot(TEXT("WeatherUI")); break;
        case 1078: bOverlay = false; break;
        case 1085: Shot(TEXT("Weather")); break;
        case 1086: Scene->SetHighlight(true); break;
        case 1103: Shot(TEXT("WeatherCards")); break;
        case 1104: Scene->SetHighlight(false); Scene->Weather.bShelter = true; break;
        case 1134: Shot(TEXT("WeatherShelter")); break;
        case 1135:
            Scene->Weather.bShelter = false;
            Scene->Weather.Select(Pinewater::ESky::Sunset);
            break;
        case 1190: Shot(TEXT("WeatherSunset")); break;
        case 1191: Scene->Weather.Select(Pinewater::ESky::Night); break;
        case 1250: Shot(TEXT("WeatherNight")); break;
        case 1251: Scene->Weather.Select(Pinewater::ESky::Day); break;
        case 1300: Shot(TEXT("WeatherReturn")); break;
        case 1301:
            // Start in the fully wet core and run the same 32x front as the UI.
            Scene->Weather.Select(Pinewater::ESky::Front);
            Scene->Weather.Sky->Seek(950.);
            break;
        case 1350: Shot(TEXT("WeatherFront")); break;
        case 1351:
            Scene->Weather.Select(Pinewater::ESky::Day);
            Scene->Weather.ToggleFog();
            break;
        case 1403: Shot(TEXT("WeatherFog")); break;
        case 1404: Scene->SetHighlight(true); break;
        case 1421: Shot(TEXT("WeatherFogCards")); break;
        case 1422:
            Scene->SetHighlight(false);
            Scene->Weather.Select(Pinewater::ESky::Marine);
            bOverlay = true;
            break;
        case 1457: Shot(TEXT("WeatherDeckFog")); break;
        case 1458: Scene->Weather.ToggleFog(); bOverlay = false; break;
        case 1512: Shot(TEXT("WeatherDeck")); break;
        case 1513: Scene->Weather.Select(Pinewater::ESky::Day); break;
        case 1565: Shot(TEXT("WeatherCleared")); break;
        case 1566: Scene->SetHighlight(true); break;
        case 1583: Shot(TEXT("WeatherClearedCards")); break;
        case 1584:
            // Shafts from the opening view, then the river in sun and in shade.
            Scene->SetHighlight(false);
            Scene->Weather.Select(Pinewater::ESky::Broken);
            Scene->Weather.Sky->SetRate(0);
            break;
        case 1645: Shot(TEXT("WeatherBroken")); break;
        case 1646: Scene->Weather.Sky->Seek(Scene->Weather.FindLight(true, 0)); break;
        case 1695: Shot(TEXT("WeatherBrokenSun")); break;
        case 1696: Scene->Weather.Sky->Seek(Scene->Weather.FindLight(false, Scene->Weather.WeatherSeconds)); break;
        case 1745: Shot(TEXT("WeatherBrokenShade")); break;
        case 1746: Scene->Weather.Select(Pinewater::ESky::Marine); break;
        case 1795: Shot(TEXT("WeatherBrokenDeck")); break;
        case 1796: Scene->Weather.Select(Pinewater::ESky::Day); break;
        case 1855: Shot(TEXT("WeatherBrokenCleared")); break;
        case 1856:
            // Same paused light and reflection with 0, 1/4 and 1/2 of the
            // stream's extinction. Differences isolate light from the bed.
            FixedView = INDEX_NONE;
            Rail = 0;
            bPaused = true;
            Scene->Weather.bFixedTone = true;
            Scene->SetStream(0, false);
            break;
        case 1896: Shot(TEXT("StreamBare")); break;
        case 1897: Scene->SetStream(.25f, false); break;
        case 1920: Shot(TEXT("StreamQuarter")); break;
        case 1921: Scene->SetStream(.5f, false); break;
        case 1944: Shot(TEXT("StreamHalf")); break;
        case 1954: FPlatformMisc::RequestExit(false); break;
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
    if (IsPathView())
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
                const bool Active = (Paths.IsWalking() && Paths.Side == I) || (I == 3 && Paths.bShowRoute) ||
                    (I == 6 && Paths.bGrow) || (I == 7 && Scene->GrassDetail == EGrassDetail::Impostors);
                const bool Hot = Hover == int32(UE_ARRAY_COUNT(Controls)) + I;
                Box(Button.X, Top+21, Button.Width, 46, Active ? Mint : FLinearColor(Hot ? FColor(65,93,92) : FColor(37,59,63)));
                Label(Active && Button.Active ? Button.Active : Button.Text, Button.X + Button.Width*.5, Top+44, 17, Active ? Ink : Paper, true, true);
            }
            const auto* Status = Paths.IsWalking() ? TEXT("Walking") :
                !Paths.bShowRoute ? TEXT("Both forks") : Paths.Route.IsEmpty() ? TEXT("No route") :
                Paths.ChosenFork() == 0 ? TEXT("Far route") : TEXT("Near route");
            Label(Status, 1420, Top+30, 17, Paper, true);
            Label(Paths.bGrow ? TEXT("5 s half-life") : TEXT("G adds 90 s"), 1420, Top+58, 16, Soft, false);
        }
    }
    if (!bOverlay) return;
    if (IsWeatherView())
    {
        const auto& W = Scene->Weather;
        const double Top = -Y / S;
        Box(0, Top, 1600, 88, Ink.CopyWithNewOpacity(.93f));
        Label(TEXT("Valley weather"), 30, Top+30, 23, Paper, true);
        const int32 Minutes = int32(60*W.SolarHour);
        Label(FString::Printf(TEXT("%02d:%02d     /     %.1f mm/h"), Minutes/60, Minutes%60, W.Rate),
            31, Top+59, 16, Mint, false);
        for (int32 I = 0; I < UE_ARRAY_COUNT(Skies); ++I)
        {
            const auto& Button = Skies[I];
            const bool Active = Button.Key == EKeys::E ? W.bShelter :
                Button.Key == EKeys::G ? W.HasFog() : I == int32(W.View);
            const bool Hot = Hover == int32(UE_ARRAY_COUNT(Controls)) + I;
            Box(Button.X, Top+21, Button.Width, 46, Active ? Mint :
                FLinearColor(Hot ? FColor(65,93,92) : FColor(37,59,63)));
            Label(Active && Button.Active ? Button.Active : Button.Text, Button.X + Button.Width*.5,
                Top+44, 17, Active ? Ink : Paper, true, true);
        }
        Label(FString::Printf(TEXT("River   +%.1f L"), W.DepositedLitres), 1387, Top+31, 18, Paper, true);
        // Keep the clear reference visible when G removes the bank in daylight.
        const bool bTrackLight = W.HasFog() || W.View == Pinewater::ESky::Day ||
            W.View == Pinewater::ESky::Marine || W.View == Pinewater::ESky::Broken;
        const FString Detail = bTrackLight
            ? FString::Printf(TEXT("Direct beam   %.0f%%"), 100*W.LiquidSun*W.CloudSun)
            : W.bShelter ? TEXT("River still exposed") : TEXT("48 x 30 m catchment");
        Label(Detail, 1388, Top+58, 15, Soft, false);
        if (W.View == Pinewater::ESky::Front)
            Box(0, Top+85, 1600*FMath::Min(1., W.WeatherSeconds/1800.), 3, Mint);
    }
    Box(0, 0, 1600, 88, Ink.CopyWithNewOpacity(0.94f));
    Box(0, 0, 1600, 2, Soft.CopyWithNewOpacity(0.24f));
    if (!HasFixedView()) Box(0, 0, Rail * 800, 2, Mint);
    Label(TEXT("Pinewater Valley"), 30, 31, 25, Paper, true);
    Label(TEXT("OpenLevelKit   /   Five plugins"), 31, 60, 13, Mint, false);
    for (int32 I = 0; I < UE_ARRAY_COUNT(Controls); ++I)
    {
        const auto& Button = Controls[I];
        const bool On = I < 3 ? !HasFixedView() && FMath::IsNearlyEqual(Rail, float(I), 0.02f) :
            I == FixedView || (Button.Key == EKeys::SpaceBar && bTour) || (Button.Key == EKeys::I && Scene->bHighlight);
        Box(Button.X, 21, Button.Width, 46, On ? (Button.Key == EKeys::I ? Warm : Mint) :
            FLinearColor(Hover == I ? FColor(65, 93, 92) : FColor(37, 59, 63)));
        Label(On && Button.Active ? Button.Active : Button.Text, Button.X + Button.Width * 0.5,
            44, 17, On ? Ink : Paper, true, true);
    }
    const auto G = Scene->Grass->GetGrassCounts();
    Label(FString::Printf(TEXT("%d of %d pines"), Scene->Cards, Scene->Trees.Num()), 1371, 30, 16,
          Scene->bHighlight ? Warm : Paper, true);
    Label(bPaused ? TEXT("P   Resume") : FString::Printf(TEXT("%d grass cards"), G.Cards), 1371, 58, 16,
          Scene->bHighlight ? FLinearColor(.18f,.74f,1.f) : Soft, false);
}
