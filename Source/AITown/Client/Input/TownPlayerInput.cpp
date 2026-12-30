#include "Shared/Network/TownPlayerController.h"
#include "Shared/World/TownWalkMap.h"
#include "Shared/Character/TownPlayerPawn.h"
#include "Client/Environment/TownBreeze.h"
#include "Components/InputComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/World.h"

void ATownPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	InputComponent->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &ATownPlayerController::GroundClick);
	InputComponent->BindKey(EKeys::B, IE_Pressed, this, &ATownPlayerController::ToggleBag);
	InputComponent->BindKey(EKeys::M, IE_Pressed, this, &ATownPlayerController::ToggleTownMap);
	InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ATownPlayerController::Interact);
	InputComponent->BindKey(EKeys::Escape, IE_Pressed, this, &ATownPlayerController::CloseShop);
	InputComponent->BindKey(EKeys::F2, IE_Pressed, this, &ATownPlayerController::ToggleGM);
	InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ATownPlayerController::ZoomIn);
	InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ATownPlayerController::ZoomOut);
#if WITH_DEV_AUTOMATION_TESTS
	InputComponent->BindKey(EKeys::F6, IE_Pressed, this, &ATownPlayerController::CycleLakeView);
#endif
}

void ATownPlayerController::CycleLakeView()
{
	if (!Breeze || !bInTown || !GetPawn() || bBagOpen || bMapOpen || bShopOpen || DialogueOpen()) return;
	LakeView=(LakeView+1)%4;
	if (!LakeView) { SetViewTarget(GetPawn()); return; }
	if (!LakeCamera.IsValid()) LakeCamera=GetWorld()->SpawnActor<ACameraActor>();
	if (!LakeCamera.IsValid()) return;
	const FVector Target[] = {FVector(-220,820,-20)*2.65,FVector(-310,1920,-10),FVector(-490,-2180,12)};
	const FVector Eye[] = {FVector(1150,2300,1650)*2.65,FVector(345,2730,886),FVector(205,-1070,995)};
	const int32 Index=LakeView-1;
	LakeCamera->SetActorLocationAndRotation(Eye[Index],(Target[Index]-Eye[Index]).Rotation());
	LakeCamera->GetCameraComponent()->SetFieldOfView(Index==0?38:36);
	SetViewTarget(LakeCamera.Get());
}

void ATownPlayerController::ZoomIn() { SetStreetView(StreetArm - 150.f); }
void ATownPlayerController::ZoomOut() { SetStreetView(StreetArm + 150.f); }

void ATownPlayerController::SetStreetView(float ArmLength)
{
	if (!GetPawn() || bBagOpen || bMapOpen || bGMOpen || bShopOpen || DialogueOpen() || GetWorld()->GetSubsystem<UTownWalkMap>()->LayoutScale() <= 1.0) return;
	if (auto* Boom = GetPawn()->FindComponentByClass<USpringArmComponent>())
	{
		StreetArm = FMath::Clamp(ArmLength,1120.f,2320.f);
		Boom->TargetArmLength = StreetArm;
		Boom->TargetOffset.Z = 1.f + (StreetArm - 1120.f) * .125f;
	}
}

void ATownPlayerController::GroundClick()
{
	if (bGMOpen || bShopOpen || bMapOpen || Dead() || RobLocked()) return;
	float X, Y;
	if (GetMousePosition(X,Y)) RouteFromScreen(X,Y);
}

void ATownPlayerController::RouteFromScreen(float X, float Y)
{
	if (!bInTown || !GetPawn()) return;
	FVector Origin, Direction;
	if (!DeprojectScreenPositionToWorld(X,Y,Origin,Direction) || Direction.Z >= -0.01) return;
	if (LakeView && Breeze)
	{
		Breeze->TouchWater(Origin - Direction * ((Origin.Z+20.) / Direction.Z));
		return;
	}
	const FVector Goal = Origin - Direction * (Origin.Z / Direction.Z);
	TArray<FVector> Points;
	auto* Map = GetWorld()->GetSubsystem<UTownWalkMap>();
	if (!Map || !Map->FindRoute(GetPawn()->GetActorLocation(), Goal, Points))
	{
		if (Breeze) Breeze->TouchWater(Origin - Direction * ((Origin.Z+20.) / Direction.Z));
		UE_LOG(LogTemp, Display, TEXT("[Town] Blocked goal=%s"), *Goal.ToString());
		return;
	}
	if (auto* A=Cast<ATownPlayerPawn>(GetPawn())) A->Path.Begin(A->GetActorLocation(), MoveTemp(Points));
	UE_LOG(LogTemp, Display, TEXT("[Town] Click goal=%s waypoints=%d"), *Goal.ToString(), GetRoute().Num());
}
