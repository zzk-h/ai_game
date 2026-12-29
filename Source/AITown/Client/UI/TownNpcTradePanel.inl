int32 TradePage=0, Partner=0, TradeCount=1, AskGold=8, Opening=6, Ceiling=8;
		uint8 Commodity=1;

		const FTownProductionView* TradeView() const
		{
			if (!Player.IsValid() || !Player->GmNpcIds.IsValidIndex(GMTarget) ||
				Player->GmNpcIds[GMTarget]!=Player->GmProduction.Id) return nullptr;
			return &Player->GmProduction;
		}

		void TradeButton(int32 Index)
		{
			const auto* V=TradeView();
			if (!V) return ExecuteGM(TEXT("npc tradeinfo @"));
			const TCHAR* Item=Commodity==1 ? TEXT("wheat") : TEXT("fish");
			if (TradePage==0)
				return ExecuteGM(FString::Printf(TEXT("npc %s @ %s %d"),Index?TEXT("deliver"):TEXT("sell"),Item,TradeCount));
			if (TradePage==2)
			{
				if (Index) return ExecuteGM(TEXT("npc demand @ clear"));
				return ExecuteGM(FString::Printf(TEXT("npc demand @ %s %d %d %d"),Item,TradeCount,Opening,Ceiling));
			}
			if (!Player->GmNpcIds.IsValidIndex(Partner)) return;
			const auto Buyer=Player->GmNpcIds[Partner];
			if (Index==0) return ExecuteGM(FString::Printf(TEXT("npc inquire @ %lld %s"),Buyer,Item));
			if (!V->TradeToken || Buyer!=V->TradeTarget || Commodity!=V->TradeItem) return;
			if (Index==1) ExecuteGM(FString::Printf(TEXT("npc offer @ %d %d %lld"),TradeCount,AskGold,V->TradeToken));
			if (Index==2) ExecuteGM(FString::Printf(TEXT("npc accept @ %d %lld"),TradeCount,V->TradeToken));
			if (Index==3) ExecuteGM(FString::Printf(TEXT("npc reject @ %lld"),V->TradeToken));
		}

		TSharedRef<SWidget> TradePanel()
		{
			auto Body=SNew(SVerticalBox).Visibility_Lambda([this]{return ResidentTab==4?EVisibility::Visible:EVisibility::Collapsed;});
			auto Row=[Body](){
				auto R=SNew(SHorizontalBox);
				Body->AddSlot().AutoHeight().Padding(0,5,0,0)[R];
				return R;
			};
			auto PageRow=[this,Row](int32 Page){
				auto R=Row();
				R->SetVisibility(TAttribute<EVisibility>::CreateLambda([this,Page]{return TradePage==Page?EVisibility::Visible:EVisibility::Collapsed;}));
				return R;
			};
			auto Button=[this](TSharedRef<SHorizontalBox> R,FString Title,TFunction<void()> Click,
				TFunction<bool()> Active={},TFunction<bool()> Enabled={}){
				auto On=[Active]{return Active && Active();};
				R->AddSlot().FillWidth(1).Padding(2,0)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(0)
					.IsEnabled_Lambda([Enabled]{return !Enabled || Enabled();})
					.OnClicked_Lambda([Click]{ Click(); return FReply::Handled(); })
					[SNew(SBorder).HAlign(HAlign_Center).Padding(2,5)
						.BorderImage_Lambda([On]()->const FSlateBrush*{ return On()?&Hint:&Plate; })
						[SNew(STextBlock).Font(Font(12)).Text(FText::FromString(Title))
							.ColorAndOpacity_Lambda([On]{return FSlateColor(On()?Ivory:Pine);})]]];
			};
			auto Step=[](TSharedRef<SHorizontalBox> R,const TCHAR* Title,int32* Value,int32 Max){
				auto Box=SNew(SHorizontalBox);
				R->AddSlot().FillWidth(1).Padding(2,0)[SNew(SBorder).BorderImage(&Track).Padding(3,1)[Box]];
				auto Add=[Box,Value,Max](int32 Delta){
					Box->AddSlot().AutoWidth()[SNew(SButton).ButtonStyle(&Action).ContentPadding(FMargin(9,3))
						.OnClicked_Lambda([Value,Max,Delta]{*Value=FMath::Clamp(*Value+Delta,1,Max);return FReply::Handled();})
						[Text(Delta>0?TEXT("+"):TEXT("−"),12)]];
				};
				Add(-1);
				Box->AddSlot().FillWidth(1).HAlign(HAlign_Center).VAlign(VAlign_Center)
					[SNew(STextBlock).Font(Font(12)).ColorAndOpacity(Pine).Text_Lambda([Value,Title]{
						return FText::FromString(FString::Printf(TEXT("%s  %d"),Title,*Value));})];
				Add(1);
			};
			auto Head=Row();
			Head->AddSlot().FillWidth(1).Padding(2,0)
			[SNew(SBorder).BorderImage(&Hint).Padding(10,5)
				[SNew(STextBlock).Font(Font(11)).ColorAndOpacity(Ivory).Text_Lambda([this]{
					auto* V=TradeView();
					return FText::FromString(V ? V->TradeGoods : FString(TEXT("点击刷新获取物资")));
				})]];
			auto Pages=Row();
			for (int I=0;I<3;++I)
				Button(Pages,I==0?TEXT("商店出售"):I==1?TEXT("居民议价"):TEXT("收购意愿"),
					[this,I]{TradePage=I;},[this,I]{return TradePage==I;});
			auto Choice=Row();
			for (uint8 I=1;I<=2;++I)
				Button(Choice,FTownProfile::ItemName(I),[this,I]{Commodity=I;},[this,I]{return Commodity==I;});
			Step(Choice,TEXT("数量"),&TradeCount,500);
			auto Targets=PageRow(1);
			Targets->AddSlot().AutoWidth().Padding(4,0).VAlign(VAlign_Center)[Text(TEXT("买家"),11)];
			for(int I=0;I<5;++I)
				Targets->AddSlot().FillWidth(1).Padding(2,0)
				[SNew(SButton).ButtonStyle(&Action).ContentPadding(0)
					.Visibility_Lambda([this,I]{return I==GMTarget?EVisibility::Collapsed:EVisibility::Visible;})
					.OnClicked_Lambda([this,I]{Partner=I;return FReply::Handled();})
					[SNew(SBorder).HAlign(HAlign_Center).Padding(1,4)
						.BorderImage_Lambda([this,I]()->const FSlateBrush*{return Partner==I?&Hint:&Plate;})
						[SNew(STextBlock).Font(Font(11)).ColorAndOpacity_Lambda([this,I]{return FSlateColor(Partner==I?Ivory:Pine);})
							.Text_Lambda([this,I]{
								return Player.IsValid() && Player->GmNpcNames.IsValidIndex(I)?
									FText::FromString(Player->GmNpcNames[I]):FText::GetEmpty();
							})]]];
			auto Ask=PageRow(1);
			Step(Ask,TEXT("还价 / 份"),&AskGold,9999);
			Button(Ask,TEXT("前往询价"),[this]{TradeButton(0);});
			auto Limits=PageRow(2);
			Step(Limits,TEXT("首次报价"),&Opening,9999);
			Step(Limits,TEXT("最高单价"),&Ceiling,9999);
			Body->AddSlot().AutoHeight().Padding(5,5,0,0)
			[SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(Pine).Font(Font(11)).Text_Lambda([this]{
				auto* V=TradeView();
				if (!V) return FText::GetEmpty();
				if (TradePage==2) return FText::FromString(V->TradeDemand+TEXT("\n个人需求仅本次开服有效，阿福按世界采购单收购"));
				if (TradePage==0) return FText::FromString(V->TradeMarket+TEXT("\n")+V->TradeStatus);
				return FText::FromString(V->TradeStatus+TEXT("\n")+(V->TradeHistory.IsEmpty()?FString(TEXT("先选买家并询价，最多还价两轮")):V->TradeHistory));
			})];
			auto Retail=PageRow(0);
			Button(Retail,TEXT("散货出售"),[this]{TradeButton(0);});
			Button(Retail,TEXT("批量交货"),[this]{TradeButton(1);});
			Button(Retail,TEXT("数量 10"),[this]{TradeCount=10;});
			auto Replies=PageRow(1);
			for(int I=1;I<=3;++I)
				Button(Replies,I==1?TEXT("提出还价"):I==2?TEXT("确认成交"):TEXT("放弃"),
					[this,I]{TradeButton(I);},{},[this]{
						auto* V=TradeView();
						return V && V->TradeToken && Player->GmNpcIds.IsValidIndex(Partner) &&
							V->TradeTarget==Player->GmNpcIds[Partner] && V->TradeItem==Commodity;
					});
			auto Demand=PageRow(2);
			Button(Demand,TEXT("设置收购"),[this]{TradeButton(0);});
			Button(Demand,TEXT("清空需求"),[this]{TradeButton(1);});
			auto Tools=Row();
			Button(Tools,TEXT("刷新"),[this]{InspectResident();});
			Button(Tools,TEXT("前往居民"),[this]{ExecuteGM(TEXT("npc goto @"));});
			Button(Tools,TEXT("查看路径"),[this]{ExecuteGM(TEXT("npc path @"));});
			Button(Tools,TEXT("取消行为"),[this]{ExecuteGM(TEXT("npc cancel @"));});
			return Body;
		}
