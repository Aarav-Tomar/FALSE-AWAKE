// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#include "AnimNode_BodycamKitView.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "BodycamKitComponent.h"
#include "BodycamKitLog.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimNode_BodycamKitView)

// The aim clamped to what a neck and spine can do, measured from the body (component space, up is +Z)
static FVector BodycamKitClampAimToBody(const FVector& AimForward, const FVector& BodyForward, float MaxYaw, float MinPitch, float MaxPitch)
{
	const FVector Up = FVector::UpVector;
	const FVector BodyFlat = FVector::VectorPlaneProject(BodyForward, Up).GetSafeNormal();
	const FVector BodyRight = FVector::CrossProduct(Up, BodyFlat);
	const float AimYaw = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(AimForward, BodyRight), FVector::DotProduct(AimForward, BodyFlat)));
	const float AimPitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(AimForward, Up), -1.f, 1.f)));
	const float Yaw = FMath::DegreesToRadians(FMath::Clamp(AimYaw, -MaxYaw, MaxYaw));
	const float Pitch = FMath::DegreesToRadians(FMath::Clamp(AimPitch, MinPitch, MaxPitch));
	const FVector Flat = BodyFlat * FMath::Cos(Yaw) + BodyRight * FMath::Sin(Yaw);
	return (Flat * FMath::Cos(Pitch) + Up * FMath::Sin(Pitch)).GetSafeNormal();
}

static FQuat BodycamKitRefRotationCS(const FReferenceSkeleton& Ref, FName BoneName)
{
	FTransform CS = FTransform::Identity;
	for (int32 I = Ref.FindBoneIndex(BoneName); I != INDEX_NONE; I = Ref.GetParentIndex(I))
	{
		CS = CS * Ref.GetRefBonePose()[I];
	}
	return CS.GetRotation();
}

FAnimNode_BodycamKitView::FAnimNode_BodycamKitView()
{
	// the mannequin of the Game Animation Sample (UE5 Manny/Quinn have the same bones)
	const TPair<const TCHAR*, float> Default[] = {
		{TEXT("spine_03"), 0.10f}, {TEXT("spine_04"), 0.12f}, {TEXT("spine_05"), 0.13f},
		{TEXT("neck_01"), 0.20f}, {TEXT("neck_02"), 0.20f}, {TEXT("head"), 0.25f}};
	AlignBone.BoneName = TEXT("spine_05");
	for (const TPair<const TCHAR*, float>& D : Default)
	{
		FBodycamKitViewSegment S;
		S.Bone.BoneName = D.Key;
		S.Weight = D.Value;
		Chain.Add(S);
	}
}

void FAnimNode_BodycamKitView::PreUpdate(const UAnimInstance* InAnimInstance)
{
	Blend = 0.f;
	const USkeletalMeshComponent* Mesh = InAnimInstance ? InAnimInstance->GetSkelMeshComponent() : nullptr;
	const AActor* Owner = Mesh ? Mesh->GetOwner() : nullptr;
	UBodycamKitComponent* Bodycam = Owner ? Owner->FindComponentByClass<UBodycamKitComponent>() : nullptr;
	if (!Bodycam)
	{
		return;
	}
	Blend = Bodycam->GetSolverAlpha();
	const FTransform& CompTM = Mesh->GetComponentTransform();
	BodyForwardCS = CompTM.InverseTransformVectorNoScale(Owner->GetActorForwardVector()).GetSafeNormal();
	AimForwardCS = CompTM.InverseTransformVectorNoScale(Bodycam->GetAimRotation().Vector()).GetSafeNormal();

	// tell the camera how much of the aim the head can't reach (body lags too far, pitch limits); with the camera
	// locked to the head it adds this back, so the view stays on the aim and only the head's own motion remains
	const FVector Reach = BodycamKitClampAimToBody(AimForwardCS, BodyForwardCS, MaxYaw, MinPitch, MaxPitch);
	const FQuat UnreachedCS = FQuat::FindBetweenNormals(Reach, AimForwardCS);
	const FQuat CompQ = CompTM.GetRotation();
	Bodycam->SetSolverUnreached(FQuat::Slerp(FQuat::Identity, CompQ * UnreachedCS * CompQ.Inverse(), Blend));
}

void FAnimNode_BodycamKitView::InitializeBoneReferences(const FBoneContainer& RequiredBones)
{
	float Total = 0.f;
	AlignBone.Initialize(RequiredBones);
	for (FBodycamKitViewSegment& S : Chain)
	{
		S.Bone.Initialize(RequiredBones);
		Total += S.Weight;
	}
	Shares.Reset();
	for (const FBodycamKitViewSegment& S : Chain)
	{
		Shares.Add(Total > 0.f ? S.Weight / Total : 0.f);
	}

	// head and chest rotation in component space at the reference pose
	RefHeadCS = FQuat::Identity;
	RefAlignCS = FQuat::Identity;
	if (Chain.Num() > 0)
	{
		const FReferenceSkeleton& Ref = RequiredBones.GetReferenceSkeleton();
		RefHeadCS = BodycamKitRefRotationCS(Ref, Chain.Last().Bone.BoneName);
		RefAlignCS = BodycamKitRefRotationCS(Ref, AlignBone.BoneName);
	}
}

bool FAnimNode_BodycamKitView::IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones)
{
	if (Chain.Num() == 0)
	{
		return false;
	}
	static bool bWarned = false;
	for (int32 i = 0; i < Chain.Num(); ++i)
	{
		if (!Chain[i].Bone.IsValidToEvaluate(RequiredBones))
		{
			if (!bWarned)
			{
				bWarned = true;
				UE_LOG(LogBodycamKit, Warning, TEXT("First Person View node: bone '%s' is not on this skeleton; set the node's Chain to your spine, neck and head bones."), *Chain[i].Bone.BoneName.ToString());
			}
			return false;
		}
		if (i > 0)
		{
			const FCompactPoseBoneIndex Me = Chain[i].Bone.GetCompactPoseIndex(RequiredBones);
			if (RequiredBones.GetParentBoneIndex(Me) != Chain[i - 1].Bone.GetCompactPoseIndex(RequiredBones))
			{
				if (!bWarned)
				{
					bWarned = true;
					UE_LOG(LogBodycamKit, Warning, TEXT("First Person View node: '%s' is not the direct child of the previous bone in the Chain."), *Chain[i].Bone.BoneName.ToString());
				}
				return false; // must be a direct parent chain
			}
		}
	}
	return true;
}

void FAnimNode_BodycamKitView::EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms)
{
	if (Blend <= KINDA_SMALL_NUMBER)
	{
		return;
	}
	const FBoneContainer& Bones = Output.Pose.GetPose().GetBoneContainer();
	const FVector Forward = MeshForward.GetSafeNormal();

	// ---- 1. root: bring the whole mesh round to face the capsule (removes the turn in place lag past MaxBodyLag)
	const FCompactPoseBoneIndex Root(0);
	const FTransform RootCS = Output.Pose.GetComponentSpaceTransform(Root);
	FQuat RootTurn = FQuat::Identity;
	if (AlignBone.IsValidToEvaluate(Bones))
	{
		const FQuat AlignCS = Output.Pose.GetComponentSpaceTransform(AlignBone.GetCompactPoseIndex(Bones)).GetRotation();
		const FVector Up = FVector::UpVector;
		const FVector RootFace = FVector::VectorPlaneProject((AlignCS * RefAlignCS.Inverse()).RotateVector(Forward), Up).GetSafeNormal();
		const FVector BodyFace = FVector::VectorPlaneProject(BodyForwardCS, Up).GetSafeNormal();
		const float Yaw = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(RootFace, BodyFace), Up), FVector::DotProduct(RootFace, BodyFace));
		const float Lag = FMath::DegreesToRadians(MaxBodyLag);
		const float Excess = FMath::Sign(Yaw) * FMath::Max(FMath::Abs(Yaw) - Lag, 0.f);
		RootTurn = FQuat(Up, Excess * AlignRootToBody * Blend);
	}
	const FVector Pivot = RootCS.GetLocation();
	auto TurnAll = [&RootTurn, &Pivot](FTransform T)
	{
		T.SetLocation(Pivot + RootTurn.RotateVector(T.GetLocation() - Pivot));
		T.SetRotation((RootTurn * T.GetRotation()).GetNormalized());
		return T;
	};
	if (!RootTurn.Equals(FQuat::Identity, 1e-4f))
	{
		// the root's children follow through their local transforms
		OutBoneTransforms.Add(FBoneTransform(Root, TurnAll(RootCS)));
	}

	// ---- 2. where the (turned) head looks now vs. where the player aims
	const FCompactPoseBoneIndex HeadIdx = Chain.Last().Bone.GetCompactPoseIndex(Bones);
	const FQuat HeadCS = RootTurn * Output.Pose.GetComponentSpaceTransform(HeadIdx).GetRotation();
	const FVector LookNow = (HeadCS * RefHeadCS.Inverse()).RotateVector(Forward).GetSafeNormal();
	const FVector Target = BodycamKitClampAimToBody(AimForwardCS, BodyForwardCS, MaxYaw, MinPitch, MaxPitch);
	const FQuat Error = FQuat::FindBetweenNormals(LookNow, Target);

	FVector Axis;
	float Angle;
	Error.ToAxisAndAngle(Axis, Angle);
	Angle = FMath::Min(Angle, FMath::DegreesToRadians(MaxCorrection)) * Blend;
	if (Angle < KINDA_SMALL_NUMBER)
	{
		return;
	}

	// ---- 3. spread it over the chain, root first; each bone turns its share around its own joint
	const FCompactPoseBoneIndex FirstIdx = Chain[0].Bone.GetCompactPoseIndex(Bones);
	const FCompactPoseBoneIndex FirstParent = Bones.GetParentBoneIndex(FirstIdx);
	FTransform ParentCS = FirstParent.IsValid() ? TurnAll(Output.Pose.GetComponentSpaceTransform(FirstParent)) : FTransform::Identity;
	for (int32 i = 0; i < Chain.Num(); ++i)
	{
		const FCompactPoseBoneIndex Idx = Chain[i].Bone.GetCompactPoseIndex(Bones);
		FTransform CS = Output.Pose.GetLocalSpaceTransform(Idx) * ParentCS;
		CS.SetRotation((FQuat(Axis, Angle * Shares[i]) * CS.GetRotation()).GetNormalized());
		OutBoneTransforms.Add(FBoneTransform(Idx, CS));
		ParentCS = CS;
	}
}
