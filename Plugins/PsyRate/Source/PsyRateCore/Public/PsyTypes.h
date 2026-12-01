// PsyRate - experiment data model (plain C++, no reflection, no UI/audio deps).
#pragma once

#include "CoreMinimal.h"

/** Ordered key/value list (keeps config order for stable CSV columns). */
using FPsyKeyValues = TArray<TPair<FString, FString>>;

enum class EPsyScaleType : uint8
{
	Slider,          // continuous VAS
	Likert,          // N discrete categories
	MultiAttribute,  // several bipolar sliders (e.g. SAQI)
	Mushra           // ITU-R BS.1534 multi-stimulus with hidden reference
};

PSYRATECORE_API const TCHAR* LexToString(EPsyScaleType Type);
PSYRATECORE_API bool LexTryParseScaleType(const FString& In, EPsyScaleType& Out);

struct FPsyAttributeDef
{
	FString Id;
	FString Title;
	FString Left;
	FString Right;
};

struct FPsyScaleDef
{
	FString Id;
	EPsyScaleType Type = EPsyScaleType::Slider;
	FString Prompt;
	double Min = 0.0;
	double Max = 100.0;
	/** 0 = continuous. */
	double Step = 0.0;
	/** Slider/MUSHRA: anchor labels spread evenly from min to max. Likert: one label per category. */
	TArray<FString> Labels;
	/** Likert: number of categories (defaults to Labels.Num()). */
	int32 Points = 0;
	bool bShowValue = false;
	/** Slider has no handle until first touched (avoids anchoring). */
	bool bStartUndefined = true;
	/** Every item must be set before the response can be submitted. */
	bool bRequireAll = true;
	/** Multi-attribute only. */
	TArray<FPsyAttributeDef> Attributes;

	int32 GetNumLikertPoints() const { return Points > 0 ? Points : Labels.Num(); }
};

struct FPsyStimulusDef
{
	FString Id;
	/** Seconds. <= 0 means "unknown, wait for the renderer / audio component to report the end". */
	double Duration = -1.0;
	/** UE asset path for the native player, e.g. /Game/Audio/Room_A.Room_A */
	FString Asset;
	/** Optional source position in cm (UE world space) for the native player. */
	TOptional<FVector> Position;
};

/** One stimulus inside a MUSHRA trial. */
struct FPsyMushraItemDef
{
	FString Stimulus;
	/** "condition", "reference" (hidden reference) or "anchor". */
	FString Role = TEXT("condition");
	FPsyKeyValues Conditions;
};

struct FPsyTrialDef
{
	FString Id;
	FString Stimulus;
	FString Scale;
	FString Prompt;
	FPsyKeyValues Conditions;
	/** MUSHRA: the stimuli that get a slider each; order is shuffled per presentation. */
	TArray<FPsyMushraItemDef> MushraItems;
	/** MUSHRA: the stimulus played by the open "Reference" button. */
	FString OpenReference;
	TOptional<int32> MaxPlays;
	TOptional<bool> bMustListen;
};

struct FPsyBlockDef
{
	FString Id;
	bool bRandomize = false;
	int32 Repetitions = 1;
	bool bTraining = false;
	/** Pause screen every N trials inside this block (0 = use experiment default). */
	int32 PauseEvery = 0;
	/** Shown before the first trial of the block (empty = no block intro). */
	FString IntroText;
	TArray<FPsyTrialDef> Trials;
};

struct FPsyHeadPoseDef
{
	bool bEnabled = false;
	double RateHz = 60.0;
	/** Receives yaw pitch roll in degrees (format "ypr") or qw qx qy qz (format "quat"). */
	FString Address = TEXT("/psy/listener/orientation");
	/** Optional: receives x y z in metres. Empty = don't send position. */
	FString PositionAddress;
	FString Format = TEXT("ypr");
	/** UE yaw is clockwise-positive seen from above. Many renderers expect counter-clockwise azimuth. */
	bool bInvertYaw = false;
};

struct FPsyOscAddresses
{
	FString Prepare = TEXT("/psy/prepare");
	FString Play = TEXT("/psy/play");
	FString Stop = TEXT("/psy/stop");
	FString Param = TEXT("/psy/param");
	FString Trial = TEXT("/psy/trial");
	/** Incoming from renderer. */
	FString Started = TEXT("/psy/started");
	FString Finished = TEXT("/psy/finished");
};

struct FPsyAudioBackendDef
{
	/** "osc", "native" or "null" (silent, timer only - for desk tests and headless runs). */
	FString Type = TEXT("null");
	FString Host = TEXT("127.0.0.1");
	int32 Port = 9000;
	/** Port on which UE listens for /started and /finished messages from the renderer (0 = disabled). */
	int32 ListenPort = 9001;
	FString ListenAddress = TEXT("0.0.0.0");
	FPsyOscAddresses Addresses;
	FPsyHeadPoseDef HeadPose;
	/** Fallback duration in seconds if a stimulus has none. */
	double DefaultDuration = -1.0;
};

struct FPsyOutputDef
{
	FString Dir = TEXT("Saved/PsyRate");
	bool bLogPose = false;
	double PoseRateHz = 60.0;
	bool bLogSliderMoves = true;
};

struct FPsyPresentationDef
{
	bool bAutoPlay = true;
	bool bHideUiDuringStimulus = false;
	/** Max plays per stimulus per trial (-1 = unlimited). */
	int32 MaxPlays = -1;
	bool bMustListen = true;
	/** Default pause screen interval in trials (0 = never). */
	int32 PauseEvery = 0;
	/** Shuffle the order of non-training blocks. */
	bool bShuffleBlocks = false;
	double PanelDistanceCm = 120.0;
	double PanelHeightOffsetCm = -15.0;
	bool bPanelFollowYaw = false;
	FString IntroText = TEXT("Welcome. Press Continue to start.");
	FString PauseText = TEXT("Take a short break. Press Continue when you are ready.");
	FString EndText = TEXT("Thank you! The experiment is finished.");
	FString SubmitLabel = TEXT("Next");
};

struct FPsyExperimentDef
{
	FString Name;
	/** "participant", "participant_session" or an integer. */
	FString SeedSpec = TEXT("participant");
	FPsyAudioBackendDef Audio;
	FPsyOutputDef Output;
	FPsyPresentationDef Presentation;
	TMap<FString, FPsyScaleDef> Scales;
	TMap<FString, FPsyStimulusDef> Stimuli;
	TArray<FPsyBlockDef> Blocks;

	/** Union of all condition keys in config order (CSV columns condition_<key>). */
	TArray<FString> ConditionKeys;

	FString SourcePath;
	FString SourceJson;

	const FPsyScaleDef* FindScale(const FString& Id) const { return Scales.Find(Id); }
	/** Returns the stimulus definition, or a default one (Id only) if the stimulus table does not list it. */
	PSYRATECORE_API FPsyStimulusDef GetStimulus(const FString& Id) const;
};

/** One trial in the final, randomized presentation order. */
struct FPsyPlannedTrial
{
	/** 1-based position in the whole session. */
	int32 TrialIndex = 0;
	int32 BlockIndex = 0;
	/** 1-based position inside the block. */
	int32 IndexInBlock = 0;
	int32 NumInBlock = 0;
	/** 1-based repetition number. */
	int32 Repetition = 1;
	int32 TrialDefIndex = 0;
	bool bTraining = false;
	bool bBlockStart = false;
	bool bPauseBefore = false;
	/** MUSHRA: MushraOrder[position] = index into TrialDef.MushraItems. */
	TArray<int32> MushraOrder;
};

struct FPsySessionInfo
{
	FString Participant = TEXT("TEST");
	int32 Session = 1;
	int32 Seed = 0;
	bool bAutoRespond = false;
};

namespace PsyRate
{
	/** Monotonic clock in milliseconds since an arbitrary origin. */
	PSYRATECORE_API double NowMs();
	PSYRATECORE_API FString MushraLetter(int32 Position);
	PSYRATECORE_API FString CsvEscape(const FString& In);
	PSYRATECORE_API FString FormatNumber(double Value);
}
