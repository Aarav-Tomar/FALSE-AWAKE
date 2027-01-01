// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AnimGraphNode_SkeletalControlBase.h"
#include "AnimNode_BodycamKitView.h"
#include "AnimGraphNode_BodycamKitView.generated.h"

/** AnimGraph node for FAnimNode_BodycamKitView ("Bodycam Kit First Person View"). */
UCLASS()
class BODYCAMKITEDITOR_API UAnimGraphNode_BodycamKitView : public UAnimGraphNode_SkeletalControlBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Settings")
	FAnimNode_BodycamKitView Node;

	virtual FText GetNodeTitle(ENodeTitleType::Type TitleType) const override;
	virtual FText GetTooltipText() const override;

protected:
	virtual FText GetControllerDescription() const override;
	virtual const FAnimNode_SkeletalControlBase* GetNode() const override { return &Node; }
};
