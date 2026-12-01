#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "PsyGameMode.generated.h"

class APsyRatingPanel;

/**
 * Default game mode of the host project: spawns a neutral environment (on the empty Entry map), the rating panel and
 * the participant pawn, then starts the experiment from the command line (see UPsyExperimentSubsystem).
 */
UCLASS()
class PSYRATEVR_API APsyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APsyGameMode();

	/** Spawn floor + lights. Disable when using a level that has its own room geometry. */
	UPROPERTY(EditAnywhere, Category = "PsyRate")
	bool bSpawnEnvironment = true;

	const FString& GetStartError() const { return StartError; }

protected:
	virtual void BeginPlay() override;

private:
	void SpawnEnvironment();
	FString DescribeHmd() const;

	UPROPERTY()
	TObjectPtr<APsyRatingPanel> Panel;

	FString StartError;
};

/** Operator overlay on the desktop window (non-stereo only) and the window title (always visible to the operator). */
UCLASS()
class PSYRATEVR_API APsyOperatorHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	FString LastTitle;
};
