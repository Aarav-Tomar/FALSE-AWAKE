// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#include "BodycamKitComponent.h"

#include "Animation/AnimInstance.h"
#include "BodycamKitLog.h"
#include "BodycamKitSettings.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "Engine/SkinnedAsset.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MoverComponent.h"
#include "ReferenceSkeleton.h"
#include "Sound/SoundBase.h"

static TAutoConsoleVariable<int32> CVarBodycamKitForceFP(TEXT("BodycamKit.ForceFirstPerson"), -1, TEXT("-1 = use the key, 0/1 = force third/first person"));
static TAutoConsoleVariable<int32> CVarBodycamKitLook(TEXT("BodycamKit.Look"), -1, TEXT("-1 = use the key, 0/1 = force the bodycam look off/on"));
static TAutoConsoleVariable<int32> CVarBodycamKitHeadLock(TEXT("BodycamKit.HeadLock"), -1, TEXT("-1 = use bLockCameraToHead, 0/1 = camera filtered / locked to the head"));

bool UBodycamKitComponent::IsCameraLockedToHead() const
{
	const int32 Force = CVarBodycamKitHeadLock.GetValueOnGameThread();
	return Force < 0 ? bLockCameraToHead : Force != 0;
}

// The body mesh: ACharacter's Mesh, otherwise (Mover pawns) the skeletal mesh that has the head bone and an AnimBP
USkeletalMeshComponent* UBodycamKitComponent::GetBodyMesh() const
{
	if (const ACharacter* Char = Cast<ACharacter>(GetOwner()))
	{
		return Char->GetMesh();
	}
	TArray<USkeletalMeshComponent*> Meshes;
	if (GetOwner())
	{
		GetOwner()->GetComponents(Meshes);
	}
	USkeletalMeshComponent* Fallback = nullptr;
	for (USkeletalMeshComponent* M : Meshes)
	{
		if (M && M->GetBoneIndex(HeadBone) != INDEX_NONE)
		{
			if (M->GetAnimInstance())
			{
				return M;
			}
			Fallback = Fallback ? Fallback : M;
		}
	}
	return Fallback;
}

// The sample keeps WantsToStrafe either on the pawn or inside a Blueprint struct (Mover: InputState.WantsToStrafe_N_GUID)
static bool FindBoolVar(UObject* Obj, const FString& Prefix, const FBoolProperty*& OutProp, void*& OutContainer)
{
	auto Matches = [&Prefix](const FProperty* P) { const FString N = P->GetName(); return N == Prefix || N.StartsWith(Prefix + TEXT("_")); };
	for (TFieldIterator<FProperty> It(Obj->GetClass()); It; ++It)
	{
		if (const FBoolProperty* B = CastField<FBoolProperty>(*It); B && Matches(B))
		{
			OutProp = B;
			OutContainer = Obj;
			return true;
		}
	}
	for (TFieldIterator<FStructProperty> It(Obj->GetClass()); It; ++It)
	{
		for (TFieldIterator<FBoolProperty> In(It->Struct); In; ++In)
		{
			if (Matches(*In))
			{
				OutProp = *In;
				OutContainer = It->ContainerPtrToValuePtr<void>(Obj);
				return true;
			}
		}
	}
	return false;
}

UBodycamKitComponent::UBodycamKitComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UBodycamKitComponent::BeginPlay()
{
	Super::BeginPlay();
	UE_LOG(LogBodycamKit, Verbose, TEXT("%s begins on %s"), *GetName(), *GetNameSafe(GetOwner()));

	const UBodycamKitSettings* Settings = UBodycamKitSettings::Get();
	const TSoftObjectPtr<UMaterialInterface>& LensPath = LensMaterial.IsNull() ? Settings->LensMaterial : LensMaterial;
	const TSoftClassPtr<UAnimInstance>& SolverPath = FirstPersonAnimBP.IsNull() ? Settings->FirstPersonAnimBP : FirstPersonAnimBP;

	if (UMaterialInterface* Mat = LensPath.IsNull() ? nullptr : LensPath.LoadSynchronous())
	{
		LensMID = UMaterialInstanceDynamic::Create(Mat, this);
		auto Set = [this](const TCHAR* Name, float V)
		{
			if (V >= 0.f)
			{
				LensMID->SetScalarParameterValue(FName(Name), V);
			}
		};
		Set(TEXT("EdgeStart"), LensEdgeStart);
		Set(TEXT("EdgeRange"), LensEdgeRange);
		Set(TEXT("Darkness"), LensDarkness);
		Set(TEXT("BlurSize"), LensBlurSize);
		Set(TEXT("Fringe"), LensFringe);
		Set(TEXT("DirtAmount"), LensDirt);
	}
	else
	{
		UE_LOG(LogBodycamKit, Warning, TEXT("Lens material '%s' not found: the view has no lens effect. Run BodycamKit.RebuildAssets in the editor or set Lens Material."), *LensPath.ToString());
	}

	// first person view solver runs as the mesh's post-process AnimBP (idle in third person)
	{
		USkeletalMeshComponent* Mesh = GetBodyMesh();
		UClass* Solver = SolverPath.IsNull() ? nullptr : SolverPath.LoadSynchronous();
		if (Mesh && Solver)
		{
			Mesh->SetOverridePostProcessAnimBP(Solver);
			SolverMesh = Mesh;
		}
		else if (!Mesh)
		{
			UE_LOG(LogBodycamKit, Warning, TEXT("%s has no skeletal mesh with a '%s' bone: first person will not work. Set Head Bone to your skeleton's head."), *GetNameSafe(GetOwner()), *HeadBone.ToString());
		}
		else
		{
			UE_LOG(LogBodycamKit, Warning, TEXT("First person Anim Blueprint '%s' not found: the head will not follow the aim. Run BodycamKit.RebuildAssets in the editor or set First Person Anim BP."), *SolverPath.ToString());
		}
	}

	if (AActor* Owner = GetOwner())
	{
		Lamp = NewObject<USpotLightComponent>(Owner, TEXT("BodycamLamp"));
		Lamp->SetupAttachment(Owner->GetRootComponent());
		Lamp->RegisterComponent();
		Lamp->SetUsingAbsoluteLocation(true);
		Lamp->SetUsingAbsoluteRotation(true);
		Lamp->SetIntensity(FlashlightIntensity);
		Lamp->SetAttenuationRadius(FlashlightRange);
		Lamp->SetInnerConeAngle(FlashlightInnerCone);
		Lamp->SetOuterConeAngle(FlashlightOuterCone);
		Lamp->SetCastShadows(true);
		Lamp->SetVisibility(false);
	}

	if (bStartInFirstPerson)
	{
		SetFirstPerson(true);
	}
}

void UBodycamKitComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	UE_LOG(LogBodycamKit, Verbose, TEXT("%s ends on %s (first person: %d)"), *GetName(), *GetNameSafe(GetOwner()), bFirstPerson ? 1 : 0);
	if (bStrafeForced)
	{
		SetStrafe(false);
		bStrafeForced = false;
	}
	if (bFirstPerson)
	{
		SetHeadHidden(false);
		SetOwnerViewProxy(false);
		SetFastTurn(false);
		bDriveBodyYaw = false;
		bFirstPerson = false;
	}
	if (Lamp)
	{
		Lamp->DestroyComponent();
		Lamp = nullptr;
	}
	if (OwnerProxy)
	{
		OwnerProxy->DestroyComponent();
		OwnerProxy = nullptr;
	}
	if (USkeletalMeshComponent* Mesh = SolverMesh.Get())
	{
		Mesh->SetOverridePostProcessAnimBP(nullptr);
	}
	if (SavedNearClip >= 0.f)
	{
		GNearClippingPlane = SavedNearClip;
		SavedNearClip = -1.f;
	}
	if (AppliedPanini > 0.f)
	{
		if (IConsoleVariable* Panini = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Upscale.Panini.D")))
		{
			Panini->Set(0.f, ECVF_SetByCode);
		}
	}
	if (Modifier)
	{
		if (APlayerCameraManager* PCM = Modifier->GetOwner())
		{
			PCM->RemoveCameraModifier(Modifier);
		}
		Modifier = nullptr;
	}
	Super::EndPlay(Reason);
}

void UBodycamKitComponent::SetFlashlight(bool bOn)
{
	if (bFlashlightOn == bOn)
	{
		return;
	}
	bFlashlightOn = bOn;
	if (Lamp)
	{
		Lamp->SetVisibility(bOn);
	}
	if (FlashlightSound)
	{
		UGameplayStatics::PlaySound2D(this, FlashlightSound);
	}
}

void UBodycamKitComponent::ToggleFlashlight()
{
	SetFlashlight(!bFlashlightOn);
}

void UBodycamKitComponent::SetFirstPerson(bool bOn)
{
	if (bFirstPerson == bOn)
	{
		return;
	}
	bFirstPerson = bOn;
	AnimControlAlpha = 0.f;
	SetFastTurn(bOn && !bNativeTurnInPlace);
	SetHeadHidden(bOn && bHideHead);
	SetOwnerViewProxy(bOn);
	bHaveHeadSmoothed = false;
	UE_LOG(LogBodycamKit, Verbose, TEXT("%s on %s: %s person"), *GetName(), *GetNameSafe(GetOwner()), bOn ? TEXT("first") : TEXT("third"));
	OnFirstPersonChanged.Broadcast(bOn);
}

FRotator UBodycamKitComponent::GetAimRotation() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const AController* C = Pawn ? Pawn->GetController() : nullptr;
	return C ? C->GetControlRotation() : (Pawn ? Pawn->GetActorRotation() : FRotator::ZeroRotator);
}

void UBodycamKitComponent::SetFastTurn(bool bOn)
{
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	if (UMoverComponent* Mover = Owner->FindComponentByClass<UMoverComponent>())
	{
		if (UCommonLegacyMovementSettings* S = Mover->FindSharedSettings_Mutable<UCommonLegacyMovementSettings>())
		{
			if (bOn)
			{
				SavedTurnRate = S->TurningRate;
				S->TurningRate = FirstPersonTurnRate;
			}
			else if (SavedTurnRate >= 0.f)
			{
				S->TurningRate = SavedTurnRate;
			}
		}
		if (bOn)
		{
			FMover_ProcessGeneratedMovement Ev;
			Ev.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(UBodycamKitComponent, OnMoverProcessMove));
			Mover->BindProcessGeneratedMovement(Ev);
		}
		else
		{
			Mover->UnbindProcessGeneratedMovement();
		}
	}
	else if (ACharacter* Char = Cast<ACharacter>(Owner))
	{
		if (UCharacterMovementComponent* Move = Char->GetCharacterMovement())
		{
			if (bOn)
			{
				SavedTurnRate = Move->RotationRate.Yaw;
				Move->RotationRate.Yaw = FirstPersonTurnRate;
			}
			else if (SavedTurnRate >= 0.f)
			{
				Move->RotationRate.Yaw = SavedTurnRate;
			}
		}
	}
}

void UBodycamKitComponent::OnMoverProcessMove(const FMoverTickStartData& StartState, const FMoverTimeStep& TimeStep, FProposedMove& OutProposedMove)
{
	const AActor* Owner = GetOwner();
	if (!bDriveBodyYaw || !Owner || TimeStep.StepMs <= 0.f)
	{
		return;
	}
	const float Dt = TimeStep.StepMs * 0.001f;
	const float Delta = FRotator::NormalizeAxis(BodyTargetYaw - Owner->GetActorRotation().Yaw);
	const float Rate = FMath::Clamp(Delta / Dt, -FirstPersonTurnRate, FirstPersonTurnRate);
	OutProposedMove.AngularVelocityDegrees = FVector(0.f, 0.f, Rate);
}

void UBodycamKitComponent::SetStrafe(bool bFP)
{
	const FBoolProperty* Prop = nullptr;
	void* Container = nullptr;
	if (!GetOwner() || !FindBoolVar(GetOwner(), StrafeVariable.ToString(), Prop, Container))
	{
		return;
	}
	if (bFP)
	{
		bSavedStrafe = Prop->GetPropertyValue_InContainer(Container);
		Prop->SetPropertyValue_InContainer(Container, true);
	}
	else
	{
		Prop->SetPropertyValue_InContainer(Container, bSavedStrafe);
	}
}

void UBodycamKitComponent::SetHeadHidden(bool bHidden)
{
	AActor* Owner = GetOwner();
	if (!Owner || HeadBone.IsNone())
	{
		return;
	}
	TArray<USkeletalMeshComponent*> Meshes;
	Owner->GetComponents(Meshes);
	for (USkeletalMeshComponent* M : Meshes)
	{
		if (M && M->GetBoneIndex(HeadBone) != INDEX_NONE)
		{
			if (bHidden)
			{
				M->HideBoneByName(HeadBone, PBO_None);
			}
			else
			{
				M->UnHideBoneByName(HeadBone);
			}
		}
	}
}

void UBodycamKitComponent::SetOwnerViewProxy(bool bOn)
{
	USkeletalMeshComponent* Body = GetBodyMesh();
	if (!Body || !bHideNeckForOwner)
	{
		return;
	}
	if (bOn && !OwnerProxy)
	{
		// the player sees a copy of the body with neck and head collapsed (no inside of the collar in view);
		// everyone else, shadows and reflections still get the full body
		OwnerProxy = NewObject<UPoseableMeshComponent>(GetOwner(), TEXT("BodycamOwnerProxy"));
		OwnerProxy->SetSkinnedAssetAndUpdate(Body->GetSkinnedAsset());
		for (int32 i = 0; i < Body->GetNumMaterials(); ++i)
		{
			OwnerProxy->SetMaterial(i, Body->GetMaterial(i));
		}
		OwnerProxy->SetupAttachment(Body);
		OwnerProxy->SetOnlyOwnerSee(true);
		OwnerProxy->SetCastShadow(false);
		OwnerProxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OwnerProxy->RegisterComponent();
		OwnerProxy->SetRelativeTransform(FTransform::Identity);
		if (OwnerProxy->GetBoneIndex(NeckBone) != INDEX_NONE)
		{
			OwnerProxy->HideBoneByName(NeckBone, PBO_None);
		}
	}
	if (OwnerProxy)
	{
		OwnerProxy->SetVisibility(bOn);
	}
	Body->SetOwnerNoSee(bOn);
	Body->bCastHiddenShadow = true;
	Body->MarkRenderStateDirty();
}

void UBodycamKitComponent::UpdateOwnerViewProxy()
{
	USkeletalMeshComponent* Body = GetBodyMesh();
	if (!OwnerProxy || !Body || !OwnerProxy->IsVisible())
	{
		return;
	}
	if (IsRagdolling())
	{
		// physics moves the bodies in world space; the copied local pose lags behind it, so take every bone
		// where physics put it (parents come first, so each child is solved under its moved parent)
		const FReferenceSkeleton& Ref = Body->GetSkinnedAsset()->GetRefSkeleton();
		for (int32 i = 0; i < Ref.GetNum(); ++i)
		{
			OwnerProxy->SetBoneTransformByName(Ref.GetBoneName(i), Body->GetBoneTransform(i), EBoneSpaces::WorldSpace);
		}
		return;
	}
	OwnerProxy->CopyPoseFromSkeletalComponent(Body);
}

bool UBodycamKitComponent::IsRagdolling() const
{
	// Mover pawns: ragdoll is a movement mode. Their bodies may simulate all the time on top of the animation
	// (the sample's ragdoll pawn uses a "Physical Animation" profile while standing), so physics alone doesn't mean ragdoll:
	// treating it as one handed the view to the head every frame and the mouse did nothing.
	if (const UMoverComponent* Mover = GetOwner() ? GetOwner()->FindComponentByClass<UMoverComponent>() : nullptr)
	{
		return Mover->GetMovementModeName().ToString().Contains(TEXT("Ragdoll"));
	}
	const USkeletalMeshComponent* Body = GetBodyMesh();
	return Body && (Body->IsSimulatingPhysics(TEXT("pelvis")) || Body->IsSimulatingPhysics(HeadBone));
}

void UBodycamKitComponent::AddJolt(FRotator Kick)
{
	// feed the jolt spring as a velocity so it snaps and then settles
	JoltVel += FVector(Kick.Pitch, Kick.Yaw, Kick.Roll) * 18.f;
}

void UBodycamKitComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!PC || !PC->IsLocalController())
	{
		return;
	}

	// hook into the camera manager (the pawn may be possessed after BeginPlay)
	if (PC->PlayerCameraManager && (!Modifier || Modifier->GetOwner() != PC->PlayerCameraManager))
	{
		Modifier = Cast<UBodycamKitCameraModifier>(PC->PlayerCameraManager->AddNewCameraModifier(UBodycamKitCameraModifier::StaticClass()));
		if (Modifier)
		{
			Modifier->Bodycam = this;
		}
	}

	if (bHandleInput)
	{
		if (PC->WasInputKeyJustPressed(FlashlightKey))
		{
			ToggleFlashlight();
		}
		if (PC->WasInputKeyJustPressed(FirstPersonKey))
		{
			UE_LOG(LogBodycamKit, Verbose, TEXT("%s: first person key %s pressed"), *GetNameSafe(GetOwner()), *FirstPersonKey.ToString());
			ToggleFirstPerson();
		}
		if (PC->WasInputKeyJustPressed(BodycamLookKey))
		{
			ToggleBodycamLook();
		}
	}
	if (const int32 ForceLook = CVarBodycamKitLook.GetValueOnGameThread(); ForceLook >= 0)
	{
		SetBodycamLook(ForceLook != 0);
	}
	BodycamLookAlpha = BodycamLookBlendSpeed > 0.f ? FMath::FInterpConstantTo(BodycamLookAlpha, bBodycamLook ? 1.f : 0.f, DeltaTime, BodycamLookBlendSpeed)
		: (bBodycamLook ? 1.f : 0.f);
	if (const int32 Force = CVarBodycamKitForceFP.GetValueOnGameThread(); Force >= 0)
	{
		SetFirstPerson(Force != 0);
	}
	// strafe mode (body faces the view, turns in place with its own animations) while in first person or while
	// asked for through SetForceStrafe; the player's own setting comes back afterwards
	{
		const bool bWantStrafe = bFirstPerson || bExternalStrafe;
		if (bWantStrafe != bStrafeForced)
		{
			SetStrafe(bWantStrafe);
			bStrafeForced = bWantStrafe;
		}
	}
	FirstPersonAlpha = FirstPersonBlendSpeed > 0.f ? FMath::FInterpTo(FirstPersonAlpha, bFirstPerson ? 1.f : 0.f, DeltaTime, FirstPersonBlendSpeed) : (bFirstPerson ? 1.f : 0.f);
	if (!bFirstPerson && FirstPersonAlpha < 0.001f)
	{
		FirstPersonAlpha = 0.f;
	}

	// near clip and fisheye only in first person
	{
		const bool bWantNear = FirstPersonAlpha > 0.5f && FirstPersonNearClip > 0.f;
		if (bWantNear && SavedNearClip < 0.f)
		{
			SavedNearClip = GNearClippingPlane;
			GNearClippingPlane = FirstPersonNearClip;
		}
		else if (!bWantNear && SavedNearClip >= 0.f)
		{
			GNearClippingPlane = SavedNearClip;
			SavedNearClip = -1.f;
		}
	}
	const float WantPanini = FMath::Clamp(FisheyeAmount, 0.f, 1.f) * FirstPersonAlpha * BodycamLookAlpha;
	if (FMath::Abs(WantPanini - AppliedPanini) > 0.002f || (WantPanini == 0.f && AppliedPanini != 0.f))
	{
		if (IConsoleVariable* Panini = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Upscale.Panini.D")))
		{
			Panini->Set(WantPanini, ECVF_SetByCode);
		}
		AppliedPanini = WantPanini;
	}
	// keep the character in strafe mode while in first person (its own input may toggle it)
	if (bFirstPerson)
	{
		const FBoolProperty* StrafeProp = nullptr;
		void* StrafeContainer = nullptr;
		if (FindBoolVar(Pawn, StrafeVariable.ToString(), StrafeProp, StrafeContainer))
		{
			StrafeProp->SetPropertyValue_InContainer(StrafeContainer, true);
		}

		// animation-driven moments (montages: traversal, vault, mantle): hand the view to the head
		const USkeletalMeshComponent* BodyMesh = GetBodyMesh();
		const UAnimInstance* BodyAnim = BodyMesh ? BodyMesh->GetAnimInstance() : nullptr;
		// ragdoll: the camera is strapped to the head, it looks wherever the head looks
		const bool bAnimDriven = IsRagdolling() || (bAnimationControlsCamera && BodyAnim && BodyAnim->IsAnyMontagePlaying());
		AnimControlAlpha = FMath::FInterpTo(AnimControlAlpha, bAnimDriven ? 1.f : 0.f, DeltaTime, AnimControlBlendSpeed);
		if (AnimControlAlpha < 0.001f && !bAnimDriven)
		{
			AnimControlAlpha = 0.f;
		}
		if (AnimControlAlpha > 0.f && bHaveHeadLook)
		{
			// pull the aim along with the head so nothing snaps back when the animation ends
			const FRotator Look = HeadLook.Rotator();
			const FQuat Ctl = PC->GetControlRotation().Quaternion();
			FRotator NewCtl = FQuat::Slerp(Ctl, FRotator(Look.Pitch, Look.Yaw, 0.f).Quaternion(), AnimControlAlpha).Rotator();
			NewCtl.Roll = 0.f;
			PC->SetControlRotation(NewCtl);
		}

		// the body turns with the view at once (classic FPS); not while an animation drives the head
		// The body follows the view gradually (rate in OnMoverProcessMove). Standing still it waits until the view
		// is TurnInPlaceAngle off, then turns all the way round, like the sample's turn in place; moving it always follows.
		{
			const float CtlYaw = PC->GetControlRotation().Yaw;
			const float Off = FMath::Abs(FRotator::NormalizeAxis(CtlYaw - GetOwner()->GetActorRotation().Yaw));
			const bool bMoving = GetOwner()->GetVelocity().Size2D() > 20.f;
			if (bMoving || Off > TurnInPlaceAngle)
			{
				bTurningInPlace = true;
			}
			else if (Off < 3.f)
			{
				bTurningInPlace = false;
			}
			if (bTurningInPlace)
			{
				BodyTargetYaw = CtlYaw;
			}
			else if (!bHoldingBodyYaw)
			{
				// hold the current facing; otherwise Mover turns the body back toward its own old orientation intent
				BodyTargetYaw = GetOwner()->GetActorRotation().Yaw;
			}
			bHoldingBodyYaw = !bTurningInPlace;
		}
		bDriveBodyYaw = AnimControlAlpha <= 0.f && !bNativeTurnInPlace;

		// clamp pitch; the body itself is turned toward the view by the character's strafe mode (never set the rotation
		// directly: Mover owns it and fights back, which made the pawn spin)
		FRotator Ctl = PC->GetControlRotation();
		const float Pitch = FRotator::NormalizeAxis(Ctl.Pitch);
		if (Pitch < MinPitch || Pitch > MaxPitch)
		{
			Ctl.Pitch = FMath::Clamp(Pitch, MinPitch, MaxPitch);
			PC->SetControlRotation(Ctl);
		}
	}

	const float ZoomTarget = (bZoomRequested || (bHandleInput && PC->IsInputKeyDown(ZoomKey))) ? 1.f : 0.f;
	ZoomAlpha = FMath::FInterpTo(ZoomAlpha, ZoomTarget, DeltaTime, ZoomInterpSpeed);
}

void UBodycamKitComponent::ApplyPostProcess(float& OutWeight, FPostProcessSettings& OutSettings)
{
	// the bodycam look is first person only
	OutWeight = FirstPersonAlpha * BodycamLookAlpha;
	if (OutWeight <= 0.f)
	{
		return;
	}
	if (bDisableMotionBlur)
	{
		OutSettings.bOverride_MotionBlurAmount = true;
		OutSettings.MotionBlurAmount = 0.f;
	}
	OutSettings.bOverride_SceneFringeIntensity = true;
	OutSettings.SceneFringeIntensity = ChromaticAberration;
	OutSettings.bOverride_ChromaticAberrationStartOffset = true;
	OutSettings.ChromaticAberrationStartOffset = ChromaticAberrationStart;
	OutSettings.bOverride_BloomIntensity = true;
	OutSettings.BloomIntensity = 0.675f * BloomBoost;
	OutSettings.bOverride_FilmGrainIntensity = true;
	OutSettings.FilmGrainIntensity = FilmGrain;
	if (LensMID)
	{
		OutSettings.AddBlendable(LensMID, FirstPersonAlpha);
	}
}

void UBodycamKitComponent::ApplyToView(float Dt, FMinimalViewInfo& POV)
{
	UpdateOwnerViewProxy();
	OnCameraUpdate.Broadcast();
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const AController* Ctrl = Pawn ? Pawn->GetController() : nullptr;
	if (!Pawn || !Ctrl)
	{
		return;
	}

	// ---- first person: the view is rigidly attached to the head bone
	const float TPSFOV = POV.FOV;
	const bool bHeadLock = IsCameraLockedToHead();
	if (FirstPersonAlpha > 0.f)
	{
		const USkeletalMeshComponent* HeadMesh = GetBodyMesh();
		const USkinnedAsset* Asset = HeadMesh ? HeadMesh->GetSkinnedAsset() : nullptr;
		const int32 HeadIndex = Asset ? Asset->GetRefSkeleton().FindBoneIndex(HeadBone) : INDEX_NONE;
		if (HeadIndex != INDEX_NONE)
		{
			// head bone in component space at the reference pose
			const FReferenceSkeleton& Ref = Asset->GetRefSkeleton();
			FTransform RefHeadCS = FTransform::Identity;
			for (int32 i = HeadIndex; i != INDEX_NONE; i = Ref.GetParentIndex(i))
			{
				RefHeadCS = RefHeadCS * Ref.GetRefBonePose()[i];
			}
			// eye offset expressed in head-bone space, so it follows every head movement
			const FVector EyeLocal = RefHeadCS.GetRotation().UnrotateVector(FRotationMatrix::MakeFromX(MeshForward.GetSafeNormal()).ToQuat().RotateVector(EyeOffset));
			const FTransform HeadWS = HeadMesh->GetSocketTransform(HeadBone, RTS_World);
			FVector Eye = HeadWS.GetLocation() + HeadWS.GetRotation().RotateVector(EyeLocal);

			// optional: follow the head loosely while standing (0 = camera locked to the head)
			if (IdleEyeFollow > 0.f && !bHeadLock)
			{
				const FTransform ActorTM = Pawn->GetActorTransform();
				const FVector Rel = ActorTM.InverseTransformPosition(Eye);
				const float Dts = GetWorld()->GetDeltaSeconds();
				const float Speed2D = Pawn->GetVelocity().Size2D();
				const float Follow = (AnimControlAlpha > 0.f) ? 30.f : FMath::GetMappedRangeValueClamped(FVector2D(10.f, 150.f), FVector2D(IdleEyeFollow, 14.f), Speed2D);
				if (!bHaveEyeRel || FVector::DistSquared(Rel, EyeRelSmoothed) > FMath::Square(60.f))
				{
					EyeRelSmoothed = Rel;
					bHaveEyeRel = true;
				}
				EyeRelSmoothed = FMath::VInterpTo(EyeRelSmoothed, Rel, Dts, Follow);
				Eye = ActorTM.TransformPosition(EyeRelSmoothed);
			}

			// keep the eye out of walls: sweep from the neck (always inside the capsule) to the eye
			if (bCameraCollision && HeadMesh->DoesSocketExist(NeckBone))
			{
				const FVector Neck = HeadMesh->GetSocketLocation(NeckBone);
				FCollisionQueryParams Q(SCENE_QUERY_STAT(BodycamEye), false, Pawn);
				FHitResult Hit;
				if (GetWorld()->SweepSingleByChannel(Hit, Neck, Eye, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(CameraCollisionRadius), Q))
				{
					Eye = Hit.Location;
				}
			}

			// animated head rotation relative to its rest pose, in world space
			const FQuat HeadCS = HeadMesh->GetSocketTransform(HeadBone, RTS_Component).GetRotation();
			const FQuat CompWS = HeadMesh->GetComponentQuat();
			const FQuat HeadDelta = CompWS * HeadCS * RefHeadCS.GetRotation().Inverse() * CompWS.Inverse();
			// the aim offset already turns the head toward the view; keep only the quick head motion on top of the aim
			if (!bHaveHeadSmoothed)
			{
				HeadSmoothed = HeadDelta;
				bHaveHeadSmoothed = true;
			}
			HeadSmoothed = FQuat::Slerp(HeadSmoothed, HeadDelta, FMath::Clamp(Dt * HeadMotionFilterSpeed, 0.f, 1.f));
			const FQuat HeadShake = HeadDelta * HeadSmoothed.Inverse();
			// where the animated head really looks (equals the body's facing at the reference pose)
			HeadLook = CompWS * HeadCS * RefHeadCS.GetRotation().Inverse() * FRotationMatrix::MakeFromX(MeshForward.GetSafeNormal()).ToQuat();
			bHaveHeadLook = true;
			// express the shake in the view frame so its roll (side tilt) can be damped separately
			const FQuat CtrlQ = Ctrl->GetControlRotation().Quaternion();
			FRotator ShakeLocal = (CtrlQ.Inverse() * HeadShake * CtrlQ).Rotator();
			ShakeLocal.Roll *= HeadRollFollow;
			const FQuat Shake = CtrlQ * ShakeLocal.Quaternion() * CtrlQ.Inverse();
			// looking down the head is pressed against its pitch limit and jitters: fade its motion out there
			const float DownFade = 1.f - FMath::Clamp((-FRotator::NormalizeAxis(CtrlQ.Rotator().Pitch) - 25.f) / 25.f, 0.f, 1.f);
			FQuat Aim = FQuat::Slerp(FQuat::Identity, Shake, FMath::Min(HeadRotationFollow, 1.f) * DownFade * FMath::GetMappedRangeValueClamped(FVector2D(10.f, 150.f), FVector2D(0.25f, 1.f), Pawn->GetVelocity().Size2D())) * CtrlQ;
			if (bHeadLock)
			{
				// camera bolted to the head: view = where the animated head really looks. The solver keeps the head on
				// the aim, so this is the aim plus all of the head's own motion. Only where the head can't reach the aim
				// (solver limits) the deviation is capped, so the view never runs away from the crosshair.
				// add back what the solver couldn't turn (body lagging behind a fast turn, pitch limits): that part is not
				// head motion, it would only drag the view off the crosshair
				const FQuat HeadAimed = SolverUnreached * HeadLook;
				FRotator DevLocal = (CtrlQ.Inverse() * HeadAimed).Rotator(); // head's offset from the aim, in the view frame
				DevLocal.Roll *= HeadLockRollFollow;
				FQuat DevQ = DevLocal.Quaternion();
				if (DevQ.W < 0.f)
				{
					DevQ = -DevQ; // shortest way round
				}
				FVector Axis;
				float Angle;
				DevQ.ToAxisAndAngle(Axis, Angle);
				const float MaxRad = FMath::DegreesToRadians(HeadLockMaxDeviation);
				if (Angle > MaxRad)
				{
					// beyond the limit this is no longer head motion but the solver failing (e.g. mid turn-in-place the
					// head needs more than its MaxCorrection): fade back to the aim over the next MaxRad instead of
					// sticking to the limit, so the view never hangs off the crosshair
					const float Soft = MaxRad * FMath::Clamp(2.f - Angle / FMath::Max(MaxRad, KINDA_SMALL_NUMBER), 0.f, 1.f);
					DevQ = FQuat(Axis, Soft);
				}
				Aim = CtrlQ * DevQ;
			}
			if (AnimControlAlpha > 0.f)
			{
				Aim = FQuat::Slerp(Aim, HeadLook, AnimControlAlpha);
			}

			const float A = FMath::SmoothStep(0.f, 1.f, FirstPersonAlpha);
			POV.Location = FMath::Lerp(POV.Location, Eye, A);
			POV.Rotation = FQuat::Slerp(POV.Rotation.Quaternion(), Aim, A).Rotator();
		}
	}

	const FRotator BaseRot = POV.Rotation;
	const FVector BaseLoc = POV.Location;

	if (Dt > 0.f)
	{
		Time += Dt;
	}
	// JS: jolts (hits, shots, landing kick); S: the procedural bodycam motion, mostly off when the camera is on the head
	const float JS = MotionScale * (bMotionEnabled ? 1.f : 0.f) * FirstPersonAlpha;
	const float S = JS * (bHeadLock ? HeadLockSyntheticMotion : 1.f) * BodycamLookAlpha;

	// ---- look-input lag: the camera trails the aim and springs back with overshoot
	const FRotator View = Ctrl->GetControlRotation();
	const FRotator CamView = BaseRot;
	if (!bHaveLastView)
	{
		LastView = View;
		LastCamView = CamView;
		bHaveLastView = true;
	}
	FRotator Delta = (View - LastView).GetNormalized();
	const FRotator DeltaCam = (CamView - LastCamView).GetNormalized();
	LastView = View;
	LastCamView = CamView;
	if (FMath::Abs(DeltaCam.Yaw) > FMath::Abs(Delta.Yaw))
	{
		Delta.Yaw = DeltaCam.Yaw;
	}
	if (FMath::Abs(DeltaCam.Pitch) > FMath::Abs(Delta.Pitch))
	{
		Delta.Pitch = DeltaCam.Pitch;
	}
	if (const APlayerController* LookPC = Cast<APlayerController>(Ctrl))
	{
		float MX = 0.f, MY = 0.f;
		LookPC->GetInputMouseDelta(MX, MY);
		constexpr float MouseDegPerCount = 0.12f;
		if (FMath::Abs(MX * MouseDegPerCount) > FMath::Abs(Delta.Yaw))
		{
			Delta.Yaw = MX * MouseDegPerCount;
		}
		if (FMath::Abs(MY * MouseDegPerCount) > FMath::Abs(Delta.Pitch))
		{
			Delta.Pitch = MY * MouseDegPerCount;
		}
	}
	const float RateDt = FMath::Max(Dt, 1.f / 240.f);
	const float YawRate = FMath::Clamp(Delta.Yaw / RateDt, -720.f, 720.f);
	const float PitchRate = FMath::Clamp(Delta.Pitch / RateDt, -720.f, 720.f);

	const float Omega = FMath::Sqrt(LagStiffness);
	const FVector2D Drive(FMath::Clamp(-PitchRate * LookLag * 0.6f, -MaxLagDegrees, MaxLagDegrees),
	                      FMath::Clamp(-YawRate * LookLag, -MaxLagDegrees, MaxLagDegrees));
	// spring-damper integrated in sub-steps (explicit Euler on a stiff spring explodes on a long frame)
	const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt / (1.f / 240.f)), 1, 16);
	const float H = FMath::Min(Dt, 1.f / 15.f) / Steps;
	for (int32 i = 0; i < Steps; ++i)
	{
		const FVector2D Accel = (Drive * LagStiffness) - Lag * LagStiffness - LagVel * (2.f * LagDamping * Omega);
		LagVel += Accel * H;
		Lag += LagVel * H;
	}
	Lag.X = FMath::Clamp(Lag.X, -MaxLagDegrees, MaxLagDegrees);
	Lag.Y = FMath::Clamp(Lag.Y, -MaxLagDegrees, MaxLagDegrees);

	// ---- movement: speed, lateral component, step phase
	const FVector Vel = Pawn->GetVelocity();
	const FVector Flat(Vel.X, Vel.Y, 0.f);
	const float Speed = Flat.Size();
	const FVector Right = FRotationMatrix(FRotator(0.f, View.Yaw, 0.f)).GetUnitAxis(EAxis::Y);
	const float Lateral = FVector::DotProduct(Flat, Right) / FMath::Max(RunSpeed, 1.f);

	const ACharacter* Char = Cast<ACharacter>(Pawn);
	const UCharacterMovementComponent* Move = Char ? Char->GetCharacterMovement() : nullptr;
	// Mover-based pawns have no CMC: treat a fast vertical speed as falling
	const bool bFalling = Move ? Move->IsFalling() : FMath::Abs(Vel.Z) > 150.f;
	const float TargetBlend = bFalling ? 0.f : (Speed < 10.f ? 0.f : (Speed <= WalkSpeed ? Speed / WalkSpeed : 1.f + (Speed - WalkSpeed) / FMath::Max(RunSpeed - WalkSpeed, 1.f)));
	MoveBlend = FMath::FInterpTo(MoveBlend, FMath::Min(TargetBlend, 2.f), Dt, 6.f);
	if (!bFalling)
	{
		StepPhase += (Speed / FMath::Max(StrideLength, 1.f)) * PI * Dt;
	}
	const float Walk = FMath::Min(MoveBlend, 1.f);
	const float Run = FMath::Max(MoveBlend - 1.f, 0.f);
	const float Amp = Walk * (1.f + 0.8f * Run);

	const float Up = -FMath::Abs(FMath::Sin(StepPhase)) * StepBobUp * Amp;
	const float Side = FMath::Sin(StepPhase) * StepSway * Amp * 0.5f;
	const float StepRollNow = FMath::Sin(StepPhase) * StepRoll * Amp;
	const float StepPitchNow = (FMath::Abs(FMath::Cos(StepPhase)) - 0.5f) * StepPitch * Amp;

	const float Still = 1.f - FMath::Clamp(MoveBlend, 0.f, 1.f);
	const float Breath = FMath::Sin(Time * 2.f * PI * 0.22f) * BreathAmount * Still;

	auto Noise = [this](float Seed) { return FMath::PerlinNoise1D(Time * 1.7f + Seed) + 0.4f * FMath::PerlinNoise1D(Time * 6.3f + Seed * 3.f); };
	const float J = Jitter * (1.f + Amp);

	const float TargetRoll = FMath::Clamp(-YawRate * TurnRoll, -4.f, 4.f) + Lateral * StrafeRoll;
	RollSmoothed = FMath::FInterpTo(RollSmoothed, TargetRoll, Dt, 5.f);

	// ---- landing jolt
	if (bFalling)
	{
		FallSpeed = FMath::Max(FallSpeed, -Vel.Z);
	}
	if (bWasFalling && !bFalling)
	{
		const float Hard = FMath::Clamp(FallSpeed / 900.f, 0.2f, 1.5f);
		// in head lock the landing animation already moves the head (and the camera with it)
		const float LandScale = (bHeadLock ? HeadLockSyntheticMotion : 1.f) * BodycamLookAlpha;
		AddJolt(FRotator(-LandingJolt * Hard, 0.f, FMath::FRandRange(-1.f, 1.f) * LandingJolt * 0.4f * Hard) * LandScale);
		DipVel -= LandingDip * Hard * 14.f;
		FallSpeed = 0.f;
	}
	bWasFalling = bFalling;

	// landing dip spring (well damped, so it sinks and comes back without bouncing much)
	for (int32 i = 0; i < Steps; ++i)
	{
		const float DA = -DipZ * LandingDipStiffness - DipVel * (2.f * 0.7f * FMath::Sqrt(LandingDipStiffness));
		DipVel += DA * H;
		DipZ += DipVel * H;
	}
	DipZ = FMath::Clamp(DipZ, -LandingDip * 2.f, LandingDip);

	// jolt spring (stiffer, a bit bouncy)
	const float JK = 180.f;
	for (int32 i = 0; i < Steps; ++i)
	{
		const FVector JA = -JoltRot * JK - JoltVel * (2.f * 0.45f * FMath::Sqrt(JK));
		JoltVel += JA * H;
		JoltRot += JoltVel * H;
	}
	JoltRot = JoltRot.BoundToCube(10.f);

	// ---- compose
	const FRotator Rot(
		(Lag.X + StepPitchNow + Breath + J * Noise(11.f)) * S + JoltRot.X * JS,
		(Lag.Y + J * Noise(37.f)) * S + JoltRot.Y * JS,
		(RollSmoothed + StepRollNow + J * 0.6f * Noise(73.f)) * S + JoltRot.Z * JS);
	const FVector2D ParallaxTarget(FMath::Clamp(-YawRate * LookParallax, -MaxParallax, MaxParallax),
	                               FMath::Clamp(-PitchRate * LookParallax * 0.6f, -MaxParallax, MaxParallax));
	ParallaxSmoothed.X = FMath::FInterpTo(ParallaxSmoothed.X, ParallaxTarget.X, Dt, ParallaxSpeed);
	ParallaxSmoothed.Y = FMath::FInterpTo(ParallaxSmoothed.Y, ParallaxTarget.Y, Dt, ParallaxSpeed);
	const FVector Loc(0.f, (Side + ParallaxSmoothed.X) * S, (Up + Breath * 0.4f + ParallaxSmoothed.Y) * S);

	LensOffset.X = FMath::FInterpTo(LensOffset.X, FMath::Clamp(-YawRate * LensSlide, -LensSlideMax, LensSlideMax), Dt, LensSlideSpeed);
	LensOffset.Y = FMath::FInterpTo(LensOffset.Y, FMath::Clamp(PitchRate * LensSlide, -LensSlideMax, LensSlideMax), Dt, LensSlideSpeed);
	if (LensMID)
	{
		LensMID->SetScalarParameterValue(TEXT("OffsetX"), LensOffset.X);
		LensMID->SetScalarParameterValue(TEXT("OffsetY"), LensOffset.Y);
	}

	// offsets are in camera space, like UCameraComponent::AddAdditiveOffset
	POV.Location = BaseLoc + BaseRot.RotateVector(Loc) + FVector(0.f, 0.f, DipZ * S);
	POV.Rotation = (BaseRot.Quaternion() * Rot.Quaternion()).Rotator();
	const float BodycamFOV = FieldOfView > 0.f ? FieldOfView : TPSFOV;
	const float PlainFOV = PlainFieldOfView > 0.f ? PlainFieldOfView : TPSFOV;
	const float BaseFOV = FMath::Lerp(TPSFOV, FMath::Lerp(PlainFOV, BodycamFOV, BodycamLookAlpha), FirstPersonAlpha);
	const float WeaponFOV = ExternalFOVOffset * FirstPersonAlpha;
	POV.FOV = FMath::Clamp(BaseFOV + ZoomFOVOffset * ZoomAlpha + WeaponFOV, 5.f, 170.f);

	// ---- lamp follows the view with some lag
	if (Lamp)
	{
		if (!bFlashlightOn)
		{
			LampRotation = BaseRot;
		}
		LampRotation = FMath::RInterpTo(LampRotation, BaseRot, Dt, FlashlightFollowSpeed);
		Lamp->SetWorldLocationAndRotation(BaseLoc, LampRotation);
	}
}

bool UBodycamKitCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	Super::ModifyCamera(DeltaTime, InOutPOV);
	if (UBodycamKitComponent* B = Bodycam.Get())
	{
		B->ApplyToView(DeltaTime, InOutPOV);
	}
	return false;
}

void UBodycamKitCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	if (UBodycamKitComponent* B = Bodycam.Get())
	{
		B->ApplyPostProcess(PostProcessBlendWeight, PostProcessSettings);
	}
}
