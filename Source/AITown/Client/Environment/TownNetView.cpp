#include "Client/Environment/TownNetView.h"
#include "Client/Environment/TownBreeze.h"
#include "Shared/Network/TownPlayerController.h"
#include "Shared/Character/TownPlayerPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

ATownNetView::ATownNetView()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Waterline")));
	auto Part = [this](const TCHAR* Name) {
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetVisibility(false);
		if (!IsRunningDedicatedServer())
		{
			const FString Path = FString::Printf(TEXT("/Game/AITown/Art/Fishing/%s/StaticMeshes/%s.%s"),Name,Name,Name);
			ConstructorHelpers::FObjectFinder<UStaticMesh> Asset(*Path);
			Mesh->SetStaticMesh(Asset.Object);
		}
		return Mesh;
	};
	Net = Part(TEXT("CastMesh"));
	Cord = Part(TEXT("HandCord"));
	Float = Part(TEXT("CorkFloat"));
	Fish = Part(TEXT("PondFish"));
	Tail = Part(TEXT("PondTail"));
	Splash = Part(TEXT("Spray"));
	Splash->SetCastShadow(false);
	Cord->SetCastShadow(false);
}

void ATownNetView::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const auto* GS = GetWorld()->GetGameState<ATownGameState>();
	if (!GS || !GS->GetPlots().IsValidIndex(Site)) return;
	const auto Stage = GS->GetPlots()[Site].Stage;
	const FVector Water = GetActorLocation();
	const double Now = GS->GetServerWorldTimeSeconds();
	const double T = Now + Site*1.23;
	const bool bReady = Stage==ETownSiteStage::Ready;
	const auto* Pawn = GS->Worker(Site);
	const bool bWorking = Stage==ETownSiteStage::Working;
	if (bWorking && !Pawn) return;
	auto Ripple = [&] {
		if (auto* PC = Cast<ATownPlayerController>(GetWorld()->GetFirstPlayerController()))
			if (PC->Breeze && PC->GetPawn() && FVector::DistSquared2D(PC->GetPawn()->GetActorLocation(),Water)<2250000.)
				PC->Breeze->TouchWater(Water);
	};

	// Match the hand release and the end of the authored ten-second sequence.
	const double Beat = Pawn ? 10.*(1.-FMath::Clamp((Pawn->GetWorkEnd()-Now)/TownFarm::CastSeconds,0.,1.)) : 10.;
	const double Flight = FMath::Clamp((Beat-3.2)/1.4,0.,1.);
	const double Spread = FMath::SmoothStep(0.,.55,Flight);
	const double Lift = 4.*Flight*(1.-Flight);
	FVector Landing = Water + FVector(0,0,.5+.45*FMath::Sin(T*2.6));
	FVector Center = Landing;
	FRotator Tilt(0,T*2.,0);
	Net->SetVisibility(true);
	Cord->SetVisibility(bWorking && Beat<9.8);
	if (Pawn)
	{
		const auto* Mesh = Pawn->GetMesh();
		const FVector Hand = Mesh->GetSocketLocation(TEXT("hand_r"));
		const FVector Grip = (Hand+Mesh->GetSocketLocation(TEXT("hand_l")))*.5;
		const FVector Origin = Grip + (Water-Grip).GetSafeNormal2D()*11.;
		Center = FMath::Lerp(Origin,Landing,Flight+.15*Lift)+FVector(0,0,76.*Lift);
		// Open the rim toward the fixed isometric camera, bank it flat for the landing.
		Tilt = FRotator(-48.*(1.-Spread)-20.*Lift, 54.,8.*Lift);
		const FVector Line = Center + FVector(0,0,4.) - Hand;
		Cord->SetWorldLocationAndRotation(Hand,Line.Rotation());
		Cord->SetWorldScale3D(FVector(Line.Size()*.01,1,1));
	}
	Net->SetWorldLocationAndRotation(Center,Tilt);
	Net->SetWorldScale3D(FVector(.18+.82*Spread,.12+.88*Spread,.4+.6*Spread));
	if (!bLanded && Flight>=1.)
	{
		if (Pawn) Ripple();
		bLanded=true;
	}
	Float->SetVisibility(Flight>=1.);
	Float->SetWorldLocationAndRotation(Landing+FVector(bReady ? 36.:0.,bReady ? -9.:0.,2.5+1.7*FMath::Sin(T*3.4)),
		FRotator(8.*FMath::Sin(T*3.2),15.,bReady ? 29. : 3.));
	Fish->SetVisibility(bReady);
	Tail->SetVisibility(bReady);
	double Foam = FMath::Clamp((Beat-4.55)/.77,0.,1.);
	if (bReady)
	{
		if (LeapStart<0) LeapStart=Now;
		const double Phase = FMath::Fmod(Now-LeapStart,2.65);
		const double U = FMath::Clamp(Phase/.94,0.,1.);
		const double Arc = 4.*U*(1.-U);
		const double Wiggle = FMath::Sin(T*14.);
		const bool bLeaping=U<1.;
		if (bLeaping!=bInAir) Ripple();
		bInAir=bLeaping;
		Foam=FMath::Clamp((Phase-(Phase>.90?.90:0.))/.59,0.,1.);
		// Rotate the tail about its own caudal joint. Keep the body centre over the net.
		const FRotator Body(48.*(1.-2.*U)*bLeaping+6.,-36.+8.*Wiggle,12.*FMath::Sin(T*7.));
		const FVector Joint = Water + FVector(-6.+4.*FMath::Sin(T*2.),4.,10.+39.*Arc) - Body.Vector()*9.;
		Fish->SetWorldLocationAndRotation(Joint,Body);
		Tail->SetWorldLocationAndRotation(Joint,Body.Quaternion()*FRotator(0,34.*Wiggle,0).Quaternion());
	}
	Splash->SetVisibility(Foam>0 && Foam<1);
	if (Splash->IsVisible())
	{
		Splash->SetWorldLocation(Water+FVector(0,0,16.*4.*Foam*(1.-Foam)));
		Splash->SetWorldScale3D(FVector(.6+1.4*Foam,.6+1.4*Foam,1.4-Foam));
	}
}
