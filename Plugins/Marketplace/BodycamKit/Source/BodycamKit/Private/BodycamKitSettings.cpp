// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#include "BodycamKitSettings.h"

#include "Animation/AnimInstance.h"
#include "BodycamKitComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInterface.h"

UBodycamKitSettings::UBodycamKitSettings()
{
	LensMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/BodycamKit/M_BodycamKit_Lens.M_BodycamKit_Lens")));
	FirstPersonAnimBP = TSoftClassPtr<UAnimInstance>(FSoftObjectPath(TEXT("/Game/BodycamKit/ABP_BodycamKit_FirstPerson.ABP_BodycamKit_FirstPerson_C")));
	CharacterMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin.SKM_UEFN_Mannequin")));
}
