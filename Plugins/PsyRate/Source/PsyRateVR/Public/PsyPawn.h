#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "InputActionValue.h"
#include "PsyPawn.generated.h"

class UCameraComponent;
class UMotionControllerComponent;
class UWidgetInteractionComponent;
class UStaticMeshComponent;
class UInputAction;
class UInputMappingContext;
class APsyRatingPanel;

/**
 * Participant pawn. VR (OpenXR): laser pointers on both controllers, trigger = click, thumbstick X = fine slider
 * adjustment. Desktop (no HMD, or -nohmd): mouse clicks on the world-space panel for piloting at the desk.
 * All input actions and mappings are created at runtime (no .uasset).
 *
 * Operator keys (keyboard, game window focused): R = recenter panel, F8 = skip trial / continue, F10 = abort.
 */
UCLASS()
class PSYRATEVR_API APsyPawn : public APawn
{
	GENERATED_BODY()

public:
	APsyPawn();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	void SetPanel(APsyRatingPanel* InPanel);
	/** Re-centers tracking (VR) and places the panel in front of the current head pose. */
	void Recenter();
	bool IsVR() const { return bVR; }

	/** Desktop eye height in cm. */
	UPROPERTY(EditAnywhere, Category = "PsyRate")
	float DesktopEyeHeight = 165.f;
	/** Fraction of the scale range per second at full thumbstick deflection. */
	UPROPERTY(EditAnywhere, Category = "PsyRate")
	float NudgeSpeed = 0.3f;

protected:
	virtual void BeginPlay() override;
	virtual void PawnClientRestart() override;

private:
	void CreateInput();
	void OnClickRightStarted() ;
	void OnClickRightCompleted();
	void OnClickLeftStarted();
	void OnClickLeftCompleted();
	void OnNudge(const FInputActionValue& Value);
	void OnRecenter();
	void OnSkip();
	void OnAbort();
	void UpdateLaser(UWidgetInteractionComponent* Interaction, UStaticMeshComponent* Laser, bool bActive);

	UPROPERTY(VisibleAnywhere, Category = "PsyRate") TObjectPtr<USceneComponent> Origin;
	UPROPERTY(VisibleAnywhere, Category = "PsyRate") TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere, Category = "PsyRate") TObjectPtr<UMotionControllerComponent> LeftController;
	UPROPERTY(VisibleAnywhere, Category = "PsyRate") TObjectPtr<UMotionControllerComponent> RightController;
	UPROPERTY(VisibleAnywhere, Category = "PsyRate") TObjectPtr<UWidgetInteractionComponent> LeftPointer;
	UPROPERTY(VisibleAnywhere, Category = "PsyRate") TObjectPtr<UWidgetInteractionComponent> RightPointer;
	UPROPERTY(VisibleAnywhere, Category = "PsyRate") TObjectPtr<UStaticMeshComponent> LeftLaser;
	UPROPERTY(VisibleAnywhere, Category = "PsyRate") TObjectPtr<UStaticMeshComponent> RightLaser;

	UPROPERTY() TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY() TObjectPtr<UInputAction> ClickRightAction;
	UPROPERTY() TObjectPtr<UInputAction> ClickLeftAction;
	UPROPERTY() TObjectPtr<UInputAction> NudgeAction;
	UPROPERTY() TObjectPtr<UInputAction> RecenterAction;
	UPROPERTY() TObjectPtr<UInputAction> SkipAction;
	UPROPERTY() TObjectPtr<UInputAction> AbortAction;

	TWeakObjectPtr<APsyRatingPanel> Panel;
	bool bVR = false;
	bool bPlacedPanel = false;
	float TimeSinceStart = 0.f;
};
