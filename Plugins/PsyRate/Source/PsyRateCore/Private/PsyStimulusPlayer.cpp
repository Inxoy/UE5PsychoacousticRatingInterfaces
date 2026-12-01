#include "PsyStimulusPlayer.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void UPsyStimulusPlayer::BroadcastStarted(const FString& Id)
{
	CurrentStimulus = Id;
	OnStarted.Broadcast(Id);
}

void UPsyStimulusPlayer::BroadcastFinished(const FString& InId, bool bCompleted)
{
	// Copy first: callers often pass CurrentStimulus itself, which is reset below.
	const FString Id = InId;
	if (CurrentStimulus.IsEmpty() || CurrentStimulus != Id) { return; }
	CurrentStimulus.Reset();
	OnFinished.Broadcast(Id, bCompleted);
}

bool UPsyNullStimulusPlayer::Initialize(const FPsyAudioBackendDef& Config, UWorld* World, FString& OutError)
{
	Super::Initialize(Config, World, OutError);
	FParse::Value(FCommandLine::Get(), TEXT("PsyTimeScale="), TimeScale);
	TimeScale = FMath::Max(TimeScale, 0.001);
	return true;
}

void UPsyNullStimulusPlayer::Shutdown()
{
	ClearTimer();
}

void UPsyNullStimulusPlayer::BeginDestroy()
{
	ClearTimer();
	Super::BeginDestroy();
}

void UPsyNullStimulusPlayer::ClearTimer()
{
	if (TimerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TimerHandle);
		TimerHandle.Reset();
	}
}

void UPsyNullStimulusPlayer::Play(const FPsyStimulusDef& Stimulus)
{
	if (IsPlaying()) { Stop(); }
	const double Duration = (Stimulus.Duration > 0 ? Stimulus.Duration : FallbackDuration) * TimeScale;
	BroadcastStarted(Stimulus.Id);
	TWeakObjectPtr<UPsyNullStimulusPlayer> WeakThis(this);
	const FString Id = Stimulus.Id;
	TimerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis, Id](float) {
		if (UPsyNullStimulusPlayer* This = WeakThis.Get())
		{
			This->TimerHandle.Reset();
			This->BroadcastFinished(Id, true);
		}
		return false;
	}), static_cast<float>(Duration));
}

void UPsyNullStimulusPlayer::Stop()
{
	ClearTimer();
	if (IsPlaying()) { BroadcastFinished(CurrentStimulus, false); }
}
