#include "PsyExperimentSubsystem.h"

#include "PsyAutoResponder.h"
#include "PsyConfigLoader.h"
#include "PsySequencer.h"
#include "PsyStimulusPlayer.h"
#include "PsyTrialPlanner.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/EngineVersion.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UObjectIterator.h"

DEFINE_LOG_CATEGORY_STATIC(LogPsyRate, Log, All);

void UPsyExperimentSubsystem::Deinitialize()
{
	if (Sequencer && !bEnded)
	{
		Sequencer->Abort(TEXT("application_shutdown"));
	}
	if (Player) { Player->Shutdown(); }
	Logger.Flush();
	Super::Deinitialize();
}

FString UPsyExperimentSubsystem::ResolveProjectPath(const FString& Path)
{
	if (Path.IsEmpty() || !FPaths::IsRelative(Path)) { return Path; }
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), Path));
}

FPsyStartOptions UPsyExperimentSubsystem::ParseCommandLine(const TCHAR* CommandLine)
{
	FPsyStartOptions O;
	FParse::Value(CommandLine, TEXT("PsyConfig="), O.ConfigPath);
	FParse::Value(CommandLine, TEXT("Participant="), O.Participant);
	FParse::Value(CommandLine, TEXT("Session="), O.Session);
	int32 Seed = 0;
	if (FParse::Value(CommandLine, TEXT("PsySeed="), Seed)) { O.SeedOverride = Seed; }
	FParse::Value(CommandLine, TEXT("PsyOutput="), O.OutputDirOverride);
	FParse::Value(CommandLine, TEXT("PsyAudio="), O.AudioBackendOverride);
	O.bAutoRespond = FParse::Param(CommandLine, TEXT("PsyAutoRespond"));
	O.bQuitOnEnd = FParse::Param(CommandLine, TEXT("PsyQuitOnEnd"));
	if (O.ConfigPath.IsEmpty()) { O.ConfigPath = TEXT("Experiments/demo_slider.json"); }
	return O;
}

bool UPsyExperimentSubsystem::StartFromCommandLine(FString& OutError)
{
	return StartExperiment(ParseCommandLine(FCommandLine::Get()), OutError);
}

UPsyStimulusPlayer* UPsyExperimentSubsystem::CreatePlayer(const FString& Backend, FString& OutError)
{
	for (TObjectIterator<UClass> It; It; ++It)
	{
		UClass* Class = *It;
		if (!Class->IsChildOf(UPsyStimulusPlayer::StaticClass()) || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
		{
			continue;
		}
		if (Class->GetDefaultObject<UPsyStimulusPlayer>()->GetBackendName() == Backend)
		{
			return NewObject<UPsyStimulusPlayer>(this, Class);
		}
	}
	OutError = FString::Printf(TEXT("no stimulus player registered for audio backend \"%s\" (is the PsyRateAudio module loaded?)"), *Backend);
	return nullptr;
}

bool UPsyExperimentSubsystem::StartExperiment(const FPsyStartOptions& InOptions, FString& OutError)
{
	if (IsRunning())
	{
		OutError = TEXT("an experiment is already running");
		return false;
	}
	Options = InOptions;
	const FString ConfigPath = ResolveProjectPath(Options.ConfigPath);
	const FPsyConfigResult Result = FPsyConfigLoader::LoadFromFile(ConfigPath, Experiment);
	for (const FString& W : Result.Warnings) { UE_LOG(LogPsyRate, Warning, TEXT("[config] %s"), *W); }
	if (!Result.IsValid())
	{
		OutError = FString::Printf(TEXT("Config \"%s\" is invalid:\n%s"), *ConfigPath, *Result.ToString());
		UE_LOG(LogPsyRate, Error, TEXT("%s"), *OutError);
		return false;
	}
	if (!Options.AudioBackendOverride.IsEmpty()) { Experiment.Audio.Type = Options.AudioBackendOverride.ToLower(); }
	if (!Options.OutputDirOverride.IsEmpty()) { Experiment.Output.Dir = Options.OutputDirOverride; }

	SessionInfo = FPsySessionInfo();
	SessionInfo.Participant = Options.Participant;
	SessionInfo.Session = Options.Session;
	SessionInfo.bAutoRespond = Options.bAutoRespond;
	SessionInfo.Seed = Options.SeedOverride.IsSet() ? Options.SeedOverride.GetValue()
		: FPsyTrialPlanner::ResolveSeed(Experiment.SeedSpec, Options.Participant, Options.Session);
	Plan = FPsyTrialPlanner::Plan(Experiment, SessionInfo.Seed);

	StartUtc = FDateTime::UtcNow();
	const FString BaseName = FString::Printf(TEXT("%s_%s_S%d_%s"), *FPaths::MakeValidFileName(Options.Participant),
		*FPaths::MakeValidFileName(Experiment.Name), Options.Session, *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
	if (!Logger.Open(ResolveProjectPath(Experiment.Output.Dir), BaseName, Options.Participant, Options.Session, Experiment.ConditionKeys,
		Experiment.Output.bLogPose, OutError))
	{
		UE_LOG(LogPsyRate, Error, TEXT("%s"), *OutError);
		return false;
	}

	Player = CreatePlayer(Experiment.Audio.Type, OutError);
	if (!Player || !Player->Initialize(Experiment.Audio, GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr, OutError))
	{
		UE_LOG(LogPsyRate, Error, TEXT("Audio backend: %s"), *OutError);
		return false;
	}
	Player->OnPlayerEvent.AddUObject(this, &UPsyExperimentSubsystem::HandlePlayerEvent);

	Logger.WriteSessionJson(BuildSessionJson(false, TEXT("running")));

	bEnded = false;
	Sequencer = NewObject<UPsySequencer>(this);
	Sequencer->OnFinished.AddUObject(this, &UPsyExperimentSubsystem::HandleFinished);

	if (Options.bAutoRespond)
	{
		AutoResponder = NewObject<UPsyAutoResponder>(this);
		AutoResponder->Attach(Sequencer, SessionInfo.Seed + 1);
	}

	UE_LOG(LogPsyRate, Display, TEXT("Starting experiment \"%s\" participant=%s session=%d seed=%d trials=%d backend=%s output=%s"),
		*Experiment.Name, *Options.Participant, Options.Session, SessionInfo.Seed, Plan.Num(), *Experiment.Audio.Type, *Logger.GetBasePath());

	OnExperimentStarted.Broadcast(Sequencer);
	Sequencer->Start(&Experiment, &Plan, SessionInfo, Player, &Logger);
	return true;
}

void UPsyExperimentSubsystem::HandlePlayerEvent(const FString& Event, const FString& Detail)
{
	if (Sequencer && !bEnded)
	{
		Logger.LogEvent(Sequencer->GetSessionTimeMs(), FString(), 0, Event, Detail);
	}
}

void UPsyExperimentSubsystem::HandleFinished(bool bCompleted)
{
	bEnded = true;
	Logger.WriteSessionJson(BuildSessionJson(bCompleted, bCompleted ? TEXT("completed") : TEXT("aborted")));
	Logger.Flush();
	UE_LOG(LogPsyRate, Display, TEXT("Experiment %s. Data: %s_*"), bCompleted ? TEXT("completed") : TEXT("aborted"), *Logger.GetBasePath());
	if (Options.bQuitOnEnd)
	{
		FPlatformMisc::RequestExit(false, TEXT("PsyRate: experiment ended"));
	}
}

void UPsyExperimentSubsystem::ReportTrackedPoses(const FTransform& Head, const FTransform* LeftHand, const FTransform* RightHand)
{
	if (!Sequencer || bEnded) { return; }
	if (Player) { Player->UpdateListenerPose(Head.GetLocation(), Head.GetRotation()); }

	if (!Experiment.Output.bLogPose || Experiment.Output.PoseRateHz <= 0) { return; }
	const double Now = PsyRate::NowMs();
	if (Now - LastPoseLogMs < 1000.0 / Experiment.Output.PoseRateHz) { return; }
	LastPoseLogMs = Now;

	const double T = Sequencer->GetSessionTimeMs();
	const int32 TrialIndex = Sequencer->GetState() == EPsyState::Trial ? Sequencer->GetCurrentTrialNumber() : 0;
	auto Log = [&](const TCHAR* Name, const FTransform& X)
	{
		FPsyPoseSample S;
		S.Device = Name;
		S.Position = X.GetLocation();
		S.Rotation = X.GetRotation();
		Logger.LogPose(T, TrialIndex, S);
	};
	Log(TEXT("head"), Head);
	if (LeftHand) { Log(TEXT("left"), *LeftHand); }
	if (RightHand) { Log(TEXT("right"), *RightHand); }
}

FString UPsyExperimentSubsystem::GetPluginVersion()
{
	if (TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("PsyRate")))
	{
		return Plugin->GetDescriptor().VersionName;
	}
	return TEXT("unknown");
}

FString UPsyExperimentSubsystem::ReadGitHash()
{
	FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
	for (int32 Depth = 0; Depth < 4 && !Dir.IsEmpty(); ++Depth)
	{
		const FString GitDir = FPaths::Combine(Dir, TEXT(".git"));
		FString Head;
		if (FFileHelper::LoadFileToString(Head, *FPaths::Combine(GitDir, TEXT("HEAD"))))
		{
			Head.TrimStartAndEndInline();
			if (!Head.StartsWith(TEXT("ref: "))) { return Head; }
			const FString Ref = Head.Mid(5);
			FString Hash;
			if (FFileHelper::LoadFileToString(Hash, *FPaths::Combine(GitDir, Ref))) { return Hash.TrimStartAndEnd(); }
			TArray<FString> Lines;
			if (FFileHelper::LoadFileToStringArray(Lines, *FPaths::Combine(GitDir, TEXT("packed-refs"))))
			{
				for (const FString& L : Lines) { if (L.EndsWith(Ref)) { return L.Left(40); } }
			}
			return TEXT("unknown");
		}
		Dir = FPaths::GetPath(Dir);
	}
	return TEXT("unknown");
}

TSharedRef<FJsonObject> UPsyExperimentSubsystem::BuildSessionJson(bool bCompleted, const FString& EndReason) const
{
	TSharedRef<FJsonObject> J = MakeShared<FJsonObject>();
	J->SetStringField(TEXT("format"), TEXT("psyrate-session/1"));
	J->SetStringField(TEXT("experiment"), Experiment.Name);
	J->SetStringField(TEXT("participant"), SessionInfo.Participant);
	J->SetNumberField(TEXT("session"), SessionInfo.Session);
	J->SetNumberField(TEXT("seed"), SessionInfo.Seed);
	J->SetStringField(TEXT("seed_spec"), Options.SeedOverride.IsSet() ? TEXT("command_line") : Experiment.SeedSpec);
	J->SetBoolField(TEXT("auto_respond"), SessionInfo.bAutoRespond);
	J->SetStringField(TEXT("status"), EndReason);
	J->SetBoolField(TEXT("completed"), bCompleted);
	J->SetStringField(TEXT("start_utc"), StartUtc.ToIso8601());
	J->SetStringField(TEXT("end_utc"), EndReason == TEXT("running") ? FString() : FDateTime::UtcNow().ToIso8601());
	J->SetStringField(TEXT("plugin_version"), GetPluginVersion());
	J->SetStringField(TEXT("engine_version"), FEngineVersion::Current().ToString());
	J->SetStringField(TEXT("git_hash"), ReadGitHash());
	J->SetStringField(TEXT("hmd"), HmdInfo);
	J->SetStringField(TEXT("audio_backend"), Experiment.Audio.Type);
	J->SetStringField(TEXT("config_path"), Experiment.SourcePath);
	J->SetStringField(TEXT("time_base"), TEXT("t_* columns are milliseconds since experiment_start (monotonic clock)"));

	TArray<TSharedPtr<FJsonValue>> CondKeys;
	for (const FString& K : Experiment.ConditionKeys) { CondKeys.Add(MakeShared<FJsonValueString>(K)); }
	J->SetArrayField(TEXT("condition_keys"), CondKeys);

	TArray<TSharedPtr<FJsonValue>> Order;
	for (const FPsyPlannedTrial& P : Plan)
	{
		const FPsyBlockDef& B = Experiment.Blocks[P.BlockIndex];
		const FPsyTrialDef& T = B.Trials[P.TrialDefIndex];
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("trial_index"), P.TrialIndex);
		O->SetStringField(TEXT("block"), B.Id);
		O->SetNumberField(TEXT("index_in_block"), P.IndexInBlock);
		O->SetNumberField(TEXT("repetition"), P.Repetition);
		O->SetStringField(TEXT("trial_id"), T.Id);
		O->SetBoolField(TEXT("training"), P.bTraining);
		if (P.MushraOrder.Num() > 0)
		{
			TSharedRef<FJsonObject> Map = MakeShared<FJsonObject>();
			for (int32 Pos = 0; Pos < P.MushraOrder.Num(); ++Pos)
			{
				Map->SetStringField(PsyRate::MushraLetter(Pos), T.MushraItems[P.MushraOrder[Pos]].Stimulus);
			}
			O->SetObjectField(TEXT("mushra_letters"), Map);
		}
		Order.Add(MakeShared<FJsonValueObject>(O));
	}
	J->SetArrayField(TEXT("trial_order"), Order);

	TSharedPtr<FJsonObject> ConfigCopy;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Experiment.SourceJson);
	if (FJsonSerializer::Deserialize(Reader, ConfigCopy) && ConfigCopy.IsValid())
	{
		J->SetObjectField(TEXT("config"), ConfigCopy);
	}
	return J;
}
