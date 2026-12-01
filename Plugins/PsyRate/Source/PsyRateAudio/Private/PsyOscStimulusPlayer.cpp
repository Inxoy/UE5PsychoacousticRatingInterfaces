#include "PsyOscStimulusPlayer.h"

#include "OSCClient.h"
#include "OSCManager.h"
#include "OSCMessage.h"
#include "OSCServer.h"

DEFINE_LOG_CATEGORY_STATIC(LogPsyOsc, Log, All);

bool UPsyOscStimulusPlayer::Initialize(const FPsyAudioBackendDef& Config, UWorld* World, FString& OutError)
{
	Super::Initialize(Config, World, OutError);

	Client = UOSCManager::CreateOSCClient(Config.Host, Config.Port, TEXT("PsyRateOscClient"), this);
	if (!Client || !Client->IsActive())
	{
		OutError = FString::Printf(TEXT("could not create OSC client for %s:%d"), *Config.Host, Config.Port);
		return false;
	}

	if (Config.ListenPort > 0)
	{
		Server = UOSCManager::CreateOSCServer(Config.ListenAddress, Config.ListenPort, false, true, TEXT("PsyRateOscServer"), this);
		if (!Server || !Server->IsActive())
		{
			OutError = FString::Printf(TEXT("could not listen for OSC on %s:%d (port in use?)"), *Config.ListenAddress, Config.ListenPort);
			return false;
		}
		Server->OnOscMessageReceivedNative.AddUObject(this, &UPsyOscStimulusPlayer::HandleMessage);
	}

	UE_LOG(LogPsyOsc, Display, TEXT("OSC renderer at %s:%d, listening on %d"), *Config.Host, Config.Port, Config.ListenPort);
	return true;
}

void UPsyOscStimulusPlayer::Shutdown()
{
	ClearTimer();
	if (Server) { Server->Stop(); }
}

void UPsyOscStimulusPlayer::BeginDestroy()
{
	ClearTimer();
	Super::BeginDestroy();
}

void UPsyOscStimulusPlayer::ClearTimer()
{
	if (TimerHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TimerHandle);
		TimerHandle.Reset();
	}
}

void UPsyOscStimulusPlayer::Send(const FString& Address, TFunctionRef<void(FOSCMessage&)> AddArgs)
{
	if (!Client || Address.IsEmpty()) { return; }
	FOSCMessage Msg;
	Msg.SetAddress(UOSCManager::ConvertStringToOSCAddress(Address));
	AddArgs(Msg);
	Client->SendOSCMessage(Msg);
}

void UPsyOscStimulusPlayer::Prepare(const TArray<FPsyStimulusDef>& Stimuli)
{
	for (const FPsyStimulusDef& S : Stimuli)
	{
		FString Id = S.Id;
		Send(BackendConfig.Addresses.Prepare, [&Id](FOSCMessage& M) { UOSCManager::AddString(M, Id); });
	}
}

void UPsyOscStimulusPlayer::NotifyTrial(int32 TrialIndex, const FString& TrialId, const FPsyKeyValues& Conditions)
{
	FString Id = TrialId;
	Send(BackendConfig.Addresses.Trial, [&](FOSCMessage& M) { UOSCManager::AddInt32(M, TrialIndex); UOSCManager::AddString(M, Id); });
}

void UPsyOscStimulusPlayer::Play(const FPsyStimulusDef& Stimulus)
{
	if (IsPlaying()) { Stop(); }
	FString Id = Stimulus.Id;
	Send(BackendConfig.Addresses.Play, [&Id](FOSCMessage& M) { UOSCManager::AddString(M, Id); });
	// Onset is taken at send time; the renderer's /started acknowledgement is logged separately to quantify latency.
	BroadcastStarted(Stimulus.Id);

	if (Stimulus.Duration > 0)
	{
		const double Delay = Stimulus.Duration + (Server ? FallbackGraceSeconds : 0.0);
		TWeakObjectPtr<UPsyOscStimulusPlayer> WeakThis(this);
		TimerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis, Id](float) {
			if (UPsyOscStimulusPlayer* This = WeakThis.Get())
			{
				This->TimerHandle.Reset();
				UE_LOG(LogPsyOsc, Verbose, TEXT("fallback timer fired for %s (current=%s)"), *Id, *This->GetCurrentStimulus());
				if (This->GetCurrentStimulus() == Id)
				{
					This->OnPlayerEvent.Broadcast(TEXT("renderer_finished_timeout"), Id);
					This->BroadcastFinished(Id, true);
				}
			}
			return false;
		}), static_cast<float>(Delay));
	}
}

void UPsyOscStimulusPlayer::Stop()
{
	ClearTimer();
	Send(BackendConfig.Addresses.Stop, [](FOSCMessage&) {});
	if (IsPlaying()) { BroadcastFinished(CurrentStimulus, false); }
}

void UPsyOscStimulusPlayer::SetParameter(const FString& Name, float Value)
{
	FString N = Name;
	Send(BackendConfig.Addresses.Param, [&](FOSCMessage& M) { UOSCManager::AddString(M, N); UOSCManager::AddFloat(M, Value); });
}

void UPsyOscStimulusPlayer::UpdateListenerPose(const FVector& Location, const FQuat& Rotation)
{
	const FPsyHeadPoseDef& H = BackendConfig.HeadPose;
	if (!H.bEnabled || H.RateHz <= 0) { return; }
	const double Now = PsyRate::NowMs();
	if (Now - LastPoseSendMs < 1000.0 / H.RateHz) { return; }
	LastPoseSendMs = Now;

	if (H.Format == TEXT("quat"))
	{
		const FQuat Q = Rotation;
		Send(H.Address, [&Q](FOSCMessage& M) {
			UOSCManager::AddFloat(M, Q.W); UOSCManager::AddFloat(M, Q.X); UOSCManager::AddFloat(M, Q.Y); UOSCManager::AddFloat(M, Q.Z);
		});
	}
	else
	{
		const FRotator R = Rotation.Rotator();
		const float Yaw = H.bInvertYaw ? -R.Yaw : R.Yaw;
		Send(H.Address, [&](FOSCMessage& M) {
			UOSCManager::AddFloat(M, Yaw); UOSCManager::AddFloat(M, R.Pitch); UOSCManager::AddFloat(M, R.Roll);
		});
	}
	if (!H.PositionAddress.IsEmpty())
	{
		const FVector P = Location / 100.0;
		Send(H.PositionAddress, [&P](FOSCMessage& M) {
			UOSCManager::AddFloat(M, P.X); UOSCManager::AddFloat(M, P.Y); UOSCManager::AddFloat(M, P.Z);
		});
	}
}

void UPsyOscStimulusPlayer::HandleMessage(const FOSCMessage& Message, const FString& IPAddress, uint16 Port)
{
	const FString Address = Message.GetAddress().GetFullPath();
	FString Id;
	UOSCManager::GetString(Message, 0, Id);
	UE_LOG(LogPsyOsc, Verbose, TEXT("received %s %s (current=%s)"), *Address, *Id, *CurrentStimulus);

	if (Address == BackendConfig.Addresses.Finished)
	{
		OnPlayerEvent.Broadcast(TEXT("renderer_finished"), Id);
		if (IsPlaying() && (Id.IsEmpty() || Id == CurrentStimulus))
		{
			ClearTimer();
			BroadcastFinished(CurrentStimulus, true);
		}
	}
	else if (Address == BackendConfig.Addresses.Started)
	{
		OnPlayerEvent.Broadcast(TEXT("renderer_started"), Id);
	}
	else
	{
		OnPlayerEvent.Broadcast(TEXT("osc_in"), Address + TEXT(" ") + Id);
	}
}
