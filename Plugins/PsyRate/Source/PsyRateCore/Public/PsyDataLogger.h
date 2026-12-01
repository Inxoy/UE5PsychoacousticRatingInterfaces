#pragma once

#include "PsyTypes.h"

class FJsonObject;

/** One row of the long-format ratings CSV (one row per rated item). Column names are a contract with analysis/. */
struct FPsyRatingRow
{
	FString Block;
	bool bTraining = false;
	int32 TrialIndex = 0;
	int32 IndexInBlock = 0;
	int32 Repetition = 0;
	FString TrialId;
	FString Stimulus;
	FString Role;
	FString Position;
	FPsyKeyValues Conditions;
	FString Scale;
	FString ScaleType;
	FString Item;
	/** Empty string = no response (NA). */
	FString Value;
	FString ValueLabel;
	double RtMs = -1;
	double RtOffsetMs = -1;
	int32 NPlays = 0;
	int32 NPlaysTotal = 0;
	double TTrialOn = -1;
	double TStimOn = -1;
	double TStimOff = -1;
	double TResponse = -1;
};

struct FPsyPoseSample
{
	FString Device;
	FVector Position = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
};

/**
 * Writes <base>_ratings.csv, <base>_events.csv, <base>_pose.csv and <base>_session.json.
 * Rows are buffered and appended to disk on Flush() (called after every trial), so a crash loses at most one trial.
 */
class PSYRATECORE_API FPsyDataLogger
{
public:
	static const TArray<FString>& RatingBaseColumnsBefore();
	static const TArray<FString>& RatingBaseColumnsAfter();

	bool Open(const FString& Directory, const FString& BaseName, const FString& Participant, int32 Session,
		const TArray<FString>& ConditionKeys, bool bWithPose, FString& OutError);
	bool IsOpen() const { return bOpen; }

	/** Timestamps are milliseconds since session start. */
	void LogEvent(double TMs, const FString& Block, int32 TrialIndex, const FString& Event, const FString& Detail = FString());
	void LogRating(const FPsyRatingRow& Row);
	void LogPose(double TMs, int32 TrialIndex, const FPsyPoseSample& Sample);
	void WriteSessionJson(const TSharedRef<FJsonObject>& Json);
	void Flush();

	const FString& GetBasePath() const { return BasePath; }
	FString GetRatingsPath() const { return BasePath + TEXT("_ratings.csv"); }
	FString GetEventsPath() const { return BasePath + TEXT("_events.csv"); }
	FString GetPosePath() const { return BasePath + TEXT("_pose.csv"); }
	FString GetSessionPath() const { return BasePath + TEXT("_session.json"); }

private:
	void AppendTo(const FString& Path, FString& Buffer);

	bool bOpen = false;
	bool bWithPose = false;
	FString BasePath;
	FString Participant;
	int32 Session = 1;
	TArray<FString> ConditionKeys;
	FString RatingsBuffer;
	FString EventsBuffer;
	FString PoseBuffer;
};
