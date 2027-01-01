// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#include "BodycamKitSubsystem.h"

#include "BodycamKitComponent.h"
#include "BodycamKitSettings.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarBodycamKitEnable(TEXT("BodycamKit.Enable"), 1,
	TEXT("1 = add the bodycam to the local player's pawn (when auto attach is on in the project settings), 0 = remove it."));

namespace BodycamKit
{
	// components made here carry this name, so only those are removed again
	static const FName AutoComponentName(TEXT("BodycamKit_Auto"));
}

void UBodycamKitSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	const UBodycamKitSettings* Settings = UBodycamKitSettings::Get();
	if (!World || !World->HasBegunPlay() || !Settings)
	{
		return;
	}
	const bool bEnabled = Settings->bAutoAttachToLocalPlayer && CVarBodycamKitEnable.GetValueOnGameThread() != 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		APawn* Pawn = PC && PC->IsLocalController() ? PC->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		UBodycamKitComponent* Existing = Pawn->FindComponentByClass<UBodycamKitComponent>();
		if (bEnabled && !Existing)
		{
			UClass* Class = Settings->ComponentClass.IsNull() ? nullptr : Settings->ComponentClass.LoadSynchronous();
			if (!Class)
			{
				Class = UBodycamKitComponent::StaticClass();
			}
			UBodycamKitComponent* Component = NewObject<UBodycamKitComponent>(Pawn, Class, BodycamKit::AutoComponentName);
			Component->RegisterComponent();
		}
		else if (!bEnabled && Existing && Existing->GetFName() == BodycamKit::AutoComponentName)
		{
			Existing->DestroyComponent();
		}
	}
}
