#include "SPsyPanel.h"

#include "PsySequencer.h"
#include "PsyTypes.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "PsyRate"

namespace PsyStyle
{
	const FLinearColor Background(0.035f, 0.04f, 0.05f, 0.97f);
	const FLinearColor Card(0.08f, 0.09f, 0.11f, 1.f);
	const FLinearColor Text(0.92f, 0.93f, 0.95f, 1.f);
	const FLinearColor Muted(0.55f, 0.58f, 0.63f, 1.f);
	const FLinearColor Accent(0.16f, 0.48f, 0.95f, 1.f);
	const FLinearColor AccentHover(0.28f, 0.58f, 1.f, 1.f);
	const FLinearColor Warning(1.f, 0.62f, 0.25f, 1.f);
	const FLinearColor Training(0.95f, 0.78f, 0.2f, 1.f);

	FSlateFontInfo Font(float Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	const FButtonStyle& Button()
	{
		static FButtonStyle S = FButtonStyle()
			.SetNormal(FSlateRoundedBoxBrush(FLinearColor(0.18f, 0.2f, 0.24f, 1.f), 10.f))
			.SetHovered(FSlateRoundedBoxBrush(FLinearColor(0.26f, 0.29f, 0.35f, 1.f), 10.f))
			.SetPressed(FSlateRoundedBoxBrush(Accent, 10.f))
			.SetDisabled(FSlateRoundedBoxBrush(FLinearColor(0.12f, 0.13f, 0.15f, 1.f), 10.f))
			.SetNormalForeground(Text).SetHoveredForeground(Text).SetPressedForeground(Text).SetDisabledForeground(Muted)
			.SetNormalPadding(FMargin(24, 14)).SetPressedPadding(FMargin(24, 14));
		return S;
	}

	const FButtonStyle& PrimaryButton()
	{
		static FButtonStyle S = FButtonStyle(Button())
			.SetNormal(FSlateRoundedBoxBrush(Accent, 10.f))
			.SetHovered(FSlateRoundedBoxBrush(AccentHover, 10.f));
		return S;
	}

	const FSliderStyle& Slider()
	{
		static FSliderStyle S = FSliderStyle()
			.SetNormalBarImage(FSlateRoundedBoxBrush(FLinearColor(0.3f, 0.32f, 0.37f, 1.f), 6.f))
			.SetHoveredBarImage(FSlateRoundedBoxBrush(FLinearColor(0.38f, 0.4f, 0.46f, 1.f), 6.f))
			.SetDisabledBarImage(FSlateRoundedBoxBrush(FLinearColor(0.16f, 0.17f, 0.2f, 1.f), 6.f))
			.SetNormalThumbImage(FSlateRoundedBoxBrush(FLinearColor::White, 18.f, FVector2f(36.f, 36.f)))
			.SetHoveredThumbImage(FSlateRoundedBoxBrush(FLinearColor::White, 18.f, FVector2f(36.f, 36.f)))
			.SetDisabledThumbImage(FSlateRoundedBoxBrush(FLinearColor(0.4f, 0.4f, 0.4f, 1.f), 18.f, FVector2f(36.f, 36.f)))
			.SetBarThickness(10.f);
		return S;
	}

	const FSlateBrush* Brush(const FLinearColor& Color, float Radius)
	{
		// Leaked on purpose: lives as long as the process, like style-set brushes.
		static TMap<uint32, FSlateBrush*> Cache;
		const uint32 Key = HashCombine(GetTypeHash(Color), GetTypeHash(Radius));
		if (FSlateBrush** Found = Cache.Find(Key)) { return *Found; }
		FSlateBrush* B = new FSlateRoundedBoxBrush(Color, Radius);
		Cache.Add(Key, B);
		return B;
	}
}

SPsyPanel::~SPsyPanel()
{
	if (UPsySequencer* Seq = Sequencer.Get())
	{
		Seq->OnStateChanged.Remove(StateChangedHandle);
	}
}

void SPsyPanel::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(PsyStyle::Brush(PsyStyle::Background, 24.f))
		.Padding(FMargin(56, 40))
		[
			SAssignNew(Content, SBox)
			.HAlign(HAlign_Fill)
			.VAlign(VAlign_Fill)
		]
	];
	Rebuild();
}

void SPsyPanel::SetSequencer(UPsySequencer* InSequencer)
{
	if (UPsySequencer* Old = Sequencer.Get()) { Old->OnStateChanged.Remove(StateChangedHandle); }
	Sequencer = InSequencer;
	if (InSequencer)
	{
		StateChangedHandle = InSequencer->OnStateChanged.AddSP(this, &SPsyPanel::Rebuild);
	}
	Rebuild();
}

void SPsyPanel::Rebuild()
{
	if (!Content.IsValid()) { return; }
	UPsySequencer* Seq = Sequencer.Get();
	ActiveItem = 0;
	if (!Seq || Seq->GetState() == EPsyState::Idle)
	{
		Content->SetContent(
			SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(LOCTEXT("Waiting", "Waiting for the experiment to start ...")).Font(PsyStyle::Font(34)).ColorAndOpacity(PsyStyle::Muted)
			]);
		return;
	}
	Content->SetContent(Seq->GetState() == EPsyState::Trial ? BuildTrial() : BuildMessage());
}

TSharedRef<SWidget> SPsyPanel::MakeButton(const TAttribute<FText>& Label, TFunction<void()> OnClick, const TAttribute<bool>& Enabled, float MinWidth)
{
	return SNew(SBox).MinDesiredWidth(MinWidth)
	[
		SNew(SButton)
		.ButtonStyle(&PsyStyle::Button())
		.HAlign(HAlign_Center)
		.IsEnabled(Enabled)
		.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
		[
			SNew(STextBlock).Text(Label).Font(PsyStyle::Font(30, true))
		]
	];
}

TSharedRef<SWidget> SPsyPanel::BuildMessage()
{
	UPsySequencer* Seq = Sequencer.Get();
	const bool bEnd = Seq->GetMessageKind() == EPsyMessageKind::End;
	TWeakObjectPtr<UPsySequencer> Weak = Sequencer;

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1.f).VAlign(VAlign_Center).HAlign(HAlign_Center).Padding(40)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Seq->GetMessageText()))
			.Font(PsyStyle::Font(40))
			.ColorAndOpacity(PsyStyle::Text)
			.AutoWrapText(true)
			.Justification(ETextJustify::Center)
		];
	if (!bEnd)
	{
		Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 20)
		[
			SNew(SBox).MinDesiredWidth(320)
			[
				SNew(SButton)
				.ButtonStyle(&PsyStyle::PrimaryButton())
				.HAlign(HAlign_Center)
				.OnClicked_Lambda([Weak]() { if (Weak.IsValid()) { Weak->Continue(); } return FReply::Handled(); })
				[
					SNew(STextBlock).Text(LOCTEXT("Continue", "Continue")).Font(PsyStyle::Font(34, true))
				]
			]
		];
	}
	return Box;
}

float SPsyPanel::GetNormalized(int32 ItemIndex) const
{
	const UPsySequencer* Seq = Sequencer.Get();
	if (!Seq || !Seq->GetTrial().Items.IsValidIndex(ItemIndex)) { return 0.f; }
	const FPsyScaleDef& S = *Seq->GetTrial().Scale;
	const double V = Seq->GetTrial().Items[ItemIndex].Value;
	return S.Max > S.Min ? static_cast<float>((V - S.Min) / (S.Max - S.Min)) : 0.f;
}

void SPsyPanel::SetFromNormalized(int32 ItemIndex, float Normalized)
{
	UPsySequencer* Seq = Sequencer.Get();
	if (!Seq || Seq->GetState() != EPsyState::Trial) { return; }
	const FPsyScaleDef& S = *Seq->GetTrial().Scale;
	ActiveItem = ItemIndex;
	Seq->SetValue(ItemIndex, S.Min + FMath::Clamp(Normalized, 0.f, 1.f) * (S.Max - S.Min));
}

void SPsyPanel::NudgeActiveItem(float Fraction)
{
	UPsySequencer* Seq = Sequencer.Get();
	if (!Seq || Seq->GetState() != EPsyState::Trial || !Seq->GetTrial().Items.IsValidIndex(ActiveItem)) { return; }
	const FPsyTrialRuntime& T = Seq->GetTrial();
	if (!T.Items[ActiveItem].bTouched) { return; } // never create a first response from the thumbstick
	if (T.Scale->Type == EPsyScaleType::Likert)
	{
		// Accumulate so that holding the stick steps one category roughly every 0.15 of travel.
		LikertAccum += Fraction;
		if (FMath::Abs(LikertAccum) >= 0.15f)
		{
			Seq->SetValue(ActiveItem, T.Items[ActiveItem].Value + FMath::Sign(LikertAccum));
			LikertAccum = 0.f;
		}
		return;
	}
	SetFromNormalized(ActiveItem, GetNormalized(ActiveItem) + Fraction);
}

TSharedRef<SWidget> SPsyPanel::BuildPlayControls()
{
	TWeakObjectPtr<UPsySequencer> Weak = Sequencer;
	auto PlayLabel = TAttribute<FText>::CreateLambda([Weak]()
	{
		if (!Weak.IsValid() || Weak->GetState() != EPsyState::Trial) { return FText::GetEmpty(); }
		const FPsyTrialRuntime& T = Weak->GetTrial();
		if (T.PlayingSlot == 0) { return LOCTEXT("Playing", "Playing ..."); }
		return T.Slots[0].NPlays == 0 ? LOCTEXT("Play", "Play") : LOCTEXT("Replay", "Replay");
	});
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 16, 0)
		[
			MakeButton(PlayLabel, [Weak]() { if (Weak.IsValid()) { Weak->Play(0); } },
				TAttribute<bool>::CreateLambda([Weak]() { return Weak.IsValid() && Weak->CanPlay(0) && Weak->GetTrial().PlayingSlot != 0; }))
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			MakeButton(LOCTEXT("Stop", "Stop"), [Weak]() { if (Weak.IsValid()) { Weak->StopPlayback(); } },
				TAttribute<bool>::CreateLambda([Weak]() { return Weak.IsValid() && Weak->GetTrial().PlayingSlot != INDEX_NONE; }), 160.f)
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).HAlign(HAlign_Right)
		[
			SNew(STextBlock).Font(PsyStyle::Font(24)).ColorAndOpacity(PsyStyle::Muted)
			.Text_Lambda([Weak]()
			{
				if (!Weak.IsValid() || Weak->GetState() != EPsyState::Trial) { return FText::GetEmpty(); }
				const FPsyTrialRuntime& T = Weak->GetTrial();
				return T.MaxPlays >= 0
					? FText::Format(LOCTEXT("PlaysMax", "Plays: {0} / {1}"), T.Slots[0].NPlays, T.MaxPlays)
					: FText::GetEmpty();
			})
		];
}

TSharedRef<SWidget> SPsyPanel::BuildHorizontalSlider(int32 ItemIndex)
{
	TWeakObjectPtr<UPsySequencer> Weak = Sequencer;
	const FPsyTrialRuntime& T = Sequencer->GetTrial();
	const FPsyScaleDef& Scale = *T.Scale;
	const FPsyItemState& Item = T.Items[ItemIndex];
	const bool bHideUntilTouched = Scale.bStartUndefined;
	TSharedPtr<SPsyPanel> Self = SharedThis(this);

	TSharedRef<SVerticalBox> Col = SNew(SVerticalBox);
	if (!Item.Title.IsEmpty())
	{
		Col->AddSlot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(STextBlock).Text(FText::FromString(Item.Title)).Font(PsyStyle::Font(26, true)).ColorAndOpacity(PsyStyle::Text)
		];
	}

	Col->AddSlot().AutoHeight()
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(230).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Text(FText::FromString(Item.Left)).Font(PsyStyle::Font(28)).ColorAndOpacity(PsyStyle::Text).AutoWrapText(true).Justification(ETextJustify::Right)
			]
		]
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(28, 0)
		[
			SNew(SBox).HeightOverride(64)
			[
				SNew(SSlider)
				.Style(&PsyStyle::Slider())
				.IndentHandle(false)
				.MouseUsesStep(false)
				.Value_Lambda([Self, ItemIndex]() { return Self->GetNormalized(ItemIndex); })
				.Locked_Lambda([Weak, ItemIndex]() { return !Weak.IsValid() || !Weak->CanRate(ItemIndex); })
				.SliderHandleColor_Lambda([Weak, ItemIndex, bHideUntilTouched]()
				{
					const bool bTouched = Weak.IsValid() && Weak->GetTrial().Items.IsValidIndex(ItemIndex) && Weak->GetTrial().Items[ItemIndex].bTouched;
					return FSlateColor(bTouched || !bHideUntilTouched ? PsyStyle::Accent : FLinearColor::Transparent);
				})
				.SliderBarColor(FLinearColor::White)
				.OnMouseCaptureBegin_Lambda([Self, ItemIndex]() { Self->ActiveItem = ItemIndex; })
				.OnValueChanged_Lambda([Self, ItemIndex](float V) { Self->SetFromNormalized(ItemIndex, V); })
			]
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(230)
			[
				SNew(STextBlock).Text(FText::FromString(Item.Right)).Font(PsyStyle::Font(28)).ColorAndOpacity(PsyStyle::Text).AutoWrapText(true)
			]
		]
	];

	// Intermediate anchors (labels beyond the two end labels) and optional numeric value.
	if (Scale.Type == EPsyScaleType::Slider && Scale.Labels.Num() > 2)
	{
		TSharedRef<SHorizontalBox> Ticks = SNew(SHorizontalBox);
		for (int32 i = 0; i < Scale.Labels.Num(); ++i)
		{
			Ticks->AddSlot().FillWidth(1.f).HAlign(i == 0 ? HAlign_Left : (i == Scale.Labels.Num() - 1 ? HAlign_Right : HAlign_Center))
			[
				SNew(STextBlock).Text(FText::FromString(Scale.Labels[i])).Font(PsyStyle::Font(20)).ColorAndOpacity(PsyStyle::Muted)
			];
		}
		Col->AddSlot().AutoHeight().Padding(258, 0, 258, 0)[Ticks];
	}
	if (Scale.bShowValue)
	{
		Col->AddSlot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(STextBlock).Font(PsyStyle::Font(24)).ColorAndOpacity(PsyStyle::Muted)
			.Text_Lambda([Weak, ItemIndex]()
			{
				if (!Weak.IsValid() || !Weak->GetTrial().Items.IsValidIndex(ItemIndex) || !Weak->GetTrial().Items[ItemIndex].bTouched) { return FText::FromString(TEXT("–")); }
				return FText::FromString(PsyRate::FormatNumber(Weak->GetTrial().Items[ItemIndex].Value));
			})
		];
	}
	return Col;
}

TSharedRef<SWidget> SPsyPanel::BuildLikert(int32 ItemIndex)
{
	TWeakObjectPtr<UPsySequencer> Weak = Sequencer;
	const FPsyScaleDef& Scale = *Sequencer->GetTrial().Scale;
	TSharedPtr<SPsyPanel> Self = SharedThis(this);
	TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
	const int32 N = Scale.GetNumLikertPoints();
	for (int32 k = 1; k <= N; ++k)
	{
		const FString Label = Scale.Labels.IsValidIndex(k - 1) ? Scale.Labels[k - 1] : FString::FromInt(k);
		Row->AddSlot().FillWidth(1.f).Padding(8, 0)
		[
			SNew(SButton)
			.ButtonStyle(&PsyStyle::Button())
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.IsEnabled_Lambda([Weak, ItemIndex]() { return Weak.IsValid() && Weak->CanRate(ItemIndex); })
			.ButtonColorAndOpacity_Lambda([Weak, ItemIndex, k]()
			{
				const bool bSel = Weak.IsValid() && Weak->GetTrial().Items.IsValidIndex(ItemIndex) && Weak->GetTrial().Items[ItemIndex].bTouched
					&& FMath::RoundToInt(Weak->GetTrial().Items[ItemIndex].Value) == k;
				return FLinearColor(bSel ? PsyStyle::Accent * 3.f : FLinearColor::White);
			})
			.OnClicked_Lambda([Weak, Self, ItemIndex, k]()
			{
				if (Weak.IsValid()) { Self->ActiveItem = ItemIndex; Weak->SetValue(ItemIndex, k); }
				return FReply::Handled();
			})
			[
				SNew(SBox).MinDesiredHeight(110).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(Label)).Font(PsyStyle::Font(26, true)).AutoWrapText(true).Justification(ETextJustify::Center)
				]
			]
		];
	}
	return Row;
}

TSharedRef<SWidget> SPsyPanel::BuildMushraColumn(int32 ItemIndex)
{
	TWeakObjectPtr<UPsySequencer> Weak = Sequencer;
	TSharedPtr<SPsyPanel> Self = SharedThis(this);
	const FPsyItemState& Item = Sequencer->GetTrial().Items[ItemIndex];
	const int32 Slot = Item.SlotIndex;
	const bool bHideUntilTouched = Sequencer->GetTrial().Scale->bStartUndefined;

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 6)
		[
			SNew(STextBlock).Font(PsyStyle::Font(24)).ColorAndOpacity(PsyStyle::Muted)
			.Text_Lambda([Weak, ItemIndex]()
			{
				if (!Weak.IsValid() || !Weak->GetTrial().Items.IsValidIndex(ItemIndex) || !Weak->GetTrial().Items[ItemIndex].bTouched) { return FText::FromString(TEXT("–")); }
				return FText::AsNumber(FMath::RoundToInt(Weak->GetTrial().Items[ItemIndex].Value));
			})
		]
		+ SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center)
		[
			SNew(SBox).WidthOverride(64)
			[
				SNew(SSlider)
				.Orientation(Orient_Vertical)
				.Style(&PsyStyle::Slider())
				.IndentHandle(false)
				.MouseUsesStep(false)
				.Value_Lambda([Self, ItemIndex]() { return Self->GetNormalized(ItemIndex); })
				.Locked_Lambda([Weak, ItemIndex]() { return !Weak.IsValid() || !Weak->CanRate(ItemIndex); })
				.SliderHandleColor_Lambda([Weak, ItemIndex, bHideUntilTouched]()
				{
					const bool bTouched = Weak.IsValid() && Weak->GetTrial().Items.IsValidIndex(ItemIndex) && Weak->GetTrial().Items[ItemIndex].bTouched;
					return FSlateColor(bTouched || !bHideUntilTouched ? PsyStyle::Accent : FLinearColor::Transparent);
				})
				.OnMouseCaptureBegin_Lambda([Self, ItemIndex]() { Self->ActiveItem = ItemIndex; })
				.OnValueChanged_Lambda([Self, ItemIndex](float V) { Self->SetFromNormalized(ItemIndex, V); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0, 10, 0, 0)
		[
			SNew(SBox).WidthOverride(110)
			[
				SNew(SButton)
				.ButtonStyle(&PsyStyle::Button())
				.HAlign(HAlign_Center)
				.IsEnabled_Lambda([Weak, Slot]() { return Weak.IsValid() && Weak->CanPlay(Slot); })
				.ButtonColorAndOpacity_Lambda([Weak, Slot]()
				{
					return FLinearColor(Weak.IsValid() && Weak->GetTrial().PlayingSlot == Slot ? PsyStyle::Accent * 3.f : FLinearColor::White);
				})
				.OnClicked_Lambda([Weak, Slot]() { if (Weak.IsValid()) { Weak->Play(Slot); } return FReply::Handled(); })
				[
					SNew(STextBlock).Text(FText::FromString(Item.Title)).Font(PsyStyle::Font(32, true))
				]
			]
		];
}

TSharedRef<SWidget> SPsyPanel::BuildMushra()
{
	TWeakObjectPtr<UPsySequencer> Weak = Sequencer;
	const FPsyTrialRuntime& T = Sequencer->GetTrial();
	const FPsyScaleDef& Scale = *T.Scale;

	// Category labels on the left (Excellent at the top).
	TSharedRef<SVerticalBox> Labels = SNew(SVerticalBox);
	Labels->AddSlot().AutoHeight()[SNew(SSpacer).Size(FVector2D(1, 40))];
	for (int32 i = Scale.Labels.Num() - 1; i >= 0; --i)
	{
		Labels->AddSlot().FillHeight(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(Scale.Labels[i])).Font(PsyStyle::Font(22)).ColorAndOpacity(PsyStyle::Muted)
		];
	}
	Labels->AddSlot().AutoHeight()[SNew(SSpacer).Size(FVector2D(1, 80))];

	TSharedRef<SHorizontalBox> Columns = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 24, 0)
		[
			SNew(SBox).WidthOverride(150)[Labels]
		];
	for (int32 i = 0; i < T.Items.Num(); ++i)
	{
		Columns->AddSlot().FillWidth(1.f).Padding(6, 0)[BuildMushraColumn(i)];
	}

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (T.ReferenceSlot != INDEX_NONE)
	{
		const int32 RefSlot = T.ReferenceSlot;
		Box->AddSlot().AutoHeight().HAlign(HAlign_Left).Padding(0, 0, 0, 16)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 16, 0)
			[
				SNew(SBox).MinDesiredWidth(260)
				[
					SNew(SButton)
					.ButtonStyle(&PsyStyle::Button())
					.HAlign(HAlign_Center)
					.IsEnabled_Lambda([Weak, RefSlot]() { return Weak.IsValid() && Weak->CanPlay(RefSlot); })
					.ButtonColorAndOpacity_Lambda([Weak, RefSlot]()
					{
						return FLinearColor(Weak.IsValid() && Weak->GetTrial().PlayingSlot == RefSlot ? PsyStyle::Accent * 3.f : FLinearColor::White);
					})
					.OnClicked_Lambda([Weak, RefSlot]() { if (Weak.IsValid()) { Weak->Play(RefSlot); } return FReply::Handled(); })
					[
						SNew(STextBlock).Text(LOCTEXT("Reference", "Reference")).Font(PsyStyle::Font(30, true))
					]
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				MakeButton(LOCTEXT("Stop", "Stop"), [Weak]() { if (Weak.IsValid()) { Weak->StopPlayback(); } },
					TAttribute<bool>::CreateLambda([Weak]() { return Weak.IsValid() && Weak->GetTrial().PlayingSlot != INDEX_NONE; }), 160.f)
			]
		];
	}
	Box->AddSlot().FillHeight(1.f)[Columns];
	return Box;
}

TSharedRef<SWidget> SPsyPanel::BuildTrial()
{
	UPsySequencer* Seq = Sequencer.Get();
	TWeakObjectPtr<UPsySequencer> Weak = Sequencer;
	const FPsyTrialRuntime& T = Seq->GetTrial();
	const EPsyScaleType Type = T.Scale->Type;

	// Header: progress + training badge
	TSharedRef<SHorizontalBox> Header = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(PsyStyle::Font(22)).ColorAndOpacity(PsyStyle::Muted)
			.Text(FText::Format(LOCTEXT("Progress", "Trial {0} of {1}"), Seq->GetCurrentTrialNumber(), Seq->GetNumTrials()))
		];
	if (T.Planned->bTraining)
	{
		Header->AddSlot().AutoWidth()
		[
			SNew(SBorder).BorderImage(PsyStyle::Brush(PsyStyle::Training, 8.f)).Padding(FMargin(14, 4))
			[
				SNew(STextBlock).Text(LOCTEXT("TrainingBadge", "TRAINING")).Font(PsyStyle::Font(20, true)).ColorAndOpacity(FLinearColor::Black)
			]
		];
	}

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)[Header];

	if (!T.Prompt.IsEmpty())
	{
		Body->AddSlot().AutoHeight().Padding(0, 0, 0, 24)
		[
			SNew(STextBlock).Text(FText::FromString(T.Prompt)).Font(PsyStyle::Font(34, true)).ColorAndOpacity(PsyStyle::Text).AutoWrapText(true)
		];
	}

	if (Type == EPsyScaleType::Mushra)
	{
		Body->AddSlot().FillHeight(1.f)[BuildMushra()];
	}
	else
	{
		Body->AddSlot().AutoHeight().Padding(0, 0, 0, 30)[BuildPlayControls()];
		TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
		for (int32 i = 0; i < T.Items.Num(); ++i)
		{
			Items->AddSlot().AutoHeight().Padding(0, 10)
			[
				Type == EPsyScaleType::Likert ? BuildLikert(i) : BuildHorizontalSlider(i)
			];
		}
		Body->AddSlot().FillHeight(1.f).VAlign(VAlign_Center)[Items];
	}

	// Footer: status + submit
	Body->AddSlot().AutoHeight().Padding(0, 24, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(PsyStyle::Font(26)).ColorAndOpacity(PsyStyle::Warning)
			.Text_Lambda([Weak]() { return Weak.IsValid() ? FText::FromString(Weak->GetTrial().Status) : FText::GetEmpty(); })
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).MinDesiredWidth(260)
			[
				SNew(SButton)
				.ButtonStyle(&PsyStyle::PrimaryButton())
				.HAlign(HAlign_Center)
				.OnClicked_Lambda([Weak]() { if (Weak.IsValid()) { Weak->Submit(); } return FReply::Handled(); })
				[
					SNew(STextBlock).Text(FText::FromString(Seq->GetExperiment()->Presentation.SubmitLabel)).Font(PsyStyle::Font(32, true))
				]
			]
		]
	];

	// Optionally hide the UI while a stimulus plays (audiovisual studies).
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->IsUiHidden() ? EVisibility::Hidden : EVisibility::Visible; })
			[Body]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(LOCTEXT("Listen", "Listen ...")).Font(PsyStyle::Font(40)).ColorAndOpacity(PsyStyle::Muted)
			.Visibility_Lambda([Weak]() { return Weak.IsValid() && Weak->IsUiHidden() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		];
}

#undef LOCTEXT_NAMESPACE
