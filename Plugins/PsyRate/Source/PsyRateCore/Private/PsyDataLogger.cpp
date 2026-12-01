#include "PsyDataLogger.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	FString Ms(double V) { return V < 0 ? FString() : FString::Printf(TEXT("%.3f"), V); }

	FString JoinCsv(const TArray<FString>& Fields)
	{
		FString Line;
		for (int32 i = 0; i < Fields.Num(); ++i)
		{
			if (i > 0) { Line += TEXT(","); }
			Line += PsyRate::CsvEscape(Fields[i]);
		}
		return Line + TEXT("\n");
	}
}

const TArray<FString>& FPsyDataLogger::RatingBaseColumnsBefore()
{
	static const TArray<FString> Cols = { TEXT("participant"), TEXT("session"), TEXT("block"), TEXT("training"), TEXT("trial_index"),
		TEXT("index_in_block"), TEXT("repetition"), TEXT("trial_id"), TEXT("stimulus"), TEXT("role"), TEXT("position") };
	return Cols;
}

const TArray<FString>& FPsyDataLogger::RatingBaseColumnsAfter()
{
	static const TArray<FString> Cols = { TEXT("scale"), TEXT("scale_type"), TEXT("item"), TEXT("value"), TEXT("value_label"), TEXT("rt_ms"),
		TEXT("rt_offset_ms"), TEXT("n_plays"), TEXT("n_plays_total"), TEXT("t_trial_on"), TEXT("t_stim_on"), TEXT("t_stim_off"), TEXT("t_response") };
	return Cols;
}

bool FPsyDataLogger::Open(const FString& Directory, const FString& BaseName, const FString& InParticipant, int32 InSession,
	const TArray<FString>& InConditionKeys, bool bInWithPose, FString& OutError)
{
	if (!IFileManager::Get().MakeDirectory(*Directory, true))
	{
		OutError = FString::Printf(TEXT("could not create output directory \"%s\""), *Directory);
		return false;
	}
	BasePath = FPaths::Combine(Directory, BaseName);
	Participant = InParticipant;
	Session = InSession;
	ConditionKeys = InConditionKeys;
	bWithPose = bInWithPose;

	TArray<FString> Header = RatingBaseColumnsBefore();
	for (const FString& K : ConditionKeys) { Header.Add(TEXT("condition_") + K); }
	Header.Append(RatingBaseColumnsAfter());

	if (!FFileHelper::SaveStringToFile(JoinCsv(Header), *GetRatingsPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("could not write \"%s\""), *GetRatingsPath());
		return false;
	}
	FFileHelper::SaveStringToFile(JoinCsv({ TEXT("participant"), TEXT("session"), TEXT("t_ms"), TEXT("block"), TEXT("trial_index"), TEXT("event"), TEXT("detail") }),
		*GetEventsPath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	if (bWithPose)
	{
		FFileHelper::SaveStringToFile(JoinCsv({ TEXT("participant"), TEXT("session"), TEXT("t_ms"), TEXT("trial_index"), TEXT("device"),
			TEXT("x_cm"), TEXT("y_cm"), TEXT("z_cm"), TEXT("qw"), TEXT("qx"), TEXT("qy"), TEXT("qz"), TEXT("yaw"), TEXT("pitch"), TEXT("roll") }),
			*GetPosePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}
	bOpen = true;
	return true;
}

void FPsyDataLogger::LogEvent(double TMs, const FString& Block, int32 TrialIndex, const FString& Event, const FString& Detail)
{
	if (!bOpen) { return; }
	EventsBuffer += JoinCsv({ Participant, FString::FromInt(Session), Ms(TMs), Block, TrialIndex > 0 ? FString::FromInt(TrialIndex) : FString(), Event, Detail });
}

void FPsyDataLogger::LogRating(const FPsyRatingRow& Row)
{
	if (!bOpen) { return; }
	TArray<FString> F = { Participant, FString::FromInt(Session), Row.Block, Row.bTraining ? TEXT("1") : TEXT("0"), FString::FromInt(Row.TrialIndex),
		FString::FromInt(Row.IndexInBlock), FString::FromInt(Row.Repetition), Row.TrialId, Row.Stimulus, Row.Role, Row.Position };
	for (const FString& K : ConditionKeys)
	{
		const TPair<FString, FString>* Found = Row.Conditions.FindByPredicate([&K](const TPair<FString, FString>& P) { return P.Key == K; });
		F.Add(Found ? Found->Value : FString());
	}
	F.Append({ Row.Scale, Row.ScaleType, Row.Item, Row.Value, Row.ValueLabel, Ms(Row.RtMs), Ms(Row.RtOffsetMs), FString::FromInt(Row.NPlays),
		FString::FromInt(Row.NPlaysTotal), Ms(Row.TTrialOn), Ms(Row.TStimOn), Ms(Row.TStimOff), Ms(Row.TResponse) });
	RatingsBuffer += JoinCsv(F);
}

void FPsyDataLogger::LogPose(double TMs, int32 TrialIndex, const FPsyPoseSample& S)
{
	if (!bOpen || !bWithPose) { return; }
	const FRotator R = S.Rotation.Rotator();
	PoseBuffer += FString::Printf(TEXT("%s,%d,%.3f,%s,%s,%.3f,%.3f,%.3f,%.6f,%.6f,%.6f,%.6f,%.3f,%.3f,%.3f\n"),
		*PsyRate::CsvEscape(Participant), Session, TMs, TrialIndex > 0 ? *FString::FromInt(TrialIndex) : TEXT(""), *S.Device,
		S.Position.X, S.Position.Y, S.Position.Z, S.Rotation.W, S.Rotation.X, S.Rotation.Y, S.Rotation.Z, R.Yaw, R.Pitch, R.Roll);
	if (PoseBuffer.Len() > 256 * 1024) { AppendTo(GetPosePath(), PoseBuffer); }
}

void FPsyDataLogger::WriteSessionJson(const TSharedRef<FJsonObject>& Json)
{
	if (!bOpen) { return; }
	FString Out;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Json, Writer);
	// Write to a temp file first and move, so the JSON is never half-written.
	const FString Tmp = GetSessionPath() + TEXT(".tmp");
	if (FFileHelper::SaveStringToFile(Out, *Tmp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		IFileManager::Get().Move(*GetSessionPath(), *Tmp, true, true);
	}
}

void FPsyDataLogger::Flush()
{
	if (!bOpen) { return; }
	AppendTo(GetRatingsPath(), RatingsBuffer);
	AppendTo(GetEventsPath(), EventsBuffer);
	if (bWithPose) { AppendTo(GetPosePath(), PoseBuffer); }
}

void FPsyDataLogger::AppendTo(const FString& Path, FString& Buffer)
{
	if (Buffer.IsEmpty()) { return; }
	FFileHelper::SaveStringToFile(Buffer, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	Buffer.Reset();
}
