// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BodycamKitSettings.generated.h"

class UAnimInstance;
class UBodycamKitComponent;
class UMaterialInterface;
class USkeletalMesh;

/**
 * Project Settings > Plugins > Bodycam Kit.
 * Stored in Config/DefaultGame.ini of the project.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Bodycam Kit"))
class BODYCAMKIT_API UBodycamKitSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UBodycamKitSettings();

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	static const UBodycamKitSettings* Get() { return GetDefault<UBodycamKitSettings>(); }

	/**
	 * Add the bodycam component to every locally controlled player pawn at runtime, so no Blueprint has to be edited.
	 * Turn this off if you add the component to your character Blueprint yourself.
	 * A pawn that already has a Bodycam Kit component is always left alone.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Runtime")
	bool bAutoAttachToLocalPlayer = true;

	/**
	 * Component class the auto attach uses. Leave empty for the native component with its default values, or pick a
	 * Blueprint subclass of Bodycam Kit Component to change keys, lens and motion values without touching the pawn.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Runtime")
	TSoftClassPtr<UBodycamKitComponent> ComponentClass;

	/** Lens post process material. Used by components that have no lens material of their own. */
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftObjectPtr<UMaterialInterface> LensMaterial;

	/**
	 * Post process Anim Blueprint with the "Bodycam Kit First Person View" node. Used by components that have none
	 * of their own. It must be built for the skeleton of your character.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Assets")
	TSoftClassPtr<UAnimInstance> FirstPersonAnimBP;

	/**
	 * Create the two assets above when the editor starts and they do not exist yet.
	 * Console command to build them again: BodycamKit.RebuildAssets
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Asset Builder")
	bool bAutoBuildAssets = true;

	/**
	 * Character mesh the first person Anim Blueprint is built for (its skeleton, and its own post process Anim
	 * Blueprint, which is kept running after the view solver). Default: the mannequin of the Game Animation Sample.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Asset Builder")
	TSoftObjectPtr<USkeletalMesh> CharacterMesh;

	/**
	 * Add the folder of the built assets to Project Settings > Packaging > Additional Asset Directories to Cook.
	 * The assets are loaded by path at runtime, so a packaged game only has them when they are cooked explicitly.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Asset Builder")
	bool bAddBuiltAssetsToAlwaysCook = true;
};
