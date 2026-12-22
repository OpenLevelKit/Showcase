#include "ValleyWeather.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "OpenCloudSky.h"
#include "OpenWaterDomain.h"
#include "PineView.h"
#include "ValleyScene.h"

namespace Pinewater
{
namespace
{
// Mean of a broken deck over the valley at 17:00, from independent columns.
constexpr double BrokenLight = .62;
// Light under a storm against clear sky. Fitted to the gray card as the front
// arrives and leaves, with shade read where the sun's rays cross the cloud.
constexpr double StormFloor = .11;
constexpr double StormEdge = .1;
constexpr double StormCrossing = 8.e4; // Centimetres above the ground.
// Forest and wet rock reflect about half as much as the gray card, so a
// camera pointed at them opens up by most of a stop.
constexpr double DarkGround = .8;
constexpr double CleanAir = 1.8e-5; // SkyAtmosphere's own green extinction at the ground, 1/m.
constexpr double FogUnits = 20.8138; // Unreal fog density for 1/m: 10/ln(2)^2. See HeightFogCommon.ush.
// Follow most of a change in light. At one, dusk and rain would look like noon.
constexpr double Adaptation = .83;

// Metres to 2% contrast, the only haze control. Scene choices within good visibility.
// The broken deck draws this air inside its shafts instead.
double Visibility(ESky View)
{
    return View == ESky::Marine ? 20000 : 40000;
}

// Lux on level ground in clear air. Fitted to the card table in the
// OpenClouds guide, Docs/EarthLighting.md. Z is the sine of the elevation.
double ClearLux(double Z, double Source)
{
    const double Beam = Z>0 ? Source*Z*FMath::Exp(-.151/(Z+.018)) : 0;
    return Beam + .07625*Source*FMath::Sqrt(FMath::Max(Z,.012))*FMath::Exp(FMath::Min(Z,0.)/.022);
}
} // namespace

void FValleyWeather::Build(UWorld* World, bool bPortable)
{
    Mist = World->SpawnActor<AExponentialHeightFog>()->GetComponent();
    Mist->SetFogMaxOpacity(1);
    Mist->SetEndDistance(200000); // All land is nearer. The sky brings its own haze.
    Mist->SetVolumetricFogAlbedo(FColor(249,249,249)); // .95 linear, as the shafts use.
    Mist->SetVolumetricFogScatteringDistribution(.65f);
    // The sky light must measure cloud and sky, not our own estimate of fog.
    Mist->bVisibleInRealTimeSkyCaptures = false;
    Mist->MarkRenderStateDirty();
    Sky = World->SpawnActorDeferred<AOpenCloudSky>(AOpenCloudSky::StaticClass(), FTransform::Identity);
    Sky->Renderer = bPortable ? EOpenCloudsRenderer::Projection : EOpenCloudsRenderer::Automatic;
    // Desktop water, ground and shade are lit by the sky overhead. Mobile
    // renderers have no live sky light, so they keep a riverbank photograph.
    if (bPortable) Sky->ReflectionSource = Load<UTextureCube>(TEXT("/Game/WaterLab/Scans/monbachtal_riverbank"));
    else Sky->bEarthLighting = true;
    // One tile covers every bank seen by the six cameras. The river surface
    // and the portable forward renderer only read light from this window.
    Sky->SunlightWindowMetres = 3200;
    Sky->FinishSpawning(FTransform::Identity);
    if (!Sky->IsWeatherReady()) UE_LOG(LogTemp, Fatal, TEXT("Pinewater sky materials missing"));
    Select(ESky::Day);
}

void FValleyWeather::Select(ESky Next)
{
    View = Next;
    const bool Storm = View == ESky::Front || View == ESky::Rain;
    FOpenCloudsForecast Forecast;
    Forecast.Preset = Storm ? EOpenCloudsPreset::StormFront :
        View == ESky::Marine ? EOpenCloudsPreset::MarineLayer :
        View == ESky::Broken ? EOpenCloudsPreset::Stratocumulus : EOpenCloudsPreset::Cumulus;
    // Cells of a few hundred metres pass over the valley at the wind speed.
    Forecast.Broken.bEnabled = View == ESky::Broken;
    Forecast.Broken.RepeatMetres = 7000;
    Forecast.Broken.DepthMetres = 350;
    Forecast.Broken.HazeRangeMetres = 20000;
    // Keep the near bank clear. This cylinder of 90 m core range passes
    // half the afternoon beam at the river centre, from any camera.
    Forecast.Liquid.bSurfaceFog = HasFog();
    Forecast.Liquid.FogBankCentreMetres = FVector2D(-35, -14);
    Forecast.Liquid.FogBankRadiusMetres = 65;
    Forecast.Liquid.FogDepthMetres = 28;
    Forecast.Liquid.FogRangesMetres = {90.};
    // Preserve the original direction over the river in the afternoon.
    // Broken cloud turns north to put a lower sun, and its shafts, over the trees.
    Forecast.NorthDegrees = View == ESky::Broken ? -71.5 : -25.5;
    Forecast.StartHour = View == ESky::Night ? 0 : View == ESky::Sunset ? 18.15 : View == ESky::Broken ? 17 : 16.05;
    Forecast.CoverBias = Storm ? 0 : -.12;
    Forecast.WindMetresPerSecond = Storm ? 11 : 8;
    // Broken cloud opens in shade with a gap about ten seconds away at 4x.
    const double Time = View == ESky::Front ? 270 : View == ESky::Rain ? 990 : View == ESky::Broken ? 815 :
        View == ESky::Sunset ? 600 : 0; // A cloud covers the low sun until then.
    // The projection has no cloud shadow map. All six cameras sit below
    // the opaque marine deck. Light the valley with its riverbank cube
    // alone in that case. A local fog bank never switches off the sun.
    if (!Sky->UsesVolume())
    {
        const bool Overcast = View == ESky::Marine;
        Sky->AmbientScale = Overcast ? 1.5f : 1.f;
    }
    if (!Sky->SetForecast(Forecast, Time) || !Sky->SetRate(View == ESky::Front ? 32 : View == ESky::Rain ? 0 : View == ESky::Broken ? 4 : 1))
        UE_LOG(LogTemp, Fatal, TEXT("Invalid valley forecast"));
    // Changing cloud materials restores the sun, so hide it last.
    if (!Sky->UsesVolume()) Sky->Sun->SetVisibility(View != ESky::Marine);
    LastShade = LastBeam = -1;
    bCut = true;
}

bool FValleyWeather::HasFog() const
{
    return Sky->Forecast.Liquid.bSurfaceFog;
}

void FValleyWeather::ToggleFog()
{
    // The sky reads its inputs each tick, even when paused. Leave the forecast
    // and drop clocks alone so adding mist never restarts a passing shower.
    Sky->Forecast.Liquid.bSurfaceFog = !HasFog();
    LastShade = -1;
}

double FValleyWeather::FindLight(bool bSunny, double From) const
{
    FOpenCloudsSample State;
    for (double Time = From; Time < From+7200; Time += 5)
        if (Sky->SampleAt(Time, FVector::ZeroVector, 1, State) &&
            (bSunny ? State.CloudSunTransmission > .97 : State.CloudSunTransmission < .03)) return Time;
    return -1;
}

// The camera follows an estimate of the light, never the picture. The same
// weather and hour give the same exposure on every run.
void FValleyWeather::Expose(FValley& Valley, const FOpenCloudsSample& Sample, float Seconds)
{
    auto& Post = Valley.Camera->GetCameraComponent()->PostProcessSettings;
    const bool Earth = Sky->UsesEarthLighting();
    Post.bOverride_AutoExposureMethod = Earth;
    Post.bOverride_AutoExposureApplyPhysicalCameraExposure = Earth;
    Post.bOverride_AutoExposureBias = Earth;
    Post.bOverride_BloomIntensity = Earth;
    Post.bOverride_LocalExposureMethod = Earth;
    Post.bOverride_LocalExposureHighlightContrastScale = Earth;
    Post.bOverride_LocalExposureShadowContrastScale = Earth;
    Post.bOverride_ColorSaturation = Earth;
    Post.bOverride_ColorGain = Earth;
    if (!Earth)
    {
        Bias = 0;
        LocalLight = Sky->LocalLight = 1;
    }
    else
    {
        // A low sun shines in under the back of a storm that is still overhead.
        const FVector ToSun = Sample.SunDirection;
        const FVector Crossing = FVector(ToSun.X,ToSun.Y,0)*StormCrossing*FMath::SmoothStep(0.,.1,ToSun.Z)/FMath::Max(.1,ToSun.Z);
        const double Shade = Sky->SampleWeather(Valley.Water->GetActorLocation()+Crossing).CloudShade;
        LocalLight = View == ESky::Marine ? Sample.ColumnDirect+Sample.ColumnDiffuse :
            View == ESky::Broken ? BrokenLight : StormFloor+(1-StormFloor)*FMath::Exp(-Shade/StormEdge);
        const double Z = Sample.SunDirection.Z;
        GroundLux = FMath::Max(1.e-3,LocalLight*(ClearLux(Z,120000)+ClearLux(-Z,.26)));
        Sky->LocalLight = float(LocalLight);
        // Below about 1 lux only part of the light returns as brightness.
        const float Moonlit = 1-FMath::SmoothStep(-1.f,1.f,float(FMath::LogX(10.,GroundLux)));
        // A white wall in 100,000 lux has a luminance of 1e5/pi.
        const float Target = float(FMath::Log2(UE_DOUBLE_PI/1.e5)+Adaptation*FMath::Log2(1.e5/GroundLux)+DarkGround-2.7*Moonlit);
        Bias = bCut ? Target : FMath::Lerp(Bias,Target,1-FMath::Exp(-Seconds));
        Post.AutoExposureMethod = AEM_Manual;
        Post.AutoExposureApplyPhysicalCameraExposure = false;
        Post.AutoExposureBias = Bias;
        Post.BloomIntensity = .3f;
        // Film and eyes both hold more shade than one global curve.
        Post.LocalExposureMethod = ELocalExposureMethod::Bilateral;
        Post.LocalExposureHighlightContrastScale = bFixedTone ? 1.f : .8f;
        Post.LocalExposureShadowContrastScale = bFixedTone ? 1.f : .6f;
        // Colour vision fades in moonlight and the eye turns more sensitive to blue.
        const float Colour = 1-.75f*Moonlit;
        Post.ColorSaturation = FVector4(Colour,Colour,Colour,1);
        Post.ColorGain = FVector4(1-.2f*Moonlit,1-.06f*Moonlit,1+.2f*Moonlit,1);
        if (auto* Player = Valley.World->GetFirstPlayerController(); bCut && Player && Player->PlayerCameraManager)
            Player->PlayerCameraManager->SetGameCameraCutThisFrame();
    }
    bCut = false;
    if (Valley.bHighlight && FMath::Abs(Bias-ShownBias)>.001f)
    {
        ShownBias = Bias;
        Valley.SetHighlight(true);
    }
}

#if WITH_EDITOR
double FValleyWeather::MeterLux(UWorld* World)
{
    if (!Sky->UsesEarthLighting()) return -1;
    if (!Meter)
    {
        // Above the trees, so local shade cannot stand in for weather.
        auto* Stand = World->SpawnActor<AActor>();
        auto* Card = NewObject<UStaticMeshComponent>(Stand);
        Stand->SetRootComponent(Card);
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetCastShadow(false);
        Card->bVisibleInSceneCaptureOnly = true;
        // The card must not hide the sky from itself.
        Card->SetAffectDistanceFieldLighting(false);
        Card->SetAffectDynamicIndirectLighting(false);
        Card->SetStaticMesh(Load<UStaticMesh>(TEXT("/Engine/BasicShapes/Plane")));
        Card->SetMaterial(0,Load<UMaterialInterface>(TEXT("/Game/Diagnostics/M_GrayCard")));
        Card->SetWorldLocation(FVector(0,0,6000));
        Card->SetWorldScale3D(FVector(5));
        Card->RegisterComponent();
        Meter = NewObject<USceneCaptureComponent2D>(Stand);
        Meter->SetWorldLocationAndRotation(FVector(0,0,6120),FRotator(-90,0,0));
        Meter->bCaptureOnMovement = false;
        Meter->CaptureSource = SCS_SceneColorHDR;
        Meter->ShowFlags.SetFog(false);
        Meter->ShowFlags.SetAmbientOcclusion(false);
        Meter->ShowFlags.SetScreenSpaceAO(false);
        // Light the card as the game does. Without Lumen, distance field
        // occlusion hides the sky from it. Lumen needs a history to settle.
        Meter->ShowFlags.SetLumenGlobalIllumination(true);
        Meter->ShowFlags.SetLumenReflections(true);
        Meter->bAlwaysPersistRenderingState = true;
        Meter->TextureTarget = NewObject<UTextureRenderTarget2D>(Meter);
        Meter->TextureTarget->RenderTargetFormat = RTF_RGBA16f;
        Meter->TextureTarget->InitAutoFormat(64,64);
        Meter->RegisterComponent();
        return -1;
    }
    TArray<FLinearColor> Pixels;
    if (!Meter->TextureTarget->GameThread_GetRenderTargetResource()->ReadLinearColorPixels(Pixels) || Pixels.Num() != 4096) return -1;
    double Luminance = 0;
    for (int32 Y = 24; Y < 40; ++Y)
        for (int32 X = 24; X < 40; ++X)
        {
            const FLinearColor& C = Pixels[Y*64+X];
            Luminance += .2126*C.R+.7152*C.G+.0722*C.B;
        }
    return UE_DOUBLE_PI*Luminance/(256*.18);
}
#endif

void FValleyWeather::Update(FValley& Valley, float Seconds, bool bPaused)
{
    Sky->bPaused = bPaused;
    Sky->ObserverExposure = bShelter ? 0.f : 1.f;
    // The catchment is outside even when the player shelters. The river's
    // 48 by 30 metre footprint is small relative to a kilometre-scale cell.
    auto* Water = Valley.Water;
    const auto Sample = Sky->SampleWeather(Water->GetActorLocation());
    LiquidSun = Sample.LiquidSunTransmission;
    CloudSun = Sample.bBrokenDeck ? Sample.CloudSunTransmission : 1;
    Rate = Sample.RainMmPerHour;
    SolarHour = Sample.SolarHour;
    WeatherSeconds = Sky->WeatherSeconds;
    Expose(Valley, Sample, Seconds);

    // A time lapse moves the weather. Only elapsed water time adds depth.
    if (!bPaused && Rate > 0 && !Gauge.Advance(Rate, Seconds, [&](float Millimetres)
    {
        if (!Water->AddRainfall(Millimetres)) return false;
        const auto& G = Water->GetGrid();
        DepositedLitres += double(Millimetres)*G.width*G.height*G.dx*G.dx;
        return true;
    })) UE_LOG(LogTemp, Fatal, TEXT("Pinewater rainfall rejected"));

    const float Rain = float(Rate / 36);
    if (!bPaused) WetBank = FMath::Max(Rain, WetBank - .08f*Seconds);
    const float Wet = FMath::GridSnap(WetBank, .025f);
    if (Wet != LastWet)
    {
        Valley.Trails.SetWetness(Wet);
        LastWet = Wet;
    }
    const float Shade = FMath::GridSnap(float(Sample.CloudShade), .025f);
    // Update expensive optical bindings only when their inputs change.
    const float Beam = FMath::GridSnap(float(CloudSun), .025f);
    const float Local = FMath::GridSnap(float(LocalLight), .02f);
    if (LastShade == Shade && LastBeam == Beam && LastLight == Local && FMath::Abs(Rate-Water->RainMmPerHour)<.4 &&
        ((Rate>0) == (Water->RainMmPerHour>0))) return;
    LastShade = Shade;
    LastBeam = Beam;
    LastLight = Local;
    const float Sun = float(Sample.Daylight);
    const float Dusk = float(Sample.Twilight);
    const float Light = (.042f+.958f*Sun)*(1-.78f*Shade)*(View == ESky::Broken ? .72f : 1.f);
    const double Haze = View == ESky::Broken ? 0 : 3.912/Visibility(View)-(Sky->UsesEarthLighting() ? CleanAir : 0);
    // Heavy rain, 1/m from mm/h. Montero-Martinez and Garcia-Garcia 2025, doi 10.20937/ATM.53491.
    const double Wash = Rate>0 ? 1.1e-4*FMath::Pow(Rate,.88) : 0;
    Mist->SetFogDensity(float(FogUnits*(Haze+Wash)));
    // Dust thins over 1,200 m. Rain fills the air up to the cloud at 740 m.
    if (Haze+Wash>0) Mist->SetFogHeightFalloff(float(10*(Haze+Wash)/((1200*Haze+740*Wash)*FMath::Loge(2.))));
    FLinearColor Glow = FLinearColor(.34f+.42f*Dusk,.48f-.13f*Dusk,.59f-.36f*Dusk)*Light;
    if (Sky->UsesEarthLighting())
    {
        // The atmosphere lights the air under clear sky. Squaring LocalLight
        // fades that and its sun lobe first. Cloud supplies a neutral rest.
        const float Clear = View == ESky::Broken ? 1.f : View == ESky::Marine ? 0.f : FMath::GridSnap(float(LocalLight*LocalLight),.05f);
        const float Rest = View == ESky::Broken ? 0.f : float(.95*FMath::Max(0.,1-Clear/FMath::Max(1.e-6,LocalLight))*GroundLux*1.15/(2*UE_DOUBLE_PI));
        Sky->Air->SetHeightFogContribution(Clear);
        Glow = FLinearColor(Rest,Rest,Rest);
        Mist->SetFogInscatteringColor(FLinearColor::Black);
        // The live sky capture hides the haze, but UE 5.9 still draws it over
        // the clouds there. The haze has 55% of the cloud's light, so return
        // what it hides on the way up to the base.
        Sky->AmbientScale = float(1/(1-.45*(1-FMath::Exp(-Wash*740*.63))));
    }
    else Mist->SetFogInscatteringColor(Glow);
    Mist->SetVolumetricFogEmissive(Glow); // The colour when fog matches volumetric fog.
    const float Wind = float(Sample.WindMetresPerSecond.Length()) / 8.f;
    Valley.SetGrassWind(bStillGrass ? 0.f : Wind*(1+.35f*Rain));
    // Focus only the surviving direct beam. The static bank, deck and solar hour
    // change with controls, which also invalidate the cached shade above.
    const float Direct = .72f*Sun*(1-Shade)*float(LiquidSun*CloudSun);
    const float Beams = Direct<.001f ? 0.f : Direct; // Below a dense deck nothing is left to focus.
    const bool UpdateCaustics = !Valley.bPortable && (FMath::Abs(Water->CausticStrength-Beams)>.015f ||
        (Beams>0 && !Water->SunTravel.Equals(-Sample.SunDirection,.02)) ||
        (Beams==0 && Water->CausticStrength>0));
    if (!Water->SetRainRipples(float(Rate)) ||
        !Water->SetWindWaves(.014f*Wind+.009f*Rain) ||
        (UpdateCaustics && !Water->SetWaterCaustics(-Sample.SunDirection, Beams)))
        UE_LOG(LogTemp, Fatal, TEXT("Pinewater optical update failed"));
}
} // namespace Pinewater
