#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "PsyTypes.h"
#include "PsySequencer.generated.h"

class FPsyDataLogger;
class UPsyStimulusPlayer;

UENUM(BlueprintType)
enum class EPsyState : uint8
{
	Idle,
	Message,   // intro / block intro / pause / end screen
	Trial,     // stimulus presentation + rating
	Finished,
	Aborted
};

UENUM(BlueprintType)
enum class EPsyMessageKind : uint8
{
	None,
	Intro,
	BlockIntro,
	Pause,
	End
};

/** A playable button in the current trial (single stimulus, MUSHRA letter or open reference). */
struct FPsySlot
{
	FString Label;
	FString StimulusId;
	bool bIsReference = false;
	int32 NPlays = 0;
	bool bHeardFully = false;
};

/** One rated value in the current trial (slider, likert, one attribute, or one MUSHRA stimulus). */
struct FPsyItemState
{
	FString Id;
	FString Title;
	FString Left;
	FString Right;
	FString StimulusId;
	FString Role;
	FString Position;
	FPsyKeyValues Conditions;
	int32 SlotIndex = 0;
	double Value = 0.0;
	bool bTouched = false;
};

struct FPsyTrialRuntime
{
	const FPsyPlannedTrial* Planned = nullptr;
	const FPsyBlockDef* Block = nullptr;
	const FPsyTrialDef* Def = nullptr;
	const FPsyScaleDef* Scale = nullptr;
	FString Prompt;
	TArray<FPsySlot> Slots;
	TArray<FPsyItemState> Items;
	int32 ReferenceSlot = INDEX_NONE;
	int32 PlayingSlot = INDEX_NONE;
	int32 TotalPlays = 0;
	int32 MaxPlays = -1;
	bool bMustListen = true;
	double TOn = -1;
	double TFirstStimOn = -1;
	double TFirstStimOff = -1;
	/** Last validation message shown to the participant (empty = none). */
	FString Status;
};

DECLARE_MULTICAST_DELEGATE(FOnPsySequencerChanged);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnPsySequencerFinished, bool /*bCompleted*/);

/**
 * Explicit state machine: Intro -> [BlockIntro] -> Trial(play -> rate -> submit) -> [Pause] -> ... -> End.
 * Contains no UI and no audio code. Driven by UI / auto-responder calls and stimulus player callbacks.
 */
UCLASS()
class PSYRATECORE_API UPsySequencer : public UObject
{
	GENERATED_BODY()

public:
	/** Experiment and plan must outlive the sequencer run. Logger and player are optional (tests). */
	void Start(const FPsyExperimentDef* InExperiment, const TArray<FPsyPlannedTrial>* InPlan, const FPsySessionInfo& InSession,
		UPsyStimulusPlayer* InPlayer, FPsyDataLogger* InLogger);

	// ---- participant actions ----
	void Continue();
	/** Plays the given slot of the current trial. Returns false if refused (max plays, wrong state). */
	bool Play(int32 SlotIndex);
	void StopPlayback();
	void SetValue(int32 ItemIndex, double Value);
	/** Validates and records the response. Returns false (and sets Status) if the response is incomplete. */
	bool Submit();

	// ---- operator actions ----
	void SkipTrial();
	void Abort(const FString& Reason = TEXT("operator"));

	// ---- queries ----
	EPsyState GetState() const { return State; }
	EPsyMessageKind GetMessageKind() const { return MessageKind; }
	const FString& GetMessageText() const { return MessageText; }
	const FPsyTrialRuntime& GetTrial() const { return Trial; }
	bool CanRate(int32 ItemIndex) const;
	bool CanPlay(int32 SlotIndex) const;
	bool IsUiHidden() const;
	int32 GetCurrentTrialNumber() const { return CurrentIndex + 1; }
	int32 GetNumTrials() const { return Plan ? Plan->Num() : 0; }
	double GetSessionTimeMs() const;
	const FPsyExperimentDef* GetExperiment() const { return Experiment; }
	FString DescribeForOperator() const;

	/** Snaps and clamps a value to the current scale (step, min/max or likert range). */
	static double QuantizeValue(const FPsyScaleDef& Scale, double Value);

	/** Structural change (new screen / new trial). UIs rebuild on this. */
	FOnPsySequencerChanged OnStateChanged;
	/** Something inside the current trial changed (plays, values, status). */
	FOnPsySequencerChanged OnTrialUpdated;
	FOnPsySequencerFinished OnFinished;

	virtual void BeginDestroy() override;

private:
	struct FPendingMessage { EPsyMessageKind Kind; FString Text; };

	void AdvanceTo(int32 Index, bool bIncludeIntro);
	void ShowNextOrStartTrial();
	void StartTrial();
	void Finish();
	void RecordResponse(double TResponse);
	void LogEvent(const FString& Event, const FString& Detail = FString());
	FString CurrentBlockId() const;

	void HandleStimulusStarted(const FString& StimulusId);
	void HandleStimulusFinished(const FString& StimulusId, bool bCompleted);
	void UnbindPlayer();

	const FPsyExperimentDef* Experiment = nullptr;
	const TArray<FPsyPlannedTrial>* Plan = nullptr;
	FPsySessionInfo Session;

	UPROPERTY()
	TObjectPtr<UPsyStimulusPlayer> Player;

	FPsyDataLogger* Logger = nullptr;

	EPsyState State = EPsyState::Idle;
	EPsyMessageKind MessageKind = EPsyMessageKind::None;
	FString MessageText;
	TArray<FPendingMessage> PendingMessages;
	int32 CurrentIndex = -1;
	FPsyTrialRuntime Trial;
	double T0 = 0.0;

	FDelegateHandle StartedHandle;
	FDelegateHandle FinishedHandle;
};
