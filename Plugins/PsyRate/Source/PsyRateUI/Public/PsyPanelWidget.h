#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PsyPanelWidget.generated.h"

class UPsySequencer;
class SPsyPanel;

/** UMG wrapper around the Slate panel so it can live in a UWidgetComponent. Built entirely in C++. */
UCLASS()
class PSYRATEUI_API UPsyPanelWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetSequencer(UPsySequencer* InSequencer);
	void NudgeActiveItem(float Fraction);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	UPROPERTY()
	TObjectPtr<UPsySequencer> Sequencer;

	TSharedPtr<SPsyPanel> Panel;
};
