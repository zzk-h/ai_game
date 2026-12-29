#pragma once
#include "Shared/Character/TownPlayerPawn.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Shared/Network/TownPlayerController.h"
#include "Shared/World/TownWalkMap.h"
#include "Client/Environment/TownBreeze.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "Misc/FileHelper.h"
#include "UnrealClient.h"

// Local test only. Compare identical lenses, pixel sizes and fixed camera dwell times.
struct FTownWeatherTest
{
	double Last=0, Start=0;
	int32 Stage=-1, Reel=0;
	bool Shot=false, RouteStarted=false;
	TArray<double> Frames, GPU;
	TWeakObjectPtr<ACameraActor> Active;
	bool Shore = FParse::Param(FCommandLine::Get(),TEXT("TownShoreWalk"));
	bool Record = FParse::Param(FCommandLine::Get(),TEXT("TownWindReel"));
	int32 Sample = 0;
	FDelegateHandle Capture;
	~FTownWeatherTest()
	{
		if (Capture.IsValid()) UGameViewportClient::OnScreenshotCaptured().Remove(Capture);
	}
	void Tick(ATownPlayerController& PC)
	{
		if (!PC.GetPawn() || !PC.bInTown) return;
		const double Now=FPlatformTime::Seconds();
		if (Start==0)
		{
			Start=Last=Now+2;
			if (Record)
			{
				// Avoid PNG compression stalls during the separate video pass.
				const FString Folder=FPaths::ProjectSavedDir()/TEXT("Terrain/WindReel");
				IFileManager::Get().MakeDirectory(*Folder,true);
				Capture=UGameViewportClient::OnScreenshotCaptured().AddLambda(
					[Folder](int32 W,int32 H,const TArray<FColor>& Pixels) {
						const FString File=Folder/(FPaths::GetBaseFilename(FScreenshotRequest::GetFilename())+TEXT(".bmp"));
						FFileHelper::CreateBitmap(*File,W,H,Pixels.GetData());
					});
			}
		}
		if (Now<Start) return;
		if (Shore && !RouteStarted)
		{
			RouteStarted=true;
			PC.SetStreetView(1120);
			TArray<FVector> Path;
			const FVector Spawn=PC.GetPawn()->GetActorLocation();
			if (PC.GetWorld()->GetSubsystem<UTownWalkMap>()->FindRoute(Spawn,FVector(-360,1896,0),Path))
			{
				PC.GetPawn<ATownPlayerPawn>()->Path.Begin(Spawn,MoveTemp(Path));
				UE_LOG(LogTemp,Display,TEXT("[WindTest] shore route=%d"),PC.GetRoute().Num());
			}
		}
		const double Dt=(Now-Last)*1000.;
		Last=Now;
		const int32 Next=FMath::Min(3,int32((Now-Start)/7.));
		const double T=Now-Start-7.*Next;
		const TCHAR* Labels[]={TEXT("Lake"),TEXT("Bank"),TEXT("Farm"),TEXT("Touch")};
		if (Stage!=Next)
		{
			if (Frames.Num() && GPU.Num())
			{
				double Total=0, Sum=0;
				for (double V: Frames) Total+=V;
				for (double V: GPU) Sum+=V;
				Frames.Sort(); GPU.Sort();
				UE_LOG(LogTemp,Display,TEXT("[WindTest] %s samples=%d fps=%.2f frame95=%.2f GPUavg=%.2f GPU95=%.2f count=%d"),
					Labels[Stage],Frames.Num(),1000.*Frames.Num()/Total,Frames[int32(Frames.Num()*.95)],Sum/GPU.Num(),GPU[int32(GPU.Num()*.95)],GPU.Num());
			}
			Frames.Reset(); GPU.Reset(); Stage=Next; Shot=false; Sample=0;
			const FVector Targets[]={FVector(-220,820,-20)*2.65,FVector(-310,1920,-10),FVector(-490,-2180,12),FVector(120,1800,-20)};
			const FVector Eyes[]={FVector(1150,2300,1650)*2.65,FVector(345,2730,886),FVector(205,-1070,995),FVector(430,2210,421)};
			auto* Camera=PC.GetWorld()->SpawnActor<ACameraActor>(Eyes[Stage],(Targets[Stage]-Eyes[Stage]).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(Stage==0 ? 38:36);
			PC.SetViewTarget(Camera);
			Active=Camera;
		}
		if (Stage<3 && Active.IsValid() && PC.GetViewTarget()!=Active.Get()) PC.SetViewTarget(Active.Get());
		if (Record && Stage<3 && T>1.0+Sample*.08333 && Sample<36)
		{
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Reel%s%02d_"),Labels[Stage],Sample++),false,true);
		}
		if (!Record && Stage<3 && T>1.8 && T<6.4)
		{
			Frames.Add(Dt);
			const uint32 Cycles=RHIGetGPUFrameCycles();
			if (Cycles) GPU.Add(FPlatformTime::ToMilliseconds(Cycles));
		}
		if (!Shot && T>6.55 && Stage<3)
		{
			Shot=true;
			FScreenshotRequest::RequestScreenshot(FString(PC.Breeze ? TEXT("Wind"):TEXT("Still"))+Labels[Stage],false,true);
		}
		if (Stage==3)
		{
			if (Shore)
			{
				if (!Shot)
				{
					PC.SetViewTarget(PC.GetPawn());
					Shot=true;
				}
				const bool AtBank=FVector::Dist2D(PC.GetPawn()->GetActorLocation(),FVector(-360,1896,0))<32;
				if (AtBank && Reel<9 && T>=LastBank+.18)
				{
					LastBank=T;
					FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("BankWalk%d_"),Reel++),false,true);
				}
				if (T>24 || Reel>=9)
				{
					UE_LOG(LogTemp,Display,TEXT("[WindTest] bank arrived=%d player=%s"),AtBank,*PC.GetPawn()->GetActorLocation().ToString());
					FPlatformMisc::RequestExit(false);
				}
				return;
			}
			if (!RouteStarted)
			{
				RouteStarted=true;
				TArray<FVector> Path;
				auto* Walk=PC.GetWorld()->GetSubsystem<UTownWalkMap>();
				const FVector Spawn=PC.GetPawn()->GetActorLocation();
				const bool Wet=Walk->FindRoute(Spawn,FVector(120,1800,0),Path);
				const bool Dry=Walk->FindRoute(Spawn,FVector(-520,-2250,0),Path);
				UE_LOG(LogTemp,Display,TEXT("[WindTest] lake=%d farm=%d"),Wet,Dry);
				if (Dry) { PC.GetPawn<ATownPlayerPawn>()->Path.Begin(Spawn,MoveTemp(Path)); }
			}
			if (T>.4 && !Tapped)
			{
				Tapped=true;
				if (PC.Breeze) PC.Breeze->TouchWater(FVector(120,1800,-20));
			}
			if (PC.Breeze && T>.41 && T<2.05 && T>=.41+Reel*.083 && Reel<20)
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("Wave%02d_"),Reel++),false,true);
			}
			if (T>2.1 && !Shot)
			{
				PC.SetViewTarget(PC.GetPawn());
				PC.SetStreetView(1120);
				Shot=true;
			}
			if (Record && T>6.15+Sample*.08333 && Sample<33)
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("ReelStep%02d_"),Sample++),false,true);
			if (T>6 && Reel<21)
			{
				Reel=21;
				FScreenshotRequest::RequestScreenshot(TEXT("WindRunner"),false,true);
				UE_LOG(LogTemp,Display,TEXT("[WindTest] player=%s"), *PC.GetPawn()->GetActorLocation().ToString());
			}
			if (T>9 && Reel==21)
			{
				++Reel;
				FScreenshotRequest::RequestScreenshot(TEXT("WindStalks"),false,true);
				UE_LOG(LogTemp,Display,TEXT("[WindTest] wheat=%s"), *PC.GetPawn()->GetActorLocation().ToString());
			}
			if (T>11) FPlatformMisc::RequestExit(false);
		}
	}
	double LastBank=-1;
	bool Tapped=false;
};
#endif
