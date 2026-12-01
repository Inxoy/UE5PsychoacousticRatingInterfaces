#include "PsyNativeStimulusPlayer.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/SoftObjectPath.h"

DEFINE_LOG_CATEGORY_STATIC(LogPsyNative, Log, All);

USoundBase* UPsyNativeStimulusPlayer::LoadSound(const FString& Asset)
{
	if (TObjectPtr<USoundBase>* Found = Cache.Find(Asset)) { return *Found; }
	USoundBase* Sound = Cast<USoundBase>(FSoftObjectPath(Asset).TryLoad());
	if (!Sound) { UE_LOG(LogPsyNative, Error, TEXT("Could not load sound asset \"%s\""), *Asset); }
	Cache.Add(Asset, Sound);
	return Sound;
}

void UPsyNativeStimulusPlayer::Prepare(const TArray<FPsyStimulusDef>& Stimuli)
{
	for (const FPsyStimulusDef& S : Stimuli) { if (!S.Asset.IsEmpty()) { LoadSound(S.Asset); } }
}

void UPsyNativeStimulusPlayer::Play(const FPsyStimulusDef& Stimulus)
{
	if (IsPlaying()) { Stop(); }
	UWorld* World = WorldContext.Get();
	USoundBase* Sound = Stimulus.Asset.IsEmpty() ? nullptr : LoadSound(Stimulus.Asset);
	if (!World || !Sound)
	{
		OnPlayerEvent.Broadcast(TEXT("native_play_failed"), Stimulus.Id);
		BroadcastStarted(Stimulus.Id);
		BroadcastFinished(Stimulus.Id, false);
		return;
	}
	Active = Stimulus.Position.IsSet()
		? UGameplayStatics::SpawnSoundAtLocation(World, Sound, Stimulus.Position.GetValue(), FRotator::ZeroRotator, 1.f, 1.f, 0.f, nullptr, nullptr, false)
		: UGameplayStatics::SpawnSound2D(World, Sound, 1.f, 1.f, 0.f, nullptr, false, false);
	if (!Active)
	{
		OnPlayerEvent.Broadcast(TEXT("native_play_failed"), Stimulus.Id);
		BroadcastStarted(Stimulus.Id);
		BroadcastFinished(Stimulus.Id, false);
		return;
	}
	Active->OnAudioFinishedNative.AddUObject(this, &UPsyNativeStimulusPlayer::HandleAudioFinished);
	BroadcastStarted(Stimulus.Id);
}

void UPsyNativeStimulusPlayer::HandleAudioFinished(UAudioComponent* Component)
{
	if (Component != Active) { return; }
	Active = nullptr;
	if (IsPlaying()) { BroadcastFinished(CurrentStimulus, true); }
}

void UPsyNativeStimulusPlayer::Stop()
{
	if (UAudioComponent* AC = Active.Get())
	{
		Active = nullptr; // so the finished callback triggered by Stop() is ignored
		AC->OnAudioFinishedNative.RemoveAll(this);
		AC->Stop();
		AC->DestroyComponent();
	}
	if (IsPlaying()) { BroadcastFinished(CurrentStimulus, false); }
}

void UPsyNativeStimulusPlayer::SetParameter(const FString& Name, float Value)
{
	if (Active) { Active->SetFloatParameter(FName(*Name), Value); }
}

void UPsyNativeStimulusPlayer::Shutdown()
{
	Stop();
	Cache.Reset();
}
