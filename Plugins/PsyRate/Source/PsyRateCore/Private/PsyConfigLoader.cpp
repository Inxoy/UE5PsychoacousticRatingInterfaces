#include "PsyConfigLoader.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FString FPsyConfigResult::ToString() const
{
	FString Out;
	for (const FString& E : Errors) { Out += TEXT("ERROR: ") + E + TEXT("\n"); }
	for (const FString& W : Warnings) { Out += TEXT("WARNING: ") + W + TEXT("\n"); }
	return Out;
}

namespace
{
	/** Small helper that reads typed fields and records readable errors with a JSON path. */
	struct FReader
	{
		FPsyConfigResult& Result;

		void Error(const FString& Path, const FString& Msg) { Result.Errors.Add(FString::Printf(TEXT("%s: %s"), *Path, *Msg)); }
		void Warn(const FString& Path, const FString& Msg) { Result.Warnings.Add(FString::Printf(TEXT("%s: %s"), *Path, *Msg)); }

		void CheckKnownKeys(const TSharedPtr<FJsonObject>& Obj, const FString& Path, std::initializer_list<const TCHAR*> Known)
		{
			for (const auto& Pair : Obj->Values)
			{
				bool bKnown = false;
				for (const TCHAR* K : Known) { if (FString(Pair.Key) == K) { bKnown = true; break; } }
				if (!bKnown) { Warn(Path, FString::Printf(TEXT("unknown key \"%s\" is ignored"), *FString(Pair.Key))); }
			}
		}

		static FString ValueToString(const TSharedPtr<FJsonValue>& V)
		{
			if (!V.IsValid()) { return FString(); }
			switch (V->Type)
			{
			case EJson::String: return V->AsString();
			case EJson::Number: return PsyRate::FormatNumber(V->AsNumber());
			case EJson::Boolean: return V->AsBool() ? TEXT("true") : TEXT("false");
			default: return FString();
			}
		}

		bool String(const TSharedPtr<FJsonObject>& Obj, const FString& Path, const TCHAR* Key, FString& Out, bool bRequired = false)
		{
			const TSharedPtr<FJsonValue> V = Obj->TryGetField(Key);
			if (!V.IsValid() || V->IsNull())
			{
				if (bRequired) { Error(Path, FString::Printf(TEXT("missing required field \"%s\""), Key)); }
				return false;
			}
			if (V->Type != EJson::String && V->Type != EJson::Number)
			{
				Error(Path + TEXT(".") + Key, TEXT("expected a string"));
				return false;
			}
			Out = ValueToString(V);
			return true;
		}

		bool Number(const TSharedPtr<FJsonObject>& Obj, const FString& Path, const TCHAR* Key, double& Out)
		{
			const TSharedPtr<FJsonValue> V = Obj->TryGetField(Key);
			if (!V.IsValid() || V->IsNull()) { return false; }
			if (V->Type != EJson::Number) { Error(Path + TEXT(".") + Key, TEXT("expected a number")); return false; }
			Out = V->AsNumber();
			return true;
		}

		bool Int(const TSharedPtr<FJsonObject>& Obj, const FString& Path, const TCHAR* Key, int32& Out)
		{
			double D = 0;
			if (!Number(Obj, Path, Key, D)) { return false; }
			if (!FMath::IsNearlyEqual(D, FMath::RoundToDouble(D))) { Error(Path + TEXT(".") + Key, TEXT("expected an integer")); return false; }
			Out = static_cast<int32>(D);
			return true;
		}

		bool Bool(const TSharedPtr<FJsonObject>& Obj, const FString& Path, const TCHAR* Key, bool& Out)
		{
			const TSharedPtr<FJsonValue> V = Obj->TryGetField(Key);
			if (!V.IsValid() || V->IsNull()) { return false; }
			if (V->Type != EJson::Boolean) { Error(Path + TEXT(".") + Key, TEXT("expected true or false")); return false; }
			Out = V->AsBool();
			return true;
		}

		TSharedPtr<FJsonObject> Object(const TSharedPtr<FJsonObject>& Obj, const FString& Path, const TCHAR* Key, bool bRequired = false)
		{
			const TSharedPtr<FJsonValue> V = Obj->TryGetField(Key);
			if (!V.IsValid() || V->IsNull())
			{
				if (bRequired) { Error(Path, FString::Printf(TEXT("missing required object \"%s\""), Key)); }
				return nullptr;
			}
			if (V->Type != EJson::Object) { Error(Path + TEXT(".") + Key, TEXT("expected an object { ... }")); return nullptr; }
			return V->AsObject();
		}

		const TArray<TSharedPtr<FJsonValue>>* Array(const TSharedPtr<FJsonObject>& Obj, const FString& Path, const TCHAR* Key, bool bRequired = false)
		{
			const TSharedPtr<FJsonValue> V = Obj->TryGetField(Key);
			if (!V.IsValid() || V->IsNull())
			{
				if (bRequired) { Error(Path, FString::Printf(TEXT("missing required array \"%s\""), Key)); }
				return nullptr;
			}
			if (V->Type != EJson::Array) { Error(Path + TEXT(".") + Key, TEXT("expected an array [ ... ]")); return nullptr; }
			return &V->AsArray();
		}

		void StringArray(const TSharedPtr<FJsonObject>& Obj, const FString& Path, const TCHAR* Key, TArray<FString>& Out)
		{
			if (const TArray<TSharedPtr<FJsonValue>>* Arr = Array(Obj, Path, Key))
			{
				Out.Reset();
				for (const TSharedPtr<FJsonValue>& V : *Arr) { Out.Add(ValueToString(V)); }
			}
		}

		void Conditions(const TSharedPtr<FJsonObject>& Obj, const FString& Path, FPsyKeyValues& Out)
		{
			if (TSharedPtr<FJsonObject> C = Object(Obj, Path, TEXT("conditions")))
			{
				for (const auto& Pair : C->Values)
				{
					if (Pair.Value->Type == EJson::Object || Pair.Value->Type == EJson::Array)
					{
						Error(Path + TEXT(".conditions.") + FString(Pair.Key), TEXT("condition values must be strings, numbers or booleans"));
						continue;
					}
					Out.Emplace(FString(Pair.Key), ValueToString(Pair.Value));
				}
			}
		}
	};

	void ParseScale(FReader& R, const FString& Id, const TSharedPtr<FJsonObject>& Obj, FPsyScaleDef& S)
	{
		const FString Path = TEXT("scales.") + Id;
		R.CheckKnownKeys(Obj, Path, { TEXT("type"), TEXT("prompt"), TEXT("min"), TEXT("max"), TEXT("step"), TEXT("labels"), TEXT("points"),
			TEXT("showValue"), TEXT("startUndefined"), TEXT("requireAll"), TEXT("attributes") });
		S.Id = Id;
		FString Type;
		if (R.String(Obj, Path, TEXT("type"), Type, true) && !LexTryParseScaleType(Type, S.Type))
		{
			R.Error(Path + TEXT(".type"), FString::Printf(TEXT("unknown scale type \"%s\" (use slider, likert, multiAttribute or mushra)"), *Type));
		}
		if (S.Type == EPsyScaleType::Mushra) { S.Labels = { TEXT("Bad"), TEXT("Poor"), TEXT("Fair"), TEXT("Good"), TEXT("Excellent") }; }
		R.String(Obj, Path, TEXT("prompt"), S.Prompt);
		R.Number(Obj, Path, TEXT("min"), S.Min);
		R.Number(Obj, Path, TEXT("max"), S.Max);
		R.Number(Obj, Path, TEXT("step"), S.Step);
		R.StringArray(Obj, Path, TEXT("labels"), S.Labels);
		R.Int(Obj, Path, TEXT("points"), S.Points);
		R.Bool(Obj, Path, TEXT("showValue"), S.bShowValue);
		R.Bool(Obj, Path, TEXT("startUndefined"), S.bStartUndefined);
		R.Bool(Obj, Path, TEXT("requireAll"), S.bRequireAll);
		if (const TArray<TSharedPtr<FJsonValue>>* Attrs = R.Array(Obj, Path, TEXT("attributes")))
		{
			for (int32 i = 0; i < Attrs->Num(); ++i)
			{
				const FString APath = FString::Printf(TEXT("%s.attributes[%d]"), *Path, i);
				const TSharedPtr<FJsonObject>* AObj = nullptr;
				if (!(*Attrs)[i]->TryGetObject(AObj)) { R.Error(APath, TEXT("expected an object { \"id\": ..., \"left\": ..., \"right\": ... }")); continue; }
				FPsyAttributeDef A;
				R.String(*AObj, APath, TEXT("id"), A.Id, true);
				R.String(*AObj, APath, TEXT("title"), A.Title);
				R.String(*AObj, APath, TEXT("left"), A.Left);
				R.String(*AObj, APath, TEXT("right"), A.Right);
				S.Attributes.Add(MoveTemp(A));
			}
		}
	}

	void ParseTrial(FReader& R, const FString& Path, const TSharedPtr<FJsonObject>& Obj, FPsyTrialDef& T)
	{
		R.CheckKnownKeys(Obj, Path, { TEXT("id"), TEXT("stimulus"), TEXT("scale"), TEXT("prompt"), TEXT("conditions"), TEXT("stimuli"),
			TEXT("reference"), TEXT("maxPlays"), TEXT("mustListen") });
		R.String(Obj, Path, TEXT("id"), T.Id);
		R.String(Obj, Path, TEXT("stimulus"), T.Stimulus);
		R.String(Obj, Path, TEXT("scale"), T.Scale, true);
		R.String(Obj, Path, TEXT("prompt"), T.Prompt);
		R.String(Obj, Path, TEXT("reference"), T.OpenReference);
		R.Conditions(Obj, Path, T.Conditions);
		int32 MaxPlays = 0;
		if (R.Int(Obj, Path, TEXT("maxPlays"), MaxPlays)) { T.MaxPlays = MaxPlays; }
		bool bMust = true;
		if (R.Bool(Obj, Path, TEXT("mustListen"), bMust)) { T.bMustListen = bMust; }
		if (const TArray<TSharedPtr<FJsonValue>>* Items = R.Array(Obj, Path, TEXT("stimuli")))
		{
			for (int32 i = 0; i < Items->Num(); ++i)
			{
				const FString IPath = FString::Printf(TEXT("%s.stimuli[%d]"), *Path, i);
				FPsyMushraItemDef Item;
				const TSharedPtr<FJsonObject>* IObj = nullptr;
				if ((*Items)[i]->Type == EJson::String)
				{
					Item.Stimulus = (*Items)[i]->AsString();
				}
				else if ((*Items)[i]->TryGetObject(IObj))
				{
					R.CheckKnownKeys(*IObj, IPath, { TEXT("stimulus"), TEXT("role"), TEXT("conditions") });
					R.String(*IObj, IPath, TEXT("stimulus"), Item.Stimulus, true);
					R.String(*IObj, IPath, TEXT("role"), Item.Role);
					R.Conditions(*IObj, IPath, Item.Conditions);
				}
				else
				{
					R.Error(IPath, TEXT("expected a stimulus id or { \"stimulus\": ..., \"role\": ... }"));
					continue;
				}
				T.MushraItems.Add(MoveTemp(Item));
			}
		}
	}

	void AddConditionKeys(TArray<FString>& Keys, const FPsyKeyValues& KV)
	{
		for (const auto& Pair : KV) { Keys.AddUnique(FString(Pair.Key)); }
	}
}

FPsyConfigResult FPsyConfigLoader::LoadFromFile(const FString& Path, FPsyExperimentDef& Out)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		FPsyConfigResult R;
		R.Errors.Add(FString::Printf(TEXT("could not read config file \"%s\""), *Path));
		return R;
	}
	FPsyConfigResult R = LoadFromString(Json, Out);
	Out.SourcePath = FPaths::ConvertRelativePathToFull(Path);
	return R;
}

FPsyConfigResult FPsyConfigLoader::LoadFromString(const FString& Json, FPsyExperimentDef& Out)
{
	FPsyConfigResult Result;
	FReader R{ Result };
	Out = FPsyExperimentDef();
	Out.SourceJson = Json;

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> JsonReader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(JsonReader, Root) || !Root.IsValid())
	{
		Result.Errors.Add(FString::Printf(TEXT("invalid JSON near line %d, column %d: %s"),
			JsonReader->GetLineNumber(), JsonReader->GetCharacterNumber(), *JsonReader->GetErrorMessage()));
		return Result;
	}

	R.CheckKnownKeys(Root, TEXT("<root>"), { TEXT("experiment"), TEXT("seed"), TEXT("audioBackend"), TEXT("output"), TEXT("presentation"),
		TEXT("scales"), TEXT("stimuli"), TEXT("blocks"), TEXT("$schema"), TEXT("description") });

	R.String(Root, TEXT("<root>"), TEXT("experiment"), Out.Name, true);
	R.String(Root, TEXT("<root>"), TEXT("seed"), Out.SeedSpec);

	if (TSharedPtr<FJsonObject> A = R.Object(Root, TEXT("<root>"), TEXT("audioBackend")))
	{
		const FString P = TEXT("audioBackend");
		R.CheckKnownKeys(A, P, { TEXT("type"), TEXT("host"), TEXT("port"), TEXT("listenPort"), TEXT("listenAddress"), TEXT("addresses"), TEXT("headPose"), TEXT("defaultDuration") });
		R.String(A, P, TEXT("type"), Out.Audio.Type);
		Out.Audio.Type.ToLowerInline();
		R.String(A, P, TEXT("host"), Out.Audio.Host);
		R.Int(A, P, TEXT("port"), Out.Audio.Port);
		R.Int(A, P, TEXT("listenPort"), Out.Audio.ListenPort);
		R.String(A, P, TEXT("listenAddress"), Out.Audio.ListenAddress);
		R.Number(A, P, TEXT("defaultDuration"), Out.Audio.DefaultDuration);
		if (TSharedPtr<FJsonObject> Ad = R.Object(A, P, TEXT("addresses")))
		{
			const FString AP = P + TEXT(".addresses");
			R.CheckKnownKeys(Ad, AP, { TEXT("prepare"), TEXT("play"), TEXT("stop"), TEXT("param"), TEXT("trial"), TEXT("started"), TEXT("finished") });
			FPsyOscAddresses& O = Out.Audio.Addresses;
			R.String(Ad, AP, TEXT("prepare"), O.Prepare);
			R.String(Ad, AP, TEXT("play"), O.Play);
			R.String(Ad, AP, TEXT("stop"), O.Stop);
			R.String(Ad, AP, TEXT("param"), O.Param);
			R.String(Ad, AP, TEXT("trial"), O.Trial);
			R.String(Ad, AP, TEXT("started"), O.Started);
			R.String(Ad, AP, TEXT("finished"), O.Finished);
		}
		if (TSharedPtr<FJsonObject> H = R.Object(A, P, TEXT("headPose")))
		{
			const FString HP = P + TEXT(".headPose");
			R.CheckKnownKeys(H, HP, { TEXT("enabled"), TEXT("rateHz"), TEXT("address"), TEXT("positionAddress"), TEXT("format"), TEXT("invertYaw") });
			FPsyHeadPoseDef& HD = Out.Audio.HeadPose;
			HD.bEnabled = true;
			R.Bool(H, HP, TEXT("enabled"), HD.bEnabled);
			R.Number(H, HP, TEXT("rateHz"), HD.RateHz);
			R.String(H, HP, TEXT("address"), HD.Address);
			R.String(H, HP, TEXT("positionAddress"), HD.PositionAddress);
			R.String(H, HP, TEXT("format"), HD.Format);
			R.Bool(H, HP, TEXT("invertYaw"), HD.bInvertYaw);
		}
	}

	if (TSharedPtr<FJsonObject> O = R.Object(Root, TEXT("<root>"), TEXT("output")))
	{
		R.CheckKnownKeys(O, TEXT("output"), { TEXT("dir"), TEXT("logPose"), TEXT("poseRateHz"), TEXT("logSliderMoves") });
		R.String(O, TEXT("output"), TEXT("dir"), Out.Output.Dir);
		R.Bool(O, TEXT("output"), TEXT("logPose"), Out.Output.bLogPose);
		R.Number(O, TEXT("output"), TEXT("poseRateHz"), Out.Output.PoseRateHz);
		R.Bool(O, TEXT("output"), TEXT("logSliderMoves"), Out.Output.bLogSliderMoves);
	}

	if (TSharedPtr<FJsonObject> Pr = R.Object(Root, TEXT("<root>"), TEXT("presentation")))
	{
		const FString P = TEXT("presentation");
		R.CheckKnownKeys(Pr, P, { TEXT("autoPlay"), TEXT("hideUiDuringStimulus"), TEXT("maxPlays"), TEXT("mustListen"), TEXT("pauseEvery"),
			TEXT("shuffleBlocks"), TEXT("panelDistance"), TEXT("panelHeightOffset"), TEXT("panelFollowYaw"), TEXT("introText"), TEXT("pauseText"),
			TEXT("endText"), TEXT("submitLabel") });
		FPsyPresentationDef& D = Out.Presentation;
		R.Bool(Pr, P, TEXT("autoPlay"), D.bAutoPlay);
		R.Bool(Pr, P, TEXT("hideUiDuringStimulus"), D.bHideUiDuringStimulus);
		R.Int(Pr, P, TEXT("maxPlays"), D.MaxPlays);
		R.Bool(Pr, P, TEXT("mustListen"), D.bMustListen);
		R.Int(Pr, P, TEXT("pauseEvery"), D.PauseEvery);
		R.Bool(Pr, P, TEXT("shuffleBlocks"), D.bShuffleBlocks);
		R.Number(Pr, P, TEXT("panelDistance"), D.PanelDistanceCm);
		R.Number(Pr, P, TEXT("panelHeightOffset"), D.PanelHeightOffsetCm);
		R.Bool(Pr, P, TEXT("panelFollowYaw"), D.bPanelFollowYaw);
		R.String(Pr, P, TEXT("introText"), D.IntroText);
		R.String(Pr, P, TEXT("pauseText"), D.PauseText);
		R.String(Pr, P, TEXT("endText"), D.EndText);
		R.String(Pr, P, TEXT("submitLabel"), D.SubmitLabel);
	}

	if (TSharedPtr<FJsonObject> Sc = R.Object(Root, TEXT("<root>"), TEXT("scales"), true))
	{
		for (const auto& Pair : Sc->Values)
		{
			const TSharedPtr<FJsonObject>* SObj = nullptr;
			if (!Pair.Value->TryGetObject(SObj)) { R.Error(TEXT("scales.") + FString(Pair.Key), TEXT("expected an object")); continue; }
			FPsyScaleDef S;
			ParseScale(R, FString(Pair.Key), *SObj, S);
			Out.Scales.Add(FString(Pair.Key), MoveTemp(S));
		}
	}

	if (TSharedPtr<FJsonObject> St = R.Object(Root, TEXT("<root>"), TEXT("stimuli")))
	{
		for (const auto& Pair : St->Values)
		{
			const FString P = TEXT("stimuli.") + FString(Pair.Key);
			const TSharedPtr<FJsonObject>* SObj = nullptr;
			if (!Pair.Value->TryGetObject(SObj)) { R.Error(P, TEXT("expected an object { \"duration\": ..., \"asset\": ... }")); continue; }
			R.CheckKnownKeys(*SObj, P, { TEXT("duration"), TEXT("asset"), TEXT("position") });
			FPsyStimulusDef S;
			S.Id = FString(Pair.Key);
			R.Number(*SObj, P, TEXT("duration"), S.Duration);
			R.String(*SObj, P, TEXT("asset"), S.Asset);
			if (const TArray<TSharedPtr<FJsonValue>>* Pos = R.Array(*SObj, P, TEXT("position")))
			{
				if (Pos->Num() == 3) { S.Position = FVector((*Pos)[0]->AsNumber(), (*Pos)[1]->AsNumber(), (*Pos)[2]->AsNumber()); }
				else { R.Error(P + TEXT(".position"), TEXT("expected [x, y, z] in cm")); }
			}
			Out.Stimuli.Add(FString(Pair.Key), MoveTemp(S));
		}
	}

	if (const TArray<TSharedPtr<FJsonValue>>* Blocks = R.Array(Root, TEXT("<root>"), TEXT("blocks"), true))
	{
		for (int32 b = 0; b < Blocks->Num(); ++b)
		{
			const FString BPath = FString::Printf(TEXT("blocks[%d]"), b);
			const TSharedPtr<FJsonObject>* BObj = nullptr;
			if (!(*Blocks)[b]->TryGetObject(BObj)) { R.Error(BPath, TEXT("expected an object")); continue; }
			R.CheckKnownKeys(*BObj, BPath, { TEXT("id"), TEXT("randomize"), TEXT("repetitions"), TEXT("training"), TEXT("pauseEvery"), TEXT("introText"), TEXT("trials") });
			FPsyBlockDef Block;
			R.String(*BObj, BPath, TEXT("id"), Block.Id, true);
			R.Bool(*BObj, BPath, TEXT("randomize"), Block.bRandomize);
			R.Int(*BObj, BPath, TEXT("repetitions"), Block.Repetitions);
			Block.bTraining = Block.Id.Equals(TEXT("training"), ESearchCase::IgnoreCase);
			R.Bool(*BObj, BPath, TEXT("training"), Block.bTraining);
			R.Int(*BObj, BPath, TEXT("pauseEvery"), Block.PauseEvery);
			R.String(*BObj, BPath, TEXT("introText"), Block.IntroText);
			if (const TArray<TSharedPtr<FJsonValue>>* Trials = R.Array(*BObj, BPath, TEXT("trials"), true))
			{
				for (int32 t = 0; t < Trials->Num(); ++t)
				{
					const FString TPath = FString::Printf(TEXT("%s.trials[%d]"), *BPath, t);
					const TSharedPtr<FJsonObject>* TObj = nullptr;
					if (!(*Trials)[t]->TryGetObject(TObj)) { R.Error(TPath, TEXT("expected an object")); continue; }
					FPsyTrialDef Trial;
					ParseTrial(R, TPath, *TObj, Trial);
					if (Trial.Id.IsEmpty())
					{
						Trial.Id = Trial.Stimulus.IsEmpty() ? FString::Printf(TEXT("%s_%02d"), *Block.Id, t + 1) : Trial.Stimulus;
					}
					AddConditionKeys(Out.ConditionKeys, Trial.Conditions);
					for (const FPsyMushraItemDef& Item : Trial.MushraItems) { AddConditionKeys(Out.ConditionKeys, Item.Conditions); }
					Block.Trials.Add(MoveTemp(Trial));
				}
			}
			Out.Blocks.Add(MoveTemp(Block));
		}
	}

	if (Result.IsValid())
	{
		Validate(Out, Result);
	}
	return Result;
}

void FPsyConfigLoader::Validate(const FPsyExperimentDef& Def, FPsyConfigResult& Result)
{
	FReader R{ Result };

	if (Def.SeedSpec != TEXT("participant") && Def.SeedSpec != TEXT("participant_session") && !Def.SeedSpec.IsNumeric())
	{
		R.Error(TEXT("seed"), TEXT("use \"participant\", \"participant_session\" or an integer"));
	}
	if (Def.Audio.Type != TEXT("osc") && Def.Audio.Type != TEXT("native") && Def.Audio.Type != TEXT("null"))
	{
		R.Error(TEXT("audioBackend.type"), FString::Printf(TEXT("unknown backend \"%s\" (use osc, native or null)"), *Def.Audio.Type));
	}
	if (Def.Audio.Type == TEXT("osc"))
	{
		if (Def.Audio.Port <= 0 || Def.Audio.Port > 65535) { R.Error(TEXT("audioBackend.port"), TEXT("must be 1..65535")); }
		if (Def.Audio.ListenPort < 0 || Def.Audio.ListenPort > 65535) { R.Error(TEXT("audioBackend.listenPort"), TEXT("must be 0..65535")); }
	}
	if (Def.Audio.HeadPose.bEnabled && Def.Audio.HeadPose.Format != TEXT("ypr") && Def.Audio.HeadPose.Format != TEXT("quat"))
	{
		R.Error(TEXT("audioBackend.headPose.format"), TEXT("use \"ypr\" or \"quat\""));
	}

	for (const auto& Pair : Def.Scales)
	{
		const FPsyScaleDef& S = Pair.Value;
		const FString P = TEXT("scales.") + S.Id;
		if (S.Type != EPsyScaleType::Likert && !(S.Max > S.Min)) { R.Error(P, TEXT("max must be greater than min")); }
		if (S.Step < 0) { R.Error(P + TEXT(".step"), TEXT("must be >= 0")); }
		if (S.Type == EPsyScaleType::Likert && S.GetNumLikertPoints() < 2) { R.Error(P, TEXT("likert scale needs \"points\" >= 2 or at least two \"labels\"")); }
		if (S.Type == EPsyScaleType::Likert && S.Points > 0 && S.Labels.Num() > 0 && S.Labels.Num() != S.Points)
		{
			R.Error(P, FString::Printf(TEXT("likert has %d points but %d labels"), S.Points, S.Labels.Num()));
		}
		if (S.Type == EPsyScaleType::MultiAttribute && S.Attributes.Num() == 0) { R.Error(P, TEXT("multiAttribute scale needs a non-empty \"attributes\" array")); }
		TSet<FString> AttrIds;
		for (const FPsyAttributeDef& A : S.Attributes)
		{
			bool bDup = false;
			AttrIds.Add(A.Id, &bDup);
			if (bDup) { R.Error(P, FString::Printf(TEXT("duplicate attribute id \"%s\""), *A.Id)); }
		}
	}

	if (Def.Blocks.Num() == 0) { R.Error(TEXT("blocks"), TEXT("at least one block is required")); }
	TSet<FString> BlockIds;
	for (int32 b = 0; b < Def.Blocks.Num(); ++b)
	{
		const FPsyBlockDef& B = Def.Blocks[b];
		const FString BPath = FString::Printf(TEXT("blocks[%d] (\"%s\")"), b, *B.Id);
		bool bDup = false;
		BlockIds.Add(B.Id, &bDup);
		if (bDup) { R.Error(BPath, TEXT("duplicate block id")); }
		if (B.Repetitions < 1) { R.Error(BPath + TEXT(".repetitions"), TEXT("must be >= 1")); }
		if (B.Trials.Num() == 0) { R.Error(BPath, TEXT("block has no trials")); }

		TSet<FString> TrialIds;
		for (int32 t = 0; t < B.Trials.Num(); ++t)
		{
			const FPsyTrialDef& T = B.Trials[t];
			const FString TPath = FString::Printf(TEXT("%s.trials[%d] (\"%s\")"), *BPath, t, *T.Id);
			TrialIds.Add(T.Id, &bDup);
			if (bDup) { R.Error(TPath, TEXT("duplicate trial id inside block; give trials unique \"id\" fields")); }

			const FPsyScaleDef* Scale = Def.FindScale(T.Scale);
			if (!Scale)
			{
				R.Error(TPath, FString::Printf(TEXT("scale \"%s\" is not defined in \"scales\""), *T.Scale));
				continue;
			}
			auto CheckStim = [&](const FString& Id, const FString& Where)
			{
				if (Def.Stimuli.Num() > 0 && !Def.Stimuli.Contains(Id))
				{
					R.Error(TPath, FString::Printf(TEXT("%s \"%s\" is not listed in \"stimuli\""), *Where, *Id));
				}
				if (Def.Audio.Type == TEXT("native") && Def.GetStimulus(Id).Asset.IsEmpty())
				{
					R.Error(TPath, FString::Printf(TEXT("%s \"%s\" has no \"asset\" but the native audio backend needs one"), *Where, *Id));
				}
			};
			if (Scale->Type == EPsyScaleType::Mushra)
			{
				if (T.MushraItems.Num() < 2) { R.Error(TPath, TEXT("MUSHRA trial needs a \"stimuli\" array with at least two entries")); }
				for (const FPsyMushraItemDef& Item : T.MushraItems)
				{
					if (Item.Role != TEXT("condition") && Item.Role != TEXT("reference") && Item.Role != TEXT("anchor"))
					{
						R.Error(TPath, FString::Printf(TEXT("stimulus role \"%s\" must be condition, reference or anchor"), *Item.Role));
					}
					CheckStim(Item.Stimulus, TEXT("stimulus"));
				}
				if (!T.OpenReference.IsEmpty()) { CheckStim(T.OpenReference, TEXT("reference")); }
				else { R.Warn(TPath, TEXT("MUSHRA trial without \"reference\" - no open reference button will be shown")); }
				if (!T.Stimulus.IsEmpty()) { R.Warn(TPath, TEXT("\"stimulus\" is ignored for MUSHRA trials, use \"stimuli\"")); }
			}
			else
			{
				if (T.Stimulus.IsEmpty()) { R.Error(TPath, TEXT("missing \"stimulus\"")); }
				else { CheckStim(T.Stimulus, TEXT("stimulus")); }
				if (T.MushraItems.Num() > 0) { R.Warn(TPath, TEXT("\"stimuli\" is only used by MUSHRA scales and is ignored here")); }
			}
		}
	}

	if (Def.Audio.Type == TEXT("osc") && Def.Audio.ListenPort == 0)
	{
		for (const FPsyBlockDef& B : Def.Blocks)
		{
			for (const FPsyTrialDef& T : B.Trials)
			{
				TArray<FString> Ids;
				if (!T.Stimulus.IsEmpty()) { Ids.Add(T.Stimulus); }
				for (const FPsyMushraItemDef& I : T.MushraItems) { Ids.Add(I.Stimulus); }
				for (const FString& Id : Ids)
				{
					if (Def.GetStimulus(Id).Duration <= 0)
					{
						R.Error(TEXT("audioBackend"), FString::Printf(TEXT("listenPort is 0 and stimulus \"%s\" has no duration - stimulus end can never be detected"), *Id));
						return;
					}
				}
			}
		}
	}
}
