#include "PsyRatingPanel.h"

#include "PsyExperimentSubsystem.h"
#include "PsyPanelWidget.h"
#include "PsySequencer.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

APsyRatingPanel::APsyRatingPanel()
{
	PrimaryActorTick.bCanEverTick = true;
	Widget = CreateDefaultSubobject<UWidgetComponent>(TEXT("Widget"));
	RootComponent = Widget;
	Widget->SetWidgetSpace(EWidgetSpace::World);
	Widget->SetWidgetClass(UPsyPanelWidget::StaticClass());
	Widget->SetDrawSize(DrawSize);
	Widget->SetPivot(FVector2D(0.5, 0.5));
	Widget->SetBlendMode(EWidgetBlendMode::Transparent);
	Widget->SetTwoSided(false);
	Widget->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Widget->SetCollisionResponseToAllChannels(ECR_Ignore);
	Widget->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void APsyRatingPanel::BeginPlay()
{
	Super::BeginPlay();
	Widget->SetDrawSize(DrawSize);
	Widget->SetRelativeScale3D(FVector(WorldScale));
	Widget->InitWidget();

	if (UPsyExperimentSubsystem* Sub = GetGameInstance()->GetSubsystem<UPsyExperimentSubsystem>())
	{
		StartedHandle = Sub->OnExperimentStarted.AddUObject(this, &APsyRatingPanel::Bind);
		if (Sub->GetSequencer()) { Bind(Sub->GetSequencer()); }
	}
}

void APsyRatingPanel::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UGameInstance* GI = GetGameInstance())
	{
		if (UPsyExperimentSubsystem* Sub = GI->GetSubsystem<UPsyExperimentSubsystem>()) { Sub->OnExperimentStarted.Remove(StartedHandle); }
	}
	Super::EndPlay(Reason);
}

void APsyRatingPanel::Bind(UPsySequencer* Sequencer)
{
	if (const FPsyExperimentDef* Exp = Sequencer ? Sequencer->GetExperiment() : nullptr)
	{
		Distance = Exp->Presentation.PanelDistanceCm;
		HeightOffset = Exp->Presentation.PanelHeightOffsetCm;
		bFollowYaw = Exp->Presentation.bPanelFollowYaw;
	}
	else if (UPsyExperimentSubsystem* Sub = GetGameInstance()->GetSubsystem<UPsyExperimentSubsystem>())
	{
		// Called from OnExperimentStarted before Sequencer->Start(): read presentation from the subsystem.
		const FPsyPresentationDef& P = Sub->GetExperiment().Presentation;
		Distance = P.PanelDistanceCm;
		HeightOffset = P.PanelHeightOffsetCm;
		bFollowYaw = P.bPanelFollowYaw;
	}
	if (UPsyPanelWidget* W = GetPanelWidget()) { W->SetSequencer(Sequencer); }
}

UPsyPanelWidget* APsyRatingPanel::GetPanelWidget() const
{
	return Cast<UPsyPanelWidget>(Widget->GetUserWidgetObject());
}

void APsyRatingPanel::PlaceInFrontOf(const FTransform& Head)
{
	const FRotator Yaw(0.f, Head.Rotator().Yaw, 0.f);
	const FVector Forward = Yaw.Vector();
	const FVector Location = Head.GetLocation() + Forward * Distance + FVector(0, 0, HeightOffset);
	// The widget's visible side faces +X, so point +X back at the participant; tilt slightly up towards the eyes.
	const FVector ToHead = Head.GetLocation() - Location;
	SetActorLocationAndRotation(Location, ToHead.Rotation());
}

void APsyRatingPanel::NudgeActiveItem(float Fraction)
{
	if (UPsyPanelWidget* W = GetPanelWidget()) { W->NudgeActiveItem(Fraction); }
}

void APsyRatingPanel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bFollowYaw) { return; }
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FTransform Head(Cam->GetCameraRotation(), Cam->GetCameraLocation());
		const FVector Target = Head.GetLocation() + FRotator(0, Head.Rotator().Yaw, 0).Vector() * Distance + FVector(0, 0, HeightOffset);
		const FVector NewLoc = FMath::VInterpTo(GetActorLocation(), Target, DeltaSeconds, 2.f);
		SetActorLocationAndRotation(NewLoc, (Head.GetLocation() - NewLoc).Rotation());
	}
}
