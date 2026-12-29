// The town itself is the map. Project markers through the same view as the visible geometry.
namespace TownPlay
{
	namespace Atlas
	{
		FVector2D Project(ATownPlayerController* PC, const FVector& Point)
		{
			FVector2D Pixel;
			if (!PC || !PC->IsMapOpen() || !PC->ProjectWorldLocationToScreen(Point,Pixel,true))
				return FVector2D(-1000,-1000);
			int32 W=0,H=0;
			PC->GetViewportSize(W,H);
			return Pixel / FMath::Clamp(FMath::Min(W/1152.f,H/648.f),.5f,2.5f);
		}

		struct FLandmark
		{
			FVector Base;
			FVector2D Caption(ATownPlayerController* PC) const
			{
				const FVector2D P=Project(PC,Base);
				const FVector2D D=Project(PC,PC->GetPawn()->GetActorLocation())-P;
				// Keep a single side while walking past the label to avoid a left/right flip.
				const double Shift=(FMath::Abs(D.X)<42 && D.Y>-46 && D.Y<14) ? (D.X>12 ? -54 : 54) : 0;
				return P+FVector2D(Shift,Shift==0?-7:1);
			}
		};

		class SRoute : public SLeafWidget
		{
		public:
			SLATE_BEGIN_ARGS(SRoute) {}
			SLATE_END_ARGS()
			void Construct(const FArguments&, ATownPlayerController* Owner, const TArray<FLandmark>& Points) { PC=Owner; Landmarks=Points; SetCanTick(false); }
			FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
			int32 OnPaint(const FPaintArgs&, const FGeometry& Geo, const FSlateRect&,
				FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const override
			{
				if (!PC.IsValid() || !PC->IsMapOpen() || !PC->GetPawn()) return Layer;
				for (const auto& Place:Landmarks)
				{
					const FVector2D P=Project(PC.Get(),Place.Base);
					const FVector2D C=Place.Caption(PC.Get());
					if (FMath::Abs(P.X-C.X)<1) continue;
					TArray<FVector2f> Leader{FVector2f(P),FVector2f(C-FVector2D(0,9))};
					FSlateDrawElement::MakeLines(Out,Layer,Geo.ToPaintGeometry(),Leader,ESlateDrawEffect::None,Pine,true,3.f);
					FSlateDrawElement::MakeLines(Out,Layer+1,Geo.ToPaintGeometry(),Leader,ESlateDrawEffect::None,Ivory,true,1.5f);
				}
				const auto& View=PC->GmRoute;
				if (PC->CanUseGM() && IsValid(View.Subject.Get()))
				{
					const FLinearColor Mint(.09f,1.f,.78f);
					FVector Start=View.Subject->GetActorLocation();
					Start.Z=2;
					TArray<FVector2f> NpcLine{FVector2f(Project(PC.Get(),Start))};
					for (const auto& V : View.Points) NpcLine.Add(FVector2f(Project(PC.Get(),V)));
					auto Stroke=[&](const TArray<FVector2f>& Path,FLinearColor Color,float Width) {
						FSlateDrawElement::MakeLines(Out,Layer+2,Geo.ToPaintGeometry(),Path,ESlateDrawEffect::None,Pine,true,Width+3.f);
						FSlateDrawElement::MakeLines(Out,Layer+3,Geo.ToPaintGeometry(),Path,ESlateDrawEffect::None,Color,true,Width);
					};
					if (NpcLine.Num()>1)
					{
						Stroke(NpcLine,Mint,2.6f);
						const auto P=NpcLine.Last();
						Stroke({P+FVector2f(0,-7),P+FVector2f(7,0),P+FVector2f(0,7),P+FVector2f(-7,0),P+FVector2f(0,-7)},FLinearColor(1,.66f,.12f),3.f);
					}
					TArray<FVector2f> Circle;
					for (int I=0; I<=24; ++I)
						Circle.Add(NpcLine[0]+FVector2f(FMath::Cos(I*UE_PI/12),FMath::Sin(I*UE_PI/12))*8.f);
					Stroke(Circle,Mint,4.f);
				}
				if (PC->GetRoute().IsEmpty()) return Layer+3;
				TArray<FVector2f> Line;
				Line.Add(FVector2f(Project(PC.Get(),PC->GetPawn()->GetActorLocation())));
				for (const FVector& P:PC->GetRoute()) Line.Add(FVector2f(Project(PC.Get(),P)));
				FSlateDrawElement::MakeLines(Out,Layer,Geo.ToPaintGeometry(),Line,ESlateDrawEffect::None,Ivory,true,4.f);
				FSlateDrawElement::MakeLines(Out,Layer+1,Geo.ToPaintGeometry(),Line,ESlateDrawEffect::None,Pine,true,2.f);
				return Layer+3;
			}
		private:
			TWeakObjectPtr<ATownPlayerController> PC;
			TArray<FLandmark> Landmarks;
		};
	}

	TSharedRef<SWidget> STownPlayUI::TownMapPanel()
	{
		using namespace Atlas;
		static const FSlateVectorImageBrush Scroll(FPaths::ProjectContentDir()/TEXT("Slate/TownMap.svg"),FVector2f(34,34));
		auto Markers=SNew(SConstraintCanvas).Visibility(EVisibility::HitTestInvisible);
		TArray<FLandmark> Places;
		auto Label=[&](const TCHAR* Name,FVector WorldPoint,bool bShop=false)
		{
			const FLandmark Place{WorldPoint};
			Places.Add(Place);
			Markers->AddSlot().Alignment(FVector2D(.5,1)).Offset_Lambda([this,Place]{
				if (!Player.IsValid() || !Player->IsMapOpen() || !Player->GetPawn()) return FMargin(-1000,-1000,0,0);
				const FVector2D Anchor=Place.Caption(Player.Get());
				return FMargin(Anchor.X,Anchor.Y,0,0);
			}).AutoSize(true)
			[SNew(SBorder).BorderImage(bShop ? &Hint : &Plate).Padding(9,3)
				[Text(Name,11,bShop ? Ivory : Pine)]];
		};
		auto* Grid=Player->GetWorld()->GetSubsystem<UTownWalkMap>();
		if (Grid && Grid->ShopStep.IsSet())
			Label(TEXT("商店"),Grid->ShopStep.GetValue()+FVector(-74,-154,340),true);
		Label(TEXT("警局"),FVector(0,-913.61,515));
		Label(TEXT("农田"),FVector(795,-2295,20));
		Label(TEXT("池塘"),FVector(-1500,1570,-20));
		Markers->AddSlot().Alignment(FVector2D(.5,.5)).Offset_Lambda([this] {
			if (!Player.IsValid() || !Player->IsMapOpen() || !Player->GetPawn()) return FMargin(0,0,0,0);
			const FVector2D Point=Atlas::Project(Player.Get(),Player->GetPawn()->GetActorLocation());
			return FMargin(Point.X,Point.Y,37,37);
		})[Icon(Portrait,37)];
		return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("NoBrush")).Padding(0)
			.Visibility_Lambda([this] {return Player.IsValid() && Player->IsMapOpen()?EVisibility::Visible:EVisibility::Collapsed;})
			.OnMouseButtonDown_Lambda([](const FGeometry&,const FPointerEvent&){return FReply::Handled();})
			[SNew(SOverlay)
				+SOverlay::Slot()[SNew(SRoute,Player.Get(),Places).Visibility(EVisibility::HitTestInvisible)]
				+SOverlay::Slot()[Markers]
				+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0,18)
				[SNew(SBorder).BorderImage(&Hint).Padding(14,7).Visibility_Lambda([this]{
					return Player.IsValid() && Player->CanUseGM() && Player->GmRoute.Subject ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
				})[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Ivory).Text_Lambda([this]{
					return Player.IsValid() ? FText::FromString(Player->RouteSummary()) : FText::GetEmpty();
				})]]
				+SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(20,16)
				[SNew(SBorder).BorderImage(&Plate).Padding(10,4,17,4)
					[SNew(SHorizontalBox)
						+SHorizontalBox::Slot().AutoWidth()[SNew(SImage).Image(&Scroll)]
						+SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6,0)[Text(TEXT("小镇地图"),16)]]]
				+SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(20,16)
				[SNew(SButton).ButtonStyle(&Action).IsFocusable(false).ContentPadding(FMargin(16,9))
					.OnClicked_Lambda([this]{
						if (Player.IsValid() && Player->IsMapOpen()) Player->ToggleTownMap();
						return FReply::Handled();
					})[Text(TEXT("返回  ·  M / Esc"),13)]]
				+SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0,14)
				[SNew(SBorder).BorderImage(&Plate).Padding(16,5,6,5)
					[SNew(SHorizontalBox)
						+SHorizontalBox::Slot().AutoWidth().Padding(0,0,16,0).VAlign(VAlign_Center)
						[SNew(STextBlock).Font(Font(13)).ColorAndOpacity(Pine).Text_Lambda([this]{
							if (!Player.IsValid() || !Player->IsMapOpen() || !Player->GetPawn()) return FText::GetEmpty();
							const auto* Map=Player->GetWorld()->GetSubsystem<UTownWalkMap>();
							if (Map && Map->AtShop(Player->GetPawn()->GetActorLocation())) return FText::FromString(TEXT("已到商店门前，返回后按 E 交易"));
							if (!Player->MapFeedback().IsEmpty()) return FText::FromString(Player->MapFeedback());
							return FText::FromString(TEXT("商店　·　购买面包，出售小麦和鲜鱼"));
						})]
						+SHorizontalBox::Slot().AutoWidth()
						[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(18,7)).IsFocusable(false)
							.OnClicked_Lambda([this]{if (Player.IsValid()) Player->WalkToShop(); return FReply::Handled();})
							[SNew(STextBlock).Font(Font(14)).ColorAndOpacity(Pine).Text_Lambda([this]{
								if (!Player.IsValid() || !Player->IsMapOpen() || !Player->GetPawn()) return FText::GetEmpty();
								if (!Player->GetRoute().IsEmpty()) return FText::FromString(TEXT("停止移动"));
								const auto* Map=Player->GetWorld()->GetSubsystem<UTownWalkMap>();
								return FText::FromString(Map && Map->AtShop(Player->GetPawn()->GetActorLocation())?TEXT("返回街道"):TEXT("前往商店"));
							})]]]
				]];
	}
}

void ATownPlayerController::CloseTownMap()
{
	if (!bMapOpen) return;
	bMapOpen=false;
	if (GetPawn()) SetViewTarget(GetPawn());
}

void ATownPlayerController::FitTownOverview()
{
	if (!TownOverview.IsValid()) { CloseTownMap(); return; }
	FIntPoint Screen;
	GetViewportSize(Screen.X,Screen.Y);
	if (Screen.X<=0 || Screen.Y<=0 || Screen==OverviewSize) return;
	OverviewSize=Screen;
	const float Aspect=float(Screen.X)/Screen.Y;
	// Fit the playable area on both narrow and ultrawide windows.
	const float HalfAngle=FMath::Atan(FMath::Max(.109f,.07425f*Aspect));
	TownOverview->GetCameraComponent()->SetFieldOfView(2.f*FMath::RadiansToDegrees(HalfAngle));
}

void ATownPlayerController::ToggleTownMap()
{
	if (bMapOpen) { CloseTownMap(); return; }
	if (!bInTown || Dead() || RobLocked() || !GetPawn() || bShopOpen || bGMOpen || LakeView) return;
	const auto* Grid=GetWorld()->GetSubsystem<UTownWalkMap>();
	if (!Grid || !Grid->ShopStep.IsSet()) return;
	if (!TownOverview.IsValid())
	{
		const FRotator Angle(-32.4,-126,0);
		const FVector Focus=FVector(0,0,45)-FRotator(0,Angle.Yaw,0).Vector()*315;
		TownOverview=GetWorld()->SpawnActor<ACameraActor>(Focus-Angle.Vector()*32000,Angle);
		if (!TownOverview.IsValid()) return;
		auto* Lens=TownOverview->GetCameraComponent();
		Lens->SetConstraintAspectRatio(false);
		Lens->bOverrideAspectRatioAxisConstraint=true;
		Lens->SetAspectRatioAxisConstraint(EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV);
		OverviewSize=FIntPoint::ZeroValue;
	}
	CloseBag();
	MapMessage.Reset();
	bMapOpen=true;
	FitTownOverview();
	SetViewTarget(TownOverview.Get());
}

void ATownPlayerController::WalkToShop()
{
	if (!bMapOpen || !GetPawn() || Dead()) return;
	MapMessage.Reset();
	if (!GetRoute().IsEmpty()) { ClearRoute(); return; }
	const auto* Grid=GetWorld()->GetSubsystem<UTownWalkMap>();
	if (!Grid || !Grid->ShopStep.IsSet()) return;
	if (const auto* Resident=Cast<ATownPlayerPawn>(GetPawn()); Resident && Resident->GetWorkEnd()>0)
	{
		MapMessage=TEXT("请先完成当前动作");
		return;
	}
	auto* Walker=Cast<ATownPlayerPawn>(GetPawn());
	if (!Walker) return;
	const FVector Start=Walker->GetActorLocation();
	if (Grid->AtShop(Start)) { CloseTownMap(); return; }
	TArray<FVector> Steps;
	for (const FVector& Goal : TownDestination::Shop(*Grid))
		if (Grid->FindRoute(Start,Goal,Steps))
		{
			Walker->Path.Begin(Start,MoveTemp(Steps));
			UE_LOG(LogTemp,Display,TEXT("[TownMap] shop route=%d from=%s goal=%s"),GetRoute().Num(),*Start.ToString(),*Goal.ToString());
			return;
		}
	MapMessage=TEXT("未找到通路，请先走到附近的空地");
}
