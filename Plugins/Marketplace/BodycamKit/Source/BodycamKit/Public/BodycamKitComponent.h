// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Camera/CameraModifier.h"
#include "InputCoreTypes.h"
#include "MoverComponent.h"
#include "BodycamKitComponent.generated.h"

class USpotLightComponent;
class USoundBase;
class UAnimInstance;
class USkeletalMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
struct FMinimalViewInfo;
struct FPostProcessSettings;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBodycamKitFirstPersonChanged, bool, bFirstPerson);

// Body camera for the player view.
//  - true first person: the camera sits on the head bone of the full body, and a view solver (post process
//    Anim Blueprint) turns spine, neck and head toward the aim, so the mouse steers while the animation moves the view
//  - the camera lags behind look input on a spring and overshoots a little, rolls into turns, bobs with each
//    step, breathes when still, has hand-held micro jitter, and kicks on landing (and on AddJolt)
//  - wide FOV, slight fisheye (Panini), no motion blur, lens post process (M_CameraLens)
//  - a lamp that follows the view with a little lag (toggle key), hold-to-zoom
// Everything is applied through a camera modifier on the PlayerCameraManager, so it works with both a plain
// UCameraComponent and the Gameplay Cameras system the Game Animation Sample uses.
// UBodycamKitSubsystem adds this to the local player's pawn automatically (Project Settings > Plugins > Bodycam Kit,
// console: BodycamKit.Enable 0/1). Everything here is local to the owning player; nothing is replicated.
UCLASS(ClassGroup = (Camera), meta = (BlueprintSpawnableComponent))
class BODYCAMKIT_API UBodycamKitComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBodycamKitComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Bodycam")
	void SetFlashlight(bool bOn);

	UFUNCTION(BlueprintCallable, Category = "Bodycam")
	void ToggleFlashlight();

	UFUNCTION(BlueprintPure, Category = "Bodycam")
	bool IsFlashlightOn() const { return bFlashlightOn; }

	// Add a one-off jolt (pitch, yaw, roll in degrees), e.g. from damage, a shot or an explosion.
	UFUNCTION(BlueprintCallable, Category = "Bodycam")
	void AddJolt(FRotator Kick);

	// The character's body mesh: ACharacter's Mesh, otherwise (Mover pawns) the skeletal mesh that has the head bone.
	UFUNCTION(BlueprintPure, Category = "Bodycam")
	USkeletalMeshComponent* GetBodyMesh() const;

	// Extra field of view (degrees, usually negative) added in first person, e.g. from a weapon's aim down sights.
	UFUNCTION(BlueprintCallable, Category = "Bodycam")
	void SetExternalFOVOffset(float Degrees) { ExternalFOVOffset = Degrees; }

	// Keep the character in strafe (face the view) locomotion in third person too, e.g. while a weapon is drawn.
	UFUNCTION(BlueprintCallable, Category = "Bodycam")
	void SetForceStrafe(bool bOn) { bExternalStrafe = bOn; }

	// Fired when the view switches between third and first person.
	UPROPERTY(BlueprintAssignable, Category = "Bodycam")
	FBodycamKitFirstPersonChanged OnFirstPersonChanged;

	// Native: fired every camera update before the view is taken from the head, after the animation of this frame.
	// The place to update things that must sit exactly on the final pose (e.g. a weapon attached to the hands).
	FSimpleMulticastDelegate OnCameraUpdate;

	// Called by the camera modifier every camera update.
	void ApplyToView(float DeltaTime, FMinimalViewInfo& InOutPOV);
	void ApplyPostProcess(float& OutWeight, FPostProcessSettings& OutSettings);

	// Read the keys below directly from the player controller. Turn off to drive everything from your own input
	// (Enhanced Input, Blueprint) through SetFirstPerson, SetFlashlight, SetZoom and SetBodycamLook.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Input")
	bool bHandleInput = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Input")
	FKey FlashlightKey = EKeys::T;

	// Hold to zoom
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Input")
	FKey ZoomKey = EKeys::Y;

	// Zoom from your own input (used together with the key: either one zooms)
	UFUNCTION(BlueprintCallable, Category = "Bodycam")
	void SetZoom(bool bOn) { bZoomRequested = bOn; }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Input")
	FKey FirstPersonKey = EKeys::F;

	// Turns the bodycam look on/off in first person (lens, fisheye, wide FOV, procedural camera shake), leaving a
	// plain first person view. The first person camera itself (head lock, solver) stays.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Input")
	FKey BodycamLookKey = EKeys::B;

	UFUNCTION(BlueprintCallable, Category = "Bodycam")
	void SetBodycamLook(bool bOn) { bBodycamLook = bOn; }

	UFUNCTION(BlueprintCallable, Category = "Bodycam")
	void ToggleBodycamLook() { bBodycamLook = !bBodycamLook; }

	UFUNCTION(BlueprintPure, Category = "Bodycam")
	bool IsBodycamLookOn() const { return bBodycamLook; }

	// First person field of view while the bodycam look is off
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float PlainFieldOfView = 90.f;

	// How fast the bodycam look fades in/out when toggled, per second (4 = a quarter second, 0 = instant).
	// Console: BodycamKit.Look -1 (use the key) / 0 / 1
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float BodycamLookBlendSpeed = 4.f;

	// ---- first person
	// Begin play in first person
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	bool bStartInFirstPerson = false;

	UFUNCTION(BlueprintCallable, Category = "Bodycam|FirstPerson")
	void SetFirstPerson(bool bOn);

	UFUNCTION(BlueprintCallable, Category = "Bodycam|FirstPerson")
	void ToggleFirstPerson() { SetFirstPerson(!bFirstPerson); }

	UFUNCTION(BlueprintPure, Category = "Bodycam|FirstPerson")
	bool IsFirstPerson() const { return bFirstPerson; }

	// 0 = third person, 1 = first person (blends while switching). Read by the Bodycam First Person View anim node.
	UFUNCTION(BlueprintPure, Category = "Bodycam|FirstPerson")
	float GetFirstPersonAlpha() const { return FirstPersonAlpha; }

	// How much the view solver should turn the head toward the aim (0 while an animation drives the camera)
	float GetSolverAlpha() const { return FirstPersonAlpha * (1.f - AnimControlAlpha); }

	// While a montage plays (traversal, vault, mantle...) the head is
	// left to the animation and the camera follows it; afterwards the aim continues from where the head looked.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	bool bAnimationControlsCamera = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float AnimControlBlendSpeed = 8.f;

	// Body turn speed in first person (deg/s). Very high = the body turns with the mouse at once, like a classic FPS,
	// instead of waiting and turning in place. Third person keeps the original rate.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float FirstPersonTurnRate = 300.f;

	// Standing still, the body starts turning once the view is this far (deg) off its facing
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float TurnInPlaceAngle = 60.f;

	// Leave body turning to the character (strafe orientation + its turn in place animations) instead of driving the capsule
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	bool bNativeTurnInPlace = true;

	// Where the player aims (the controller's view rotation)
	UFUNCTION(BlueprintPure, Category = "Bodycam|FirstPerson")
	FRotator GetAimRotation() const;

	// The direction the character faces in its reference pose, in mesh component space (+Y for UE mannequins)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	FVector MeshForward = FVector(0.f, 1.f, 0.f);

	// Bone/socket the first person camera sits on
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	FName HeadBone = TEXT("head");

	// Eye position relative to the head bone, in the character's space at rest (X forward, Y right, Z up).
	// It is rigidly attached to the head, so it moves and turns with the head animation.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	FVector EyeOffset = FVector(9.f, 0.f, 7.f);

	// Hide the head bone in first person. Off by default: the camera sits just in front of the face, so the head
	// stays on the body (and in its shadow) without blocking the view.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	bool bHideHead = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float MinPitch = -60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float MaxPitch = 75.f;

	// How much of the head bone's animated rotation is added on top of the aim (0 = pure aim, 1 = fully head-locked)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadRotationFollow = 0.6f;

	// How much of the head's side tilt (roll) reaches the view; the sample leans the head a lot when starting to run
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadRollFollow = 0.2f;

	// "True FPS": the camera is locked to the head bone, position AND rotation, so every real head movement of the
	// animation (steps, turns, landing, lean) is the camera movement. The view solver keeps the head on the aim, so
	// the mouse still steers. The filtered/synthetic camera motion below is turned off in this mode (no double motion).
	// HeadRotationFollow / HeadRollFollow / HeadMotionFilterSpeed / IdleEyeFollow are not used while this is on.
	// Console: BodycamKit.HeadLock -1 (use this) / 0 / 1
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson|HeadLock")
	bool bLockCameraToHead = true;

	// How much of the head's side tilt reaches the view in head lock (1 = all of it, like a camera bolted to the head).
	// The sample's turn-in-place and step animations tilt the head a lot (often 10+ degrees), so half is kept by default.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson|HeadLock", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadLockRollFollow = 0.5f;

	// The head may look at most this far (deg) from the aim. Where the view solver can't reach the aim (pitch/yaw
	// limits) the view stays near the crosshair instead of following the stuck head.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson|HeadLock", meta = (ClampMin = "0", ClampMax = "90"))
	float HeadLockMaxDeviation = 12.f;

	// Share of the procedural bodycam motion (look lag, step bob, breath, jitter, landing dip) kept in head lock.
	// 0 = only the animation moves the camera. Jolts from AddJolt (hits, shots) always apply.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson|HeadLock", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadLockSyntheticMotion = 0.f;

	UFUNCTION(BlueprintPure, Category = "Bodycam|FirstPerson|HeadLock")
	bool IsCameraLockedToHead() const;

	// Set by the view solver (game thread, anim PreUpdate): world rotation from where it can turn the head to the
	// real aim. Identity while the head can reach the aim.
	void SetSolverUnreached(const FQuat& Q) { SolverUnreached = Q; }

	// How fast the camera blends between third and first person
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float FirstPersonBlendSpeed = 0.f; // 0 = instant cut

	// Bool variable on the character Blueprint that switches the character to strafe (face the camera) locomotion.
	// Set while in first person so the body, head and aim offset follow the view with the character's own animation.
	// Looked up by name (also inside Blueprint struct variables); nothing happens if the pawn has no such variable.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	FName StrafeVariable = TEXT("WantsToStrafe");

	// Post-process AnimBP with the first person view solver (spine/neck/head turn toward the aim).
	// Put on the character mesh while the bodycam is active. Empty = the one from the project settings, which the
	// editor module builds for the sample's mannequin. It replaces the mesh's own post process Anim Blueprint, so
	// the built one runs that as a linked graph after the solver.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	TSoftClassPtr<UAnimInstance> FirstPersonAnimBP;

	// How fast the head's slow movement is filtered out; only the quick head motion (steps, landing, turns) shakes the view
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float HeadMotionFilterSpeed = 3.f;

	// How tightly the eye follows the head while standing still (low = idle sway is smoothed out)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float IdleEyeFollow = 0.f;

	// Lens near clip (cm) in first person: geometry closer than this to the lens is not drawn, so the camera can sit
	// at the eyes without showing the inside of the collar and shoulders
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float FirstPersonNearClip = 5.f;

	// In first person, show the player a copy of the body with the neck and head collapsed, so the camera never
	// looks into the collar. Others, shadows and the real head stay untouched.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	bool bHideNeckForOwner = true;

	// ---- motion
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	bool bMotionEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float MotionScale = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float LookLag = 0.03f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float LagStiffness = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float LagDamping = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float MaxLagDegrees = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float TurnRoll = 0.004f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float StrafeRoll = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float StrideLength = 75.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float StepBobUp = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float StepSway = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float StepRoll = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float StepPitch = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float LookParallax = 0.01f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float MaxParallax = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float ParallaxSpeed = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float BreathAmount = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float Jitter = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float WalkSpeed = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float RunSpeed = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float LandingJolt = 4.f;

	// The view sinks on landing (cm at a hard landing) and springs back up.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float LandingDip = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Motion")
	float LandingDipStiffness = 90.f;

	// Keeps the first person camera out of walls by tracing from the neck to the eye.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	bool bCameraCollision = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	float CameraCollisionRadius = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|FirstPerson")
	FName NeckBone = TEXT("neck_01");

	// ---- lens
	// Wide body-camera field of view (0 keeps the camera's own FOV)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float FieldOfView = 100.f;

	// Lens post process material (scalar parameters: EdgeStart, EdgeRange, Darkness, BlurSize, Fringe, DirtAmount,
	// OffsetX, OffsetY). Empty = the one from the project settings, which the editor module builds.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	TSoftObjectPtr<UMaterialInterface> LensMaterial;

	// Negative = keep the material's value.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensEdgeStart = 0.68f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensEdgeRange = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensDarkness = 0.8f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensBlurSize = 6.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensFringe = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensDirt = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensSlide = 0.00025f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensSlideMax = 0.07f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float LensSlideSpeed = 7.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens", meta = (ClampMin = "0", ClampMax = "1"))
	float FisheyeAmount = 0.45f;

	// Engine lens effects on top of the lens material: colour fringe toward the edges, glow, grain
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float ChromaticAberration = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float ChromaticAberrationStart = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float BloomBoost = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	float FilmGrain = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Lens")
	bool bDisableMotionBlur = true;

	// ---- zoom
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Zoom")
	float ZoomFOVOffset = -35.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Zoom")
	float ZoomInterpSpeed = 8.f;

	// ---- lamp
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Flashlight")
	float FlashlightIntensity = 8000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Flashlight")
	float FlashlightRange = 3500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Flashlight")
	float FlashlightInnerCone = 14.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Flashlight")
	float FlashlightOuterCone = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Flashlight")
	float FlashlightFollowSpeed = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bodycam|Flashlight")
	TObjectPtr<USoundBase> FlashlightSound;

private:
	UPROPERTY(Transient)
	TObjectPtr<USpotLightComponent> Lamp;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LensMID;

	UPROPERTY(Transient)
	TObjectPtr<class UBodycamKitCameraModifier> Modifier;

	bool bFlashlightOn = false;
	bool bBodycamLook = true;
	float BodycamLookAlpha = 1.f;
	bool bFirstPerson = false;
	float FirstPersonAlpha = 0.f;
	float AnimControlAlpha = 0.f;
	bool bHaveHeadLook = false;
	FQuat HeadLook = FQuat::Identity;
	FQuat SolverUnreached = FQuat::Identity;
	float AppliedPanini = -1.f;
	bool bSavedStrafe = false;
	TWeakObjectPtr<USkeletalMeshComponent> SolverMesh;
	float SavedTurnRate = -1.f;
	void SetFastTurn(bool bOn);
	float BodyTargetYaw = 0.f;
	bool bTurningInPlace = false;
	bool bHoldingBodyYaw = false;
	bool bStrafeForced = false;
	float SavedNearClip = -1.f;
	FVector EyeRelSmoothed = FVector::ZeroVector;
	bool bHaveEyeRel = false;
	bool bDriveBodyYaw = false;

	// Mover: turn the body toward the view inside the movement simulation (setting the actor rotation fights Mover)
	UFUNCTION()
	void OnMoverProcessMove(const FMoverTickStartData& StartState, const FMoverTimeStep& TimeStep, FProposedMove& OutProposedMove);
	bool bHaveHeadSmoothed = false;
	FQuat HeadSmoothed = FQuat::Identity;
	void SetStrafe(bool bFP);
	float ExternalFOVOffset = 0.f;
	bool bExternalStrafe = false;
	bool bZoomRequested = false;
	void SetHeadHidden(bool bHidden);
	void SetOwnerViewProxy(bool bOn);
	void UpdateOwnerViewProxy();
public:
	// physics drives the body (ragdoll)
	bool IsRagdolling() const;
private:
	UPROPERTY(Transient)
	TObjectPtr<class UPoseableMeshComponent> OwnerProxy;
	float ZoomAlpha = 0.f;
	FRotator LampRotation = FRotator::ZeroRotator;

	bool bHaveLastView = false;
	FRotator LastView = FRotator::ZeroRotator;
	FRotator LastCamView = FRotator::ZeroRotator;
	FVector2D Lag = FVector2D::ZeroVector;
	FVector2D LagVel = FVector2D::ZeroVector;
	float RollSmoothed = 0.f;
	FVector2D LensOffset = FVector2D::ZeroVector;
	FVector2D ParallaxSmoothed = FVector2D::ZeroVector;
	FVector JoltRot = FVector::ZeroVector;
	FVector JoltVel = FVector::ZeroVector;
	float StepPhase = 0.f;
	float MoveBlend = 0.f;
	float Time = 0.f;
	bool bWasFalling = false;
	float FallSpeed = 0.f;
	float DipZ = 0.f;
	float DipVel = 0.f;
};

UCLASS()
class BODYCAMKIT_API UBodycamKitCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

	TWeakObjectPtr<UBodycamKitComponent> Bodycam;
	APlayerCameraManager* GetOwner() const { return CameraOwner; }
};
