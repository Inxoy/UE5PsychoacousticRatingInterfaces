#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "PsyOscStimulusPlayer.h"
#include "OSCClient.h"
#include "OSCManager.h"
#include "OSCMessage.h"
#include "OSCServer.h"

/**
 * Loopback test over real UDP: a fake renderer (UOSCServer) receives the player's messages and
 * answers /psy/finished to the player's listen port.
 */
BEGIN_DEFINE_SPEC(FPsyOscSpec, "PsyRate.Audio.Osc", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
	UPsyOscStimulusPlayer* Player = nullptr;
	UOSCServer* Renderer = nullptr;
	UOSCClient* RendererReply = nullptr;
	TArray<FString> Received;
	bool bFinished = false;
	bool bCompleted = false;
END_DEFINE_SPEC(FPsyOscSpec)

void FPsyOscSpec::Define()
{
	BeforeEach([this]()
	{
		Received.Reset();
		bFinished = bCompleted = false;

		Renderer = UOSCManager::CreateOSCServer(TEXT("0.0.0.0"), 39110, false, true, TEXT("PsyTestRenderer"));
		Renderer->AddToRoot();
		Renderer->OnOscMessageReceivedNative.AddLambda([this](const FOSCMessage& M, const FString&, uint16)
		{
			FString Arg;
			UOSCManager::GetString(M, 0, Arg);
			Received.Add(M.GetAddress().GetFullPath() + TEXT(" ") + Arg);
			if (M.GetAddress().GetFullPath() == TEXT("/psy/play"))
			{
				FOSCMessage Reply;
				Reply.SetAddress(UOSCManager::ConvertStringToOSCAddress(TEXT("/psy/finished")));
				UOSCManager::AddString(Reply, Arg);
				RendererReply->SendOSCMessage(Reply);
			}
		});
		RendererReply = UOSCManager::CreateOSCClient(TEXT("127.0.0.1"), 39111, TEXT("PsyTestRendererReply"));
		RendererReply->AddToRoot();

		FPsyAudioBackendDef Config;
		Config.Type = TEXT("osc");
		Config.Port = 39110;
		Config.ListenPort = 39111;
		Config.ListenAddress = TEXT("0.0.0.0");
		Player = NewObject<UPsyOscStimulusPlayer>();
		Player->AddToRoot();
		FString Err;
		TestTrue(TEXT("init: ") + Err, Player->Initialize(Config, nullptr, Err));
		Player->OnFinished.AddLambda([this](const FString&, bool bInCompleted) { bFinished = true; bCompleted = bInCompleted; });
	});

	AfterEach([this]()
	{
		Player->Shutdown();
		Renderer->Stop();
		Player->RemoveFromRoot();
		Renderer->RemoveFromRoot();
		RendererReply->RemoveFromRoot();
	});

	LatentIt("sends /play and ends the stimulus on /finished from the renderer", EAsyncExecution::TaskGraphMainThread, FTimespan::FromSeconds(5),
		[this](const FDoneDelegate& Done)
	{
		// The OSC receivers open their sockets on a worker thread; give them a moment before sending.
		const double Start = FPlatformTime::Seconds();
		TSharedRef<bool> bSent = MakeShared<bool>(false);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this, Done, Start, bSent](float)
		{
			if (!*bSent)
			{
				if (FPlatformTime::Seconds() - Start < 0.5) { return true; }
				*bSent = true;
				FPsyStimulusDef Stim;
				Stim.Id = TEXT("room_A");
				Stim.Duration = 30.0; // long fallback, so only /finished can end it within the test timeout
				Player->Play(Stim);
				TestTrue("playing", Player->IsPlaying());
				return true;
			}
			if (bFinished || FPlatformTime::Seconds() - Start > 4.0)
			{
				TestTrue("renderer got /psy/play room_A", Received.Contains(TEXT("/psy/play room_A")));
				TestTrue("finished via OSC", bFinished);
				TestTrue("completed", bCompleted);
				TestFalse("no longer playing", Player->IsPlaying());
				Done.Execute();
				return false;
			}
			return true;
		}));
	});

	It("stop ends playback synchronously as interrupted", [this]()
	{
		FPsyStimulusDef Stim;
		Stim.Id = TEXT("x");
		Stim.Duration = 10.0;
		Player->Play(Stim);
		Player->Stop();
		TestTrue("finished", bFinished);
		TestFalse("interrupted", bCompleted);
	});
}

#endif
