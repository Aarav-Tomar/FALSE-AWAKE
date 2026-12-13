// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#include "AnimGraphNode_BodycamKitView.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AnimGraphNode_BodycamKitView)

#define LOCTEXT_NAMESPACE "BodycamKit"

FText UAnimGraphNode_BodycamKitView::GetNodeTitle(ENodeTitleType::Type TitleType) const
{
	return LOCTEXT("ViewTitle", "Bodycam Kit First Person View");
}

FText UAnimGraphNode_BodycamKitView::GetTooltipText() const
{
	return LOCTEXT("ViewTip", "Turns spine, neck and head toward the player's aim while the pawn's Bodycam Kit component is in first person.");
}

FText UAnimGraphNode_BodycamKitView::GetControllerDescription() const
{
	return LOCTEXT("ViewDesc", "Bodycam Kit First Person View");
}

#undef LOCTEXT_NAMESPACE
