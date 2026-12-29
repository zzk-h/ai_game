#include "Server/Persistence/TownStore.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_TOWN_MYSQL
#include "Windows/WindowsHWrapper.h"
THIRD_PARTY_INCLUDES_START
#include <bcrypt.h>
#include <mysql.h>
THIRD_PARTY_INCLUDES_END
#endif

namespace TownStore
{
	const TCHAR* Unavailable = TEXT("存储服务暂不可用，请稍后重试");
#if WITH_TOWN_MYSQL
	bool LoadLibraryOnce()
	{
		FString Base = FPlatformMisc::GetEnvironmentVariable(TEXT("AITOWN_MYSQL_HOME"));
		if (Base.IsEmpty())
			Base = TEXT("C:/Program Files/MySQL/MySQL Server 8.4");
		for (const TCHAR* Dll :
		     {TEXT("bin/libcrypto-3-x64.dll"), TEXT("bin/libssl-3-x64.dll"), TEXT("lib/libmysql.dll")})
			if (!FPlatformProcess::GetDllHandle(*FPaths::Combine(Base, Dll)))
				return false;
		return mysql_library_init(0, nullptr, nullptr) == 0;
	}

	// Only hex literals and validated numbers enter SQL. The four-digit test code never enters SQL.
	FString Hex(const FString& Value)
	{
		FTCHARToUTF8 Data(*Value);
		return BytesToHex(reinterpret_cast<const uint8*>(Data.Get()), Data.Length());
	}

	FString Verifier(const FString& Code, const FString& Salt, const FString& Pepper)
	{
		BCRYPT_ALG_HANDLE Algorithm = nullptr;
		if (BCryptOpenAlgorithmProvider(&Algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) < 0)
			return {};
		FString Combined = Code + Pepper;
		FTCHARToUTF8 Secret(*Combined);
		FTCHARToUTF8 SaltBytes(*Salt);
		uint8 Digest[32];
		const auto Status =
		    BCryptDeriveKeyPBKDF2(Algorithm, (PUCHAR)Secret.Get(), Secret.Length(), (PUCHAR)SaltBytes.Get(),
		                          SaltBytes.Length(), 600000, Digest, sizeof(Digest), 0);
		BCryptCloseAlgorithmProvider(Algorithm, 0);
		return Status < 0 ? FString() : BytesToHex(Digest, sizeof(Digest));
	}

	struct FConnection
	{
		MYSQL* Db = mysql_init(nullptr);
		MYSQL_RES* Result = nullptr;

		~FConnection()
		{
			if (Result)
				mysql_free_result(Result);
			if (Db)
				mysql_close(Db);
			mysql_thread_end();
		}

		bool Connect(const FString& Password, unsigned long Flags = 0)
		{
			if (!Db)
				return false;
			unsigned int Timeout = 3;
			mysql_options(Db, MYSQL_OPT_CONNECT_TIMEOUT, &Timeout);
			mysql_options(Db, MYSQL_OPT_READ_TIMEOUT, &Timeout);
			mysql_options(Db, MYSQL_OPT_WRITE_TIMEOUT, &Timeout);
			mysql_options(Db, MYSQL_SET_CHARSET_NAME, "utf8mb4");
			const char* Schema = "aitown_s1";
#if WITH_DEV_AUTOMATION_TESTS
			if (FParse::Param(FCommandLine::Get(), TEXT("TownMarketTestDB")))
				Schema = "aitown_s1_qa";
#endif
			return mysql_real_connect(Db, "127.0.0.1", "town_game", TCHAR_TO_UTF8(*Password), Schema, 13308, nullptr,
			                          Flags) != nullptr;
		}

		bool Query(const FString& Sql) { return mysql_query(Db, TCHAR_TO_UTF8(*Sql)) == 0; }
	};

	FString Inventory(const FTownProfile& P)
	{
		TArray<FString> Rows;
		for (const auto& S : P.Bag)
			Rows.Add(FString::Printf(TEXT("[%d,%d]"), S.Item, S.Count));
		return TEXT("[") + FString::Join(Rows, TEXT(",")) + TEXT("]");
	}

	bool LoadInventory(const FString& Json, FTownProfile& Profile)
	{
		TArray<TSharedPtr<FJsonValue>> Rows;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Rows) ||
		    Rows.Num() > FTownProfile::Capacity)
			return false;
		for (const auto& Row : Rows)
		{
			const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
			if (!Row->TryGetArray(Values) || Values->Num() != 2)
				return false;
			double Type = 0, Count = 0;
			if (!(*Values)[0]->TryGetNumber(Type) || !(*Values)[1]->TryGetNumber(Count) || Type < 1 || Type > 255 ||
			    Count < 1 || Count > FTownProfile::StackLimit || Type != int32(Type) || Count != int32(Count))
				return false;
			auto& Stack = Profile.Bag.AddDefaulted_GetRef();
			Stack.Item = uint8(Type);
			Stack.Count = int32(Count);
		}
		return true;
	}
	const TCHAR* Columns = TEXT("c.character_id,c.name,c.control_type,c.profession,c.strength,c.skill,c.hearts,c.coins,c.inventory,c.revision,c.stamina,c.meals,c.arrested,c.crimes,c.safe_until,c.pos_x,c.pos_y,c.pos_z,c.yaw");

	MYSQL_ROW Read(FConnection& C,const FString& Sql)
	{
		if(C.Result) { mysql_free_result(C.Result); C.Result=nullptr; }
		if (!C.Query(Sql)) return nullptr;
		C.Result=mysql_store_result(C.Db);
		return C.Result ? mysql_fetch_row(C.Result) : nullptr;
	}

	bool ReadCharacter(MYSQL_ROW Row,FTownResident& Out)
	{
		if (!Row) return false;
		Out={};
		Out.Id=FCStringAnsi::Atoi64(Row[0]);
		Out.Nickname=UTF8_TO_TCHAR(Row[1]);
		Out.bNPC=FCStringAnsi::Atoi(Row[2])==1;
		Out.Revision=FCStringAnsi::Atoi64(Row[9]);
		Out.SafeUntil=FCStringAnsi::Atoi64(Row[14]);
		if (Row[15] && Row[16] && Row[17] && Row[18])
		{
			Out.Position=FVector(FCStringAnsi::Atod(Row[15]),FCStringAnsi::Atod(Row[16]),FCStringAnsi::Atod(Row[17]));
			Out.Yaw=FCStringAnsi::Atod(Row[18]);
		}
		auto& P=Out.Profile;
		P.Profession=FCStringAnsi::Atoi(Row[3]);
		P.Power=FCStringAnsi::Atoi(Row[4]);
		P.Skill=FCStringAnsi::Atoi(Row[5]);
		P.Hearts=FCStringAnsi::Atoi(Row[6]);
		P.Coins=FCStringAnsi::Atoi(Row[7]);
		P.Stamina=FCStringAnsi::Atoi(Row[10]);
		P.bArrested=FCStringAnsi::Atoi(Row[12])!=0;
		P.Crimes=FCStringAnsi::Atoi(Row[13]);
		return Out.Id>0 && Out.Revision>0 && (!Row[11] || P.Meals.Decode(UTF8_TO_TCHAR(Row[11]))) &&
			LoadInventory(UTF8_TO_TCHAR(Row[8]),P) && P.IsValid();
	}

	FString Values(const FTownResident& Row)
	{
		const auto& P=Row.Profile;
		return FString::Printf(TEXT("profession=%d,strength=%d,skill=%d,hearts=%d,coins=%d,stamina=%d,inventory='%s',meals='%s',")
			TEXT("arrested=%d,crimes=%d,safe_until=%lld,pos_x=%.6f,pos_y=%.6f,pos_z=%.6f,yaw=%.6f"),
			P.Profession,P.Power,P.Skill,P.Hearts,P.Coins,P.Stamina,*Inventory(P),*P.Meals.Encode(),
			int32(P.bArrested),P.Crimes,Row.SafeUntil,Row.Position.X,Row.Position.Y,Row.Position.Z,Row.Yaw);
	}

	int64 Insert(FConnection& C,const FTownResident& Row)
	{
		if(!Row.Profile.IsValid() || !C.Query(FString::Printf(
			TEXT("INSERT INTO characters SET name=CONVERT(X'%s' USING utf8mb4),control_type=%d,%s"),
			*Hex(Row.Nickname),int32(Row.bNPC),*Values(Row)))) return 0;
		return int64(mysql_insert_id(C.Db));
	}

	bool ReadMarket(FConnection& C,int64 Owner,FTownMarket& Out,bool Lock)
	{
		const auto Row=Read(C,FString::Printf(TEXT("SELECT board,delivery FROM town_market CROSS JOIN merchant_orders WHERE id=1 AND character_id=%lld%s"),
			Owner,Lock ? TEXT(" FOR UPDATE"):TEXT("")));
		if(!Row) return false;
		Out=FTownMarket{};
		FString Raw=UTF8_TO_TCHAR(Row[0]);
		return Raw.IsEmpty() || Out.Decode(Raw+TEXT(",")+UTF8_TO_TCHAR(Row[1]));
	}

	bool SaveMarket(FConnection& C,int64 Owner,const FTownMarket& Market)
	{
		TArray<FString> Parts;
		Market.Encode().ParseIntoArray(Parts,TEXT(","));
		if (Parts.Num()!=8) return false;
		const FString Delivery=FString::Printf(TEXT("%s,%s,%s"),*Parts[5],*Parts[6],*Parts[7]);
		Parts.SetNum(5);
		return C.Query(FString::Printf(TEXT("UPDATE town_market SET board='%s' WHERE id=1"),*FString::Join(Parts,TEXT(",")))) &&
			C.Query(FString::Printf(TEXT("UPDATE merchant_orders SET delivery='%s' WHERE character_id=%lld"),*Delivery,Owner));
	}
#endif
}

bool FTownStore::Initialize()
{
#if WITH_TOWN_MYSQL
	static const bool bLoaded = TownStore::LoadLibraryOnce();
	TArray<FString> Keys;
	if (bLoaded &&
	    FFileHelper::LoadFileToStringArray(
	        Keys, *FPaths::Combine(FPaths::ProjectDir(), TEXT("PrivateLocal/TownDB/server.key"))) &&
	    Keys.Num() == 2 && Keys[0].Len() == 64 && Keys[1].Len() == 64)
	{
		Password = Keys[0];
		Pepper = Keys[1];
		return true;
	}
#endif
	return false;
}

FString FTownStore::Enter(const FString& Nickname, const FString& Code, bool bRegister, FTownResident& Out) const
{
	using namespace TownStore;
#if WITH_TOWN_MYSQL
	if (Password.IsEmpty())
		return Unavailable;
	FConnection Conn;
	if (!Conn.Connect(Password))
		return Unavailable;
	const FString Key = Hex(Nickname.ToLower());
	if (bRegister)
	{
		const FString Salt = FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const FString Proof = Verifier(Code,Salt,Pepper);
		if (Proof.IsEmpty() || !Conn.Query(TEXT("START TRANSACTION"))) return Unavailable;
		FTownResident New;
		New.Nickname=Nickname;
		New.Profile=FTownProfile::Create();
		const int64 Id=Insert(Conn,New);
		if(!Id || !Conn.Query(FString::Printf(TEXT("INSERT INTO accounts(login_key,pin_salt,pin_verifier,character_id) VALUES(X'%s','%s','%s',%lld)"),
			*Key,*Salt,*Proof,Id)))
		{
			const bool Duplicate=mysql_errno(Conn.Db)==1062;
			Conn.Query(TEXT("ROLLBACK"));
			return Duplicate ? TEXT("昵称已注册，请直接登录") : Unavailable;
		}
		if(!Conn.Query(TEXT("COMMIT"))) return Unavailable;
		return {};
	}
	const auto Row=Read(Conn,FString::Printf(TEXT("SELECT %s,a.pin_salt,a.pin_verifier FROM accounts a JOIN characters c USING(character_id) WHERE login_key=X'%s' AND c.control_type=0"),Columns,*Key));
	if(!Row || !Verifier(Code,UTF8_TO_TCHAR(Row[19]),Pepper).Equals(UTF8_TO_TCHAR(Row[20]),ESearchCase::CaseSensitive))
		return TEXT("昵称或测试码有误，首次进入请先注册");
	if (!ReadCharacter(Row,Out)) return TEXT("居民档案异常，已停止加载");
	return {};
#else
	return Unavailable;
#endif
}

bool FTownStore::LoadNPC(const FString& Key,FTownResident& Data,FTownMarket* Market,bool Create) const
{
#if WITH_TOWN_MYSQL
	using namespace TownStore;
	FConnection C;
	if(Password.IsEmpty() || !C.Connect(Password) || !C.Query(TEXT("START TRANSACTION"))) return false;
	const FString Selector=FString::Printf(TEXT("SELECT %s FROM npc_spawns s JOIN characters c USING(character_id) WHERE s.spawn_key=X'%s' AND c.control_type=1 FOR UPDATE OF c"),Columns,*Hex(Key));
	auto Row=Read(C,Selector);
	if(!Row && C.Result && Create && !Market && Data.bNPC)
	{
		const auto Id=Insert(C,Data);
		if(!Id || !C.Query(FString::Printf(TEXT("INSERT INTO npc_spawns VALUES(X'%s',%lld)"),*Hex(Key),Id))) return false;
		Row=Read(C,Selector);
	}
	if(!ReadCharacter(Row,Data) || (Market && !ReadMarket(C,Data.Id,*Market,false))) return false;
	return C.Query(TEXT("COMMIT"));
#else
	return false;
#endif
}

bool FTownStore::RefillStamina() const
{
#if WITH_TOWN_MYSQL
	TownStore::FConnection C;
	return !Password.IsEmpty() && C.Connect(Password) && C.Query(FString::Printf(
		TEXT("UPDATE characters SET stamina=%d,revision=revision+1 WHERE control_type IN (0,1) AND stamina<%d"),
		FTownProfile::MaxStamina,FTownProfile::MaxStamina));
#else
	return false;
#endif
}

// A movement checkpoint cannot advance a trade quote revision or mutate assets.
bool FTownStore::SavePosition(const FTownResident& Row) const
{
#if WITH_TOWN_MYSQL
	if (Row.Id<=0 || !Row.bNPC || Row.Position.ContainsNaN() || !FMath::IsFinite(Row.Yaw)) return false;
	TownStore::FConnection C;
	return C.Connect(Password,CLIENT_FOUND_ROWS) && C.Query(FString::Printf(
		TEXT("UPDATE characters SET pos_x=%.6f,pos_y=%.6f,pos_z=%.6f,yaw=%.6f ")
		TEXT("WHERE character_id=%lld AND control_type=1 AND revision=%lld"),
		Row.Position.X,Row.Position.Y,Row.Position.Z,Row.Yaw,Row.Id,Row.Revision)) && mysql_affected_rows(C.Db)==1;
#else
	return false;
#endif
}

ETownCommit FTownStore::Commit(const FTownWrite& W) const
{
#if WITH_TOWN_MYSQL
	using namespace TownStore;
	TArray<int64> Ids;
	for (const auto& Row: W.Characters)
	{
		if (Row.Id<=0 || Row.Revision<=0 || Ids.Contains(Row.Id) || !Row.Profile.IsValid() ||
			Row.Position.ContainsNaN() || !FMath::IsFinite(Row.Yaw)) return ETownCommit::Rejected;
		Ids.Add(Row.Id);
	}
	if(Ids.IsEmpty() || Password.IsEmpty() || (W.Market && !Ids.Contains(W.MarketOwner)) ||
		(W.Raid && (Ids.Num()!=2 || !W.Raid->Id.IsValid()))) return ETownCommit::Rejected;
	FConnection C;
	if(!C.Connect(Password) || !C.Query(TEXT("START TRANSACTION"))) return ETownCommit::Rejected;
	Ids.Sort();
	for(auto Id:Ids)
	{
		const auto& Row=*W.Characters.FindByPredicate([Id](const auto& A){return A.Id==Id;});
		if (!C.Query(FString::Printf(TEXT("UPDATE characters SET %s,revision=revision+1 WHERE character_id=%lld AND revision=%lld AND control_type=%d"),
			*Values(Row),Id,Row.Revision,int32(Row.bNPC))) || mysql_affected_rows(C.Db)!=1)
		{
			C.Query(TEXT("ROLLBACK"));
			return ETownCommit::Conflict;
		}
	}
	if (W.Market && !SaveMarket(C,W.MarketOwner,*W.Market)) return ETownCommit::Rejected;
	if (W.Raid)
	{
		const auto& Loot=*W.Raid;
		if (!C.Query(FString::Printf(TEXT("INSERT INTO robberies(battle_id,attacker_id,target_id,won,coins,wheat,fish) VALUES('%s',%lld,%lld,%d,%d,%d,%d)"),
			*Loot.Id.ToString(EGuidFormats::Digits),W.Characters[0].Id,W.Characters[1].Id,int32(Loot.Won),Loot.Coins,Loot.Wheat,Loot.Fish)))
		{
			const bool Duplicate=mysql_errno(C.Db)==1062;
			C.Query(TEXT("ROLLBACK"));
			return Duplicate ? ETownCommit::Unknown : ETownCommit::Rejected;
		}
	}
	return C.Query(TEXT("COMMIT")) ? ETownCommit::Applied : ETownCommit::Unknown;
#else
	return ETownCommit::Rejected;
#endif
}

bool FTownStore::Reconcile(FTownWrite& W,bool& Applied) const
{
#if WITH_TOWN_MYSQL
	using namespace TownStore;
	FConnection C;
	if(Password.IsEmpty() || !C.Connect(Password) || !C.Query(TEXT("START TRANSACTION"))) return false;
	auto Loaded=W;
	Applied=true;
	TArray<int64> Ids;
	for(const auto& A: W.Characters) Ids.Add(A.Id);
	Ids.Sort();
	for(int64 Id:Ids)
	{
		auto& Row=*Loaded.Characters.FindByPredicate([Id](const auto& A){return A.Id==Id;});
		const auto Expected=Row;
		if(!ReadCharacter(Read(C,FString::Printf(TEXT("SELECT %s FROM characters c WHERE c.character_id=%lld FOR UPDATE"),Columns,Id)),Row)) return false;
		Applied &= Row.Revision==Expected.Revision+1 && Values(Row)==Values(Expected);
	}
	if(W.Market)
	{
		if(!ReadMarket(C,W.MarketOwner,*Loaded.Market,true)) return false;
		Applied &= Loaded.Market->Encode()==W.Market->Encode();
	}
	if(W.Raid)
		Applied &= Read(C,FString::Printf(TEXT("SELECT 1 FROM robberies WHERE battle_id='%s' AND attacker_id=%lld AND target_id=%lld"),
			*W.Raid->Id.ToString(EGuidFormats::Digits),W.Characters[0].Id,W.Characters[1].Id))!=nullptr;
	if (!C.Query(TEXT("COMMIT"))) return false;
	W=MoveTemp(Loaded);
	return true;
#else
	return false;
#endif
}
