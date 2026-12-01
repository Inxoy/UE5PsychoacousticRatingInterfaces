#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PsyRatingPanel.generated.h"

class UWidgetComponent;
class UPsyPanelWidget;
class UPsySequencer;

/**
 * World-space rating panel. Connects to the experiment subsystem automatically and places itself
 * in front of the participant (distance/height from the config's "presentation" block).
 */
UCLASS()
class PSYRATEUI_API APsyRatingPanel : public AActor
{
	GENERATED_BODY()

public:
	APsyRatingPanel();

	/** Places the panel in front of the given head pose (yaw only, so it stays upright). */
	void PlaceInFrontOf(const FTransform& Head);
	void NudgeActiveItem(float Fraction);
	UPsyPanelWidget* GetPanelWidget() const;

	/** Pixel size of the panel's render target; world size = DrawSize * WorldScale (cm). */
	UPROPERTY(EditAnywhere, Category = "PsyRate")
	FVector2D DrawSize = FVector2D(1600, 1000);
	UPROPERTY(EditAnywhere, Category = "PsyRate")
	float WorldScale = 0.075f;

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void Bind(UPsySequencer* Sequencer);

	UPROPERTY(VisibleAnywhere, Category = "PsyRate")
	TObjectPtr<UWidgetComponent> Widget;

	FDelegateHandle StartedHandle;
	float Distance = 120.f;
	float HeightOffset = -15.f;
	bool bFollowYaw = false;
	TWeakObjectPtr<AActor> FollowTarget;
};
