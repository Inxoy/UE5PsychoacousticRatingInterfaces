#include "PsyGameMode.h"

#include "PsyExperimentSubsystem.h"
#include "PsyPawn.h"
#include "PsyRatingPanel.h"
#include "PsySequencer.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogPsyGameMode, Log, All);

APsyGameMode::APsyGameMode()
{
	DefaultPawnClass = APsyPawn::StaticClass();
	HUDClass = APsyOperatorHUD::StaticClass();
}

FString APsyGameMode::DescribeHmd() const
{
	if (!UHeadMountedDisplayFunctionLibrary::IsHeadMountedDisplayEnabled())
	{
		return TEXT("desktop (no HMD)");
	}
	return FString::Printf(TEXT("%s | %s"), *UHeadMountedDisplayFunctionLibrary::GetHMDDeviceName().ToString(),
		*UHeadMountedDisplayFunctionLibrary::GetVersionString());
}

void APsyGameMode::SpawnEnvironment()
{
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Floor->GetStaticMeshComponent()->SetStaticMesh(Plane);
		Floor->SetActorScale3D(FVector(40.f, 40.f, 1.f));
		Floor->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (UMaterialInstanceDynamic* Mat = Floor->GetStaticMeshComponent()->CreateDynamicMaterialInstance(0))
		{
			Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.055f, 0.06f));
		}
	}
	if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 500), FRotator(-55.f, 30.f, 0.f), Params))
	{
		Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Sun->GetLightComponent()->SetIntensity(3.f);
	}
	if (APointLight* Fill = World->SpawnActor<APointLight>(FVector(0, 0, 260), FRotator::ZeroRotator, Params))
	{
		Fill->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Fill->PointLightComponent->SetIntensity(6000.f);
		Fill->PointLightComponent->SetAttenuationRadius(2000.f);
	}
}

void APsyGameMode::BeginPlay()
{
	Super::BeginPlay();

	if (bSpawnEnvironment && GetWorld()->GetMapName().Contains(TEXT("Entry")))
	{
		SpawnEnvironment();
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Panel = GetWorld()->SpawnActor<APsyRatingPanel>(FVector(120, 0, 150), FRotator(0, 180, 0), Params);

	if (APsyPawn* Pawn = Cast<APsyPawn>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Pawn->SetPanel(Panel);
	}

	UPsyExperimentSubsystem* Sub = GetGameInstance()->GetSubsystem<UPsyExperimentSubsystem>();
	Sub->SetHmdInfo(DescribeHmd());
	if (!Sub->StartFromCommandLine(StartError))
	{
		UE_LOG(LogPsyGameMode, Error, TEXT("Experiment did not start: %s"), *StartError);
		if (FParse::Param(FCommandLine::Get(), TEXT("PsyQuitOnEnd")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 2);
		}
	}
}

void APsyOperatorHUD::DrawHUD()
{
	Super::DrawHUD();

	UPsyExperimentSubsystem* Sub = GetGameInstance()->GetSubsystem<UPsyExperimentSubsystem>();
	const APsyGameMode* GM = GetWorld()->GetAuthGameMode<APsyGameMode>();
	FString Status;
	if (GM && !GM->GetStartError().IsEmpty()) { Status = TEXT("NOT STARTED - see log / config errors"); }
	else if (Sub && Sub->GetSequencer()) { Status = Sub->GetSequencer()->DescribeForOperator(); }
	else { Status = TEXT("Idle"); }

	// The window title is always visible to the operator, even while the HMD mirrors to the window.
	const FString Title = FString::Printf(TEXT("PsyRate | %s | %s"), Sub ? *Sub->GetSessionInfo().Participant : TEXT("-"), *Status);
	if (Title != LastTitle && GEngine && GEngine->GameViewport)
	{
		if (TSharedPtr<SWindow> Window = GEngine->GameViewport->GetWindow())
		{
			Window->SetTitle(FText::FromString(Title));
			LastTitle = Title;
		}
	}

	// On-screen text only in desktop mode (in VR it would be drawn into the headset).
	if (!Canvas || (GEngine && GEngine->IsStereoscopic3D())) { return; }
	UFont* Font = GEngine->GetSmallFont();
	float Y = 12.f;
	auto Line = [&](const FString& Text, const FLinearColor& Color)
	{
		Canvas->SetDrawColor(Color.ToFColor(true));
		Canvas->DrawText(Font, Text, 12.f, Y, 1.2f, 1.2f);
		Y += 20.f;
	};
	Line(TEXT("OPERATOR  ") + Status, FLinearColor(0.9f, 0.9f, 0.5f));
	if (GM && !GM->GetStartError().IsEmpty())
	{
		TArray<FString> Lines;
		GM->GetStartError().ParseIntoArrayLines(Lines);
		for (const FString& L : Lines) { Line(L, FLinearColor(1.f, 0.4f, 0.3f)); }
	}
	else if (Sub && Sub->GetSequencer())
	{
		Line(FString::Printf(TEXT("Experiment %s   participant %s   session %d   seed %d"), *Sub->GetExperiment().Name,
			*Sub->GetSessionInfo().Participant, Sub->GetSessionInfo().Session, Sub->GetSessionInfo().Seed), FLinearColor(0.7f, 0.7f, 0.7f));
		Line(TEXT("Data: ") + Sub->GetOutputBasePath() + TEXT("_*"), FLinearColor(0.7f, 0.7f, 0.7f));
	}
	Line(TEXT("Keys: R recenter | F8 skip/continue | F10 abort | arrows fine-adjust"), FLinearColor(0.5f, 0.5f, 0.5f));
}
