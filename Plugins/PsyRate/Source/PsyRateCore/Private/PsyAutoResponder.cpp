#include "PsyAutoResponder.h"
#include "PsySequencer.h"

void UPsyAutoResponder::Attach(UPsySequencer* InSequencer, int32 Seed)
{
	Detach();
	Sequencer = InSequencer;
	Rng.Initialize(Seed);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UPsyAutoResponder::Step), StepInterval);
}

void UPsyAutoResponder::Detach()
{
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
}

void UPsyAutoResponder::BeginDestroy()
{
	Detach();
	Super::BeginDestroy();
}

bool UPsyAutoResponder::Step(float)
{
	if (!Sequencer) { return false; }
	switch (Sequencer->GetState())
	{
	case EPsyState::Idle:
		return true;
	case EPsyState::Message:
		if (Sequencer->GetMessageKind() != EPsyMessageKind::End) { Sequencer->Continue(); }
		return true;
	case EPsyState::Finished:
	case EPsyState::Aborted:
		TickHandle.Reset();
		return false;
	case EPsyState::Trial:
		break;
	}

	const FPsyTrialRuntime& T = Sequencer->GetTrial();
	if (Sequencer->GetCurrentTrialNumber() != LastTrialNumber)
	{
		LastTrialNumber = Sequencer->GetCurrentTrialNumber();
		NextSlotToPlay = 0;
		FailedSubmits = 0;
	}
	if (T.PlayingSlot != INDEX_NONE) { return true; } // wait until the current stimulus ends

	// Listen to every slot once, in order (reference first for MUSHRA, like a typical listener).
	TArray<int32> SlotOrder;
	if (T.ReferenceSlot != INDEX_NONE) { SlotOrder.Add(T.ReferenceSlot); }
	for (int32 s = 0; s < T.Slots.Num(); ++s) { if (s != T.ReferenceSlot) { SlotOrder.Add(s); } }
	while (NextSlotToPlay < SlotOrder.Num())
	{
		const int32 Slot = SlotOrder[NextSlotToPlay++];
		if (T.Slots[Slot].NPlays == 0 && Sequencer->CanPlay(Slot))
		{
			Sequencer->Play(Slot);
			return true;
		}
	}

	const FPsyScaleDef& Scale = *T.Scale;
	for (int32 i = 0; i < T.Items.Num(); ++i)
	{
		double V;
		if (Scale.Type == EPsyScaleType::Likert)
		{
			V = Rng.RandRange(1, Scale.GetNumLikertPoints());
		}
		else if (T.Items[i].Role == TEXT("reference"))
		{
			V = Scale.Min + (Scale.Max - Scale.Min) * Rng.FRandRange(0.92, 1.0);
		}
		else if (T.Items[i].Role == TEXT("anchor"))
		{
			V = Scale.Min + (Scale.Max - Scale.Min) * Rng.FRandRange(0.05, 0.3);
		}
		else
		{
			V = Rng.FRandRange(Scale.Min, Scale.Max);
		}
		Sequencer->SetValue(i, V);
	}
	if (!Sequencer->Submit() && ++FailedSubmits > 3)
	{
		Sequencer->Abort(TEXT("auto_responder_stuck: ") + T.Status);
	}
	return true;
}
