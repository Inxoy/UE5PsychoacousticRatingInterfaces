#include "PsyPawn.h"

#include "PsyExperimentSubsystem.h"
#include "PsyRatingPanel.h"
#include "PsySequencer.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetInteractionComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "HeadMountedDisplayFunctionLibrary.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MotionControllerComponent.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogPsyVR, Log, All);

namespace
{
	UStaticMeshComponent* MakeLaser(APawn* Owner, const TCHAR* Name, USceneComponent* Parent, UStaticMesh* Mesh)
	{
		UStaticMeshComponent* Laser = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Laser->SetupAttachment(Parent);
		Laser->SetStaticMesh(Mesh);
		Laser->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Laser->SetCastShadow(false);
		Laser->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
		return Laser;
	}
}

APsyPawn::APsyPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessPlayer = EAutoReceiveInput::Player0;

	Origin = CreateDefaultSubobject<USceneComponent>(TEXT("TrackingOrigin"));
	RootComponent = Origin;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Origin);
	Camera->bLockToHmd = true;

	LeftController = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("LeftController"));
	LeftController->SetupAttachment(Origin);
	LeftController->SetTrackingMotionSource(FName(TEXT("LeftAim")));

	RightController = CreateDefaultSubobject<UMotionControllerComponent>(TEXT("RightController"));
	RightController->SetupAttachment(Origin);
	RightController->SetTrackingMotionSource(FName(TEXT("RightAim")));

	LeftPointer = CreateDefaultSubobject<UWidgetInteractionComponent>(TEXT("LeftPointer"));
	LeftPointer->SetupAttachment(LeftController);
	LeftPointer->PointerIndex = 1;
	LeftPointer->InteractionDistance = 500.f;
	LeftPointer->TraceChannel = ECC_Visibility;

	RightPointer = CreateDefaultSubobject<UWidgetInteractionComponent>(TEXT("RightPointer"));
	RightPointer->SetupAttachment(RightController);
	RightPointer->PointerIndex = 0;
	RightPointer->InteractionDistance = 500.f;
	RightPointer->TraceChannel = ECC_Visibility;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	LeftLaser = MakeLaser(this, TEXT("LeftLaser"), LeftController, Cylinder.Object);
	RightLaser = MakeLaser(this, TEXT("RightLaser"), RightController, Cylinder.Object);
}

void APsyPawn::BeginPlay()
{
	Super::BeginPlay();

	// Tracking origin == world origin (floor at z=0), so logged poses are in tracking space and the
	// environment/floor line up regardless of where the map's player start is.
	SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);

	bVR = UHeadMountedDisplayFunctionLibrary::IsHeadMountedDisplayEnabled();
	APlayerController* PC = Cast<APlayerController>(GetController());

	if (bVR)
	{
		UHeadMountedDisplayFunctionLibrary::SetTrackingOrigin(EHMDTrackingOrigin::LocalFloor);
		UE_LOG(LogPsyVR, Display, TEXT("VR mode: %s"), *UHeadMountedDisplayFunctionLibrary::GetHMDDeviceName().ToString());
	}
	else
	{
		Camera->SetRelativeLocation(FVector(0, 0, DesktopEyeHeight));
		RightPointer->InteractionSource = EWidgetInteractionSource::Mouse;
		LeftPointer->Deactivate();
		LeftLaser->SetVisibility(false);
		RightLaser->SetVisibility(false);
		if (PC)
		{
			PC->bShowMouseCursor = true;
			PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
		}
		UE_LOG(LogPsyVR, Display, TEXT("Desktop mode (no HMD): click the panel with the mouse"));
	}

	for (UStaticMeshComponent* Laser : { LeftLaser.Get(), RightLaser.Get() })
	{
		if (UMaterialInstanceDynamic* Mat = Laser->CreateDynamicMaterialInstance(0))
		{
			Mat->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.2f, 0.6f, 1.f));
		}
	}
}

void APsyPawn::PawnClientRestart()
{
	Super::PawnClientRestart();
	CreateInput();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Sub->ClearAllMappings();
			Sub->AddMappingContext(Mapping, 0);
		}
	}
}

void APsyPawn::CreateInput()
{
	if (Mapping) { return; }
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		return A;
	};
	ClickRightAction = MakeAction(TEXT("IA_PsyClickRight"), EInputActionValueType::Boolean);
	ClickLeftAction = MakeAction(TEXT("IA_PsyClickLeft"), EInputActionValueType::Boolean);
	NudgeAction = MakeAction(TEXT("IA_PsyNudge"), EInputActionValueType::Axis1D);
	RecenterAction = MakeAction(TEXT("IA_PsyRecenter"), EInputActionValueType::Boolean);
	SkipAction = MakeAction(TEXT("IA_PsySkip"), EInputActionValueType::Boolean);
	AbortAction = MakeAction(TEXT("IA_PsyAbort"), EInputActionValueType::Boolean);

	Mapping = NewObject<UInputMappingContext>(this, TEXT("IMC_PsyRate"));
	// Several interaction profiles: the Vive Focus Vision is exposed by most OpenXR runtimes
	// (VIVE Hub / SteamVR) with a Touch-compatible profile; Index/Vive keys cover SteamVR bindings.
	for (const TCHAR* Key : { TEXT("LeftMouseButton"), TEXT("OculusTouch_Right_Trigger_Click"), TEXT("ValveIndex_Right_Trigger_Click"),
		TEXT("Vive_Right_Trigger_Click"), TEXT("MixedReality_Right_Trigger_Click"), TEXT("Gamepad_RightTrigger") })
	{
		Mapping->MapKey(ClickRightAction, FKey(Key));
	}
	for (const TCHAR* Key : { TEXT("OculusTouch_Left_Trigger_Click"), TEXT("ValveIndex_Left_Trigger_Click"), TEXT("Vive_Left_Trigger_Click"),
		TEXT("MixedReality_Left_Trigger_Click") })
	{
		Mapping->MapKey(ClickLeftAction, FKey(Key));
	}
	for (const TCHAR* Key : { TEXT("OculusTouch_Right_Thumbstick_X"), TEXT("OculusTouch_Left_Thumbstick_X"), TEXT("ValveIndex_Right_Thumbstick_X"),
		TEXT("ValveIndex_Left_Thumbstick_X"), TEXT("Vive_Right_Trackpad_X"), TEXT("MixedReality_Right_Thumbstick_X"), TEXT("Gamepad_LeftX") })
	{
		FEnhancedActionKeyMapping& M = Mapping->MapKey(NudgeAction, FKey(Key));
		M.Modifiers.Add(NewObject<UInputModifierDeadZone>(Mapping));
	}
	Mapping->MapKey(NudgeAction, EKeys::Right);
	{
		FEnhancedActionKeyMapping& M = Mapping->MapKey(NudgeAction, EKeys::Left);
		M.Modifiers.Add(NewObject<UInputModifierNegate>(Mapping));
	}
	Mapping->MapKey(RecenterAction, EKeys::R);
	Mapping->MapKey(RecenterAction, FKey(TEXT("OculusTouch_Right_Thumbstick_Click")));
	Mapping->MapKey(SkipAction, EKeys::F8);
	Mapping->MapKey(AbortAction, EKeys::F10);
}

void APsyPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	CreateInput();
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogPsyVR, Error, TEXT("Enhanced Input is not the default input component class - check Config/DefaultInput.ini"));
		return;
	}
	Input->BindAction(ClickRightAction, ETriggerEvent::Started, this, &APsyPawn::OnClickRightStarted);
	Input->BindAction(ClickRightAction, ETriggerEvent::Completed, this, &APsyPawn::OnClickRightCompleted);
	Input->BindAction(ClickLeftAction, ETriggerEvent::Started, this, &APsyPawn::OnClickLeftStarted);
	Input->BindAction(ClickLeftAction, ETriggerEvent::Completed, this, &APsyPawn::OnClickLeftCompleted);
	Input->BindAction(NudgeAction, ETriggerEvent::Triggered, this, &APsyPawn::OnNudge);
	Input->BindAction(RecenterAction, ETriggerEvent::Started, this, &APsyPawn::OnRecenter);
	Input->BindAction(SkipAction, ETriggerEvent::Started, this, &APsyPawn::OnSkip);
	Input->BindAction(AbortAction, ETriggerEvent::Started, this, &APsyPawn::OnAbort);
}

void APsyPawn::OnClickRightStarted() { RightPointer->PressPointerKey(EKeys::LeftMouseButton); }
void APsyPawn::OnClickRightCompleted() { RightPointer->ReleasePointerKey(EKeys::LeftMouseButton); }
void APsyPawn::OnClickLeftStarted() { if (bVR) { LeftPointer->PressPointerKey(EKeys::LeftMouseButton); } }
void APsyPawn::OnClickLeftCompleted() { if (bVR) { LeftPointer->ReleasePointerKey(EKeys::LeftMouseButton); } }

void APsyPawn::OnNudge(const FInputActionValue& Value)
{
	if (APsyRatingPanel* P = Panel.Get())
	{
		P->NudgeActiveItem(Value.Get<float>() * NudgeSpeed * GetWorld()->GetDeltaSeconds());
	}
}

void APsyPawn::OnRecenter() { Recenter(); }

void APsyPawn::Recenter()
{
	if (bVR)
	{
		UHeadMountedDisplayFunctionLibrary::ResetOrientationAndPosition(0.f, EOrientPositionSelector::OrientationAndPosition);
	}
	// Tracking updates the camera on the next frame; place the panel then.
	bPlacedPanel = false;
	TimeSinceStart = 0.4f;
}

void APsyPawn::OnSkip()
{
	if (UPsyExperimentSubsystem* Sub = GetGameInstance()->GetSubsystem<UPsyExperimentSubsystem>())
	{
		if (UPsySequencer* Seq = Sub->GetSequencer()) { Seq->SkipTrial(); }
	}
}

void APsyPawn::OnAbort()
{
	if (UPsyExperimentSubsystem* Sub = GetGameInstance()->GetSubsystem<UPsyExperimentSubsystem>())
	{
		if (UPsySequencer* Seq = Sub->GetSequencer()) { Seq->Abort(TEXT("operator_F10")); }
	}
}

void APsyPawn::UpdateLaser(UWidgetInteractionComponent* Interaction, UStaticMeshComponent* Laser, bool bActive)
{
	if (!bVR || !bActive)
	{
		Laser->SetVisibility(false);
		return;
	}
	const FHitResult& Hit = Interaction->GetLastHitResult();
	const float Length = Hit.bBlockingHit ? Hit.Distance : 300.f;
	Laser->SetVisibility(true);
	Laser->SetRelativeLocation(FVector(Length * 0.5f, 0, 0));
	Laser->SetRelativeScale3D(FVector(0.006f, 0.006f, Length / 100.f));
}

void APsyPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	TimeSinceStart += DeltaSeconds;
	if (!bPlacedPanel && TimeSinceStart > 0.5f && Panel.IsValid())
	{
		Panel->PlaceInFrontOf(Camera->GetComponentTransform());
		bPlacedPanel = true;
	}

	UpdateLaser(LeftPointer, LeftLaser, LeftController->IsTracked());
	UpdateLaser(RightPointer, RightLaser, RightController->IsTracked());

	if (UPsyExperimentSubsystem* Sub = GetGameInstance()->GetSubsystem<UPsyExperimentSubsystem>())
	{
		const FTransform Left = LeftController->GetComponentTransform();
		const FTransform Right = RightController->GetComponentTransform();
		Sub->ReportTrackedPoses(Camera->GetComponentTransform(),
			bVR && LeftController->IsTracked() ? &Left : nullptr,
			bVR && RightController->IsTracked() ? &Right : nullptr);
	}
}

void APsyPawn::SetPanel(APsyRatingPanel* InPanel)
{
	Panel = InPanel;
}
