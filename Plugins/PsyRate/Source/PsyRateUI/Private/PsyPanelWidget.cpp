#include "PsyPanelWidget.h"
#include "SPsyPanel.h"
#include "PsySequencer.h"

void UPsyPanelWidget::SetSequencer(UPsySequencer* InSequencer)
{
	Sequencer = InSequencer;
	if (Panel.IsValid()) { Panel->SetSequencer(InSequencer); }
}

void UPsyPanelWidget::NudgeActiveItem(float Fraction)
{
	if (Panel.IsValid()) { Panel->NudgeActiveItem(Fraction); }
}

TSharedRef<SWidget> UPsyPanelWidget::RebuildWidget()
{
	Panel = SNew(SPsyPanel);
	if (Sequencer) { Panel->SetSequencer(Sequencer); }
	return Panel.ToSharedRef();
}

void UPsyPanelWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	Super::ReleaseSlateResources(bReleaseChildren);
	Panel.Reset();
}
