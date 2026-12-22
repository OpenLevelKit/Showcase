#pragma once

#include "CoreMinimal.h"
#include "OpenWaterRain.h"

class AOpenCloudSky;
class UExponentialHeightFogComponent;

namespace Pinewater
{
struct FValley;
enum class ESky : uint8 { Day, Rain, Front, Sunset, Night, Marine, Broken };

// The sample owns the connections. Each plugin can run without its siblings.
struct FValleyWeather
{
    AOpenCloudSky* Sky = nullptr;
    UExponentialHeightFogComponent* Mist = nullptr;
    ESky View = ESky::Day;
    bool bShelter = false;
    bool bStillGrass = false;
    double LiquidSun = 1;
    double CloudSun = 1; // Through a broken deck at the river centre.
    double SolarHour = 0;
    double Rate = 0;
    double WeatherSeconds = 0;
    double DepositedLitres = 0;
    OpenWater::RainGauge Gauge;

    void Build(UWorld* World, bool bPortable);
    void Select(ESky Next);
    bool HasFog() const;
    void ToggleFog();
    // First time the river centre is clearly in sun or shade, or -1.
    double FindLight(bool bSunny, double From) const;
    void Update(FValley& Valley, float Seconds, bool bPaused);

private:
    float WetBank = 0;
    float LastWet = -1;
    float LastShade = -1;
    float LastBeam = -1;
};
} // namespace Pinewater
