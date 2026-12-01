#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "PsyConfigLoader.h"
#include "PsyDataLogger.h"
#include "PsySequencer.h"
#include "PsyTrialPlanner.h"
#include "PsyStimulusPlayer.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace PsyTest
{
	static const TCHAR* MinimalConfig = TEXT(R"JSON(
{
  "experiment": "unit",
  "seed": "participant",
  "presentation": { "introText": "hi", "pauseEvery": 2 },
  "scales": {
    "plaus": { "type": "slider", "min": 0, "max": 100, "labels": ["implausible", "plausible"] },
    "acr":   { "type": "likert", "labels": ["Bad", "Poor", "Fair", "Good", "Excellent"] },
    "saqi":  { "type": "multiAttribute", "attributes": [
                 { "id": "tone_color", "left": "darker", "right": "brighter" },
                 { "id": "source_width", "left": "smaller", "right": "larger" } ] },
    "mu":    { "type": "mushra" }
  },
  "blocks": [
    { "id": "training", "trials": [ { "stimulus": "train_01", "scale": "plaus" } ] },
    { "id": "main", "randomize": true, "repetitions": 2, "trials": [
        { "stimulus": "a1", "scale": "saqi", "conditions": { "room": "A", "hrtf": 1 } },
        { "stimulus": "a2", "scale": "acr",  "conditions": { "room": "A", "hrtf": 2 } },
        { "id": "m1", "scale": "mu", "reference": "ref", "conditions": { "room": "B" },
          "stimuli": [ { "stimulus": "ref", "role": "reference" }, { "stimulus": "lp35", "role": "anchor" },
                       { "stimulus": "codec1", "conditions": { "codec": "x" } } ] }
    ] }
  ]
}
)JSON");

	static FString TempDir()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PsyRateTests"), FGuid::NewGuid().ToString());
	}
}

BEGIN_DEFINE_SPEC(FPsyConfigSpec, "PsyRate.Core.Config", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
END_DEFINE_SPEC(FPsyConfigSpec)
void FPsyConfigSpec::Define()
{
	It("parses a valid config", [this]()
	{
		FPsyExperimentDef Def;
		const FPsyConfigResult R = FPsyConfigLoader::LoadFromString(PsyTest::MinimalConfig, Def);
		TestTrue(R.ToString(), R.IsValid());
		TestEqual("name", Def.Name, FString(TEXT("unit")));
		TestEqual("blocks", Def.Blocks.Num(), 2);
		TestTrue("training flag from id", Def.Blocks[0].bTraining);
		TestEqual("scales", Def.Scales.Num(), 4);
		TestEqual("likert points", Def.FindScale(TEXT("acr"))->GetNumLikertPoints(), 5);
		TestEqual("number condition becomes string", Def.Blocks[1].Trials[0].Conditions[1].Value, FString(TEXT("1")));
		TestEqual("condition keys union", Def.ConditionKeys, TArray<FString>({ TEXT("room"), TEXT("hrtf"), TEXT("codec") }));
		TestEqual("trial id defaults to stimulus", Def.Blocks[0].Trials[0].Id, FString(TEXT("train_01")));
		TestEqual("mushra items", Def.Blocks[1].Trials[2].MushraItems.Num(), 3);
	});

	It("reports JSON syntax errors with a position", [this]()
	{
		FPsyExperimentDef Def;
		const FPsyConfigResult R = FPsyConfigLoader::LoadFromString(TEXT("{ \"experiment\": \"x\", }"), Def);
		TestFalse("invalid", R.IsValid());
		TestTrue("mentions line", R.ToString().Contains(TEXT("line")));
	});

	It("rejects undefined scales and bad types", [this]()
	{
		FPsyExperimentDef Def;
		const FPsyConfigResult R = FPsyConfigLoader::LoadFromString(TEXT(R"({ "experiment": "x",
			"scales": { "s": { "type": "wobble" } },
			"blocks": [ { "id": "b", "trials": [ { "stimulus": "a", "scale": "nope" } ] } ] })"), Def);
		TestFalse("invalid", R.IsValid());
		const FString S = R.ToString();
		TestTrue("unknown scale type", S.Contains(TEXT("unknown scale type")));
	});

	It("rejects references to missing scales", [this]()
	{
		FPsyExperimentDef Def;
		const FPsyConfigResult R = FPsyConfigLoader::LoadFromString(TEXT(R"({ "experiment": "x",
			"scales": { "s": { "type": "slider" } },
			"blocks": [ { "id": "b", "trials": [ { "stimulus": "a", "scale": "nope" } ] } ] })"), Def);
		TestFalse("invalid", R.IsValid());
		TestTrue("names the scale", R.ToString().Contains(TEXT("\"nope\"")));
	});

	It("requires stimuli to be listed when a stimulus table exists", [this]()
	{
		FPsyExperimentDef Def;
		const FPsyConfigResult R = FPsyConfigLoader::LoadFromString(TEXT(R"({ "experiment": "x",
			"stimuli": { "a": { "duration": 1 } },
			"scales": { "s": { "type": "slider" } },
			"blocks": [ { "id": "b", "trials": [ { "stimulus": "zzz", "scale": "s" } ] } ] })"), Def);
		TestFalse("invalid", R.IsValid());
		TestTrue("names stimulus", R.ToString().Contains(TEXT("zzz")));
	});

	It("warns about unknown keys but stays valid", [this]()
	{
		FPsyExperimentDef Def;
		const FPsyConfigResult R = FPsyConfigLoader::LoadFromString(TEXT(R"({ "experiment": "x", "typo": 1,
			"scales": { "s": { "type": "slider" } },
			"blocks": [ { "id": "b", "trials": [ { "stimulus": "a", "scale": "s" } ] } ] })"), Def);
		TestTrue(R.ToString(), R.IsValid());
		TestEqual("one warning", R.Warnings.Num(), 1);
	});

	It("rejects OSC without listen port and without durations", [this]()
	{
		FPsyExperimentDef Def;
		const FPsyConfigResult R = FPsyConfigLoader::LoadFromString(TEXT(R"({ "experiment": "x",
			"audioBackend": { "type": "osc", "listenPort": 0 },
			"scales": { "s": { "type": "slider" } },
			"blocks": [ { "id": "b", "trials": [ { "stimulus": "a", "scale": "s" } ] } ] })"), Def);
		TestFalse("invalid", R.IsValid());
	});
}

BEGIN_DEFINE_SPEC(FPsyPlannerSpec, "PsyRate.Core.Planner", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
	FPsyExperimentDef Def;
END_DEFINE_SPEC(FPsyPlannerSpec)
void FPsyPlannerSpec::Define()
{
	BeforeEach([this]()
	{
		FPsyConfigLoader::LoadFromString(PsyTest::MinimalConfig, Def);
	});

	It("is reproducible for the same seed", [this]()
	{
		const TArray<FPsyPlannedTrial> A = FPsyTrialPlanner::Plan(Def, 42);
		const TArray<FPsyPlannedTrial> B = FPsyTrialPlanner::Plan(Def, 42);
		TestEqual("count", A.Num(), B.Num());
		for (int32 i = 0; i < A.Num(); ++i)
		{
			TestEqual("same trial", A[i].TrialDefIndex, B[i].TrialDefIndex);
			TestEqual("same rep", A[i].Repetition, B[i].Repetition);
			TestEqual("same mushra order", A[i].MushraOrder, B[i].MushraOrder);
		}
	});

	It("differs between seeds", [this]()
	{
		bool bAnyDifferent = false;
		const TArray<FPsyPlannedTrial> A = FPsyTrialPlanner::Plan(Def, 1);
		for (int32 Seed = 2; Seed < 20 && !bAnyDifferent; ++Seed)
		{
			const TArray<FPsyPlannedTrial> B = FPsyTrialPlanner::Plan(Def, Seed);
			for (int32 i = 0; i < A.Num(); ++i) { bAnyDifferent |= A[i].TrialDefIndex != B[i].TrialDefIndex || A[i].MushraOrder != B[i].MushraOrder; }
		}
		TestTrue("some seed changes the order", bAnyDifferent);
	});

	It("expands repetitions, keeps training first and sets pause flags", [this]()
	{
		const TArray<FPsyPlannedTrial> P = FPsyTrialPlanner::Plan(Def, 7);
		TestEqual("1 training + 3 trials x 2 reps", P.Num(), 7);
		TestTrue("training first", P[0].bTraining);
		TestTrue("block start", P[1].bBlockStart);
		TestEqual("indices are 1-based and contiguous", P.Last().TrialIndex, 7);
		int32 Pauses = 0;
		for (const FPsyPlannedTrial& T : P) { Pauses += T.bPauseBefore ? 1 : 0; }
		TestEqual("pause every 2 inside main block of 6 -> before trials 3 and 5", Pauses, 2);
		TMap<int32, int32> Counts;
		for (int32 i = 1; i < P.Num(); ++i) { Counts.FindOrAdd(P[i].TrialDefIndex)++; }
		for (const auto& C : Counts) { TestEqual("each trial twice", C.Value, 2); }
	});

	It("resolves participant seeds deterministically and case-insensitively", [this]()
	{
		TestEqual("same", FPsyTrialPlanner::ResolveSeed(TEXT("participant"), TEXT("P07"), 1), FPsyTrialPlanner::ResolveSeed(TEXT("participant"), TEXT("p07"), 1));
		TestNotEqual("session matters", FPsyTrialPlanner::ResolveSeed(TEXT("participant_session"), TEXT("P07"), 1),
			FPsyTrialPlanner::ResolveSeed(TEXT("participant_session"), TEXT("P07"), 2));
		TestEqual("numeric", FPsyTrialPlanner::ResolveSeed(TEXT("1234"), TEXT("P07"), 1), 1234);
	});
}

BEGIN_DEFINE_SPEC(FPsySequencerSpec, "PsyRate.Core.Sequencer", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
	FPsyExperimentDef Def;
	TArray<FPsyPlannedTrial> Plan;
	FPsyDataLogger Logger;
	UPsySequencer* Seq = nullptr;
	FString Dir;

	void RateAndSubmitCurrent()
	{
		const FPsyTrialRuntime& T = Seq->GetTrial();
		for (int32 s = 0; s < T.Slots.Num(); ++s) { if (T.Slots[s].NPlays == 0) { Seq->Play(s); Seq->StopPlayback(); } }
		for (int32 i = 0; i < T.Items.Num(); ++i) { Seq->SetValue(i, 3.0); }
		TestTrue(TEXT("submit ok: ") + Seq->GetTrial().Status, Seq->Submit());
	}
END_DEFINE_SPEC(FPsySequencerSpec)
void FPsySequencerSpec::Define()
{
	BeforeEach([this]()
	{
		FPsyConfigLoader::LoadFromString(PsyTest::MinimalConfig, Def);
		Plan = FPsyTrialPlanner::Plan(Def, 3);
		Dir = PsyTest::TempDir();
		Logger = FPsyDataLogger();
		FString Err;
		TestTrue("logger open", Logger.Open(Dir, TEXT("T"), TEXT("P01"), 1, Def.ConditionKeys, false, Err));
		Seq = NewObject<UPsySequencer>();
		Seq->AddToRoot();
		FPsySessionInfo Info;
		Info.Participant = TEXT("P01");
		Seq->Start(&Def, &Plan, Info, nullptr, &Logger);
	});

	AfterEach([this]()
	{
		Seq->RemoveFromRoot();
		Seq = nullptr;
		IFileManager::Get().DeleteDirectory(*Dir, false, true);
	});

	It("starts with the intro screen", [this]()
	{
		TestEqual("state", Seq->GetState(), EPsyState::Message);
		TestEqual("kind", Seq->GetMessageKind(), EPsyMessageKind::Intro);
	});

	It("enforces listen-before-rate and rate-all rules", [this]()
	{
		Seq->Continue();
		TestEqual("trial", Seq->GetState(), EPsyState::Trial);
		// autoPlay already played the training stimulus; stop it and test the rate-all rule.
		Seq->StopPlayback();
		TestFalse("cannot submit untouched", Seq->Submit());
		Seq->SetValue(0, 150.0);
		TestEqual("value clamped", Seq->GetTrial().Items[0].Value, 100.0);
		TestTrue("submit", Seq->Submit());
	});

	It("refuses rating before listening when autoplay is off", [this]()
	{
		Def.Presentation.bAutoPlay = false;
		Seq->Continue();
		TestFalse("cannot rate", Seq->CanRate(0));
		Seq->SetValue(0, 50);
		TestFalse("untouched", Seq->GetTrial().Items[0].bTouched);
		TestFalse("submit refused", Seq->Submit());
		Seq->Play(0);
		TestTrue("can rate", Seq->CanRate(0));
	});

	It("enforces max plays", [this]()
	{
		Def.Presentation.MaxPlays = 2;
		Seq->Continue();
		TestTrue("second play", Seq->Play(0));
		TestFalse("third refused", Seq->Play(0));
	});

	It("runs to the end and writes one row per item", [this]()
	{
		int32 Guard = 0;
		while (Seq->GetState() != EPsyState::Finished && Guard++ < 100)
		{
			if (Seq->GetState() == EPsyState::Message) { Seq->Continue(); }
			else { RateAndSubmitCurrent(); }
		}
		TestEqual("finished", Seq->GetState(), EPsyState::Finished);

		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *Logger.GetRatingsPath());
		// training slider 1 + 2x saqi(2) + 2x acr(1) + 2x mushra(3) = 1 + 4 + 2 + 6 = 13 rows + header
		TestEqual("row count", Lines.Num(), 14);
		TestTrue("header has condition columns", Lines[0].Contains(TEXT("condition_room,condition_hrtf,condition_codec")));
		TestTrue("header starts with participant", Lines[0].StartsWith(TEXT("participant,session,block,training,trial_index")));
		bool bLikertLabel = false, bMushraRef = false, bCodecCondition = false;
		for (const FString& L : Lines)
		{
			bLikertLabel |= L.Contains(TEXT(",acr,likert,acr,3,Fair,"));
			bMushraRef |= L.Contains(TEXT(",ref,reference,"));
			bCodecCondition |= L.Contains(TEXT(",codec1,condition,")) && L.Contains(TEXT(",B,,x,"));
		}
		TestTrue("likert value label", bLikertLabel);
		TestTrue("mushra hidden reference row", bMushraRef);
		TestTrue("per-stimulus condition merged with trial condition", bCodecCondition);
	});

	It("clears the playing state when a real player is stopped (regression)", [this]()
	{
		UPsyNullStimulusPlayer* NullPlayer = NewObject<UPsyNullStimulusPlayer>();
		NullPlayer->AddToRoot();
		FString Err;
		NullPlayer->Initialize(Def.Audio, nullptr, Err);
		UPsySequencer* Seq2 = NewObject<UPsySequencer>();
		Seq2->AddToRoot();
		Seq2->Start(&Def, &Plan, FPsySessionInfo(), NullPlayer, nullptr);
		Seq2->Continue(); // autoplay starts the training stimulus
		TestEqual("playing slot 0", Seq2->GetTrial().PlayingSlot, 0);
		Seq2->StopPlayback();
		TestEqual("not playing anymore", Seq2->GetTrial().PlayingSlot, static_cast<int32>(INDEX_NONE));
		TestTrue("offset recorded", Seq2->GetTrial().TFirstStimOff >= 0);
		Seq2->RemoveFromRoot();
		NullPlayer->Shutdown();
		NullPlayer->RemoveFromRoot();
	});

	It("supports skip and abort", [this]()
	{
		Seq->Continue();
		const int32 Before = Seq->GetCurrentTrialNumber();
		Seq->SkipTrial();
		TestTrue("advanced", Seq->GetCurrentTrialNumber() > Before);
		Seq->Abort(TEXT("test"));
		TestEqual("aborted", Seq->GetState(), EPsyState::Aborted);
	});
}

BEGIN_DEFINE_SPEC(FPsyUtilSpec, "PsyRate.Core.Util", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
END_DEFINE_SPEC(FPsyUtilSpec)
void FPsyUtilSpec::Define()
{
	It("formats MUSHRA letters", [this]()
	{
		TestEqual("A", PsyRate::MushraLetter(0), FString(TEXT("A")));
		TestEqual("Z", PsyRate::MushraLetter(25), FString(TEXT("Z")));
		TestEqual("AA", PsyRate::MushraLetter(26), FString(TEXT("AA")));
	});
	It("escapes CSV fields", [this]()
	{
		TestEqual("plain", PsyRate::CsvEscape(TEXT("abc")), FString(TEXT("abc")));
		TestEqual("comma", PsyRate::CsvEscape(TEXT("a,b")), FString(TEXT("\"a,b\"")));
		TestEqual("quote", PsyRate::CsvEscape(TEXT("a\"b")), FString(TEXT("\"a\"\"b\"")));
	});
	It("formats numbers compactly", [this]()
	{
		TestEqual("int", PsyRate::FormatNumber(3.0), FString(TEXT("3")));
		TestEqual("frac", PsyRate::FormatNumber(2.5), FString(TEXT("2.5")));
	});
	It("quantizes to step", [this]()
	{
		FPsyScaleDef S;
		S.Min = 0; S.Max = 10; S.Step = 0.5;
		TestEqual("snap", UPsySequencer::QuantizeValue(S, 3.3), 3.5);
	});
}

#endif
