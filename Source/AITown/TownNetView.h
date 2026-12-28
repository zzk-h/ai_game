#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TownNetView.generated.h"

// Client presentation only. Site ownership and timing live in GameState.
UCLASS()
class ATownNetView : public AActor
{
	GENERATED_BODY()

public:
	ATownNetView();
	int32 Site = INDEX_NONE;
	virtual void Tick(float DeltaSeconds) override;

private:
	UStaticMeshComponent *Net, *Cord, *Float, *Fish, *Tail, *Splash;
	bool bLanded = false;
	bool bInAir = false;
	double LeapStart = -1;
};
