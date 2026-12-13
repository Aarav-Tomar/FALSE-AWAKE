// Copyright (c) 2026 Han Interactive Entertaiment. All Rights Reserved.

#include "AnimGraphNode_BodycamKitView.h"
#include "AnimGraphNode_LinkedAnimGraph.h"
#include "AnimGraphNode_LinkedInputPose.h"
#include "AnimGraphNode_Root.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "AnimationGraphSchema.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BodycamKitLog.h"
#include "BodycamKitSettings.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionScreenPosition.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "Settings/ProjectPackagingSettings.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

// Builds the two assets the bodycam loads by path, into the project (see Project Settings > Plugins > Bodycam Kit):
//  - the lens post process material
//  - the first person post process Anim Blueprint for the project's character skeleton
// They are made in code because they depend on the project (the skeleton), which a plugin cannot ship.
namespace BodycamKitAssets
{
	static bool SavePkg(UPackage* Pkg, UObject* Asset)
	{
		Pkg->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		return UPackage::SavePackage(Pkg, Asset, *File, Args);
	}

	// ---------------------------------------------------------------------------------------------------------------
	// lens material

	static const TCHAR* LensCode = TEXT(R"HLSL(
float2 uv = UV + float2(OffsetX, OffsetY);
float2 c = uv - 0.5;
float aspect = View.ViewSizeAndInvSize.x * View.ViewSizeAndInvSize.w;
float d = length(float2(c.x * aspect, c.y)) / length(float2(0.5 * aspect, 0.5));
float e = smoothstep(EdgeStart, EdgeStart + max(EdgeRange, 0.001), d);
float2 px = View.ViewSizeAndInvSize.zw;
float2 fr = c * Fringe * e * 0.25;
float3 col = 0;
float w = 0;
for (int i = 0; i < 9; i++)
{
	float2 o = 0;
	if (i > 0)
	{
		float a = (i - 1) * 0.785398;
		o = float2(cos(a), sin(a)) * BlurSize * e * px * 2.0;
	}
	float2 s = clamp(uv + o, 0.001, 0.999);
	float3 t;
	t.r = SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(s + fr, 0.001, 0.999), 14), 14, true).r;
	t.g = SceneTextureLookup(ViewportUVToSceneTextureUV(s, 14), 14, true).g;
	t.b = SceneTextureLookup(ViewportUVToSceneTextureUV(clamp(s - fr, 0.001, 0.999), 14), 14, true).b;
	float k = (i == 0) ? 2.0 : 1.0;
	col += t * k;
	w += k;
}
col /= w;
float dark = e * e * Darkness;
col *= (1.0 - dark);
col *= lerp(float3(1, 1, 1), float3(1.0, 0.82, 0.62), saturate(e * Darkness * 0.6));
float n = frac(sin(dot(floor(uv * View.ViewSizeAndInvSize.xy), float2(12.9898, 78.233)) + View.RealTime * 7.0) * 43758.5453);
col += (n - 0.5) * DirtAmount * 0.15;
col *= 1.0 + 0.0 * Scene.r;
return max(col, 0);
)HLSL");

	// returns true when the material exists afterwards
	static bool BuildLens(const FSoftObjectPath& Path)
	{
		const FString PackagePath = Path.GetLongPackageName();
		const FString AssetName = Path.GetAssetName();
		if (PackagePath.IsEmpty() || AssetName.IsEmpty())
		{
			return false;
		}
		if (FPackageName::DoesPackageExist(PackagePath))
		{
			return true;
		}
		UPackage* Pkg = CreatePackage(*PackagePath);
		UMaterial* M = NewObject<UMaterial>(Pkg, *AssetName, RF_Public | RF_Standalone | RF_Transactional);
		M->MaterialDomain = MD_PostProcess;

		UMaterialExpressionCustom* Custom = NewObject<UMaterialExpressionCustom>(M);
		Custom->Material = M;
		Custom->Code = LensCode;
		Custom->OutputType = CMOT_Float3;
		Custom->Description = TEXT("BodycamKitLens");
		Custom->Inputs.Reset();
		Custom->MaterialExpressionEditorX = -300;
		M->GetExpressionCollection().AddExpression(Custom);

		auto AddInput = [&](const TCHAR* Name, UMaterialExpression* Expr)
		{
			FCustomInput In;
			In.InputName = Name;
			In.Input.Connect(0, Expr);
			Custom->Inputs.Add(In);
		};

		UMaterialExpressionScreenPosition* Screen = NewObject<UMaterialExpressionScreenPosition>(M);
		Screen->Material = M;
		Screen->MaterialExpressionEditorX = -700;
		M->GetExpressionCollection().AddExpression(Screen);
		AddInput(TEXT("UV"), Screen); // ViewportUV

		// referenced so the post process input texture is bound for SceneTextureLookup
		UMaterialExpressionSceneTexture* SceneTex = NewObject<UMaterialExpressionSceneTexture>(M);
		SceneTex->Material = M;
		SceneTex->SceneTextureId = PPI_PostProcessInput0;
		SceneTex->MaterialExpressionEditorX = -700;
		SceneTex->MaterialExpressionEditorY = 100;
		M->GetExpressionCollection().AddExpression(SceneTex);
		AddInput(TEXT("Scene"), SceneTex);

		const TPair<const TCHAR*, float> Params[] = {
			{TEXT("EdgeStart"), 0.5f}, {TEXT("EdgeRange"), 0.45f}, {TEXT("Darkness"), 0.85f}, {TEXT("BlurSize"), 3.5f},
			{TEXT("Fringe"), 0.06f}, {TEXT("DirtAmount"), 0.f}, {TEXT("OffsetX"), 0.f}, {TEXT("OffsetY"), 0.f}};
		int32 Y = 250;
		for (const TPair<const TCHAR*, float>& P : Params)
		{
			UMaterialExpressionScalarParameter* S = NewObject<UMaterialExpressionScalarParameter>(M);
			S->Material = M;
			S->ParameterName = P.Key;
			S->DefaultValue = P.Value;
			S->MaterialExpressionEditorX = -700;
			S->MaterialExpressionEditorY = Y;
			Y += 80;
			M->GetExpressionCollection().AddExpression(S);
			AddInput(P.Key, S);
		}

		M->GetEditorOnlyData()->EmissiveColor.Connect(0, Custom);
		M->PreEditChange(nullptr);
		M->PostEditChange();

		FAssetRegistryModule::AssetCreated(M);
		const bool bSaved = SavePkg(Pkg, M);
		UE_LOG(LogBodycamKit, Log, TEXT("Created lens material %s (%s)"), *PackagePath, bSaved ? TEXT("saved") : TEXT("NOT saved"));
		return true;
	}

	// ---------------------------------------------------------------------------------------------------------------
	// first person post process Anim Blueprint: input pose -> first person view -> the mesh's own post process -> output

	static UEdGraphPin* PosePin(UEdGraphNode* Node, EEdGraphPinDirection Dir)
	{
		for (UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin->Direction == Dir && UAnimationGraphSchema::IsPosePin(Pin->PinType))
			{
				return Pin;
			}
		}
		return nullptr;
	}

	template <typename T>
	static T* AddNode(UEdGraph* Graph, int32 X)
	{
		FGraphNodeCreator<T> Creator(*Graph);
		T* N = Creator.CreateNode();
		N->NodePosX = X;
		Creator.Finalize();
		return N;
	}

	static bool Link(const UAnimationGraphSchema* Schema, UEdGraphNode* From, UEdGraphNode* To)
	{
		UEdGraphPin* Out = From ? PosePin(From, EGPD_Output) : nullptr;
		UEdGraphPin* In = To ? PosePin(To, EGPD_Input) : nullptr;
		// the schema inserts local <-> component space conversion nodes by itself
		return Out && In && Schema->TryCreateConnection(Out, In);
	}

	// returns true when the Anim Blueprint exists afterwards
	static bool BuildAnimBP(const FSoftObjectPath& ClassPath, const TSoftObjectPtr<USkeletalMesh>& MeshPath, bool bForce)
	{
		const FString PackagePath = ClassPath.GetLongPackageName();
		const FString AssetName = FPackageName::GetShortName(PackagePath);
		if (PackagePath.IsEmpty())
		{
			return false;
		}
		const bool bExists = FPackageName::DoesPackageExist(PackagePath);
		if (bExists && !bForce)
		{
			return true;
		}
		USkeletalMesh* Mesh = MeshPath.IsNull() ? nullptr : MeshPath.LoadSynchronous();
		if (!Mesh || !Mesh->GetSkeleton())
		{
			UE_LOG(LogBodycamKit, Log, TEXT("Character mesh '%s' not found, so the first person Anim Blueprint was not built. Set Project Settings > Plugins > Bodycam Kit > Character Mesh and run BodycamKit.RebuildAssets."), *MeshPath.ToString());
			return bExists;
		}

		UAnimBlueprint* ABP = bExists ? LoadObject<UAnimBlueprint>(nullptr, *(PackagePath + TEXT(".") + AssetName)) : nullptr;
		UPackage* Pkg = ABP ? ABP->GetPackage() : nullptr;
		const bool bNew = ABP == nullptr;
		if (bNew)
		{
			if (bExists)
			{
				UE_LOG(LogBodycamKit, Warning, TEXT("%s exists but is not an Anim Blueprint; not touched."), *PackagePath);
				return false;
			}
			Pkg = CreatePackage(*PackagePath);
			ABP = CastChecked<UAnimBlueprint>(FKismetEditorUtilities::CreateBlueprint(
				UAnimInstance::StaticClass(), Pkg, *AssetName, BPTYPE_Normal,
				UAnimBlueprint::StaticClass(), UAnimBlueprintGeneratedClass::StaticClass()));
		}
		ABP->TargetSkeleton = Mesh->GetSkeleton();
		ABP->SetPreviewMesh(Mesh);

		UEdGraph* Graph = nullptr;
		for (UEdGraph* G : ABP->FunctionGraphs)
		{
			if (G->GetFName() == UEdGraphSchema_K2::GN_AnimGraph)
			{
				Graph = G;
			}
		}
		UAnimGraphNode_Root* Root = nullptr;
		if (Graph)
		{
			for (UEdGraphNode* N : Graph->Nodes)
			{
				Root = Root ? Root : Cast<UAnimGraphNode_Root>(N);
			}
		}
		if (!Graph || !Root)
		{
			UE_LOG(LogBodycamKit, Warning, TEXT("AnimGraph not found in %s"), *PackagePath);
			return false;
		}
		// (re)build the graph: everything but the output node goes
		for (UEdGraphNode* N : TArray<UEdGraphNode*>(Graph->Nodes))
		{
			if (N != Root)
			{
				N->BreakAllNodeLinks();
				Graph->RemoveNode(N);
			}
		}
		Root->BreakAllNodeLinks();
		Root->NodePosX = 1200;
		const UAnimationGraphSchema* Schema = CastChecked<UAnimationGraphSchema>(Graph->GetSchema());

		UAnimGraphNode_LinkedInputPose* Input = AddNode<UAnimGraphNode_LinkedInputPose>(Graph, -400);
		UAnimGraphNode_BodycamKitView* View = AddNode<UAnimGraphNode_BodycamKitView>(Graph, 0);
		UEdGraphNode* Last = View;

		// keep the mesh's own post process (twist/corrective bones) running after the solver
		UClass* OwnPPClass = Mesh->GetPostProcessAnimBlueprint();
		if (UAnimBlueprint* OwnPP = Cast<UAnimBlueprint>(OwnPPClass ? OwnPPClass->ClassGeneratedBy : nullptr); OwnPP && OwnPP != ABP)
		{
			// make sure its class carries the input pose function the linked node reads its pins from
			OwnPP->ConditionalPostLoad();
			FKismetEditorUtilities::CompileBlueprint(OwnPP, EBlueprintCompileOptions::SkipSave);
			UAnimGraphNode_LinkedAnimGraph* Linked = AddNode<UAnimGraphNode_LinkedAnimGraph>(Graph, 600);
			Linked->Node.InstanceClass = OwnPP->GeneratedClass.Get();
			// what the editor does when an Anim Blueprint is picked: point the node at the target's AnimGraph function
			if (FStructProperty* RefProp = FindFProperty<FStructProperty>(UAnimGraphNode_LinkedAnimGraphBase::StaticClass(), TEXT("FunctionReference")))
			{
				RefProp->ContainerPtrToValuePtr<FMemberReference>(Linked)->SetExternalMember(UEdGraphSchema_K2::GN_AnimGraph, OwnPP->GeneratedClass.Get());
			}
			Linked->ReconstructNode();
			if (Link(Schema, View, Linked))
			{
				Last = Linked;
			}
			else
			{
				Linked->BreakAllNodeLinks();
				Graph->RemoveNode(Linked);
				UE_LOG(LogBodycamKit, Warning, TEXT("Could not chain the mesh's post process Anim Blueprint %s; it will not run in first person."), *GetNameSafe(OwnPP));
			}
		}

		const bool bLinked = Link(Schema, Input, View) && Link(Schema, Last, Root);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(ABP);
		FKismetEditorUtilities::CompileBlueprint(ABP);
		if (bNew)
		{
			FAssetRegistryModule::AssetCreated(ABP);
		}
		const bool bSaved = SavePkg(Pkg, ABP);
		UE_LOG(LogBodycamKit, Log, TEXT("%s first person Anim Blueprint %s for %s (links %s, %s)"), bNew ? TEXT("Created") : TEXT("Rebuilt"), *PackagePath,
			*Mesh->GetName(), bLinked ? TEXT("ok") : TEXT("FAILED"), bSaved ? TEXT("saved") : TEXT("NOT saved"));
		return true;
	}

	// the assets are loaded by path at runtime, nothing references them: have the cooker take their folder
	static void AddToAlwaysCook(const FString& Folder)
	{
		UProjectPackagingSettings* Packaging = GetMutableDefault<UProjectPackagingSettings>();
		if (!Packaging || Folder.IsEmpty())
		{
			return;
		}
		for (const FDirectoryPath& Dir : Packaging->DirectoriesToAlwaysCook)
		{
			if (Dir.Path == Folder)
			{
				return;
			}
		}
		FDirectoryPath NewDir;
		NewDir.Path = Folder;
		Packaging->DirectoriesToAlwaysCook.Add(NewDir);

		// Add the one line to the project's ini by hand: saving the settings object would dump every packaging
		// setting into the file, and the single property update of the engine does not handle arrays.
		const FString IniFile = Packaging->GetDefaultConfigFilename();
		const FString Section = TEXT("[/Script/UnrealEd.ProjectPackagingSettings]");
		const FString Line = FString::Printf(TEXT("+DirectoriesToAlwaysCook=(Path=\"%s\")"), *Folder);
		TArray<uint8> Raw;
		FFileHelper::LoadFileToArray(Raw, *IniFile, FILEREAD_Silent);
		FFileHelper::EEncodingOptions Encoding = FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM;
		if (Raw.Num() >= 3 && Raw[0] == 0xEF && Raw[1] == 0xBB && Raw[2] == 0xBF)
		{
			Encoding = FFileHelper::EEncodingOptions::ForceUTF8;
		}
		else if (Raw.Num() >= 2 && Raw[0] == 0xFF && Raw[1] == 0xFE)
		{
			Encoding = FFileHelper::EEncodingOptions::ForceUnicode;
		}
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *IniFile);
		int32 SectionLine = INDEX_NONE;
		for (int32 i = 0; i < Lines.Num(); ++i)
		{
			if (Lines[i].TrimStartAndEnd().Equals(Section, ESearchCase::IgnoreCase))
			{
				SectionLine = i;
				break;
			}
		}
		if (SectionLine != INDEX_NONE)
		{
			Lines.Insert(Line, SectionLine + 1);
		}
		else
		{
			if (Lines.Num() > 0 && !Lines.Last().TrimStartAndEnd().IsEmpty())
			{
				Lines.Add(FString());
			}
			Lines.Add(Section);
			Lines.Add(Line);
		}
		// keep the file's own line endings
		const TCHAR* NewLine = Raw.Contains(uint8('\r')) || Raw.Num() == 0 ? TEXT("\r\n") : TEXT("\n");
		if (FFileHelper::SaveStringToFile(FString::Join(Lines, NewLine) + NewLine, *IniFile, Encoding))
		{
			UE_LOG(LogBodycamKit, Log, TEXT("Added %s to Project Settings > Packaging > Additional Asset Directories to Cook"), *Folder);
		}
		else
		{
			UE_LOG(LogBodycamKit, Warning, TEXT("Could not write %s. Add %s to Project Settings > Packaging > Additional Asset Directories to Cook yourself, or packaged builds will miss the bodycam assets."), *IniFile, *Folder);
		}
	}

	static void Build(bool bForce)
	{
		const UBodycamKitSettings* Settings = UBodycamKitSettings::Get();
		if (!Settings)
		{
			return;
		}
		const bool bLens = BuildLens(Settings->LensMaterial.ToSoftObjectPath());
		const bool bAnim = BuildAnimBP(Settings->FirstPersonAnimBP.ToSoftObjectPath(), Settings->CharacterMesh, bForce);
		if (Settings->bAddBuiltAssetsToAlwaysCook)
		{
			if (bLens)
			{
				AddToAlwaysCook(FPackageName::GetLongPackagePath(Settings->LensMaterial.ToSoftObjectPath().GetLongPackageName()));
			}
			if (bAnim)
			{
				AddToAlwaysCook(FPackageName::GetLongPackagePath(Settings->FirstPersonAnimBP.ToSoftObjectPath().GetLongPackageName()));
			}
		}
	}

	static void AutoBuild()
	{
		const UBodycamKitSettings* Settings = UBodycamKitSettings::Get();
		if (Settings && Settings->bAutoBuildAssets)
		{
			Build(false);
		}
	}
}

static FAutoConsoleCommand CmdBodycamKitRebuildAssets(
	TEXT("BodycamKit.RebuildAssets"),
	TEXT("Builds the lens material (if missing) and rebuilds the first person Anim Blueprint for the character mesh set in Project Settings > Plugins > Bodycam Kit."),
	FConsoleCommandDelegate::CreateLambda([]() { BodycamKitAssets::Build(true); }));

class FBodycamKitEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// -BodycamKitBuildAssets: also build from a commandlet (build machines)
		if ((GIsEditor && !IsRunningCommandlet()) || FParse::Param(FCommandLine::Get(), TEXT("BodycamKitBuildAssets")))
		{
			PostEngineInitHandle = FCoreDelegates::GetOnPostEngineInit().AddStatic(&BodycamKitAssets::AutoBuild);
		}
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::GetOnPostEngineInit().Remove(PostEngineInitHandle);
	}

private:
	FDelegateHandle PostEngineInitHandle;
};

IMPLEMENT_MODULE(FBodycamKitEditorModule, BodycamKitEditor);
