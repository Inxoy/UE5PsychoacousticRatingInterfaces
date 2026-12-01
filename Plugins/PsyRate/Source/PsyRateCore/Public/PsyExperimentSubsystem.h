#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "PsyTypes.h"
#include "PsyDataLogger.h"
#include "PsyExperimentSubsystem.generated.h"

class UPsySequencer;
class UPsyStimulusPlayer;
class UPsyAutoResponder;

struct FPsyStartOptions
{
	FString ConfigPath;
	FString Participant = TEXT("TEST");
	int32 Session = 1;
	TOptional<int32> SeedOverride;
	bool bAutoRespond = false;
	bool bQuitOnEnd = false;
	/** Overrides output.dir of the config if set. */
	FString OutputDirOverride;
	/** Overrides audioBackend.type of the config if set (e.g. "null" for a silent desk test). */
	FString AudioBackendOverride;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnPsyExperimentStarted, UPsySequencer* /*Sequencer*/);

/**
 * Owns one experiment session: config, trial plan, logger, audio backend and sequencer.
 *
 * Command line (all optional):
 *   -PsyConfig=<path.json>   relative paths are resolved against the project directory
 *   -Participant=P07 -Session=2 -PsySeed=1234
 *   -PsyAudio=null|osc|native  override the backend from the config
 *   -PsyOutput=<dir>         override output.dir
 *   -PsyAutoRespond          scripted participant (headless pipeline tests)
 *   -PsyQuitOnEnd            exit the application when the session ends
 */
UCLASS()
class PSYRATECORE_API UPsyExperimentSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	bool StartExperiment(const FPsyStartOptions& Options, FString& OutError);
	bool StartFromCommandLine(FString& OutError);
	static FPsyStartOptions ParseCommandLine(const TCHAR* CommandLine);
	static FString ResolveProjectPath(const FString& Path);

	/** Called every frame by the VR/desktop pawn with world-space poses. Throttled internally. */
	void ReportTrackedPoses(const FTransform& Head, const FTransform* LeftHand, const FTransform* RightHand);
	/** Free-form HMD/runtime description stored in the session JSON. Call before StartExperiment. */
	void SetHmdInfo(const FString& Info) { HmdInfo = Info; }

	UPsySequencer* GetSequencer() const { return Sequencer; }
	UPsyStimulusPlayer* GetPlayer() const { return Player; }
	bool IsRunning() const { return Sequencer != nullptr && !bEnded; }
	const FPsyExperimentDef& GetExperiment() const { return Experiment; }
	const FPsySessionInfo& GetSessionInfo() const { return SessionInfo; }
	const FString& GetOutputBasePath() const { return Logger.GetBasePath(); }

	FOnPsyExperimentStarted OnExperimentStarted;

	static FString GetPluginVersion();

private:
	UPsyStimulusPlayer* CreatePlayer(const FString& Backend, FString& OutError);
	TSharedRef<class FJsonObject> BuildSessionJson(bool bCompleted, const FString& EndReason) const;
	void HandleFinished(bool bCompleted);
	void HandlePlayerEvent(const FString& Event, const FString& Detail);
	static FString ReadGitHash();

	UPROPERTY()
	TObjectPtr<UPsySequencer> Sequencer;
	UPROPERTY()
	TObjectPtr<UPsyStimulusPlayer> Player;
	UPROPERTY()
	TObjectPtr<UPsyAutoResponder> AutoResponder;

	FPsyExperimentDef Experiment;
	TArray<FPsyPlannedTrial> Plan;
	FPsySessionInfo SessionInfo;
	FPsyStartOptions Options;
	FPsyDataLogger Logger;
	FString HmdInfo = TEXT("none");
	FDateTime StartUtc;
	double LastPoseLogMs = -1e9;
	bool bEnded = false;
};
