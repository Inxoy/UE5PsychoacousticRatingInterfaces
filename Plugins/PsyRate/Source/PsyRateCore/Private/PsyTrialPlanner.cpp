#include "PsyTrialPlanner.h"
#include "Misc/Crc.h"

int32 FPsyTrialPlanner::ResolveSeed(const FString& SeedSpec, const FString& Participant, int32 Session)
{
	if (SeedSpec.IsNumeric())
	{
		return FCString::Atoi(*SeedSpec);
	}
	FString Key = Participant.ToUpper();
	if (SeedSpec == TEXT("participant_session"))
	{
		Key += FString::Printf(TEXT("_S%d"), Session);
	}
	// StrCrc32 works on the string's characters and is stable across platforms and runs.
	return static_cast<int32>(FCrc::StrCrc32(*Key) & 0x7fffffff);
}

TArray<FPsyPlannedTrial> FPsyTrialPlanner::Plan(const FPsyExperimentDef& Def, int32 Seed)
{
	FRandomStream Rng(Seed);
	TArray<FPsyPlannedTrial> Out;

	// Block order: training blocks keep their position, the remaining blocks are optionally shuffled among themselves.
	TArray<int32> BlockOrder;
	for (int32 b = 0; b < Def.Blocks.Num(); ++b) { BlockOrder.Add(b); }
	if (Def.Presentation.bShuffleBlocks)
	{
		TArray<int32> Movable;
		for (int32 b : BlockOrder) { if (!Def.Blocks[b].bTraining) { Movable.Add(b); } }
		Shuffle(Movable, Rng);
		int32 m = 0;
		for (int32& b : BlockOrder) { if (!Def.Blocks[b].bTraining) { b = Movable[m++]; } }
	}

	int32 GlobalIndex = 0;
	for (int32 BlockIndex : BlockOrder)
	{
		const FPsyBlockDef& Block = Def.Blocks[BlockIndex];

		TArray<TPair<int32, int32>> Items; // (trial def index, repetition)
		for (int32 Rep = 1; Rep <= Block.Repetitions; ++Rep)
		{
			for (int32 t = 0; t < Block.Trials.Num(); ++t) { Items.Emplace(t, Rep); }
		}
		if (Block.bRandomize) { Shuffle(Items, Rng); }

		const int32 PauseEvery = Block.PauseEvery > 0 ? Block.PauseEvery : Def.Presentation.PauseEvery;
		for (int32 i = 0; i < Items.Num(); ++i)
		{
			FPsyPlannedTrial P;
			P.TrialIndex = ++GlobalIndex;
			P.BlockIndex = BlockIndex;
			P.IndexInBlock = i + 1;
			P.NumInBlock = Items.Num();
			P.TrialDefIndex = Items[i].Key;
			P.Repetition = Items[i].Value;
			P.bTraining = Block.bTraining;
			P.bBlockStart = (i == 0);
			P.bPauseBefore = PauseEvery > 0 && i > 0 && (i % PauseEvery) == 0;

			const FPsyTrialDef& TrialDef = Block.Trials[P.TrialDefIndex];
			if (TrialDef.MushraItems.Num() > 0)
			{
				for (int32 k = 0; k < TrialDef.MushraItems.Num(); ++k) { P.MushraOrder.Add(k); }
				Shuffle(P.MushraOrder, Rng);
			}
			Out.Add(MoveTemp(P));
		}
	}
	return Out;
}
