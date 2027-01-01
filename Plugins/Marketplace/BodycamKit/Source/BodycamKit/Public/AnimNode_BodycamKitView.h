// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "BoneControllers/AnimNode_SkeletalControlBase.h"
#include "AnimNode_BodycamKitView.generated.h"

USTRUCT(BlueprintType)
struct BODYCAMKIT_API FBodycamKitViewSegment
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "View")
	FBoneReference Bone;

	/** Share of the look rotation this bone takes (the shares are normalised). */
	UPROPERTY(EditAnywhere, Category = "View", meta = (ClampMin = "0"))
	float Weight = 1.f;
};

/**
 * First person view solver: turns the spine, neck and head so the head looks exactly where the player aims,
 * spreading the rotation over the chain. UBodycamKitComponent then takes the camera from the head bone, so the view
 * always comes from the body.
 *
 * It reads the aim and the first person blend from the pawn's UBodycamKitComponent, so it does nothing in third
 * person. Normally it runs in a post process Anim Blueprint the component puts on the mesh; it can also be placed in
 * a character AnimGraph right before the Output Pose.
 */
USTRUCT(BlueprintInternalUseOnly)
struct BODYCAMKIT_API FAnimNode_BodycamKitView : public FAnimNode_SkeletalControlBase
{
	GENERATED_BODY()

	FAnimNode_BodycamKitView();

	/** Root to head, each bone must be the parent of the next. The last one is the head the camera sits on. */
	UPROPERTY(EditAnywhere, Category = "View")
	TArray<FBodycamKitViewSegment> Chain;

	/** How far the spine+neck+head may turn away from the body. Past this the view keeps going but the head stops. */
	UPROPERTY(EditAnywhere, Category = "View|Clamp", meta = (ClampMin = "0", ClampMax = "180"))
	float MaxYaw = 75.f;

	UPROPERTY(EditAnywhere, Category = "View|Clamp", meta = (ClampMin = "-90", ClampMax = "0"))
	float MinPitch = -65.f;

	UPROPERTY(EditAnywhere, Category = "View|Clamp", meta = (ClampMin = "0", ClampMax = "90"))
	float MaxPitch = 70.f;

	/**
	 * Turn the whole mesh (root bone) to face the capsule first. The sample's Anim Blueprint lets the mesh lag behind
	 * the capsule for turn in place; 1 = the mesh is pulled all the way round once the lag exceeds Max Body Lag.
	 */
	UPROPERTY(EditAnywhere, Category = "View", meta = (ClampMin = "0", ClampMax = "1"))
	float AlignRootToBody = 1.f;

	/**
	 * How far (degrees) the body may lag behind the view before the root is pulled round. Within this range the
	 * character's own turn in place animation turns the body, and the neck and spine cover the gap.
	 */
	UPROPERTY(EditAnywhere, Category = "View", meta = (ClampMin = "0", ClampMax = "180"))
	float MaxBodyLag = 180.f;

	/** The direction the character faces in its reference pose, in component space (+Y for UE mannequins). */
	UPROPERTY(EditAnywhere, Category = "View")
	FVector MeshForward = FVector(0.f, 1.f, 0.f);

	/** Bone whose facing is matched to the capsule by turning the root (the chest). */
	UPROPERTY(EditAnywhere, Category = "View")
	FBoneReference AlignBone;

	/** Largest correction the chain will make, in degrees. */
	UPROPERTY(EditAnywhere, Category = "View", meta = (ClampMin = "0", ClampMax = "180"))
	float MaxCorrection = 80.f;

	virtual bool HasPreUpdate() const override { return true; }
	virtual void PreUpdate(const UAnimInstance* InAnimInstance) override;
	virtual void EvaluateSkeletalControl_AnyThread(FComponentSpacePoseContext& Output, TArray<FBoneTransform>& OutBoneTransforms) override;
	virtual bool IsValidToEvaluate(const USkeleton* Skeleton, const FBoneContainer& RequiredBones) override;

private:
	virtual void InitializeBoneReferences(const FBoneContainer& RequiredBones) override;

	FQuat RefHeadCS = FQuat::Identity;
	FQuat RefAlignCS = FQuat::Identity;
	TArray<float> Shares;

	// gathered on the game thread
	float Blend = 0.f;
	FVector BodyForwardCS = FVector::ForwardVector;
	FVector AimForwardCS = FVector::ForwardVector;
};
