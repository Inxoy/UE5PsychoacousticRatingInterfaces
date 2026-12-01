#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Containers/Ticker.h"
#include "Math/RandomStream.h"
#include "PsyAutoResponder.generated.h"

class UPsySequencer;

/**
 * Scripted participant for headless pipeline tests (-PsyAutoRespond): continues every screen,
 * listens to every stimulus once (to the end), gives seeded random ratings and submits.
 */
UCLASS()
class PSYRATECORE_API UPsyAutoResponder : public UObject
{
	GENERATED_BODY()

public:
	void Attach(UPsySequencer* InSequencer, int32 Seed);
	void Detach();
	virtual void BeginDestroy() override;

	/** Seconds between actions. */
	float StepInterval = 0.05f;

private:
	bool Step(float DeltaTime);

	UPROPERTY()
	TObjectPtr<UPsySequencer> Sequencer;

	FRandomStream Rng;
	FTSTicker::FDelegateHandle TickHandle;
	int32 LastTrialNumber = -1;
	int32 NextSlotToPlay = 0;
	int32 FailedSubmits = 0;
};
