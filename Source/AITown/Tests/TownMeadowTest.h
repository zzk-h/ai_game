#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "TownPlayerController.h"
#include "TownMeadowLayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "UnrealClient.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/App.h"
#include "HAL/PlatformMisc.h"
#include "Containers/Ticker.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

/**
 * P12 local acceptance harness (client only, opt-in command line; never runs in normal play).
 *   -TownMeadowPlay  : logs in via the normal ServerEntry path, waits for shader compilation to go idle, then captures
 *                      the real game view (default follow camera, then a closer follow boom for wind/palette/density
 *                      comparison) into Saved/Screenshots. No gameplay/economy action is issued.
 *   -TownMeadowPerf  : same login, then records per-frame wall-clock intervals at 1280x720 for the active density tiers
 *                      (or for the OFF baseline when paired with -TownMeadowOff). Logs [PERF] lines with count/ms/fps.
 * Both modes exit the process themselves (HARNESS_EXIT_OK). Evidence files land under Saved/Logs and Saved/Screenshots.
 */
struct FTownMeadowTest
{
	struct FPhase { FString Name; float Duration = 8.0f; FString Tier; };

	struct FState
	{
		TWeakObjectPtr<ATownPlayerController> PC;
		TWeakObjectPtr<ATownMeadowLayer> Layer;
		bool bPerf = false;
		bool bStudioTest = false;
		int32 Step = 0;
		int32 Sub = 0;
		double Since = 0.0;
		double InTownAt = 0.0;
		double ShaderIdleSince = 0.0;
		// frame interval recording (milliseconds)
		bool bRecording = false;
		double LastFrameTime = 0.0;
		TArray<double> FrameDeltas;
		// perf phases
		TArray<FPhase> Phases;
		int32 Phase = 0;
		int32 PhaseSub = 0;
		// saved camera tweak for the close-up shots
		float SavedArmLength = 1120.0f;
		FRotator SavedArmRot = FRotator(-41.0f, -126.0f, 0.0f);
		bool bSavedArm = false;
		TWeakObjectPtr<ACameraActor> PondCamera;
		FTSTicker::FDelegateHandle TickerHandle;
	};

	static ATownMeadowLayer* FindLayer(ATownPlayerController* PC)
	{
		if (!PC || !PC->GetWorld()) return nullptr;
		if (PC->MeadowLayer) return PC->MeadowLayer;
		for (TActorIterator<ATownMeadowLayer> It(PC->GetWorld()); It; ++It) return *It;
		return nullptr;
	}

	static bool ShadersCompiling()
	{
#if WITH_EDITOR
		return GShaderCompilingManager && GShaderCompilingManager->IsCompiling();
#else
		return false;
#endif
	}

	static void Shot(const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FString(Name), true, true);
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=SHOT name=%s time=%.3f"), Name, FPlatformTime::Seconds());
	}

	static void State(ATownPlayerController* PC, const TCHAR* Event)
	{
		ATownMeadowLayer* L = FindLayer(PC);
		if (L)
		{
			UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=%s %s"), Event, *L->GetSummary());
		}
		else
		{
			UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=%s layer=absent"), Event);
		}
	}

	static FState* Raw(TSharedPtr<FState>& S) { return S.Get(); }

	static void Arm(TSharedPtr<FState> S)
	{
		if (!S.IsValid() || !S->PC.IsValid()) return;
		FTimerHandle H;
		S->PC->GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([S]() { Update(S); }), 0.05f, false);
	}

	static void Fail(TSharedPtr<FState> S, const TCHAR* Why)
	{
		UE_LOG(LogTemp, Error, TEXT("[TownTest][Meadow] event=FAIL reason=%s step=%d"), Why, S->Step);
		if (S.IsValid() && S->PC.IsValid()) S->PC->GetWorldTimerManager().ClearAllTimersForObject(S->PC.Get());
		FPlatformMisc::RequestExit(false);
	}

	static void Start(ATownPlayerController& PC)
	{
		const bool bPlay = FParse::Param(FCommandLine::Get(), TEXT("TownMeadowPlay"));
		const bool bPerf = FParse::Param(FCommandLine::Get(), TEXT("TownMeadowPerf"));
		const bool bStudioTest = FParse::Param(FCommandLine::Get(), TEXT("TownMeadowStudioTest"));
		if (!bPlay && !bPerf && !bStudioTest) return;
		if (PC.GetNetMode() != NM_Client || PC.GetWorld()->URL.Host != TEXT("127.0.0.1")) return;
		TSharedPtr<FState> S = MakeShared<FState>();
		S->PC = &PC;
		S->Layer = FindLayer(&PC);
		S->bStudioTest = bStudioTest && !bPlay && !bPerf;
		S->bPerf = bPerf && !bPlay && !bStudioTest; // Play, then studio self-test take precedence if flags are combined
		S->Since = FPlatformTime::Seconds();
		S->Step = 1;
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=HARNESS_START mode=%s meadowOffFlag=%d tuningPresent=%d"), S->bStudioTest ? TEXT("STUDIO_TEST") : (S->bPerf ? TEXT("PERF") : TEXT("PLAY")), FParse::Param(FCommandLine::Get(), TEXT("TownMeadowOff")) ? 1 : 0, FPaths::FileExists(FPaths::Combine(FPaths::ProjectContentDir(), TEXT("AITown/Data/GrassTuning.json"))) ? 1 : 0);
		PC.ServerEntry(TEXT("草甸验收"), TEXT("2468"), true);
		S->TickerHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([S](float) -> bool
		{
			if (S.IsValid() && S->bRecording && S->PC.IsValid())
			{
				const double Now = FPlatformTime::Seconds();
				if (S->LastFrameTime > 0.0) S->FrameDeltas.Add((Now - S->LastFrameTime) * 1000.0);
				S->LastFrameTime = Now;
			}
			return true;
		}));
		Arm(S);
	}

	static double Pct(const TArray<double>& Sorted, double P)
	{
		if (!Sorted.Num()) return 0.0;
		const double Idx = (Sorted.Num() - 1) * P;
		const int32 Lo = FMath::FloorToInt(Idx), Hi = FMath::CeilToInt(Idx);
		return Lo == Hi ? Sorted[Lo] : FMath::Lerp(Sorted[Lo], Sorted[Hi], Idx - Lo);
	}

	static void LogPerf(TSharedPtr<FState>& S, const FString& PhaseName, double Seconds, int32 Frames)
	{
		ATownPlayerController* PC = S->PC.Get();
		if (!PC || Frames <= 0) return;
		TArray<double> D = S->FrameDeltas;
		D.Sort();
		double Sum = 0.0;
		for (double V : D) Sum += V;
		const double Avg = Sum / D.Num();
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=PERF phase=%s seconds=%.3f frames=%d avgMs=%.3f minMs=%.3f p50Ms=%.3f p95Ms=%.3f p99Ms=%.3f maxMs=%.3f fps=%.2f %s"),
			*PhaseName, Seconds, D.Num(), Avg, D[0], Pct(D, 0.5), Pct(D, 0.95), Pct(D, 0.99), D.Last(), Avg > 0 ? 1000.0 / Avg : 0.0, *FindLayer(PC)->GetSummary());
	}

	static void EnterCloseCamera(TSharedPtr<FState>& S)
	{
		ATownPlayerController* PC = S->PC.Get();
		APawn* P = PC ? PC->GetPawn() : nullptr;
		USpringArmComponent* Boom = P ? P->FindComponentByClass<USpringArmComponent>() : nullptr;
		if (Boom && !S->bSavedArm)
		{
			S->SavedArmLength = Boom->TargetArmLength;
			S->SavedArmRot = Boom->GetRelativeRotation();
			S->bSavedArm = true;
			Boom->TargetArmLength = 430.0f;
			Boom->SetRelativeRotation(FRotator(-24.0f, -122.0f, 0.0f));
			UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=CLOSE_CAMERA boomCm=430 pitch=-24 yaw=-122 (local pawn camera only; restored at exit)"));
		}
	}

	static void RestoreCamera(TSharedPtr<FState>& S)
	{
		ATownPlayerController* PC = S->PC.Get();
		APawn* P = PC ? PC->GetPawn() : nullptr;
		USpringArmComponent* Boom = P ? P->FindComponentByClass<USpringArmComponent>() : nullptr;
		if (Boom && S->bSavedArm)
		{
			Boom->TargetArmLength = S->SavedArmLength;
			Boom->SetRelativeRotation(S->SavedArmRot);
		}
	}

	static void EnterPlayStep(TSharedPtr<FState>& S, int32 NewStep, double Now)
	{
		ATownPlayerController* PC = S->PC.Get();
		ATownMeadowLayer* L = FindLayer(PC);
		S->Step = NewStep;
		S->Sub = 0;
		S->Since = Now;
		switch (NewStep)
		{
		case 3: State(PC, TEXT("PLAY_DEFAULT_SPAWN_VIEW")); break;
		case 4: EnterCloseCamera(S); State(PC, TEXT("PLAY_DEFAULT_CLOSE")); break;
		case 5: State(PC, TEXT("PLAY_WIND_DEFAULT_T0")); break;
		case 6: if (L) { L->SetWindStrength(2.6f); L->SetWindSpeed(1.5f); } State(PC, TEXT("PLAY_WIND_STRONG_T0")); break;
		case 7: if (L) L->SetPalettePreset(TEXT("golden")); State(PC, TEXT("PLAY_PALETTE_GOLDEN")); break;
		case 8: if (L) L->SetPalettePreset(TEXT("lush")); State(PC, TEXT("PLAY_PALETTE_LUSH")); break;
		case 9: if (L) L->SetPalettePreset(TEXT("default")); if (L) L->SetDensityTier(TEXT("low")); State(PC, TEXT("PLAY_DENSITY_LOW")); break;
		case 10: if (L) L->SetDensityTier(TEXT("high")); State(PC, TEXT("PLAY_DENSITY_HIGH")); break;
		case 11: if (L) L->SetDensityTier(TEXT("medium")); State(PC, TEXT("PLAY_DENSITY_MEDIUM")); break;
		case 12:
		{
			RestoreCamera(S);
			const FVector CamLoc(-470.0, 600.0, 285.0);
			const FVector LookAt(-392.0, 505.0, 40.0);
			if (UWorld* W = PC ? PC->GetWorld() : nullptr)
			{
				ACameraActor* Cam = W->SpawnActor<ACameraActor>(CamLoc, (LookAt - CamLoc).Rotation());
				if (Cam)
				{
					Cam->GetCameraComponent()->SetFieldOfView(46.0f);
					S->PondCamera = Cam;
					PC->SetViewTarget(Cam);
				}
			}
			State(PC, TEXT("PLAY_REED_ACCENT_CAMERA"));
			break;
		}
		default: break;
		}
	}

	static void EnterPerf(TSharedPtr<FState>& S, double Now)
	{
		ATownPlayerController* PC = S->PC.Get();
		ATownMeadowLayer* L = FindLayer(PC);
		S->Phases.Reset();
		if (L && L->IsMeadowEnabled())
		{
			S->Phases.Add({TEXT("ON_medium"), 10.0f, TEXT("medium")});
			S->Phases.Add({TEXT("ON_low"), 8.0f, TEXT("low")});
			S->Phases.Add({TEXT("ON_high"), 8.0f, TEXT("high")});
		}
		else
		{
			S->Phases.Add({TEXT("OFF_baseline"), 10.0f, FString()});
		}
		S->Step = 4;
		S->Phase = 0;
		S->PhaseSub = 0;
		S->Since = Now;
		State(PC, TEXT("PERF_START"));
	}

	/** Self-test for the Art Studio debug API: drives the same layer setters as the Slate panel and logs every state. */
	static void EnterStudioTest(TSharedPtr<FState>& S, double Now)
	{
		ATownPlayerController* PC = S->PC.Get();
		ATownMeadowLayer* L = FindLayer(PC);
		S->Step = 20;
		S->Sub = 0;
		S->Since = Now;
		State(PC, TEXT("STUDIO_TEST_START"));
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=STUDIO_TEST_PANEL layer=%d studioActive=%d brushActive=%d"), L ? 1 : 0, L && L->IsStudioActive() ? 1 : 0, L && L->IsStudioBrushActive() ? 1 : 0);
	}

	static void Finish(TSharedPtr<FState>& S, const TCHAR* Event)
	{
		S->bRecording = false;
		RestoreCamera(S);
		State(S->PC.Get(), Event);
		UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=HARNESS_EXIT_OK"));
		FTSTicker::GetCoreTicker().RemoveTicker(S->TickerHandle);
		FPlatformMisc::RequestExit(false);
	}

	static void Update(TSharedPtr<FState> S)
	{
		ATownPlayerController* PC = S.IsValid() ? S->PC.Get() : nullptr;
		if (!PC || !PC->GetWorld()) return;
		const double Now = FPlatformTime::Seconds();
		ATownMeadowLayer* L = FindLayer(PC);

		if (S->Step == 1)
		{
			if (Now - S->Since >= 0.55)
			{
				PC->ServerEntry(TEXT("草甸验收"), TEXT("2468"), false);
				S->Step = 2; S->Since = Now;
			}
			Arm(S); return;
		}
		if (S->Step == 2)
		{
			if (!PC->bInTown || !PC->GetPawn())
			{
				if (Now - S->Since > 20.0) { Fail(S, TEXT("login_timeout")); return; }
				Arm(S); return;
			}
			if (S->InTownAt <= 0.0)
			{
				S->InTownAt = Now;
				S->Layer = L;
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=IN_TOWN pawn=%s layer=%d"), *PC->GetPawn()->GetActorLocation().ToString(), L ? 1 : 0);
				if (L) L->AuditImportedChannels();
			}
			const bool bCompiling = ShadersCompiling();
			if (bCompiling) S->ShaderIdleSince = 0.0;
			else if (S->ShaderIdleSince <= 0.0) S->ShaderIdleSince = Now;
			const double IdleFor = S->ShaderIdleSince > 0.0 ? Now - S->ShaderIdleSince : 0.0;
			const bool bSettled = (Now - S->InTownAt) >= 3.0 && IdleFor >= 1.5;
			if (bSettled || (Now - S->InTownAt) > 75.0)
			{
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=WARM_DONE waited=%.2fs compiling=%d idle=%.2fs"), Now - S->InTownAt, bCompiling ? 1 : 0, IdleFor);
				State(PC, TEXT("PLAY_OR_PERF_BEGIN"));
				if (S->bStudioTest) EnterStudioTest(S, Now);
				else if (S->bPerf) EnterPerf(S, Now);
				else EnterPlayStep(S, 3, Now);
			}
			Arm(S); return;
		}

		if (S->Step >= 20 && S->Step <= 25 && S->bStudioTest)
		{
			// ---------------- Art Studio self-test: same layer setters as the interactive Slate panel ----------------
			ATownMeadowLayer* SL = FindLayer(PC);
			const double E = Now - S->Since;
			switch (S->Step)
			{
			case 20:
				if (S->Sub == 0 && E >= 0.9) { Shot(TEXT("Studio_T01_Default")); S->Sub = 1; }
				if (E >= 1.7)
				{
					if (SL)
					{
						SL->StudioSetSpacingCm(11.5f);
						SL->StudioSetHeightJitter(0.08f);
						SL->StudioSetFlowerFrequency(0.18f);
						SL->SetBrightness(1.12f);
					}
					S->Step = 21; S->Sub = 0; S->Since = Now;
				}
				break;
			case 21:
				if (S->Sub == 0 && E >= 1.0) { State(PC, TEXT("STUDIO_T_DENSE_SHORT_FLOWERS")); Shot(TEXT("Studio_T02_DenseShort_Flowers")); S->Sub = 1; }
				if (E >= 1.9)
				{
					if (SL)
					{
						SL->StudioSetSetbackCm(0.0f);
						SL->StudioSetSpacingCm(15.0f);
						SL->StudioSetPaletteMix(TEXT("dry"), 0.55f);
						SL->StudioSetGroupWeight(SL->StudioGetSelectedPalette(), 0, 0.15f);
						SL->SetWindStrength(1.6f);
					}
					S->Step = 22; S->Sub = 0; S->Since = Now;
				}
				break;
			case 22:
				if (S->Sub == 0 && E >= 1.1) { State(PC, TEXT("STUDIO_T_SETBACK0_WARM_DRYGROUP")); Shot(TEXT("Studio_T03_Setback0_Warm")); S->Sub = 1; }
				if (E >= 2.0)
				{
					if (SL) SL->StudioResetDefaults();
					S->Step = 23; S->Sub = 0; S->Since = Now;
				}
				break;
			case 23:
				if (S->Sub == 0 && E >= 1.0)
				{
					State(PC, TEXT("STUDIO_T_RESET_DEFAULTS"));
					if (SL)
					{
						const bool bOk = SL->StudioPaintWorld(180.0f, 320.0f, 40.0f, true);
						UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=STUDIO_TEST_PAINT_ADD ok=%d brushCells=%d"), bOk ? 1 : 0, SL->StudioGetBrushCellCount());
					}
					S->Sub = 1;
				}
				if (S->Sub == 1 && E >= 2.0) { State(PC, TEXT("STUDIO_T_BRUSH_ADD")); Shot(TEXT("Studio_T04_BrushAdd")); S->Sub = 2; }
				if (S->Sub == 2 && E >= 2.8)
				{
					if (SL)
					{
						const bool bOk = SL->StudioPaintWorld(180.0f, 320.0f, 40.0f, false);
						UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=STUDIO_TEST_PAINT_ERASE ok=%d brushCells=%d"), bOk ? 1 : 0, SL->StudioGetBrushCellCount());
					}
					S->Step = 24; S->Sub = 0; S->Since = Now;
				}
				break;
			case 24:
				if (S->Sub == 0 && E >= 1.1) { State(PC, TEXT("STUDIO_T_BRUSH_ERASE")); Shot(TEXT("Studio_T05_BrushErase")); S->Sub = 1; }
				if (E >= 2.0)
				{
					if (SL)
					{
						SL->StudioClearBrush();
						SL->StudioExportPreset();
						State(PC, TEXT("STUDIO_T_EXPORTED_BRUSH_CLEARED"));
					}
					S->Step = 25; S->Sub = 0; S->Since = Now;
				}
				break;
			case 25:
				if (S->Sub == 0 && E >= 1.1) { Shot(TEXT("Studio_T06_Final")); S->Sub = 1; }
				if (E >= 2.0) { Finish(S, TEXT("STUDIO_TEST_DONE")); return; }
				break;
			default: break;
			}
			Arm(S); return;
		}

		if (S->Step >= 3 && S->Step <= 12 && !S->bPerf)
		{
			// ---------------- visual capture playbook (all shots are real -game frames) ----------------
			const double E = Now - S->Since;
			switch (S->Step)
			{
			case 3: // untouched default follow camera at the shop spawn: the normal game view (ON / OFF evidence)
				if (S->Sub == 0 && E >= 1.0) { Shot(TEXT("Grass_G01_Spawn_Default")); S->Sub = 1; }
				if (E >= 2.1) EnterPlayStep(S, 4, Now);
				break;
			case 4: // close follow camera settled
				if (S->Sub == 0 && E >= 1.1) { Shot(TEXT("Grass_G02_FollowClose_Default")); S->Sub = 1; }
				if (E >= 2.0) EnterPlayStep(S, 5, Now);
				break;
			case 5: // default wind, three moments 0.8 s apart
				if (S->Sub == 0 && E >= 0.0) { Shot(TEXT("Grass_G03_Wind_Default_t0")); S->Sub = 1; }
				else if (S->Sub == 1 && E >= 0.85) { Shot(TEXT("Grass_G03_Wind_Default_t1")); S->Sub = 2; }
				else if (S->Sub == 2 && E >= 1.7) { Shot(TEXT("Grass_G03_Wind_Default_t2")); S->Sub = 3; }
				if (E >= 2.6) EnterPlayStep(S, 6, Now);
				break;
			case 6: // stronger / faster wind
				if (S->Sub == 0) { Shot(TEXT("Grass_G04_Wind_Strong_t0")); S->Sub = 1; }
				else if (S->Sub == 1 && E >= 0.75) { Shot(TEXT("Grass_G04_Wind_Strong_t1")); S->Sub = 2; }
				if (E >= 1.75)
				{
					if (L) { L->SetWindStrength(1.0f); L->SetWindSpeed(1.0f); }
					EnterPlayStep(S, 7, Now);
				}
				break;
			case 7: // golden palette preset
				if (S->Sub == 0 && E >= 0.95) { Shot(TEXT("Grass_G05_Palette_Golden")); S->Sub = 1; }
				if (E >= 1.9) EnterPlayStep(S, 8, Now);
				break;
			case 8: // lush palette preset
				if (S->Sub == 0 && E >= 0.95) { Shot(TEXT("Grass_G06_Palette_Lush")); S->Sub = 1; }
				if (E >= 1.9) EnterPlayStep(S, 9, Now);
				break;
			case 9: // low density
				if (S->Sub == 0 && E >= 1.15) { Shot(TEXT("Grass_G07_Density_Low")); S->Sub = 1; }
				if (E >= 2.1) EnterPlayStep(S, 10, Now);
				break;
			case 10: // high density
				if (S->Sub == 0 && E >= 1.25) { Shot(TEXT("Grass_G08_Density_High")); S->Sub = 1; }
				if (E >= 2.2) EnterPlayStep(S, 11, Now);
				break;
			case 11: // back to medium default then exit
				if (S->Sub == 0 && E >= 1.15) { Shot(TEXT("Grass_G09_Density_Medium")); S->Sub = 1; }
				if (E >= 2.2) EnterPlayStep(S, 12, Now);
				break;
			case 12: // lake-bank reed accent seen from a review camera (client only, does not move the pawn)
				if (S->Sub == 0 && E >= 1.3) { Shot(TEXT("Grass_G10_ReedAccent_Pond")); S->Sub = 1; }
				if (E >= 2.4) { Finish(S, TEXT("PLAY_DONE")); return; }
				break;
			default: break;
			}
			Arm(S); return;
		}

		if (S->Step == 4 && S->bPerf)
		{
			// ---------------- frame-interval performance playbook ----------------
			if (S->Phase >= S->Phases.Num())
			{
				Finish(S, TEXT("PERF_DONE")); return;
			}
			const FPhase& Ph = S->Phases[S->Phase];
			if (S->PhaseSub == 0)
			{
				if (!Ph.Tier.IsEmpty() && L) L->SetDensityTier(Ph.Tier);
				S->FrameDeltas.Reset();
				S->LastFrameTime = 0.0;
				S->bRecording = false;
				S->Since = Now;
				S->PhaseSub = 1; // settle (let the rebuild / shader state / present settle)
				UE_LOG(LogTemp, Display, TEXT("[TownTest][Meadow] event=PERF_PHASE_BEGIN phase=%s"), *Ph.Name);
			}
			else if (S->PhaseSub == 1)
			{
				if (Now - S->Since >= 1.2)
				{
					S->FrameDeltas.Reset();
					S->LastFrameTime = FPlatformTime::Seconds();
					S->bRecording = true;
					S->Since = Now;
					S->PhaseSub = 2;
				}
			}
			else
			{
				const double Elapsed = Now - S->Since;
				if (Elapsed >= Ph.Duration)
				{
					S->bRecording = false;
					const int32 Frames = S->FrameDeltas.Num();
					LogPerf(S, Ph.Name, Elapsed, Frames);
					++S->Phase;
					S->PhaseSub = 0;
					S->Since = Now;
				}
			}
			Arm(S); return;
		}
		Arm(S);
	}
};
#endif
