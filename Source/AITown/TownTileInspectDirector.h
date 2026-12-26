#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TownTileInspectDirector.generated.h"

class ATownPlayerController;
class ACameraActor;
class AStaticMeshActor;

/**
 * Client-only acceptance helper for the P13 tile review (2026-12-27). It is spawned by the local controller only
 * when launched with -TownTileInspect or -TownTileSurvey. It never runs on a server, never edits collision/navigation,
 * never changes gameplay state and never modifies map/assets. Visibility changes are local rendering flags only.
 *
 *   -TownTileInspect : playable "clean screen" review. Ground tile visuals + the local player Pawn stay visible;
 *                      every other mesh-like actor (NPC bodies/hats, props, buildings, crops, VFX) is hidden locally.
 *                      The controller suppresses its Slate HUD and auto-logs in. Newly replicated NPCs are swept.
 *   -TownTileSurvey  : whole-map orthographic capture. Only the 169 reworked ground visuals and a neutral UE matte
 *                      stay visible. The real UE renderer saves a single 3072x2720 PNG, then the client exits.
 */
UCLASS()
class AITOWN_API ATownTileInspectDirector : public AActor
{
	GENERATED_BODY()

public:
	ATownTileInspectDirector();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

	bool IsInspectMode() const { return bInspect; }
	bool IsSurveyMode() const { return bSurvey; }
	int32 GetLocalHiddenCount() const { return LocalHidden.Num(); }
	int32 GetLocalHiddenNpcCount() const { return HiddenNpcCount; }

private:
	void SweepRenderOnly();
	static bool HasRenderableVisual(const AActor* A);
	void BeginSurvey();
	void TickSurvey();
	void FinishSurvey(bool bOk, const TCHAR* Reason);
	void TickInspectTest();
	void LoadInspectScript();

	TWeakObjectPtr<ATownPlayerController> OwnerPC;

	UPROPERTY()
	TObjectPtr<ACameraActor> SurveyCamera;

	UPROPERTY()
	TObjectPtr<AStaticMeshActor> SurveyBackdrop;

	/** Actors this director hid itself (never the originals/Meadow owned by ATownTileReworkLayer). */
	TArray<TWeakObjectPtr<AActor>> LocalHidden;

	bool bInspect = false;
	bool bSurvey = false;
	bool bInspectTest = false;
	bool bSurveyStarted = false;
	bool bSurveyFinished = false;
	double ModeStart = 0.0;
	double SweepAccum = 0.0;
	double SurveyPhaseStart = 0.0;
	double SurveyLastBytes = 0.0;
	int32 SurveyStablePolls = 0;
	int32 SurveyPhase = 0;
	int32 Sweeps = 0;
	int32 HiddenNpcCount = 0;
	int32 HiddenOtherCount = 0;
	int32 SurveyWidth = 3072;
	int32 SurveyHeight = 2720;
	int32 SurveyVisualActors = 0;
	FBox SurveyBounds;
	FString OutputPath;

	// Optional opt-in self-test (-TownTileInspect -TownTileInspectTest), driven by a small text script in Survey/.
	// Only injects key events at APlayerController::InputKey. It never writes the Pawn/camera/gameplay transforms.
	TArray<FString> InspectScript;
	int32 InspectScriptIndex = 0;
	bool bTestArmed = false;
	bool bTestFinished = false;
	bool bTestWaiting = false;
	double TestWaitUntil = 0.0;
	bool bTestWaitingShot = false;
	double TestShotFirstSeen = 0.0;
	double TestShotDeadline = 0.0;
	FString TestShotFile;
	bool bTestReleasePending = false;
	double TestReleaseAt = 0.0;
	FKey TestReleaseKey;
	bool bTestWaitMove = false;
	bool bTestMoveObserved = false;
	double TestMoveDeadline = 0.0;
	FString InspectScriptDir;
};
