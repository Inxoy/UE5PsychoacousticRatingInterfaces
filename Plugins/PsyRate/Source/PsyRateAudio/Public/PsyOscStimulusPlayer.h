#pragma once

#include "CoreMinimal.h"
#include "PsyStimulusPlayer.h"
#include "PsyOscStimulusPlayer.generated.h"

class UOSCClient;
class UOSCServer;
struct FOSCMessage;

/**
 * Controls an external renderer (Max/Pd, SSR, SPARTA, a lab engine ...) over OSC.
 *
 * Outgoing (addresses configurable in audioBackend.addresses):
 *   /psy/trial    <int trialIndex> <string trialId>
 *   /psy/prepare  <string stimulusId>                 one per stimulus of the coming trial
 *   /psy/play     <string stimulusId>
 *   /psy/stop
 *   /psy/param    <string name> <float value>
 *   /psy/listener/orientation  <yaw> <pitch> <roll> (deg)  or  <qw> <qx> <qy> <qz>
 *   headPose.positionAddress   <x> <y> <z> (metres, UE axes: x forward, y right, z up)
 * Incoming on listenPort (optional but recommended):
 *   /psy/started  <string stimulusId>     logged as renderer_started (latency check)
 *   /psy/finished <string stimulusId>     marks the stimulus offset
 * If the stimulus has a duration, a timer ends it as a fallback when /finished does not arrive in time.
 */
UCLASS()
class PSYRATEAUDIO_API UPsyOscStimulusPlayer : public UPsyStimulusPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetBackendName() const override { return TEXT("osc"); }
	virtual bool Initialize(const FPsyAudioBackendDef& Config, UWorld* World, FString& OutError) override;
	virtual void Shutdown() override;
	virtual void Prepare(const TArray<FPsyStimulusDef>& Stimuli) override;
	virtual void Play(const FPsyStimulusDef& Stimulus) override;
	virtual void Stop() override;
	virtual void SetParameter(const FString& Name, float Value) override;
	virtual void NotifyTrial(int32 TrialIndex, const FString& TrialId, const FPsyKeyValues& Conditions) override;
	virtual void UpdateListenerPose(const FVector& Location, const FQuat& Rotation) override;
	virtual void BeginDestroy() override;

	/** Seconds added to the stimulus duration before the fallback timer fires (gives /finished a chance). */
	double FallbackGraceSeconds = 0.25;

private:
	void Send(const FString& Address, TFunctionRef<void(FOSCMessage&)> AddArgs);
	void HandleMessage(const FOSCMessage& Message, const FString& IPAddress, uint16 Port);
	void ClearTimer();

	UPROPERTY()
	TObjectPtr<UOSCClient> Client;
	UPROPERTY()
	TObjectPtr<UOSCServer> Server;

	FTSTicker::FDelegateHandle TimerHandle;
	double LastPoseSendMs = -1e9;
};
