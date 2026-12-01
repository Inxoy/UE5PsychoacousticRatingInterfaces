#pragma once

#include "PsyTypes.h"
#include "Math/RandomStream.h"

/** Seeded, reproducible construction of the presentation order. Pure logic, unit tested. */
class PSYRATECORE_API FPsyTrialPlanner
{
public:
	/** Resolves the seed spec of the config ("participant", "participant_session", integer). */
	static int32 ResolveSeed(const FString& SeedSpec, const FString& Participant, int32 Session);

	/** Builds the full trial list (blocks, repetitions, shuffling, MUSHRA letter mapping, pause flags). */
	static TArray<FPsyPlannedTrial> Plan(const FPsyExperimentDef& Def, int32 Seed);

	/** In-place Fisher-Yates shuffle driven by a FRandomStream (deterministic across platforms). */
	template <typename T>
	static void Shuffle(TArray<T>& Items, FRandomStream& Rng)
	{
		for (int32 i = Items.Num() - 1; i > 0; --i)
		{
			const int32 j = Rng.RandRange(0, i);
			if (i != j) { Items.Swap(i, j); }
		}
	}
};
