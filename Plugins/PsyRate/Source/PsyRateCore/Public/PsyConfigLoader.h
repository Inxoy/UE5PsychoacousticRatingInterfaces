#pragma once

#include "PsyTypes.h"

/** Result of loading/validating an experiment config. Errors are fatal, warnings are not. */
struct FPsyConfigResult
{
	TArray<FString> Errors;
	TArray<FString> Warnings;
	bool IsValid() const { return Errors.Num() == 0; }
	FString ToString() const;
};

/** Parses an experiment JSON file into FPsyExperimentDef and validates it with readable messages. */
class PSYRATECORE_API FPsyConfigLoader
{
public:
	static FPsyConfigResult LoadFromFile(const FString& Path, FPsyExperimentDef& Out);
	static FPsyConfigResult LoadFromString(const FString& Json, FPsyExperimentDef& Out);
	static void Validate(const FPsyExperimentDef& Def, FPsyConfigResult& Result);
};
