#include "PsyTypes.h"
#include "HAL/PlatformTime.h"

const TCHAR* LexToString(EPsyScaleType Type)
{
	switch (Type)
	{
	case EPsyScaleType::Slider: return TEXT("slider");
	case EPsyScaleType::Likert: return TEXT("likert");
	case EPsyScaleType::MultiAttribute: return TEXT("multiAttribute");
	case EPsyScaleType::Mushra: return TEXT("mushra");
	}
	return TEXT("unknown");
}

bool LexTryParseScaleType(const FString& In, EPsyScaleType& Out)
{
	if (In.Equals(TEXT("slider"), ESearchCase::IgnoreCase) || In.Equals(TEXT("vas"), ESearchCase::IgnoreCase)) { Out = EPsyScaleType::Slider; return true; }
	if (In.Equals(TEXT("likert"), ESearchCase::IgnoreCase) || In.Equals(TEXT("categorical"), ESearchCase::IgnoreCase)) { Out = EPsyScaleType::Likert; return true; }
	if (In.Equals(TEXT("multiAttribute"), ESearchCase::IgnoreCase) || In.Equals(TEXT("semanticDifferential"), ESearchCase::IgnoreCase)) { Out = EPsyScaleType::MultiAttribute; return true; }
	if (In.Equals(TEXT("mushra"), ESearchCase::IgnoreCase)) { Out = EPsyScaleType::Mushra; return true; }
	return false;
}

FPsyStimulusDef FPsyExperimentDef::GetStimulus(const FString& Id) const
{
	if (const FPsyStimulusDef* Found = Stimuli.Find(Id))
	{
		FPsyStimulusDef Copy = *Found;
		if (Copy.Duration <= 0.0) { Copy.Duration = Audio.DefaultDuration; }
		return Copy;
	}
	FPsyStimulusDef Def;
	Def.Id = Id;
	Def.Duration = Audio.DefaultDuration;
	return Def;
}

namespace PsyRate
{
	double NowMs()
	{
		return FPlatformTime::Seconds() * 1000.0;
	}

	FString MushraLetter(int32 Position)
	{
		FString Out;
		int32 N = Position;
		do
		{
			Out.InsertAt(0, TCHAR('A' + (N % 26)));
			N = N / 26 - 1;
		} while (N >= 0);
		return Out;
	}

	FString CsvEscape(const FString& In)
	{
		if (In.Contains(TEXT(",")) || In.Contains(TEXT("\"")) || In.Contains(TEXT("\n")) || In.Contains(TEXT("\r")))
		{
			return TEXT("\"") + In.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"");
		}
		return In;
	}

	FString FormatNumber(double Value)
	{
		if (FMath::IsNearlyEqual(Value, FMath::RoundToDouble(Value)) && FMath::Abs(Value) < 1e15)
		{
			return FString::Printf(TEXT("%lld"), static_cast<int64>(FMath::RoundToDouble(Value)));
		}
		FString S = FString::Printf(TEXT("%.4f"), Value);
		while (S.EndsWith(TEXT("0"))) { S.LeftChopInline(1); }
		if (S.EndsWith(TEXT("."))) { S.LeftChopInline(1); }
		return S;
	}
}
