#include "PsySequencer.h"

#include "PsyDataLogger.h"
#include "PsyStimulusPlayer.h"

DEFINE_LOG_CATEGORY_STATIC(LogPsySequencer, Log, All);

void UPsySequencer::Start(const FPsyExperimentDef* InExperiment, const TArray<FPsyPlannedTrial>* InPlan, const FPsySessionInfo& InSession,
	UPsyStimulusPlayer* InPlayer, FPsyDataLogger* InLogger)
{
	check(InExperiment && InPlan);
	UnbindPlayer();
	Experiment = InExperiment;
	Plan = InPlan;
	Session = InSession;
	Player = InPlayer;
	Logger = InLogger;
	T0 = PsyRate::NowMs();
	CurrentIndex = -1;

	if (Player)
	{
		StartedHandle = Player->OnStarted.AddUObject(this, &UPsySequencer::HandleStimulusStarted);
		FinishedHandle = Player->OnFinished.AddUObject(this, &UPsySequencer::HandleStimulusFinished);
	}

	LogEvent(TEXT("experiment_start"), FString::Printf(TEXT("%s seed=%d trials=%d"), *Experiment->Name, Session.Seed, Plan->Num()));
	AdvanceTo(0, true);
}

void UPsySequencer::BeginDestroy()
{
	UnbindPlayer();
	Super::BeginDestroy();
}

void UPsySequencer::UnbindPlayer()
{
	if (Player)
	{
		Player->OnStarted.Remove(StartedHandle);
		Player->OnFinished.Remove(FinishedHandle);
	}
	StartedHandle.Reset();
	FinishedHandle.Reset();
}

double UPsySequencer::GetSessionTimeMs() const
{
	return PsyRate::NowMs() - T0;
}

FString UPsySequencer::CurrentBlockId() const
{
	if (Plan && Plan->IsValidIndex(CurrentIndex) && Experiment)
	{
		return Experiment->Blocks[(*Plan)[CurrentIndex].BlockIndex].Id;
	}
	return FString();
}

void UPsySequencer::LogEvent(const FString& Event, const FString& Detail)
{
	if (Logger)
	{
		const bool bInTrial = State == EPsyState::Trial && Plan && Plan->IsValidIndex(CurrentIndex);
		Logger->LogEvent(GetSessionTimeMs(), CurrentBlockId(), bInTrial ? (*Plan)[CurrentIndex].TrialIndex : 0, Event, Detail);
	}
	UE_LOG(LogPsySequencer, Verbose, TEXT("%s %s"), *Event, *Detail);
}

void UPsySequencer::AdvanceTo(int32 Index, bool bIncludeIntro)
{
	CurrentIndex = Index;
	PendingMessages.Reset();
	if (bIncludeIntro && !Experiment->Presentation.IntroText.IsEmpty())
	{
		PendingMessages.Add({ EPsyMessageKind::Intro, Experiment->Presentation.IntroText });
	}
	if (!Plan->IsValidIndex(Index))
	{
		Finish();
		return;
	}
	const FPsyPlannedTrial& P = (*Plan)[Index];
	const FPsyBlockDef& Block = Experiment->Blocks[P.BlockIndex];
	if (P.bBlockStart && !Block.IntroText.IsEmpty())
	{
		PendingMessages.Add({ EPsyMessageKind::BlockIntro, Block.IntroText });
	}
	else if (P.bBlockStart && Index > 0 && !Experiment->Presentation.PauseText.IsEmpty())
	{
		// Always give a break between blocks.
		PendingMessages.Add({ EPsyMessageKind::Pause, Experiment->Presentation.PauseText });
	}
	if (P.bPauseBefore && !Experiment->Presentation.PauseText.IsEmpty())
	{
		PendingMessages.Add({ EPsyMessageKind::Pause, Experiment->Presentation.PauseText });
	}
	ShowNextOrStartTrial();
}

void UPsySequencer::ShowNextOrStartTrial()
{
	if (PendingMessages.Num() > 0)
	{
		const FPendingMessage Msg = PendingMessages[0];
		PendingMessages.RemoveAt(0);
		State = EPsyState::Message;
		MessageKind = Msg.Kind;
		MessageText = Msg.Text;
		LogEvent(TEXT("screen"), StaticEnum<EPsyMessageKind>()->GetNameStringByValue(static_cast<int64>(Msg.Kind)));
		OnStateChanged.Broadcast();
		return;
	}
	StartTrial();
}

void UPsySequencer::Continue()
{
	if (State != EPsyState::Message || MessageKind == EPsyMessageKind::End) { return; }
	LogEvent(TEXT("continue"));
	ShowNextOrStartTrial();
}

void UPsySequencer::StartTrial()
{
	const FPsyPlannedTrial& P = (*Plan)[CurrentIndex];
	const FPsyBlockDef& Block = Experiment->Blocks[P.BlockIndex];
	const FPsyTrialDef& Def = Block.Trials[P.TrialDefIndex];
	const FPsyScaleDef* Scale = Experiment->FindScale(Def.Scale);
	check(Scale); // guaranteed by config validation

	Trial = FPsyTrialRuntime();
	Trial.Planned = &P;
	Trial.Block = &Block;
	Trial.Def = &Def;
	Trial.Scale = Scale;
	Trial.Prompt = Def.Prompt.IsEmpty() ? Scale->Prompt : Def.Prompt;
	Trial.MaxPlays = Def.MaxPlays.Get(Experiment->Presentation.MaxPlays);
	Trial.bMustListen = Def.bMustListen.Get(Experiment->Presentation.bMustListen);

	const double Initial = Scale->Type == EPsyScaleType::Likert ? 0.0 : (Scale->bStartUndefined ? Scale->Min : (Scale->Min + Scale->Max) * 0.5);

	if (Scale->Type == EPsyScaleType::Mushra)
	{
		for (int32 Pos = 0; Pos < P.MushraOrder.Num(); ++Pos)
		{
			const FPsyMushraItemDef& MI = Def.MushraItems[P.MushraOrder[Pos]];
			FPsySlot Slot;
			Slot.Label = PsyRate::MushraLetter(Pos);
			Slot.StimulusId = MI.Stimulus;
			Trial.Slots.Add(Slot);

			FPsyItemState Item;
			Item.Id = Slot.Label;
			Item.Title = Slot.Label;
			Item.StimulusId = MI.Stimulus;
			Item.Role = MI.Role;
			Item.Position = FString::FromInt(Pos + 1);
			Item.Conditions = Def.Conditions;
			for (const auto& KV : MI.Conditions)
			{
				if (TPair<FString, FString>* Existing = Item.Conditions.FindByPredicate([&KV](const TPair<FString, FString>& E) { return E.Key == KV.Key; }))
				{
					Existing->Value = KV.Value;
				}
				else { Item.Conditions.Add(KV); }
			}
			Item.SlotIndex = Pos;
			Item.Value = Initial;
			Trial.Items.Add(Item);
		}
		if (!Def.OpenReference.IsEmpty())
		{
			FPsySlot Ref;
			Ref.Label = TEXT("Reference");
			Ref.StimulusId = Def.OpenReference;
			Ref.bIsReference = true;
			Trial.ReferenceSlot = Trial.Slots.Add(Ref);
		}
	}
	else
	{
		FPsySlot Slot;
		Slot.Label = TEXT("Play");
		Slot.StimulusId = Def.Stimulus;
		Trial.Slots.Add(Slot);

		auto MakeItem = [&](const FString& Id, const FString& Title, const FString& Left, const FString& Right)
		{
			FPsyItemState Item;
			Item.Id = Id;
			Item.Title = Title;
			Item.Left = Left;
			Item.Right = Right;
			Item.StimulusId = Def.Stimulus;
			Item.Conditions = Def.Conditions;
			Item.SlotIndex = 0;
			Item.Value = Initial;
			Trial.Items.Add(Item);
		};
		if (Scale->Type == EPsyScaleType::MultiAttribute)
		{
			for (const FPsyAttributeDef& A : Scale->Attributes) { MakeItem(A.Id, A.Title, A.Left, A.Right); }
		}
		else
		{
			const FString Left = Scale->Labels.Num() > 0 ? Scale->Labels[0] : FString();
			const FString Right = Scale->Labels.Num() > 1 ? Scale->Labels.Last() : FString();
			MakeItem(Scale->Id, FString(), Left, Right);
		}
	}

	State = EPsyState::Trial;
	MessageKind = EPsyMessageKind::None;
	Trial.TOn = GetSessionTimeMs();
	LogEvent(TEXT("trial_start"), FString::Printf(TEXT("%s rep=%d"), *Def.Id, P.Repetition));

	if (Player)
	{
		TArray<FPsyStimulusDef> Stims;
		for (const FPsySlot& S : Trial.Slots) { Stims.Add(Experiment->GetStimulus(S.StimulusId)); }
		Player->NotifyTrial(P.TrialIndex, Def.Id, Def.Conditions);
		Player->Prepare(Stims);
	}

	OnStateChanged.Broadcast();

	if (Experiment->Presentation.bAutoPlay && Scale->Type != EPsyScaleType::Mushra)
	{
		Play(0);
	}
}

bool UPsySequencer::CanPlay(int32 SlotIndex) const
{
	if (State != EPsyState::Trial || !Trial.Slots.IsValidIndex(SlotIndex)) { return false; }
	return Trial.MaxPlays < 0 || Trial.Slots[SlotIndex].NPlays < Trial.MaxPlays;
}

bool UPsySequencer::CanRate(int32 ItemIndex) const
{
	if (State != EPsyState::Trial || !Trial.Items.IsValidIndex(ItemIndex)) { return false; }
	if (IsUiHidden()) { return false; }
	return !Trial.bMustListen || Trial.Slots[Trial.Items[ItemIndex].SlotIndex].NPlays > 0;
}

bool UPsySequencer::IsUiHidden() const
{
	return State == EPsyState::Trial && Experiment && Experiment->Presentation.bHideUiDuringStimulus && Trial.PlayingSlot != INDEX_NONE;
}

bool UPsySequencer::Play(int32 SlotIndex)
{
	if (State != EPsyState::Trial || !Trial.Slots.IsValidIndex(SlotIndex)) { return false; }
	FPsySlot& Slot = Trial.Slots[SlotIndex];
	if (!CanPlay(SlotIndex))
	{
		LogEvent(TEXT("play_refused"), FString::Printf(TEXT("%s max_plays=%d"), *Slot.Label, Trial.MaxPlays));
		Trial.Status = TEXT("No more replays allowed.");
		OnTrialUpdated.Broadcast();
		return false;
	}
	if (Player && Player->IsPlaying()) { Player->Stop(); }

	Slot.NPlays++;
	Trial.TotalPlays++;
	Trial.PlayingSlot = SlotIndex;
	Trial.Status.Reset();
	LogEvent(TEXT("play"), FString::Printf(TEXT("%s %s"), *Slot.Label, *Slot.StimulusId));

	if (Player)
	{
		Player->Play(Experiment->GetStimulus(Slot.StimulusId));
	}
	else
	{
		HandleStimulusStarted(Slot.StimulusId);
	}
	OnTrialUpdated.Broadcast();
	return true;
}

void UPsySequencer::StopPlayback()
{
	if (State != EPsyState::Trial) { return; }
	if (Player && Player->IsPlaying())
	{
		LogEvent(TEXT("stop"));
		Player->Stop();
	}
	else if (!Player && Trial.PlayingSlot != INDEX_NONE)
	{
		HandleStimulusFinished(Trial.Slots[Trial.PlayingSlot].StimulusId, false);
	}
}

void UPsySequencer::HandleStimulusStarted(const FString& StimulusId)
{
	if (State != EPsyState::Trial) { return; }
	const double T = GetSessionTimeMs();
	if (Trial.TFirstStimOn < 0) { Trial.TFirstStimOn = T; }
	LogEvent(TEXT("stim_on"), StimulusId);
	OnTrialUpdated.Broadcast();
}

void UPsySequencer::HandleStimulusFinished(const FString& StimulusId, bool bCompleted)
{
	if (State != EPsyState::Trial) { return; }
	const double T = GetSessionTimeMs();
	if (Trial.Slots.IsValidIndex(Trial.PlayingSlot) && Trial.Slots[Trial.PlayingSlot].StimulusId == StimulusId)
	{
		if (bCompleted) { Trial.Slots[Trial.PlayingSlot].bHeardFully = true; }
		Trial.PlayingSlot = INDEX_NONE;
	}
	if (Trial.TFirstStimOff < 0) { Trial.TFirstStimOff = T; }
	LogEvent(TEXT("stim_off"), FString::Printf(TEXT("%s %s"), *StimulusId, bCompleted ? TEXT("completed") : TEXT("interrupted")));
	OnTrialUpdated.Broadcast();
}

double UPsySequencer::QuantizeValue(const FPsyScaleDef& Scale, double Value)
{
	if (Scale.Type == EPsyScaleType::Likert)
	{
		return FMath::Clamp(FMath::RoundToDouble(Value), 1.0, static_cast<double>(Scale.GetNumLikertPoints()));
	}
	double V = FMath::Clamp(Value, Scale.Min, Scale.Max);
	if (Scale.Step > 0)
	{
		V = Scale.Min + FMath::RoundToDouble((V - Scale.Min) / Scale.Step) * Scale.Step;
		V = FMath::Clamp(V, Scale.Min, Scale.Max);
	}
	return V;
}

void UPsySequencer::SetValue(int32 ItemIndex, double Value)
{
	if (!CanRate(ItemIndex)) { return; }
	FPsyItemState& Item = Trial.Items[ItemIndex];
	const double Q = QuantizeValue(*Trial.Scale, Value);
	if (Item.bTouched && Q == Item.Value) { return; }
	const bool bFirst = !Item.bTouched;
	Item.Value = Q;
	Item.bTouched = true;
	Trial.Status.Reset();
	if (bFirst || Experiment->Output.bLogSliderMoves)
	{
		LogEvent(bFirst ? TEXT("first_touch") : TEXT("value"), FString::Printf(TEXT("%s=%s"), *Item.Id, *PsyRate::FormatNumber(Q)));
	}
	OnTrialUpdated.Broadcast();
}

bool UPsySequencer::Submit()
{
	if (State != EPsyState::Trial) { return false; }

	if (Trial.bMustListen)
	{
		for (const FPsyItemState& Item : Trial.Items)
		{
			if (Trial.Slots[Item.SlotIndex].NPlays == 0)
			{
				Trial.Status = Trial.Slots.Num() > 1 ? TEXT("Please listen to all stimuli before rating.") : TEXT("Please listen to the stimulus first.");
				LogEvent(TEXT("submit_refused"), TEXT("not_listened"));
				OnTrialUpdated.Broadcast();
				return false;
			}
		}
	}
	if (Trial.Scale->bRequireAll)
	{
		for (const FPsyItemState& Item : Trial.Items)
		{
			if (!Item.bTouched)
			{
				Trial.Status = Trial.Items.Num() > 1 ? TEXT("Please rate all items.") : TEXT("Please give a rating.");
				LogEvent(TEXT("submit_refused"), FString::Printf(TEXT("untouched=%s"), *Item.Id));
				OnTrialUpdated.Broadcast();
				return false;
			}
		}
	}

	const double TResponse = GetSessionTimeMs();
	// Stopping playback after the response must not count as the stimulus offset for RT purposes.
	const double OffsetBeforeResponse = Trial.TFirstStimOff;
	if (Player && Player->IsPlaying()) { Player->Stop(); }
	Trial.TFirstStimOff = OffsetBeforeResponse;
	LogEvent(TEXT("submit"));
	RecordResponse(TResponse);
	if (Logger) { Logger->Flush(); }
	AdvanceTo(CurrentIndex + 1, false);
	return true;
}

void UPsySequencer::RecordResponse(double TResponse)
{
	if (!Logger) { return; }
	const FPsyPlannedTrial& P = *Trial.Planned;
	for (const FPsyItemState& Item : Trial.Items)
	{
		FPsyRatingRow Row;
		Row.Block = Trial.Block->Id;
		Row.bTraining = P.bTraining;
		Row.TrialIndex = P.TrialIndex;
		Row.IndexInBlock = P.IndexInBlock;
		Row.Repetition = P.Repetition;
		Row.TrialId = Trial.Def->Id;
		Row.Stimulus = Item.StimulusId;
		Row.Role = Item.Role;
		Row.Position = Item.Position;
		Row.Conditions = Item.Conditions;
		Row.Scale = Trial.Scale->Id;
		Row.ScaleType = LexToString(Trial.Scale->Type);
		Row.Item = Item.Id;
		if (Item.bTouched)
		{
			Row.Value = PsyRate::FormatNumber(Item.Value);
			if (Trial.Scale->Type == EPsyScaleType::Likert)
			{
				const int32 Idx = static_cast<int32>(Item.Value) - 1;
				if (Trial.Scale->Labels.IsValidIndex(Idx)) { Row.ValueLabel = Trial.Scale->Labels[Idx]; }
			}
		}
		Row.TTrialOn = Trial.TOn;
		Row.TStimOn = Trial.TFirstStimOn;
		Row.TStimOff = Trial.TFirstStimOff;
		Row.TResponse = TResponse;
		Row.RtMs = Trial.TFirstStimOn >= 0 ? TResponse - Trial.TFirstStimOn : -1;
		Row.RtOffsetMs = Trial.TFirstStimOff >= 0 ? TResponse - Trial.TFirstStimOff : -1;
		Row.NPlays = Trial.Slots[Item.SlotIndex].NPlays;
		Row.NPlaysTotal = Trial.TotalPlays;
		Logger->LogRating(Row);
	}
}

void UPsySequencer::SkipTrial()
{
	if (State == EPsyState::Message) { Continue(); return; }
	if (State != EPsyState::Trial) { return; }
	if (Player && Player->IsPlaying()) { Player->Stop(); }
	LogEvent(TEXT("trial_skipped"), Trial.Def ? Trial.Def->Id : FString());
	if (Logger) { Logger->Flush(); }
	AdvanceTo(CurrentIndex + 1, false);
}

void UPsySequencer::Abort(const FString& Reason)
{
	if (State == EPsyState::Finished || State == EPsyState::Aborted) { return; }
	if (Player && Player->IsPlaying()) { Player->Stop(); }
	LogEvent(TEXT("experiment_aborted"), Reason);
	State = EPsyState::Aborted;
	MessageKind = EPsyMessageKind::End;
	MessageText = TEXT("The experiment was stopped by the operator.");
	if (Logger) { Logger->Flush(); }
	UnbindPlayer();
	OnStateChanged.Broadcast();
	OnFinished.Broadcast(false);
}

void UPsySequencer::Finish()
{
	State = EPsyState::Finished;
	MessageKind = EPsyMessageKind::End;
	MessageText = Experiment->Presentation.EndText;
	CurrentIndex = Plan->Num();
	LogEvent(TEXT("experiment_end"));
	if (Logger) { Logger->Flush(); }
	UnbindPlayer();
	OnStateChanged.Broadcast();
	OnFinished.Broadcast(true);
}

FString UPsySequencer::DescribeForOperator() const
{
	switch (State)
	{
	case EPsyState::Idle: return TEXT("Idle");
	case EPsyState::Finished: return TEXT("Finished");
	case EPsyState::Aborted: return TEXT("Aborted");
	case EPsyState::Message:
		return FString::Printf(TEXT("Screen: %s  (next trial %d/%d)"), *StaticEnum<EPsyMessageKind>()->GetNameStringByValue(static_cast<int64>(MessageKind)),
			CurrentIndex + 1, GetNumTrials());
	case EPsyState::Trial:
	{
		int32 Touched = 0;
		for (const FPsyItemState& I : Trial.Items) { Touched += I.bTouched ? 1 : 0; }
		return FString::Printf(TEXT("Trial %d/%d  block=%s%s  id=%s  plays=%d  rated=%d/%d%s"), CurrentIndex + 1, GetNumTrials(), *Trial.Block->Id,
			Trial.Planned->bTraining ? TEXT(" (training)") : TEXT(""), *Trial.Def->Id, Trial.TotalPlays, Touched, Trial.Items.Num(),
			Trial.PlayingSlot != INDEX_NONE ? TEXT("  [playing]") : TEXT(""));
	}
	}
	return FString();
}
