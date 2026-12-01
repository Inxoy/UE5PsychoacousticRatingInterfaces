#pragma once

#include "CoreMinimal.h"
#include "PsyStimulusPlayer.h"
#include "PsyNativeStimulusPlayer.generated.h"

class UAudioComponent;
class USoundBase;

/**
 * Plays stimuli with UE's own audio engine (SoundWave / SoundCue / MetaSound assets given as "asset" in the stimulus table).
 * 2D unless the stimulus has a "position", then it is spawned at that world location (cm) with the project's spatializer.
 */
UCLASS()
class PSYRATEAUDIO_API UPsyNativeStimulusPlayer : public UPsyStimulusPlayer
{
	GENERATED_BODY()

public:
	virtual FString GetBackendName() const override { return TEXT("native"); }
	virtual void Prepare(const TArray<FPsyStimulusDef>& Stimuli) override;
	virtual void Play(const FPsyStimulusDef& Stimulus) override;
	virtual void Stop() override;
	virtual void SetParameter(const FString& Name, float Value) override;
	virtual void Shutdown() override;

private:
	USoundBase* LoadSound(const FString& Asset);
	void HandleAudioFinished(UAudioComponent* Component);

	UPROPERTY()
	TMap<FString, TObjectPtr<USoundBase>> Cache;
	UPROPERTY()
	TObjectPtr<UAudioComponent> Active;
};
