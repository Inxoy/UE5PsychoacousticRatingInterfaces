#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UPsySequencer;
class SBox;

/**
 * The whole participant-facing panel, built in Slate (no .uasset needed).
 * Rebuilds its layout on sequencer state changes; values, play counts and enabled states are pulled live via attributes.
 */
class SPsyPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPsyPanel) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	virtual ~SPsyPanel() override;

	void SetSequencer(UPsySequencer* InSequencer);
	/** Moves the last touched item by a fraction of its range (thumbstick fine adjustment). */
	void NudgeActiveItem(float Fraction);

private:
	void Rebuild();
	TSharedRef<SWidget> BuildMessage();
	TSharedRef<SWidget> BuildTrial();
	TSharedRef<SWidget> BuildPlayControls();
	TSharedRef<SWidget> BuildHorizontalSlider(int32 ItemIndex);
	TSharedRef<SWidget> BuildLikert(int32 ItemIndex);
	TSharedRef<SWidget> BuildMushra();
	TSharedRef<SWidget> BuildMushraColumn(int32 ItemIndex);
	TSharedRef<SWidget> MakeButton(const TAttribute<FText>& Label, TFunction<void()> OnClick, const TAttribute<bool>& Enabled, float MinWidth = 220.f);

	float GetNormalized(int32 ItemIndex) const;
	void SetFromNormalized(int32 ItemIndex, float Normalized);

	TWeakObjectPtr<UPsySequencer> Sequencer;
	FDelegateHandle StateChangedHandle;
	TSharedPtr<SBox> Content;
	int32 ActiveItem = 0;
	float LikertAccum = 0.f;
};
