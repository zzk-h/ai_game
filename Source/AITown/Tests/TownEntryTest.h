#pragma once

#if WITH_DEV_AUTOMATION_TESTS
#include "TownPlayerController.h"
#include "TownGameState.h"
#include "TownWalkMap.h"
#include "TownPlayerPawn.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/SkeletalMeshActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/GameViewportClient.h"
#include "UnrealClient.h"
#include "GameFramework/PlayerState.h"
#include "TimerManager.h"
#include "Widgets/Input/SEditableText.h"

// Optional two-client exercise. Use only on the local playtest map, without OS mouse input.
struct FTownEntryTest
{
	static void Start(ATownPlayerController& PC)
	{
		const bool bWalk = FParse::Param(FCommandLine::Get(), TEXT("TownTestWalk"));
		const bool bProfile = FParse::Param(FCommandLine::Get(), TEXT("TownTestProfile"));
		if (!bProfile && !bWalk && !FParse::Param(FCommandLine::Get(), TEXT("TownTestWatch"))) return;
		if (PC.GetNetMode() != NM_Client || PC.GetWorld()->URL.Host != TEXT("127.0.0.1")) return;
		const bool bAvenue = PC.GetWorld()->GetSubsystem<UTownWalkMap>()->LayoutScale() > 1.0;

		auto Later = [&](float Delay, TFunction<void()> Step)
		{
			FTimerHandle Handle;
			PC.GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(&PC,
				[Step = MoveTemp(Step)]() { Step(); }), Delay, false);
		};
		if (bProfile)
		{
			const bool bResume = FParse::Param(FCommandLine::Get(), TEXT("TownResume"));
			const bool bModify = FParse::Param(FCommandLine::Get(), TEXT("TownModify"));
			Later(0.6f, [&PC,bResume] {
				if (!PC.Nick || !PC.Pin) return;
				PC.Nick->SetText(FText::FromString(FPlatformMisc::GetEnvironmentVariable(TEXT("AITOWN_QA_NICK"))));
				PC.Pin->SetText(FText::FromString(FPlatformMisc::GetEnvironmentVariable(TEXT("AITOWN_QA_PIN"))));
				PC.bRegistration = !bResume;
				PC.Submit();
			});
			if (!bResume) Later(2.f, [&PC] { if (!PC.bRegistration && !PC.bPending) PC.Submit(); });
			// Two non-rendering clients on the isolated QA server. Log owner state and
			// verify that the replicated characters themselves have no private profiles.
			if (FParse::Param(FCommandLine::Get(),TEXT("TownPeerQA")) && PC.GetWorld()->URL.Port==17893)
			{
				const bool Observer=FParse::Param(FCommandLine::Get(),TEXT("TownPeerObserver"));
				if (!Observer && !bResume)
				{
					Later(4,[&PC]{ PC.SendGM(TEXT("coins 7")); });
					Later(5,[&PC]{ PC.SendGM(TEXT("stamina -1")); });
					Later(6,[&PC]{ PC.SendGM(TEXT("time 06:05")); });
					Later(7,[&PC]{ PC.SendGM(TEXT("bread 2")); });
					Later(8,[&PC]{ PC.ServerEat(3,0,PC.Meal().Id); });
					Later(9,[&PC]{ PC.ServerEat(3,0,PC.Meal().Id); });
					Later(11,[&PC]{ PC.SendGM(TEXT("time 23:58")); });
				}
				auto Report=[&PC]{
					int32 Players=0,Controllers=0,PrivateCopies=0,NPCs=0;
					for(TActorIterator<ATownCharacter> It(PC.GetWorld());It;++It)
					{
						if (It->IsA<ATownPlayerPawn>()) ++Players;
						if (It->IsA<ATownNpcPawn>() && !It->FindComponentByClass<UCameraComponent>()) ++NPCs;
						if (It->Stats().IsValid()) ++PrivateCopies;
					}
					for(TActorIterator<ATownPlayerController> It(PC.GetWorld());It;++It) ++Controllers;
					const auto& P=PC.GetProfile();
					UE_LOG(LogTemp,Display,TEXT("[PeerQA] players=%d npc=%d controllers=%d leaked=%d coins=%d stamina=%d bread=%d fed=%lld"),Players,NPCs,Controllers,PrivateCopies,P.Coins,P.Stamina,P.CountItem(3),P.Meals.Fed);
				};
				for(int I=4;I<(Observer?70:18);I+=3) Later(float(I),Report);
				Later(Observer?70.f:18.f,[]{ FPlatformMisc::RequestExit(false); });
				return;
			}
			if (FParse::Param(FCommandLine::Get(),TEXT("TownBarterQA")))
			{
				auto GM=[&](float When,const TCHAR* Arg){Later(When,[&PC,Arg]{PC.SendGM(Arg);});};
				auto Snap=[&](float When,const TCHAR* Name){Later(When,[Name]{FScreenshotRequest::RequestScreenshot(Name,true,true);});};
				GM(4,TEXT("fish 10")); GM(5,TEXT("wheat 9"));GM(6,TEXT("npc reset"));
				GM(10,TEXT("market cash 150"));
				Later(7,[&PC]{
					if (!PC.GetPawn()) return;
					PC.LastPoint=PC.GetPawn()->GetActorLocation();
					PC.GetWorld()->GetSubsystem<UTownWalkMap>()->FindRoute(PC.LastPoint,FVector(-153,353,0),PC.Route);
				});
				GM(8,TEXT("market fish 20 10")); GM(9,TEXT("market wheat 20 8"));
				Later(11,[&PC]{PC.ToggleGM();});Snap(12,TEXT("BarterGM"));Later(13,[&PC]{PC.ToggleGM();});
				Later(24,[&PC]{PC.PickNPC(1);});
				Later(25,[&PC]{PC.ChangeSaleQty(1);});Snap(26,TEXT("BarterInitial"));
				Later(27,[&PC]{PC.MakeBid(10);});Snap(28,TEXT("BarterCounter"));
				Later(29,[&PC]{PC.MakeBid(9);});Snap(30,TEXT("BarterAgreed"));
				Later(31,[&PC]{PC.MakeBid(0);PC.MakeBid(0);});Snap(32,TEXT("BarterDone"));
				Later(33,[&PC]{PC.PickNPC(1);});Later(34,[&PC]{PC.SelectSale(1);});
				Later(35,[&PC]{PC.MakeBid(15);});Later(36,[&PC]{PC.MakeBid(12);});
				Snap(37,TEXT("BarterRefuse"));Later(38,[&PC]{PC.CloseShop();});
				GM(39,TEXT("market deliver"));GM(40,TEXT("market info"));
				Later(41,[&PC]{PC.PickNPC(1);});
				Later(42,[&PC]{PC.ChangeSaleQty(4);PC.MakeBid(0);});
				GM(43,TEXT("market deliver"));GM(44,TEXT("market info"));
				Later(45,[&PC]{
					const auto& P=PC.GetProfile();
					UE_LOG(LogTemp,Display,TEXT("[MarketQA] coins=%d fish=%d wheat=%d stamina=%d left=%d"),P.Coins,P.CountItem(2),P.CountItem(1),P.Stamina,PC.ShopLeft(2));
					PC.ToggleTownMap(); PC.WalkToShop(); PC.CloseTownMap();
				});
				Later(50,[&PC]{PC.Interact();PC.ChooseTab(false);});Snap(51,TEXT("MarketRetail"));
				Later(52,[&PC]{PC.ConfirmTrade();});
				Later(53,[&PC]{PC.ChooseTab(false,true);PC.SelectGoods(1);});Snap(54,TEXT("MarketShort"));
				GM(55,TEXT("wheat 2"));
				Later(56,[&PC]{PC.AdjustQuantity(1);});Snap(57,TEXT("MarketBulk"));
				Later(58,[&PC]{PC.ConfirmTrade();PC.ConfirmTrade();});Snap(59,TEXT("MarketSold"));
				Later(60,[&PC]{PC.CloseShop();});GM(61,TEXT("market info"));
				Later(63,[]{FPlatformMisc::RequestExit(false);});
				return;
			}
			if (FParse::Param(FCommandLine::Get(),TEXT("TownRaidQA")))
			{
				auto GM=[&](float When,const TCHAR* Arg){Later(When,[&PC,Arg]{PC.SendGM(Arg);});};
				auto Snap=[&](float When,const TCHAR* Name){Later(When,[Name]{FScreenshotRequest::RequestScreenshot(Name,true,true);});};
				auto Report=[&PC]{
					const auto& P=PC.GetProfile();
					UE_LOG(LogTemp,Display,TEXT("[RaidQA] near=%d stamina=%d coins=%d wheat=%d fish=%d crimes=%d arrested=%d"),
						PC.NearMerchant(),P.Stamina,P.Coins,P.CountItem(1),P.CountItem(2),P.Crimes,P.bArrested);
				};
				GM(4,TEXT("npc reset")); GM(5,TEXT("power 12")); GM(6,TEXT("rob win"));
				Later(6.5f,[&PC]{
					if (!PC.GetPawn()) return;
					PC.SetStreetView(1120);
					PC.LastPoint=PC.GetPawn()->GetActorLocation();
					PC.GetWorld()->GetSubsystem<UTownWalkMap>()->FindRoute(PC.LastPoint,FVector(-153,353,0),PC.Route);
					UE_LOG(LogTemp,Display,TEXT("[RaidQA] path=%d"),PC.Route.Num());
				});
				Later(24,Report); Snap(24,TEXT("RaidMenu"));
				Later(25,[&PC]{PC.PickNPC(2);}); Snap(26,TEXT("RaidOdds"));
				Later(27,[&PC]{PC.ConfirmRobbery();PC.ConfirmRobbery();});
				// Sample the replicated timeline so a slow screenshot cannot shift the next hit.
				for (int I=0;I<3;++I)
				{
					Later(27.35f+I*1.19f,[&PC,I]{
						const auto* GS=PC.GetWorld()->GetGameState<ATownGameState>();
						if (!GS || !GS->Duel().Attacker) return;
						const auto& E=GS->Duel();
						const float Wait=E.Start+E.Rules.Duration*(.182f+I/3.35f)-GS->GetServerWorldTimeSeconds();
						FTimerHandle H;
						PC.GetWorld()->GetTimerManager().SetTimer(H,[I]{
							FScreenshotRequest::RequestScreenshot(I==0?TEXT("RaidPunch"):I==1?TEXT("RaidHit"):TEXT("RaidFight"),true,true);
						},FMath::Max(.01f,Wait),false);
					});
				}
				Snap(31.86f,TEXT("RaidFall")); Snap(33,TEXT("RaidWin")); Later(33,Report);
				Later(34,[&PC]{PC.DismissRobbery();PC.PickNPC(2);});
				Snap(34.6f,TEXT("RaidSafe"));
				GM(35,TEXT("npc clear")); GM(36,TEXT("rob lose"));
				Later(37,[&PC]{PC.PickNPC(2);PC.ConfirmRobbery();});
				Snap(41.86f,TEXT("RaidLost")); Snap(42.7f,TEXT("RaidCaught")); Later(42.7f,Report);
				GM(43,TEXT("revive")); GM(44,TEXT("npc reset")); GM(45,TEXT("crime clear"));
				Later(46,[&PC]{PC.ToggleGM();}); Snap(47,TEXT("RaidGM")); Later(47,Report);
				Later(48,[]{FPlatformMisc::RequestExit(false);});
				return;
			}
			if (FParse::Param(FCommandLine::Get(),TEXT("TownMapQA")))
			{
				auto Snap=[&](float When,const TCHAR* Name){Later(When,[Name]{FScreenshotRequest::RequestScreenshot(Name,true,true);});};
				Snap(4,TEXT("AtlasHud"));
				Later(5,[&PC]{PC.ToggleGM();});
				Snap(6,TEXT("AtlasGM"));
				Later(7,[&PC]{PC.ToggleGM();PC.ToggleBag();});
				Snap(8,TEXT("AtlasBag"));
				Later(9,[&PC]{PC.ToggleTownMap();PC.WalkToShop();});
				Snap(10,TEXT("AtlasRoute"));
				Snap(14,TEXT("AtlasMoving"));
				Later(15,[&PC]{PC.ToggleTownMap();});
				Snap(17,TEXT("AtlasStreet"));
				Later(24,[&PC]{PC.ToggleTownMap();});
				Snap(25,TEXT("AtlasArrival"));
				Later(26,[&PC]{PC.CloseShop();PC.Interact();
					UE_LOG(LogTemp,Display,TEXT("[TownMapQA] map=%d shop=%d returned=%d"),PC.IsMapOpen(),PC.ShopOpen(),PC.GetViewTarget()==PC.GetPawn());});
				Snap(27,TEXT("AtlasTrade"));
				Later(28,[]{FPlatformMisc::RequestExit(false);});
				return;
			}
			if (FParse::Param(FCommandLine::Get(),TEXT("TownMealQA")))
			{
				auto Report=[&PC]{
					const auto& P=PC.GetProfile();
					UE_LOG(LogTemp,Display,TEXT("[MealQA] id=%lld fed=%lld miss=%d bonus=%d base=%d/%d live=%d/%d bread=%d rich=%d dead=%d"),
						PC.Meal().Id,P.Meals.Fed,P.Meals.Missed,P.Meals.Bonus,P.Power,P.Skill,PC.Stat(1),PC.Stat(2),
						P.CountItem(3),P.CountItem(4),PC.Dead());
				};
				if (bResume)
				{
					Later(4,Report);
					Later(5,[]{FPlatformMisc::RequestExit(false);});
					return;
				}
				auto GM=[&](float When,const TCHAR* Arg){Later(When,[&PC,Arg]{PC.SendGM(Arg);});};
				auto Snap=[&](float When,const TCHAR* Name){Later(When,[Name]{FScreenshotRequest::RequestScreenshot(Name,true,true);});};
				GM(4,TEXT("bread 3")); GM(5,TEXT("brioche 3"));
				Later(6,[&PC]{PC.ToggleGM();});
				Snap(7,TEXT("MealGM"));
				Later(8,[&PC]{PC.ToggleGM();PC.OpenFood();});
				Snap(9,TEXT("MealBread"));
				Later(10,[&PC]{PC.EatSelected();PC.EatSelected();});
				Snap(10.8f,TEXT("MealFed"));
				Later(11,Report);
				Later(12,[&PC]{PC.ServerEat(3,0,PC.Meal().Id);});
				Later(13,Report);
				GM(14,TEXT("meal next"));
				GM(15,TEXT("hunger 2"));
				Later(16,[&PC]{PC.OpenFood();PC.SelectFood(4);PC.ChooseBonus(2);});
				Snap(17,TEXT("MealChoice"));
				Later(18,[&PC]{PC.EatSelected();});
				Later(19,Report);
				GM(20,TEXT("meal reset"));
				GM(21,TEXT("hunger 2")); GM(22,TEXT("meal edge"));
				Snap(24,TEXT("MealWarn"));
				Later(29,Report);
				Snap(29.5f,TEXT("MealDeath"));
				GM(31,TEXT("meal reset"));
				Later(32,[&PC]{PC.OpenFood();PC.SelectFood(4);PC.ChooseBonus(1);PC.EatSelected();});
				Later(33.5f,Report);
				Later(35,[]{FPlatformMisc::RequestExit(false);});
				return;
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("TownShopQA")))
			{
				auto Snap=[&](float At,const TCHAR* Name) {
					Later(At,[Name]{ FScreenshotRequest::RequestScreenshot(Name,true,true); });
				};
				auto Report=[&PC] {
					const auto& P=PC.GetProfile();
					UE_LOG(LogTemp,Display,TEXT("[ShopQA] coins=%d wheat=%d fish=%d bread=%d brioche=%d open=%d pending=%d"),
						P.Coins,P.CountItem(1),P.CountItem(2),P.CountItem(3),P.CountItem(4),PC.ShopOpen(),PC.TradePending());
				};
				if (bResume)
				{
					Later(4,Report);
					Later(4.5f,[]{FPlatformMisc::RequestExit(false);});
					return;
				}
				Later(4,[&PC]{
					if (!PC.GetPawn()) return;
					PC.PendingTrade=++PC.TradeSequence;
					PC.ServerTrade(PC.PendingTrade,true,3,1,PC.ShopPrice(3),false);
				});
				Later(5,Report);
				Later(5.3f,[&PC]{PC.SendGM(TEXT("wheat 6"));});
				Later(6.3f,[&PC]{PC.SendGM(TEXT("fish 3"));});
				Later(7,[&PC]{
					if (!PC.GetPawn()) return;
					auto* Map=PC.GetWorld()->GetSubsystem<UTownWalkMap>();
					PC.LastPoint=PC.GetPawn()->GetActorLocation();
					for (int32 Y=183; Y<=230; Y+=5)
						if (Map->FindRoute(PC.LastPoint,FVector(77,Y,0),PC.Route)) break;
					UE_LOG(LogTemp,Display,TEXT("[ShopQA] route=%d from=%s"),PC.Route.Num(),*PC.LastPoint.ToString());
					PC.SetStreetView(1120);
				});
				Later(24,[&PC]{
					if (PC.GetPawn()) UE_LOG(LogTemp,Display,TEXT("[ShopQA] prompt=%d location=%s"),PC.ShopPrompt(),*PC.GetPawn()->GetActorLocation().ToString());
				});
				Snap(24.5f,TEXT("ShopEntry"));
				Later(25,[&PC]{PC.Interact();});
				Snap(26,TEXT("ShopBuy"));
				Later(27,[&PC]{PC.ConfirmTrade();PC.ConfirmTrade();});
				Later(28,[&PC]{PC.SelectGoods(1);PC.ConfirmTrade();});
				Later(29,Report);
				Later(30,[&PC]{PC.ChooseTab(false);PC.AdjustQuantity(1);});
				Snap(31,TEXT("ShopSell"));
				Later(32,[&PC]{PC.ConfirmTrade();});
				Later(33,[&PC]{PC.SelectGoods(1);PC.AdjustQuantity(2);PC.ConfirmTrade();});
				Later(34,Report);
				Later(35,[&PC]{PC.CloseShop();PC.ToggleBag();});
				Snap(36,TEXT("ShopBag"));
				Later(37,[]{FPlatformMisc::RequestExit(false);});
				return;
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("TownFishQA")))
			{
				const bool bBank=FParse::Param(FCommandLine::Get(),TEXT("TownBankQA"));
				Later(3.5f,[&PC,bBank] {
					auto* GS = PC.GetWorld()->GetGameState<ATownGameState>();
					if (!GS || !PC.GetPawn()) return;
					const FVector Start=PC.GetPawn()->GetActorLocation();
					auto* Map=PC.GetWorld()->GetSubsystem<UTownWalkMap>();
					int32 Reachable=0, Index=INDEX_NONE;
					double Best=DBL_MAX;
					for (int32 I=0; I<GS->GetBeds().Num(); ++I)
					{
						const auto& Site=GS->GetBeds()[I];
						if (!Site.bFishing) continue;
						TArray<FVector> Path;
						if (!GS->InReach(I,Site.Roots[0]) || !Map->FindRoute(Start,Site.Roots[0],Path) || Path.IsEmpty()) continue;
						++Reachable;
						const double D=FVector::DistSquared2D(Site.Roots[0], FVector(-1413,750,0));
						if (D>=Best) continue;
						Best=D;
						Index=I;
						PC.Route=MoveTemp(Path);
						PC.LastPoint=Start;
					}
					UE_LOG(LogTemp,Display,TEXT("[NetQA] reachable=%d index=%d path=%d"),Reachable,Index,PC.Route.Num());
					if (bBank)
					{
						const FVector Grass(-1720,535,0);
						ensure(GS->NearestBed(Grass,TEXT(""))==INDEX_NONE);
						ensure(GS->NearestBed(FVector(-1692,610,0),TEXT(""))==INDEX_NONE);
						ensure(Map->FindRoute(Start,Grass,PC.Route));
						PC.SetStreetView(1120);
						return;
					}
					if (Index!=INDEX_NONE) PC.ServerFarm(Index,false);
				});
				auto Snap=[&](float At,const TCHAR* Name) {
					Later(At,[Name] { FScreenshotRequest::RequestScreenshot(Name,true,true); });
				};
				if (bBank)
				{
					auto Walk=[&PC](FVector Goal) {
						if (!PC.GetPawn()) return;
						PC.LastPoint=PC.GetPawn()->GetActorLocation();
						ensure(PC.GetWorld()->GetSubsystem<UTownWalkMap>()->FindRoute(PC.LastPoint,Goal,PC.Route));
					};
					Snap(24,TEXT("ShoreGrass"));
					Later(25,[Walk]{ Walk(FVector(-1692,610,0)); });
					Later(27,[&PC] {
						auto* GS=PC.GetWorld()->GetGameState<ATownGameState>();
						if (!PC.GetPawn() || !GS) return;
						const int32 I=GS->NearestBed(FVector(-1692,684,0),TEXT(""));
						const FVector Here=PC.GetPawn()->GetActorLocation();
						UE_LOG(LogTemp,Display,TEXT("[BankQA] dry=%s hint=%d site=%d"),*Here.ToString(),PC.NearbyBed(),I);
						if (ensure(I>=0 && PC.NearbyBed()==INDEX_NONE)) PC.ServerFarm(I,false);
					});
					Snap(27.6f,TEXT("ShoreDenied"));
					Later(29.3f,[Walk]{ Walk(FVector(-1692,684,0)); });
					Snap(32,TEXT("ShorePrompt"));
					Later(33,[&PC]{ if (ensure(PC.NearbyBed()!=INDEX_NONE)) PC.InteractFarm(); });
					Snap(37.25f,TEXT("ShoreCast"));
					Later(44,[&PC]{ PC.SendGM(TEXT("speed 10")); });
					Later(51,[&PC]{ PC.SendGM(TEXT("speed 1")); PC.InteractFarm(); });
					Later(52,[&PC] {
						UE_LOG(LogTemp,Display,TEXT("[BankQA] stamina=%d fish=%d"),PC.GetProfile().Stamina,PC.GetProfile().CountItem(2));
					});
					Later(53,[]{ FPlatformMisc::RequestExit(false); });
					return;
				}
				Later(28.f,[&PC] { PC.SetStreetView(1120); });
				Snap(29,TEXT("FishNear"));
				Later(30,[&PC] { PC.InteractFarm(); });
				Snap(32.5,TEXT("FishSwing"));
				Snap(34,TEXT("FishCast"));
				Snap(34.95f,TEXT("FishSplash"));
				Snap(39,TEXT("FishTight"));
				Snap(42.5,TEXT("FishWait"));
				Later(43,[&PC] { PC.SendGM(TEXT("speed 5")); });
				Later(55,[&PC] { PC.SendGM(TEXT("speed 1")); });
				Snap(55.6f,TEXT("FishTail"));
				Snap(57.6f,TEXT("FishJump"));
				Snap(57.85f,TEXT("FishLand"));
				Later(59,[&PC] { PC.InteractFarm(); });
				Later(60,[&PC] {
					UE_LOG(LogTemp,Display,TEXT("[NetQA] stamina=%d fish=%d"),PC.GetProfile().Stamina,PC.GetProfile().CountItem(2));
					PC.ToggleBag();
				});
				Snap(60.5,TEXT("FishReward"));
				Later(61,[&PC] { PC.ToggleBag(); });
				Later(62,[&PC] {
					const auto* D=GetDefault<ATownPlayerPawn>();
					const FVector Focus(-571,-1072,66);
					const FVector Forward=FRotator(0,54,0).Vector();
					const FVector Right(Forward.Y,-Forward.X,0);
					const FVector Eye=Focus+Forward*442+FVector(0,0,125);
					auto* Cam=PC.GetWorld()->SpawnActor<ACameraActor>(Eye,(Focus-Eye).Rotation());
					Cam->GetCameraComponent()->SetFieldOfView(34);
					PC.SetViewTarget(Cam);
					for (int32 I=0; I<5; ++I)
					for (int32 K=0; K<2; ++K)
					{
						auto* Actor=PC.GetWorld()->SpawnActor<ASkeletalMeshActor>();
						Actor->SetReplicates(false);
						auto* Mesh=Actor->GetSkeletalMeshComponent();
						Mesh->SetMobility(EComponentMobility::Movable);
						Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
						Mesh->SetSkeletalMeshAsset(D->WorkMeshes[I]);
						Mesh->SetWorldTransform(FTransform(FRotator(0,-74,0),
							Focus+Right*((I-2)*48)+FVector(0,0,K?6:-61),FVector(.245)));
						auto* Clip=K?D->CastNet.Get():D->Sow.Get();
						auto* Rig=D->WorkMeshes[I]->GetSkeleton();
						if (!Rig->IsCompatibleForRuntime(Clip->GetSkeleton())) Rig->AddCompatibleSkeleton(Clip->GetSkeleton());
						Mesh->PlayAnimation(Clip,true);
						ensure(Mesh->GetBoneIndex(TEXT("hand_r"))!=INDEX_NONE && Mesh->GetBoneIndex(TEXT("hand_l"))!=INDEX_NONE);
					}
				});
				Later(64.4f,[] { FScreenshotRequest::RequestScreenshot(TEXT("WorkWindup"),false,true); });
				Later(65.25,[] { FScreenshotRequest::RequestScreenshot(TEXT("WorkRelease"),false,true); });
				Later(66.1f,[] { FScreenshotRequest::RequestScreenshot(TEXT("WorkStand"),false,true); });
				Later(67,[] { FPlatformMisc::RequestExit(false); });
				return;
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("TownFarmQA")))
			{
				Later(3.5f, [&PC] {
					auto* GS = PC.GetWorld()->GetGameState<ATownGameState>();
					if (!PC.GetPawn() || !GS) return;
					const FVector Start = PC.GetPawn()->GetActorLocation();
					auto* Map=PC.GetWorld()->GetSubsystem<UTownWalkMap>();
					double Best = DBL_MAX;
					for (const auto& Bed : GS->GetBeds())
					{
						if (Bed.bFishing) continue;
						for (FVector Point : Bed.Roots)
						{
							const double D = FVector::Dist2D(Point,Start);
							if (D >= Best) continue;
							TArray<FVector> Path;
							if (Map->FindRoute(Start,Point,Path) && Path.Num())
							{
								PC.Route = MoveTemp(Path);
								PC.LastPoint = Start;
								Best = D;
							}
						}
					}
					UE_LOG(LogTemp,Display,TEXT("[FarmQA] beds=%d route=%d distance=%.1f"),GS->GetBeds().Num(), PC.Route.Num(),Best);
					if (!GS->GetBeds().IsEmpty()) PC.ServerFarm(0,false);
				});
				Later(11.f, [] { FScreenshotRequest::RequestScreenshot(TEXT("FarmNear"),true,true); });
				if (FParse::Param(FCommandLine::Get(), TEXT("TownClaimCrop")))
				{
					Later(12.f, [&PC,bResume] {
						if (bResume) PC.InteractFarm();
						else PC.ServerFarm(PC.NearbyBed(),true); // Deliberately bypass the hidden button.
					});
					Later(13.f, [&PC,bResume] {
						UE_LOG(LogTemp,Display,TEXT("[FarmQA] resume=%d stamina=%d wheat=%d"),bResume,
							PC.GetProfile().Stamina,PC.GetProfile().CountItem(1));
						if (bResume) PC.ToggleBag();
						FScreenshotRequest::RequestScreenshot(bResume?TEXT("FarmReward"):TEXT("FarmDenied"),true,true);
					});
					Later(14.f, [&PC,bResume] { if (bResume) { PC.ToggleBag(); PC.InteractFarm(); } });
					Later(16.f, [] { FPlatformMisc::RequestExit(false); });
					return;
				}
				Later(12.f, [&PC] { PC.InteractFarm(); });
				Later(14.f, [&PC] { PC.SetStreetView(1120); });
				Later(15.f, [] { FScreenshotRequest::RequestScreenshot(TEXT("FarmBend"),true,true); });
				Later(16.1f, [] { FScreenshotRequest::RequestScreenshot(TEXT("FarmRise"),true,true); });
				Later(17.f, [&PC] { PC.SetStreetView(2170); });
				Later(19.f, [&PC] {
					UE_LOG(LogTemp,Display,TEXT("[FarmQA] before=%d"),PC.GetProfile().Stamina);
					FScreenshotRequest::RequestScreenshot(TEXT("FarmWork"),true,true);
				});
				Later(24.7f, [] { FScreenshotRequest::RequestScreenshot(TEXT("FarmGrowing"),true,true); });
				Later(25.f, [&PC] { PC.SendGM(TEXT("speed 5")); });
				Later(31.f, [] { FScreenshotRequest::RequestScreenshot(TEXT("FarmTimer"),true,true); });
				Later(38.f, [&PC] { PC.SendGM(TEXT("speed 1")); });
				Later(39.f, [] { FScreenshotRequest::RequestScreenshot(TEXT("FarmReady"),true,true); });
				if (FParse::Param(FCommandLine::Get(), TEXT("TownLeaveCrop")))
				{
					Later(40.f, [] { FPlatformMisc::RequestExit(false); });
					return;
				}
				Later(40.f, [&PC] { PC.InteractFarm(); });
				Later(41.f, [&PC] { PC.ToggleBag(); });
				Later(41.5f, [&PC] {
					UE_LOG(LogTemp,Display,TEXT("[FarmQA] stamina=%d wheat=%d"),PC.GetProfile().Stamina,PC.GetProfile().CountItem(1));
					FScreenshotRequest::RequestScreenshot(TEXT("FarmReward"),true,true);
				});
				Later(43.f, [] { FPlatformMisc::RequestExit(false); });
				return;
			}
			if (FParse::Param(FCommandLine::Get(), TEXT("TownTestStamina")))
			{
				Later(3.6f, [&PC,bResume] {
					const int32 Value = PC.GetProfile().Stamina;
					UE_LOG(LogTemp,Display,TEXT("[StaminaTest] login=%d resume=%d value=%d"),
						PC.GetPawn() && PC.GetProfile().IsValid() && Value == (bResume ? 3 : 5), bResume, Value);
					FScreenshotRequest::RequestScreenshot(bResume ? TEXT("StaminaResume") : TEXT("StaminaFull"), true, true);
				});
				if (!bResume)
				{
					Later(4.7f, [&PC] { PC.SendGM(TEXT("stamina -2")); });
					Later(5.6f, [&PC] {
						UE_LOG(LogTemp,Display,TEXT("[StaminaTest] partial=%d"), PC.GetProfile().Stamina == 3);
						FScreenshotRequest::RequestScreenshot(TEXT("StaminaPartial"), true, true);
					});
					Later(6.4f, [&PC] { PC.ToggleGM(); });
					Later(6.9f, [] { FScreenshotRequest::RequestScreenshot(TEXT("StaminaGM"), true, true); });
					Later(8.f, [] { FPlatformMisc::RequestExit(false); });
					return;
				}
				Later(4.7f, [&PC] { PC.SendGM(TEXT("stamina -3")); });
				Later(5.3f, [&PC] { PC.SendGM(TEXT("stamina -1")); });
				auto Start = MakeShared<FVector>(FVector::ZeroVector);
				Later(6.f, [&PC,Start] {
					if (!PC.GetPawn()) return;
					*Start = PC.GetPawn()->GetActorLocation();
					FVector2D Pixel;
					if (PC.ProjectWorldLocationToScreen(*Start+FVector(145,90,0),Pixel))
						PC.RouteFromScreen(Pixel.X,Pixel.Y);
					FScreenshotRequest::RequestScreenshot(TEXT("StaminaEmpty"), true, true);
				});
				Later(8.f, [&PC,Start] {
					UE_LOG(LogTemp,Display,TEXT("[StaminaTest] walkAtZero=%d"),
						PC.GetPawn() && PC.GetProfile().Stamina == 0 && FVector::Dist2D(*Start,PC.GetPawn()->GetActorLocation()) > 30);
					PC.SendGM(TEXT("time 23:59"));
				});
				Later(10.f, [&PC] {
					UE_LOG(LogTemp,Display,TEXT("[StaminaTest] refill=%d"), PC.GetProfile().Stamina == 5 && PC.JustRefilled());
					FScreenshotRequest::RequestScreenshot(TEXT("StaminaMidnight"), true, true);
				});
				Later(11.4f, [&PC] { PC.SendGM(TEXT("stamina -1")); });
				Later(12.f, [&PC] {
					UE_LOG(LogTemp,Display,TEXT("[StaminaTest] nextDaySpend=%d"), PC.GetProfile().Stamina == 4);
				});
				Later(13.f, [] { FPlatformMisc::RequestExit(false); });
				return;
			}
			Later(3.8f, [&PC,bResume] {
				const auto& P = PC.GetProfile();
				const auto* Pawn = Cast<ATownPlayerPawn>(PC.GetPawn());
				const bool bOK = Pawn && P.IsValid() && P.Profession == Pawn->GetLookIndex() && (bResume ?
					(P.Coins == 27 && P.Power == 13 && P.Hearts == 2 && P.CountItem(1) == 98 && P.CountItem(2) == 4) :
					(P.Coins == 20 && P.Hearts == 3 && P.Bag.IsEmpty()));
				UE_LOG(LogTemp,Display,TEXT("[ProfileTest] login=%d resume=%d role=%d power=%d skill=%d hearts=%d coins=%d slots=%d"),
					bOK,bResume,P.Profession,P.Power,P.Skill,P.Hearts,P.Coins,P.Bag.Num());
				if (bOK) PC.ToggleBag();
			});
			Later(4.2f, [bResume] { FScreenshotRequest::RequestScreenshot(bResume ? TEXT("ProfileReturn") : TEXT("ProfileNew"),true,true); });
			if (bModify)
			{
				float Delay = 4.6f;
				for (FString Cmd : {TEXT("coins 7"),TEXT("wheat 101"),TEXT("fish 4"),TEXT("wheat -3"),
					TEXT("hp 2"),TEXT("power 13"),TEXT("coins -28"),TEXT("fish -5"),TEXT("wheat 900")})
				{
					Later(Delay, [&PC,Cmd] { PC.SendGM(Cmd); });
					Delay += .7f;
				}
				Later(11.5f, [&PC] {
					const auto& P = PC.GetProfile();
					UE_LOG(LogTemp,Display,TEXT("[ProfileTest] changes=%d"), P.IsValid() && P.Coins == 27 && P.Hearts == 2
						&& P.Power == 13 && P.Skill == 7 && P.CountItem(1) == 98 && P.CountItem(2) == 4 && P.Bag.Num() == 2);
					FScreenshotRequest::RequestScreenshot(TEXT("ProfileChanged"),true,true);
				});
				Later(12.3f, [&PC] { PC.ToggleGM(); });
				Later(12.7f, [] { FScreenshotRequest::RequestScreenshot(TEXT("ProfileGM"),true,true); });
			}
			Later(bModify ? 14.f : 7.f, [] { FPlatformMisc::RequestExit(false); });
			return;
		}
		const bool bWeather = FParse::Param(FCommandLine::Get(), TEXT("TownTestWeather"));
		if (!bWeather && bWalk && bAvenue)
		{
			Later(2.85f, [] { FScreenshotRequest::RequestScreenshot(TEXT("AvenueDoor"),true,true); });
			Later(3.12f, [&PC] { for (int I=0; I<7; ++I) PC.ZoomIn(); });
			Later(3.45f, [] { FScreenshotRequest::RequestScreenshot(TEXT("AvenueNear"),true,true); });
			Later(3.7f, [&PC] { for (int I=0; I<7; ++I) PC.ZoomOut(); });
			Later(4, [&PC] {
				if (!ensure(PC.GetPawn() && PC.bInTown)) return;
				auto* Map = PC.GetWorld()->GetSubsystem<UTownWalkMap>();
				const FVector Start = PC.GetPawn()->GetActorLocation();
				const double S = Map->LayoutScale();
				TArray<FVector> Path;
				const bool bHouse = Map->FindRoute(Start, FVector(-300,-519.615,0)*S, Path);
				const bool bShop = Map->FindRoute(Start, FVector::ZeroVector, Path);
				const bool bWet = Map->FindRoute(Start, FVector(-600,346,0)*S, Path);
				const bool bBank = Map->FindRoute(Start, FVector(-230,540,0)*S, Path);
				const bool bFarm = Map->FindRoute(Start, FVector(-101,-777,0)*S, Path);
				const bool bOutside = Map->FindRoute(Start, FVector(1600,0,0)*S, Path);
				UE_LOG(LogTemp,Display,TEXT("[TownTest] scale=%.2f house=%d shop=%d lake=%d bank=%d farm=%d outside=%d"),
					S,bHouse,bShop,bWet,bBank,bFarm,bOutside);
				FVector2D Pixel;
				if (PC.ProjectWorldLocationToScreen(Start+FVector(145,90,0),Pixel))
					PC.RouteFromScreen(Pixel.X,Pixel.Y);
			});
			Later(6.5f, [&PC] {
				if (!PC.GetPawn()) return;
				// The shop is beyond the camera. Ask the same planner for the long section.
				const FVector Start = PC.GetPawn()->GetActorLocation();
				auto* Map = PC.GetWorld()->GetSubsystem<UTownWalkMap>();
				TArray<FVector> Path;
				const bool bFound = Map->FindRoute(Start,FVector(65,255,0),Path);
				UE_LOG(LogTemp,Display,TEXT("[TownTest] toShop=%d points=%d from=%s"), bFound,Path.Num(),*Start.ToString());
				if (!bFound) return;
				PC.LastPoint = Start;
				PC.Stalled = 0;
				PC.Route = MoveTemp(Path);
			});
			Later(22, [&PC] {
				const bool bOK = PC.GetPawn() && PC.Route.IsEmpty() &&
					FVector::Dist2D(PC.GetPawn()->GetActorLocation(), FVector(65,255,0)) < 9;
				UE_LOG(LogTemp,Display,TEXT("[TownTest] walk=1 ok=%d"), bOK);
				FScreenshotRequest::RequestScreenshot(TEXT("AvenueShop"),true,true);
			});
			Later(23, [&PC] {
				const double S = PC.GetWorld()->GetSubsystem<UTownWalkMap>()->LayoutScale();
				const FVector Eye = FVector(1150,2300,1650)*S;
				const FVector Target = FVector(-220,820,-20)*S;
				ACameraActor* Camera = PC.GetWorld()->SpawnActor<ACameraActor>(Eye,(Target-Eye).Rotation());
				Camera->GetCameraComponent()->SetFieldOfView(38);
				PC.SetViewTarget(Camera);
			});
			Later(24.5f, [] { FScreenshotRequest::RequestScreenshot(TEXT("AvenueLake"),false,true); });
		}
		else if (!bWeather && bWalk)
		{
			Later(0.8f, [] { FScreenshotRequest::RequestScreenshot(TEXT("S2Login"),true,true); });
			Later(3, [&PC] {
				const auto& V = PC.GetProfile();
				ensure(V.IsValid() && V.Hearts == 3 && V.Coins == 20 && V.Bag.IsEmpty());
				PC.ToggleBag();
			});
			Later(3.45f, [] { FScreenshotRequest::RequestScreenshot(TEXT("S2Bag"),true,true); });
			Later(3.8f, [&PC] { PC.ToggleBag(); });
			Later(6.8f, [] { FScreenshotRequest::RequestScreenshot(TEXT("S2Walk"),true,true); });
			Later(10, [&PC] {
				FVector2D Pixel;
				if (PC.ProjectWorldLocationToScreen(FVector(170,246,0),Pixel))
					PC.RouteFromScreen(Pixel.X, Pixel.Y);
			});
			Later(10.45f, [] { FScreenshotRequest::RequestScreenshot(TEXT("S2Return"),true,true); });
			if (FParse::Param(FCommandLine::Get(), TEXT("TownTestLake")))
			{
				Later(11.0f, [&PC] {
					if (!PC.GetPawn()) return;
					auto* Map = PC.GetWorld()->GetSubsystem<UTownWalkMap>();
					TArray<FVector> Points;
					const FVector From = PC.GetPawn()->GetActorLocation();
					const bool bWet = Map->FindRoute(From, FVector(-600,346,0), Points);
					const bool bDry = Map->FindRoute(From, FVector(-230,540,0), Points);
					UE_LOG(LogTemp, Display, TEXT("[TownTest] lake=%d bank=%d"), bWet,bDry);
					const FVector Eye(1150,2300,1650);
					const FVector Target(-220,820,-20);
					ACameraActor* Camera = PC.GetWorld()->SpawnActor<ACameraActor>(Eye,(Target-Eye).Rotation());
					Camera->GetCameraComponent()->SetFieldOfView(38);
					PC.SetViewTarget(Camera);
				});
				Later(12.5f, [] { FScreenshotRequest::RequestScreenshot(TEXT("MeadowLake"),false,true); });
			}
		}
		Later(1, [&PC,bWalk] {
			if (!ensure(!PC.GetPawn() && PC.Nick && PC.Pin)) return;
			const FString Nick = FString(bWalk ? TEXT("Walk") : TEXT("Watch")) + FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(7);
			PC.Nick->SetText(FText::FromString(Nick));
			PC.Pin->SetText(FText::FromString(FString::FromInt(FMath::RandRange(1000,9999))));
			PC.bRegistration = true;
			PC.Submit();
		});
		Later(2, [&PC] {
			if (!ensure(!PC.GetPawn() && !PC.bPending && !PC.bRegistration)) return;
			PC.Submit();
		});
		if (bWeather) return;
		if (!bWalk && FParse::Param(FCommandLine::Get(), TEXT("TownTestClock")))
		{
			FTimerHandle Handle;
			PC.GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(&PC,
				[&PC, Last = int64(-1), bTested = false]() mutable
				{
					const auto* State = PC.GetWorld()->GetGameState<ATownGameState>();
					if (!State || !PC.GetPawn()) return;
					const FTownTime Time = State->GetTownTime();
					if (!Time.IsReady() || Last == Time.TotalMinutes) return;
					Last = Time.TotalMinutes;
					if (Time.Hour() == 23 && Time.Minute() == 59)
						FScreenshotRequest::RequestScreenshot(TEXT("ClockBefore"), true, true);
					if (!bTested && Time.IsMidnight())
					{
						bTested = true;
						FScreenshotRequest::RequestScreenshot(TEXT("ClockAfter"), true, true);
						if (!PC.CanUseGM()) return;
						auto At = [&PC](float Delay, TFunction<void()> Step) {
							FTimerHandle Timer;
							PC.GetWorldTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(&PC,
								[Step = MoveTemp(Step)] { Step(); }), Delay, false);
						};
						At(.5f, [&PC] { PC.SendGM(TEXT("speed 0")); });
						At(1, [&PC] { PC.SendGM(TEXT("time 08:00")); });
						At(2.4f, [] { FScreenshotRequest::RequestScreenshot(TEXT("ClockAM"),true,true); });
						At(2.8f, [&PC] { PC.SendGM(TEXT("time 12:00")); });
						At(4.2f, [] { FScreenshotRequest::RequestScreenshot(TEXT("ClockNoon"),true,true); });
						At(4.6f, [&PC] { PC.SendGM(TEXT("time 18:00")); });
						At(6, [] { FScreenshotRequest::RequestScreenshot(TEXT("ClockDusk"),true,true); });
						At(6.4f, [&PC] { PC.SendGM(TEXT("time 21:00")); });
						At(7.8f, [] { FScreenshotRequest::RequestScreenshot(TEXT("ClockNight"),true,true); });
						At(8.2f, [&PC] { PC.ToggleGM(); });
						At(8.7f, [] { FScreenshotRequest::RequestScreenshot(TEXT("ClockGM"),true,true); });
						At(9, [&PC] { PC.SendGM(TEXT("time 24:00")); });
						At(9.6f, [&PC] { PC.SendGM(TEXT("speed 5")); });
						At(11, [&PC] { PC.SendGM(TEXT("speed 1")); });
						At(12, [] { FPlatformMisc::RequestExit(false); });
					}
				}), 0.1f, true);
			Later(48, [] { FPlatformMisc::RequestExit(false); });
			return;
		}
		if (bWalk && bAvenue)
		{
			if (!FParse::Param(FCommandLine::Get(), TEXT("TownTestCast")))
			{
				Later(27, [] { FPlatformMisc::RequestExit(false); });
				return;
			}
			// Client-only animation review on the street. No saved actors or gameplay NPCs.
			using FModels = TArray<TWeakObjectPtr<USkeletalMeshComponent>>;
			const auto Models = MakeShared<FModels>();
			Later(25, [&PC,Models] {
				const auto* Defaults = GetDefault<ATownPlayerPawn>();
				const FVector Focus(-571,-1072,30);
				const FVector Forward = FRotator(0,54,0).Vector();
				const FVector Right(Forward.Y,-Forward.X,0);
				const FVector Eye = Focus + 348*Forward + FVector(0,0,99);
				auto* Cam = PC.GetWorld()->SpawnActor<ACameraActor>(Eye,(Focus-Eye).Rotation());
				Cam->GetCameraComponent()->SetFieldOfView(34);
				PC.SetViewTarget(Cam);
				for (int32 I=0; I<Defaults->ResidentMeshes.Num(); ++I)
				{
					auto* Actor = PC.GetWorld()->SpawnActor<ASkeletalMeshActor>();
					Actor->SetReplicates(false);
					auto* Mesh = Actor->GetSkeletalMeshComponent();
					Mesh->SetMobility(EComponentMobility::Movable);
					Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Mesh->SetCanEverAffectNavigation(false);
					Mesh->SetSkeletalMeshAsset(Defaults->ResidentMeshes[I]);
					Mesh->SetWorldTransform(FTransform(FRotator(0,-36,0),
						Focus+Right*((I-2)*41)+FVector(0,0,-28), FVector(.26)));
					Mesh->PlayAnimation(Defaults->Idle,true);
					Models->Add(Mesh);
				}
			});
			auto Measure = [Models](const TCHAR* Label) {
				for (auto Weak : *Models)
				{
					if (auto* Mesh = Weak.Get())
					{
						auto Bone = [Mesh](const TCHAR* Name) {
							ensure(Mesh->GetBoneIndex(FName(Name)) != INDEX_NONE);
							return Mesh->GetSocketTransform(FName(Name),RTS_Component).GetTranslation();
						};
						UE_LOG(LogTemp, Display, TEXT("[Cast] %s %s time=%.3f bones=%d hand=%s foot=%s head=%s"),
							Label,*GetNameSafe(Mesh->GetSkeletalMeshAsset()),Mesh->GetPosition(),Mesh->GetNumBones(),
							*Bone(TEXT("hand_r")).ToString(),*Bone(TEXT("foot_l")).ToString(),*Bone(TEXT("head")).ToString());
					}
				}
			};
			Later(26.8f, [Measure] {
				Measure(TEXT("Idle"));
				FScreenshotRequest::RequestScreenshot(TEXT("CastIdle"),false,true);
			});
			Later(27.2f, [Models] {
				for (auto Weak : *Models) if (auto* Mesh=Weak.Get())
				{
					Mesh->SetWorldRotation(FRotator(0,-64,0));
					Mesh->PlayAnimation(GetDefault<ATownPlayerPawn>()->Walk,true);
				}
			});
			Later(27.6f, [Measure] {
				Measure(TEXT("WalkA"));
				FScreenshotRequest::RequestScreenshot(TEXT("CastWalk"),false,true);
			});
			Later(28.1f, [Measure] { Measure(TEXT("WalkB")); });
			// Sample a whole stride at equal clip time intervals for visual inspection.
			for (int32 Frame=0; Frame<24; ++Frame)
			{
				Later(28.5f+Frame*.24f, [Models,Frame] {
					for (auto Weak : *Models) if (auto* Mesh=Weak.Get())
					{
						Mesh->SetPlayRate(0.f);
						Mesh->SetPosition(GetDefault<ATownPlayerPawn>()->Walk->GetPlayLength()*Frame/24.f,false);
					}
				});
				Later(28.65f+Frame*.24f, [Frame] {
					FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("CastStep%02d_"),Frame),false,true);
				});
			}
			Later(34.5f, [Models] {
				for (auto Weak : *Models) if (auto* Mesh=Weak.Get())
				{
					Mesh->SetWorldRotation(FRotator(0,128,0));
					Mesh->PlayAnimation(GetDefault<ATownPlayerPawn>()->Idle,true);
					Mesh->SetPlayRate(1.f);
				}
			});
			Later(35.5f, [] { FScreenshotRequest::RequestScreenshot(TEXT("CastRear"),false,true); });
			Later(36.5f, [] { FPlatformMisc::RequestExit(false); });
			return;
		}
		Later(4, [&PC,bWalk] {
			if (!ensure(PC.GetPawn() && PC.bInTown)) return;
			if (!bWalk) return;
			auto Click = [&PC](FVector Target) {
				FVector2D Pixel;
				if (ensure(PC.ProjectWorldLocationToScreen(Target,Pixel)))
					PC.RouteFromScreen(Pixel.X,Pixel.Y);
			};
			Click(FVector::ZeroVector);
			ensure(PC.Route.IsEmpty());
			Click(FVector(-175,-110,0));
			ensure(PC.Route.Num() > 1);
		});
		Later(9.8f, [&PC,bWalk] {
			const bool bOK = PC.GetPawn() && PC.Route.IsEmpty() && (!bWalk ||
				FVector::Dist2D(PC.GetPawn()->GetActorLocation(), FVector(-175,-110,0)) < 9);
			UE_LOG(LogTemp,Display,TEXT("[TownTest] walk=%d ok=%d"), bWalk,bOK);
		});
		Later(bWalk ? 16 : 38, [] { FPlatformMisc::RequestExit(false); });
	}
};
#endif
