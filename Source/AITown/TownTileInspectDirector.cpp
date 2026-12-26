#include "TownTileInspectDirector.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DecalComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HighResScreenshot.h"
#include "InputKeyEventArgs.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Slate/SceneViewport.h"
#include "TimerManager.h"
#include "TownNpcBase.h"
#include "TownPlayerController.h"
#include "UnrealClient.h"

ATownTileInspectDirector::ATownTileInspectDirector()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.05f;
}

void ATownTileInspectDirector::BeginPlay()
{
	Super::BeginPlay();
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;
	ATownPlayerController* PC = Cast<ATownPlayerController>(World->GetFirstPlayerController());
	if (!PC || !PC->IsLocalController()) return;
	OwnerPC = PC;
	bInspect = FParse::Param(FCommandLine::Get(), TEXT("TownTileInspect"));
	bSurvey = FParse::Param(FCommandLine::Get(), TEXT("TownTileSurvey"));
	if (!bInspect && !bSurvey) return;
	ModeStart = FPlatformTime::Seconds();
	bInspectTest = bInspect && FParse::Param(FCommandLine::Get(), TEXT("TownTileInspectTest"));
	if (bInspectTest) LoadInspectScript();
	SetActorTickEnabled(true);
	UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=DIRECTOR_BEGIN mode=%s inspect=%d survey=%d pc=%s"),
		bSurvey ? TEXT("SURVEY") : TEXT("INSPECT"), bInspect ? 1 : 0, bSurvey ? 1 : 0, *GetNameSafe(PC));
}

void ATownTileInspectDirector::EndPlay(const EEndPlayReason::Type Reason)
{
	// Restore only actors this director hid. The original ground / Meadow restoration belongs to ATownTileReworkLayer.
	for (const TWeakObjectPtr<AActor>& Weak : LocalHidden)
	{
		if (AActor* Actor = Weak.Get())
		{
			if (Actor->IsHidden()) Actor->SetActorHiddenInGame(false);
		}
	}
	LocalHidden.Reset();
	Super::EndPlay(Reason);
}

bool ATownTileInspectDirector::HasRenderableVisual(const AActor* Actor)
{
	if (!Actor) return false;
	TInlineComponentArray<UPrimitiveComponent*> Components(Actor);
	for (UPrimitiveComponent* Component : Components)
	{
		if (!Component || Component->bHiddenInGame || !Component->IsVisible()) continue;
		// Collision-only helpers (the walk map floor/wall boxes) are deliberately excluded. They stay intact.
		if (Component->IsA<UStaticMeshComponent>() || Component->IsA<USkeletalMeshComponent>() ||
			Component->IsA<UTextRenderComponent>() || Component->IsA<UDecalComponent>())
		{
			return true;
		}
	}
	return false;
}

void ATownTileInspectDirector::SweepRenderOnly()
{
	UWorld* World = GetWorld();
	ATownPlayerController* PC = OwnerPC.Get();
	if (!World || !PC) return;
	++Sweeps;
	APawn* LocalPawn = bInspect && PC->IsLocalController() ? PC->GetPawn() : nullptr;
	int32 NewlyHidden = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor) || Actor == this || Actor == PC) continue;
		// Reworked tile visuals are the only ground we keep. The survey backdrop is our own neutral matte.
		if (Actor->Tags.Contains(TEXT("TileReworkVisual")) || Actor->Tags.Contains(TEXT("TileSurveyBackdrop"))) continue;
		// In playable inspect mode the real local player Pawn remains visible; every other character/prop goes.
		if (LocalPawn && Actor == LocalPawn) continue;
		if (Actor->IsHidden()) continue;
		if (!HasRenderableVisual(Actor)) continue;
		const bool bNpc = Actor->IsA<ANpcBase>();
		Actor->SetActorHiddenInGame(true); // local rendering only; actor, movement, replication and collision remain alive
		LocalHidden.Add(Actor);
		if (bNpc) ++HiddenNpcCount; else ++HiddenOtherCount;
		++NewlyHidden;
	}
	if (NewlyHidden > 0 || Sweeps == 1)
	{
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=VISIBILITY_SWEEP mode=%s sweep=%d newlyHidden=%d localHiddenTotal=%d npcHiddenTotal=%d otherHiddenTotal=%d playerVisible=%d pawn=%s camera=%s"),
			bSurvey ? TEXT("SURVEY") : TEXT("INSPECT"), Sweeps, NewlyHidden, LocalHidden.Num(), HiddenNpcCount, HiddenOtherCount,
			(bInspect && LocalPawn) ? 1 : 0, *GetNameSafe(LocalPawn),
			PC->PlayerCameraManager ? *PC->PlayerCameraManager->GetCameraLocation().ToString() : TEXT("none"));
	}
}

void ATownTileInspectDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bSurvey)
	{
		if (!bSurveyStarted) BeginSurvey();
		SweepRenderOnly();
		TickSurvey();
		return;
	}
	if (bInspect)
	{
		SweepAccum += DeltaSeconds;
		if (Sweeps == 0 || SweepAccum >= 0.12)
		{
			SweepAccum = 0.0;
			SweepRenderOnly();
		}
		if (bInspectTest) TickInspectTest();
	}
}

void ATownTileInspectDirector::BeginSurvey()
{
	bSurveyStarted = true;
	UWorld* World = GetWorld();
	ATownPlayerController* PC = OwnerPC.Get();
	if (!World || !PC) { FinishSurvey(false, TEXT("NO_WORLD_OR_PC")); return; }

	// Measure the ACTUAL spawned reworked tile visuals (not a design-time estimate).
	SurveyBounds = FBox(EForceInit::ForceInit);
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!Actor || !Actor->Tags.Contains(TEXT("TileReworkVisual"))) continue;
		const FBox Box = Actor->GetComponentsBoundingBox(true);
		if (Box.IsValid) { SurveyBounds += Box; ++SurveyVisualActors; }
	}
	if (!SurveyBounds.IsValid || SurveyVisualActors != 169)
	{
		UE_LOG(LogTemp, Error, TEXT("TownTileSurvey event=BOUNDS_INVALID visualActors=%d validBounds=%d"), SurveyVisualActors, SurveyBounds.IsValid ? 1 : 0);
		FinishSurvey(false, TEXT("TILE_BOUNDS_INVALID"));
		return;
	}

	// The capture canvas matches the map's real width:height (no stretch). A uniform 3% safety margin keeps every
	// silhouette edge inside the PNG while the map itself fills ~97% of both dimensions.
	const float Aspect = static_cast<float>(SurveyWidth) / static_cast<float>(SurveyHeight);
	const FVector Extent = SurveyBounds.GetExtent();
	const FVector Center = SurveyBounds.GetCenter();
	const float ViewWidth = FMath::Max(static_cast<float>(Extent.X * 2.0), static_cast<float>(Extent.Y * 2.0) * Aspect) * 1.03f;

	OutputPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Review"), TEXT("TileRework"), TEXT("UE_Slice"), TEXT("Survey"), TEXT("Town_TilesOnly_Panorama.png")));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(OutputPath), true);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags |= RF_Transient;

	// A neutral UE BasicShape plane, far below the ground hull, is only a presentation matte. It is not part of the map.
	SurveyBackdrop = World->SpawnActor<AStaticMeshActor>(FVector(Center.X, Center.Y, static_cast<float>(SurveyBounds.Min.Z) - 24.0), FRotator::ZeroRotator, SpawnParams);
	if (SurveyBackdrop)
	{
		SurveyBackdrop->Tags.AddUnique(TEXT("TileSurveyBackdrop"));
		UStaticMeshComponent* Plane = SurveyBackdrop->GetStaticMeshComponent();
		Plane->SetMobility(EComponentMobility::Movable);
		Plane->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
		Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Plane->SetGenerateOverlapEvents(false);
		Plane->SetCanEverAffectNavigation(false);
		Plane->SetCastShadow(false);
		// Engine's stock EmissiveMeshMaterial is unlit: the matte stays a flat, calm slate colour instead of receiving the
		// sun's cast shadows (which otherwise draw a heavy dark outline around the six-sided map silhouette).
		if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial")))
		{
			if (UMaterialInstanceDynamic* Matte = UMaterialInstanceDynamic::Create(Base, SurveyBackdrop))
			{
				Matte->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.030f, 0.067f, 0.095f, 1.0f));
				Plane->SetMaterial(0, Matte);
			}
		}
		Plane->SetWorldLocation(FVector(Center.X, Center.Y, static_cast<float>(SurveyBounds.Min.Z) - 24.0));
		Plane->SetWorldScale3D(FVector(120.0f, 120.0f, 1.0f));
	}

	// A true orthographic camera at world +Z looking straight down -Z. We choose Yaw +90 (Roll 0) so screen-up is
	// world +Y (authored north) and screen-right is world -X. That is a pure rigid rotation of the real map (not a
	// mirror and not a post-process re-layout); no post-capture rotation or resampling is applied. We explicitly pin
	// the orthographic axis to XFOV, making OrthoWidth the horizontal world extent for this landscape canvas.
	const FVector CameraLocation(Center.X, Center.Y, static_cast<float>(SurveyBounds.Max.Z) + 4800.0f);
	const FRotator SurveyRotation(-90.0f, 90.0f, 0.0f);
	SurveyCamera = World->SpawnActor<ACameraActor>(CameraLocation, SurveyRotation, SpawnParams);
	if (!SurveyCamera) { FinishSurvey(false, TEXT("NO_CAMERA")); return; }
	UCameraComponent* Cam = SurveyCamera->GetCameraComponent();
	Cam->SetProjectionMode(ECameraProjectionMode::Orthographic);
	Cam->SetOrthoWidth(ViewWidth);
	Cam->SetAutoCalculateOrthoPlanes(false);
	Cam->SetOrthoNearClipPlane(10.0f);
	Cam->SetOrthoFarClipPlane(9000.0f);
	Cam->SetConstraintAspectRatio(false);
	Cam->bOverrideAspectRatioAxisConstraint = true;
	Cam->AspectRatioAxisConstraint = EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV;
	Cam->PostProcessBlendWeight = 1.0f;
	// Straight-down survey only: remove lens vignette/fringing so the border colour is not darkened. Lighting/exposure
	// still comes from the project's normal authored sun, sky light and post process.
	Cam->PostProcessSettings.bOverride_VignetteIntensity = true;
	Cam->PostProcessSettings.VignetteIntensity = 0.0f;
	Cam->PostProcessSettings.bOverride_SceneFringeIntensity = true;
	Cam->PostProcessSettings.SceneFringeIntensity = 0.0f;
	SurveyCamera->SetActorLocationAndRotation(CameraLocation, SurveyRotation);
	PC->SetViewTarget(SurveyCamera);

	SurveyPhase = 1;
	SurveyPhaseStart = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Display, TEXT("TownTileSurvey event=CAMERA_READY projection=Orthographic pitch=-90 yaw=90 roll=0 screenUp=+Y screenRight=-X aspectAxis=XFOV orthoWidthCm=%.2f visualActors=%d boundsMin=%s boundsMax=%s boundsSize=%s center=%s cameraPos=%s canvas=%dx%d output=%s"),
		ViewWidth, SurveyVisualActors, *SurveyBounds.Min.ToString(), *SurveyBounds.Max.ToString(), *SurveyBounds.GetSize().ToString(), *Center.ToString(), *CameraLocation.ToString(), SurveyWidth, SurveyHeight, *OutputPath);
}

void ATownTileInspectDirector::TickSurvey()
{
	if (bSurveyFinished || SurveyPhase <= 0) return;
	UWorld* World = GetWorld();
	ATownPlayerController* PC = OwnerPC.Get();
	if (!World || !PC) { FinishSurvey(false, TEXT("WORLD_LOST")); return; }
	const double Now = FPlatformTime::Seconds();
	const double ElapsedPhase = Now - SurveyPhaseStart;
	const double ElapsedTotal = Now - ModeStart;

	if (SurveyPhase == 1)
	{
		// Let view-target switch, exposure adaptation and any render resource work settle before the tiled capture.
		if (ElapsedPhase >= 4.0)
		{
			FHighResScreenshotConfig& Config = GetHighResScreenshotConfig();
			Config.SetFilename(OutputPath);
			const bool bResolutionSet = Config.SetResolution(static_cast<uint32>(SurveyWidth), static_cast<uint32>(SurveyHeight), 1.0f);
			FSceneViewport* SceneViewport = (GEngine && GEngine->GameViewport) ? GEngine->GameViewport->GetGameViewport() : nullptr;
			if (!bResolutionSet || !SceneViewport) { FinishSurvey(false, TEXT("CAPTURE_SETUP_FAILED")); return; }
			SurveyPhase = 2;
			SurveyPhaseStart = Now;
			SurveyLastBytes = 0.0;
			SurveyStablePolls = 0;
			UE_LOG(LogTemp, Display, TEXT("TownTileSurvey event=CAPTURE_REQUESTED api=HighResScreenshot realUE=1 width=%d height=%d settleSec=%.2f output=%s"),
				SurveyWidth, SurveyHeight, ElapsedPhase, *OutputPath);
			SceneViewport->TakeHighResScreenShot();
		}
		return;
	}

	if (SurveyPhase == 2)
	{
		const double Bytes = FPaths::FileExists(OutputPath) ? static_cast<double>(IFileManager::Get().FileSize(*OutputPath)) : 0.0;
		if (Bytes > 100000.0)
		{
			if (Bytes == SurveyLastBytes) ++SurveyStablePolls; else { SurveyLastBytes = Bytes; SurveyStablePolls = 1; }
			if (SurveyStablePolls >= 2)
			{
				UE_LOG(LogTemp, Display, TEXT("TownTileSurvey event=CAPTURE_SAVED file=%s bytes=%d width=%d height=%d totalSec=%.2f pixelSource=UnrealEditorHighResScreenshot"),
					*OutputPath, static_cast<int32>(Bytes), SurveyWidth, SurveyHeight, ElapsedTotal);
				SurveyPhase = 3;
				SurveyPhaseStart = Now;
				return;
			}
		}
		if (ElapsedPhase > 45.0)
		{
			UE_LOG(LogTemp, Error, TEXT("TownTileSurvey event=CAPTURE_TIMEOUT phaseSec=%.2f fileExists=%d bytes=%d"), ElapsedPhase, FPaths::FileExists(OutputPath) ? 1 : 0, static_cast<int32>(Bytes));
			FinishSurvey(false, TEXT("CAPTURE_TIMEOUT"));
		}
		return;
	}

	if (SurveyPhase == 3 && ElapsedPhase >= 0.35)
	{
		FinishSurvey(true, TEXT("CAPTURE_OK"));
	}
}

void ATownTileInspectDirector::FinishSurvey(bool bOk, const TCHAR* Reason)
{
	if (bSurveyFinished) return;
	bSurveyFinished = true;
	const double Total = FPlatformTime::Seconds() - ModeStart;
	UE_LOG(LogTemp, Display, TEXT("TownTileSurvey event=%s ok=%d reason=%s output=%s canvas=%dx%d visualActors=%d hiddenLocalTotal=%d localHiddenNpc=%d elapsedSec=%.2f"),
		bOk ? TEXT("DONE") : TEXT("FAILED"), bOk ? 1 : 0, Reason, *OutputPath, SurveyWidth, SurveyHeight, SurveyVisualActors, LocalHidden.Num(), HiddenNpcCount, Total);
	if (ATownPlayerController* PC = OwnerPC.Get())
	{
		if (UWorld* World = PC->GetWorld())
		{
			FTimerHandle ExitTimer;
			World->GetTimerManager().SetTimer(ExitTimer, FTimerDelegate::CreateLambda([]() { FPlatformMisc::RequestExit(false); }), 0.35f, false);
		}
	}
}

void ATownTileInspectDirector::LoadInspectScript()
{
	InspectScriptDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Review"), TEXT("TileRework"), TEXT("UE_Slice"), TEXT("Survey")));
	const FString ScriptPath = FPaths::Combine(InspectScriptDir, TEXT("inspect_test_script.txt"));
	TArray<FString> Raw;
	if (!FFileHelper::LoadFileToStringArray(Raw, *ScriptPath))
	{
		UE_LOG(LogTemp, Error, TEXT("TownTileInspect event=TEST_SCRIPT_MISSING path=%s"), *ScriptPath);
		return;
	}
	for (FString Line : Raw)
	{
		Line.TrimStartAndEndInline();
		if (!Line.IsEmpty() && !Line.StartsWith(TEXT("#"))) InspectScript.Add(Line);
	}
	UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_SCRIPT_LOADED path=%s commands=%d"), *ScriptPath, InspectScript.Num());
}

void ATownTileInspectDirector::TickInspectTest()
{
	if (bTestFinished) return;
	ATownPlayerController* PC = OwnerPC.Get();
	UWorld* World = GetWorld();
	if (!PC || !World) return;
	const double Now = FPlatformTime::Seconds();
	if (!bTestArmed)
	{
		if (!PC->GetPawn() || PC->GetViewTarget() != PC->GetPawn()) return;
		bTestArmed = true;
		bTestWaiting = true;
		TestWaitUntil = Now + 3.5;
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_ARMED inputDevice=EngineSimulatedKeyEvent inputPath=APlayerController.InputKey settleSec=3.50 pawn=%s"), *GetNameSafe(PC->GetPawn()));
		return;
	}
	if (Now - ModeStart > 150.0)
	{
		bTestFinished = true;
		UE_LOG(LogTemp, Error, TEXT("TownTileInspect event=TEST_TIMEOUT elapsedSec=%.2f"), Now - ModeStart);
		FTimerHandle TestExitTimer;
		PC->GetWorldTimerManager().SetTimer(TestExitTimer, FTimerDelegate::CreateLambda([]() { FPlatformMisc::RequestExit(false); }), 0.25f, false);
		return;
	}
	if (bTestReleasePending && Now >= TestReleaseAt)
	{
		const bool bAccepted = PC->InputKey(FInputKeyEventArgs::CreateSimulated(TestReleaseKey, IE_Released, 0.0f));
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_INPUT_RELEASE key=%s via=APlayerController.InputKey inputReturn=%d mono=%.3f"), *TestReleaseKey.ToString(), bAccepted ? 1 : 0, Now);
		bTestReleasePending = false;
	}
	if (bTestWaiting)
	{
		if (Now < TestWaitUntil) return;
		bTestWaiting = false;
	}
	if (bTestWaitMove)
	{
		if (PC->IsInspectMoveTracking()) bTestMoveObserved = true;
		if (bTestMoveObserved && !PC->IsInspectMoveTracking())
		{
			bTestWaitMove = false;
			UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_MOVE_WAIT_DONE mono=%.3f"), Now);
		}
		else if (Now >= TestMoveDeadline)
		{
			bTestWaitMove = false;
			UE_LOG(LogTemp, Error, TEXT("TownTileInspect event=TEST_MOVE_WAIT_TIMEOUT observedMovement=%d mono=%.3f"), bTestMoveObserved ? 1 : 0, Now);
		}
		else return;
	}
	if (bTestWaitingShot)
	{
		const double Bytes = FPaths::FileExists(TestShotFile) ? static_cast<double>(IFileManager::Get().FileSize(*TestShotFile)) : 0.0;
		if (Bytes > 50000.0)
		{
			if (TestShotFirstSeen <= 0.0) TestShotFirstSeen = Now;
			if (Now - TestShotFirstSeen >= 0.15)
			{
				bTestWaitingShot = false;
				UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_SHOT_SAVED file=%s bytes=%d realUE=1"), *TestShotFile, static_cast<int32>(Bytes));
				bTestWaiting = true;
				TestWaitUntil = Now + 0.12;
			}
			return;
		}
		if (Now >= TestShotDeadline)
		{
			bTestWaitingShot = false;
			UE_LOG(LogTemp, Error, TEXT("TownTileInspect event=TEST_SHOT_TIMEOUT file=%s bytes=%d"), *TestShotFile, static_cast<int32>(Bytes));
			bTestWaiting = true;
			TestWaitUntil = Now + 0.12;
		}
		return;
	}
	if (bTestReleasePending) return;
	if (InspectScriptIndex >= InspectScript.Num())
	{
		bTestFinished = true;
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_DONE ok=1 elapsedSec=%.2f outputDir=%s"), Now - ModeStart, *InspectScriptDir);
		FTimerHandle TestExitTimer;
		PC->GetWorldTimerManager().SetTimer(TestExitTimer, FTimerDelegate::CreateLambda([]() { FPlatformMisc::RequestExit(false); }), 0.35f, false);
		return;
	}

	const FString Line = InspectScript[InspectScriptIndex++];
	TArray<FString> Parts;
	Line.ParseIntoArrayWS(Parts);
	if (Parts.Num() == 0) return;
	const FString Op = Parts[0].ToLower();
	if (Op == TEXT("wait") && Parts.Num() >= 2)
	{
		const double Seconds = FCString::Atof(*Parts[1]);
		bTestWaiting = true;
		TestWaitUntil = Now + FMath::Max(0.0, Seconds);
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_WAIT seconds=%.2f mono=%.3f"), Seconds, Now);
		return;
	}
	if (Op == TEXT("waitmove"))
	{
		const double Timeout = Parts.Num() >= 2 ? FCString::Atof(*Parts[1]) : 15.0;
		bTestWaitMove = true;
		bTestMoveObserved = PC->IsInspectMoveTracking();
		TestMoveDeadline = Now + FMath::Max(0.5, Timeout);
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_WAIT_MOVE timeoutSec=%.2f currentlyMoving=%d mono=%.3f"), Timeout, bTestMoveObserved ? 1 : 0, Now);
		return;
	}
	if (Op == TEXT("mouse") && Parts.Num() >= 3)
	{
		const int32 X = FCString::Atoi(*Parts[1]);
		const int32 Y = FCString::Atoi(*Parts[2]);
		PC->SetMouseLocation(X, Y);
		float GotX = -1.0f, GotY = -1.0f;
		const bool bGot = PC->GetMousePosition(GotX, GotY);
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_MOUSE_POS requested=(%d,%d) viewportGot=(%.1f,%.1f) valid=%d mono=%.3f"), X, Y, GotX, GotY, bGot ? 1 : 0, Now);
		return;
	}
	if (Op == TEXT("click") && Parts.Num() >= 3)
	{
		const int32 X = FCString::Atoi(*Parts[1]);
		const int32 Y = FCString::Atoi(*Parts[2]);
		PC->SetMouseLocation(X, Y);
		float GotX = -1.0f, GotY = -1.0f;
		const bool bGot = PC->GetMousePosition(GotX, GotY);
		const bool bAccepted = PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Pressed, 1.0f));
		TestReleaseKey = EKeys::LeftMouseButton;
		bTestReleasePending = true;
		TestReleaseAt = Now + 0.08;
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_INPUT_PRESS key=LeftMouseButton action=GroundClick via=APlayerController.InputKey inputReturn=%d screen=(%d,%d) viewportMouse=(%.1f,%.1f) valid=%d mono=%.3f"), bAccepted ? 1 : 0, X, Y, GotX, GotY, bGot ? 1 : 0, Now);
		return;
	}
	if (Op == TEXT("key") && Parts.Num() >= 2)
	{
		const FString KeyName = Parts[1].ToUpper();
		FKey Key;
		if (KeyName == TEXT("F")) Key = EKeys::F;
		else if (KeyName == TEXT("E")) Key = EKeys::E;
		else if (KeyName == TEXT("B")) Key = EKeys::B;
		else if (KeyName == TEXT("X")) Key = EKeys::X;
		else { UE_LOG(LogTemp, Warning, TEXT("TownTileInspect event=TEST_KEY_UNKNOWN key=%s"), *KeyName); return; }
		const bool bAccepted = PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.0f));
		TestReleaseKey = Key;
		bTestReleasePending = true;
		TestReleaseAt = Now + 0.08;
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_INPUT_PRESS key=%s via=APlayerController.InputKey inputReturn=%d mono=%.3f"), *KeyName, bAccepted ? 1 : 0, Now);
		return;
	}
	if (Op == TEXT("state"))
	{
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_STATE label=%s inTown=%d pawn=%s shopOpen=%d bagOpen=%d nearShop=%d workActive=%d coins=%d hudPanel=%d hud=%s viewTarget=%s"),
			Parts.Num() >= 2 ? *Parts[1] : TEXT("-"), PC->IsInTownForInspectTest() ? 1 : 0, *GetNameSafe(PC->GetPawn()), PC->IsShopOpen() ? 1 : 0, PC->IsBagOpen() ? 1 : 0,
			PC->IsNearShop() ? 1 : 0, PC->IsWorkActive() ? 1 : 0, PC->GetEconomyView().Coins, PC->HasHudPanelForInspectTest() ? 1 : 0, *GetNameSafe(PC->GetHUD()), *GetNameSafe(PC->GetViewTarget()));
		return;
	}
	if (Op == TEXT("shot") && Parts.Num() >= 2)
	{
		TestShotFile = FPaths::ConvertRelativePathToFull(FPaths::Combine(InspectScriptDir, Parts[1]));
		if (FPaths::FileExists(TestShotFile)) IFileManager::Get().Delete(*TestShotFile, false, true, true);
		bTestWaitingShot = true;
		TestShotFirstSeen = 0.0;
		TestShotDeadline = Now + 8.0;
		FScreenshotRequest::RequestScreenshot(TestShotFile, false, false);
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_SHOT_REQUESTED file=%s showUI=0 realUE=1 mono=%.3f"), *TestShotFile, Now);
		return;
	}
	if (Op == TEXT("quit"))
	{
		bTestFinished = true;
		UE_LOG(LogTemp, Display, TEXT("TownTileInspect event=TEST_DONE ok=1 elapsedSec=%.2f outputDir=%s"), Now - ModeStart, *InspectScriptDir);
		FTimerHandle TestExitTimer;
		PC->GetWorldTimerManager().SetTimer(TestExitTimer, FTimerDelegate::CreateLambda([]() { FPlatformMisc::RequestExit(false); }), 0.35f, false);
		return;
	}
	UE_LOG(LogTemp, Warning, TEXT("TownTileInspect event=TEST_COMMAND_UNKNOWN line=%s"), *Line);
}
