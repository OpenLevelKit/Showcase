#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "ValleyMode.generated.h"

namespace Pinewater { struct FValley; }

UCLASS()
class AValleyMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    AValleyMode();
    void StartPlay() override;
    void Tick(float DeltaSeconds) override;
    void Draw(UCanvas& Canvas) const;

private:
    TSharedPtr<Pinewater::FValley> Scene;
    FString CaptureDir;
    int32 Frame = 0;
    bool bBake = false;
    bool bOverlay = true;
    bool bTour = false;
    int32 FixedView = INDEX_NONE;
    bool HasFixedView() const { return FixedView != INDEX_NONE; }
    bool IsPathView() const { return FixedView == 3 || FixedView == 4; }
    bool IsWeatherView() const { return FixedView == 5; }
    bool bPaused = false;
    float Rail = 0;
    float Direction = 1;
    FVector2D Mouse = FVector2D(-1, -1);
    FRotator Offset = FRotator::ZeroRotator;
    float Zoom = 0;
    int32 Hover = INDEX_NONE;

    void Interact(APlayerController& Player, float Seconds, int32 Width, int32 Height);
    void Position();
    void Capture();
};

UCLASS()
class AValleyHUD : public AHUD
{
    GENERATED_BODY()

public:
    void DrawHUD() override;
};
