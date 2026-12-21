#include "ValleyWeather.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "OpenCloudSky.h"
#include "OpenWaterDomain.h"
#include "PineView.h"
#include "ValleyScene.h"

namespace Pinewater
{
void FValleyWeather::Build(UWorld* World, bool bPortable)
{
    Mist = World->SpawnActor<AExponentialHeightFog>()->GetComponent();
    Mist->SetFogMaxOpacity(.92f);
    Mist->SetFogHeightFalloff(.12f);
    Sky = World->SpawnActorDeferred<AOpenCloudSky>(AOpenCloudSky::StaticClass(), FTransform::Identity);
    Sky->Renderer = bPortable ? EOpenCloudsRenderer::Projection : EOpenCloudsRenderer::Automatic;
    Sky->ReflectionSource = Load<UTextureCube>(TEXT("/Game/WaterLab/Scans/monbachtal_riverbank"));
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
        View == ESky::Marine ? EOpenCloudsPreset::MarineLayer : EOpenCloudsPreset::Cumulus;
    // Keep the near bank clear. This cylinder of 90 m core range passes
    // half the afternoon beam at the river centre, from any camera.
    Forecast.Liquid.bSurfaceFog = HasFog();
    Forecast.Liquid.FogBankCentreMetres = FVector2D(-35, -14);
    Forecast.Liquid.FogBankRadiusMetres = 65;
    Forecast.Liquid.FogDepthMetres = 28;
    Forecast.Liquid.FogRangesMetres = {90.};
    // Preserve the original direction over the river in the afternoon.
    Forecast.NorthDegrees = -25.5;
    Forecast.StartHour = View == ESky::Night ? 0 : View == ESky::Sunset ? 18.15 : 16.05;
    Forecast.CoverBias = Storm ? 0 : -.12;
    Forecast.WindMetresPerSecond = Storm ? 11 : 8;
    const double Time = View == ESky::Front ? 270 : View == ESky::Rain ? 990 : 0;
    // The projection has no cloud shadow map. All six cameras sit below
    // the opaque marine deck. Light the valley with its riverbank cube
    // alone in that case. A local fog bank never switches off the sun.
    if (!Sky->UsesVolume())
    {
        const bool Overcast = View == ESky::Marine;
        Sky->Sun->SetVisibility(!Overcast);
        Sky->AmbientScale = Overcast ? 1.5f : 1.f;
    }
    if (!Sky->SetForecast(Forecast, Time) || !Sky->SetRate(View == ESky::Front ? 32 : View == ESky::Rain ? 0 : 1))
        UE_LOG(LogTemp, Fatal, TEXT("Invalid valley forecast"));
    LastShade = -1;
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

void FValleyWeather::Update(FValley& Valley, float Seconds, bool bPaused)
{
    Sky->bPaused = bPaused;
    Sky->ObserverExposure = bShelter ? 0.f : 1.f;
    // The catchment is outside even when the player shelters. The river's
    // 48 by 30 metre footprint is small relative to a kilometre-scale cell.
    auto* Water = Valley.Water;
    const auto Sample = Sky->SampleWeather(Water->GetActorLocation());
    LiquidSun = Sample.LiquidSunTransmission;
    Rate = Sample.RainMmPerHour;
    SolarHour = Sample.SolarHour;
    WeatherSeconds = Sky->WeatherSeconds;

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
    if (LastShade == Shade && FMath::Abs(Rate-Water->RainMmPerHour)<.4 &&
        ((Rate>0) == (Water->RainMmPerHour>0))) return;
    LastShade = Shade;
    const float Sun = float(Sample.Daylight);
    const float Dusk = float(Sample.Twilight);
    const float Light = (.042f+.958f*Sun)*(1-.78f*Shade);
    Mist->SetFogDensity(.025f+.031f*Rain);
    Mist->SetFogInscatteringColor(FLinearColor(.34f+.42f*Dusk,.48f-.13f*Dusk,.59f-.36f*Dusk)*Light);
    const float Wind = float(Sample.WindMetresPerSecond.Length()) / 8.f;
    Valley.SetGrassWind(bStillGrass ? 0.f : Wind*(1+.35f*Rain));
    // Focus only the surviving direct beam. The static bank, deck and solar hour
    // change with controls, which also invalidate the cached shade above.
    const float Beams = .72f*Sun*(1-Shade)*float(LiquidSun);
    const bool UpdateCaustics = !Valley.bPortable && (FMath::Abs(Water->CausticStrength-Beams)>.015f ||
        (Beams>0 && !Water->SunTravel.Equals(-Sample.SunDirection,.02)) ||
        (Beams==0 && Water->CausticStrength>0));
    if (!Water->SetRainRipples(float(Rate)) ||
        !Water->SetWindWaves(.014f*Wind+.009f*Rain) ||
        (UpdateCaustics && !Water->SetWaterCaustics(-Sample.SunDirection, Beams)))
        UE_LOG(LogTemp, Fatal, TEXT("Pinewater optical update failed"));
}
} // namespace Pinewater
