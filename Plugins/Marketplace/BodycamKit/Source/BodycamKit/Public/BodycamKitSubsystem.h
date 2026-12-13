// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BodycamKitSubsystem.generated.h"

/**
 * Puts a UBodycamKitComponent on every locally controlled player pawn, so no Blueprint has to be edited.
 * Controlled by Project Settings > Plugins > Bodycam Kit and the console variable BodycamKit.Enable 0/1.
 */
UCLASS()
class BODYCAMKIT_API UBodycamKitSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UBodycamKitSubsystem, STATGROUP_Tickables); }
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}
};
