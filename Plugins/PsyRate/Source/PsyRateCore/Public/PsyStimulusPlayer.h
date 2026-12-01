#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Engine/World.h"
#include "Containers/Ticker.h"
#include "PsyTypes.h"
#include "PsyStimulusPlayer.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FOnPsyStimulusStarted, const FString& /*StimulusId*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPsyStimulusFinished, const FString& /*StimulusId*/, bool /*bCompleted*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnPsyPlayerEvent, const FString& /*Event*/, const FString& /*Detail*/);

/**
 * Audio backend abstraction. Rating UIs and the sequencer never play audio directly.
 * Implementations: UPsyNullStimulusPlayer (here), UPsyOscStimulusPlayer and UPsyNativeStimulusPlayer (PsyRateAudio).
 *
 * Contract: Play() leads to OnStarted (possibly synchronously) and later exactly one OnFinished.
 * Stop() on a playing stimulus must broadcast OnFinished(Id, false) synchronously.
 */
UCLASS(Abstract)
class PSYRATECORE_API UPsyStimulusPlayer : public UObject
{
	GENERATED_BODY()

public:
	/** Name used in the config's audioBackend.type. */
	virtual FString GetBackendName() const PURE_VIRTUAL(UPsyStimulusPlayer::GetBackendName, return FString(););

	virtual bool Initialize(const FPsyAudioBackendDef& Config, UWorld* World, FString& OutError) { BackendConfig = Config; WorldContext = World; return true; }
	virtual void Shutdown() {}

	/** Hint that these stimuli will be used in the coming trial (preload). */
	virtual void Prepare(const TArray<FPsyStimulusDef>& Stimuli) {}
	virtual void Play(const FPsyStimulusDef& Stimulus) PURE_VIRTUAL(UPsyStimulusPlayer::Play, );
	virtual void Stop() PURE_VIRTUAL(UPsyStimulusPlayer::Stop, );
	virtual void SetParameter(const FString& Name, float Value) {}
	/** Informational: a new trial starts (OSC renderers may switch scenes etc.). */
	virtual void NotifyTrial(int32 TrialIndex, const FString& TrialId, const FPsyKeyValues& Conditions) {}
	/** Listener (head) pose in UE world space, called every frame by the VR pawn. Implementations throttle. */
	virtual void UpdateListenerPose(const FVector& Location, const FQuat& Rotation) {}

	bool IsPlaying() const { return !CurrentStimulus.IsEmpty(); }
	const FString& GetCurrentStimulus() const { return CurrentStimulus; }

	FOnPsyStimulusStarted OnStarted;
	FOnPsyStimulusFinished OnFinished;
	/** Backend-specific diagnostics that should end up in the events log (e.g. renderer acknowledgements). */
	FOnPsyPlayerEvent OnPlayerEvent;

protected:
	void BroadcastStarted(const FString& Id);
	/** Clears CurrentStimulus and broadcasts once; ignores duplicates for a stimulus that is not current. */
	void BroadcastFinished(const FString& Id, bool bCompleted);

	FPsyAudioBackendDef BackendConfig;
	TWeakObjectPtr<UWorld> WorldContext;
	FString CurrentStimulus;
};

/**
 * Silent backend: "plays" for the stimulus duration using a core ticker. Used for desk tests,
 * headless automated runs and as a timing fallback. Command line -PsyTimeScale=0.1 speeds it up.
 */
UCLASS()
class PSYRATECORE_API UPsyNullStimulusPlayer : public UPsyStimulusPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetBackendName() const override { return TEXT("null"); }
	virtual bool Initialize(const FPsyAudioBackendDef& Config, UWorld* World, FString& OutError) override;
	virtual void Shutdown() override;
	virtual void Play(const FPsyStimulusDef& Stimulus) override;
	virtual void Stop() override;
	virtual void BeginDestroy() override;

	/** Duration used when the stimulus has none (seconds). */
	double FallbackDuration = 1.0;
	double TimeScale = 1.0;

private:
	void ClearTimer();
	FTSTicker::FDelegateHandle TimerHandle;
};
