#include "TownStore.h"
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

		bool Connect(const FString& Password)
		{
			if (!Db)
				return false;
			unsigned int Timeout = 3;
			mysql_options(Db, MYSQL_OPT_CONNECT_TIMEOUT, &Timeout);
			mysql_options(Db, MYSQL_OPT_READ_TIMEOUT, &Timeout);
			mysql_options(Db, MYSQL_OPT_WRITE_TIMEOUT, &Timeout);
			mysql_options(Db, MYSQL_SET_CHARSET_NAME, "utf8mb4");
			const char* Schema = "aitown";
#if WITH_DEV_AUTOMATION_TESTS
			if (FParse::Param(FCommandLine::Get(), TEXT("TownMarketTestDB")))
				Schema = "aitown_market_qa";
#endif
			return mysql_real_connect(Db, "127.0.0.1", "town_game", TCHAR_TO_UTF8(*Password), Schema, 13308, nullptr,
			                          0) != nullptr;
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

	FString PlayerUpdate(const FTownResident& R)
	{
		const auto& P = R.Profile;
		return FString::Printf(TEXT("UPDATE players SET "
		                            "strength=%d,skill=%d,hearts=%d,coins=%d,stamina=%d,inventory='%s',meals='%s',"
		                            "arrested=%d,crimes=%d,revision=revision+1 ")
		                           TEXT("WHERE login_key=X'%s' AND revision=%lld"),
		                       P.Power, P.Skill, P.Hearts, P.Coins, P.Stamina, *Inventory(P), *P.Meals.Encode(),
		                       int32(P.bArrested), P.Crimes, *Hex(R.Nickname.ToLower()), R.Revision);
	}

	FString MerchantUpdate(const FTownMerchant& M)
	{
		return FString::Printf(TEXT("UPDATE merchants SET "
		                            "strength=%d,coins=%d,inventory='%s',safe_until=%lld,market='%s',revision=revision+"
		                            "1 WHERE id=1 AND revision=%lld"),
		                       M.Data.Power, M.Data.Coins, *Inventory(M.Data), M.SafeUntil, *M.Market.Encode(),
		                       M.Revision);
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
	bool ReadPlayer(MYSQL_ROW Row, FTownResident& Out)
	{
		Out = FTownResident{};
		Out.Nickname = UTF8_TO_TCHAR(Row[0]);
		Out.Revision = FCStringAnsi::Atoi64(Row[9]);
		auto& P = Out.Profile;
		P.Profession = uint8(FCStringAnsi::Atoi(Row[3]));
		P.Power = FCStringAnsi::Atoi(Row[4]);
		P.Skill = FCStringAnsi::Atoi(Row[5]);
		P.Hearts = FCStringAnsi::Atoi(Row[6]);
		P.Coins = FCStringAnsi::Atoi(Row[7]);
		P.Stamina = FCStringAnsi::Atoi(Row[10]);
		P.bArrested = FCStringAnsi::Atoi(Row[12]) != 0;
		P.Crimes = FCStringAnsi::Atoi(Row[13]);
		if ((Row[11] && !P.Meals.Decode(UTF8_TO_TCHAR(Row[11]))) || !LoadInventory(UTF8_TO_TCHAR(Row[8]), P) ||
		    !P.IsValid() || Out.Revision < 1)
			return false;
		return true;
	}

	bool ReadMerchant(MYSQL_ROW Row, FTownMerchant& Out)
	{
		Out = FTownMerchant::Initial();
		Out.Data.Bag.Reset();
		Out.Data.Power = FCStringAnsi::Atoi(Row[0]);
		Out.Data.Skill = 20 - Out.Data.Power;
		Out.Data.Coins = FCStringAnsi::Atoi(Row[1]);
		Out.SafeUntil = FCStringAnsi::Atoi64(Row[3]);
		Out.Revision = FCStringAnsi::Atoi64(Row[4]);
		return Out.Market.Decode(UTF8_TO_TCHAR(Row[5])) && LoadInventory(UTF8_TO_TCHAR(Row[2]), Out.Data) &&
		       Out.Data.IsValid() && Out.Revision > 0;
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
		const FString Proof = Verifier(Code, Salt, Pepper);
		if (Proof.IsEmpty())
			return Unavailable;
		const auto P = FTownProfile::Create();
		const FString Sql = FString::Printf(
		    TEXT("INSERT INTO players "
		         "(login_key,nickname,pin_salt,pin_verifier,profession,strength,skill,hearts,coins,stamina,inventory) ")
		        TEXT("VALUES (X'%s',CONVERT(X'%s' USING utf8mb4),'%s','%s',%d,%d,%d,%d,%d,%d,'[]')"),
		    *Key, *Hex(Nickname), *Salt, *Proof, P.Profession, P.Power, P.Skill, P.Hearts, P.Coins, P.Stamina);
		if (Conn.Query(Sql))
			return {};
		if (mysql_errno(Conn.Db) == 1062)
			return TEXT("昵称已注册，请直接登录");
		return Unavailable;
	}
	if (!Conn.Query(FString::Printf(TEXT("SELECT "
	                                     "nickname,pin_salt,pin_verifier,profession,strength,skill,hearts,coins,"
	                                     "inventory,revision,stamina,meals,arrested,crimes ")
	                                    TEXT("FROM players WHERE login_key=X'%s'"),
	                                *Key)))
		return Unavailable;
	Conn.Result = mysql_store_result(Conn.Db);
	if (!Conn.Result)
		return Unavailable;
	MYSQL_ROW Row = mysql_fetch_row(Conn.Result);
	if (!Row ||
	    !Verifier(Code, UTF8_TO_TCHAR(Row[1]), Pepper).Equals(UTF8_TO_TCHAR(Row[2]), ESearchCase::CaseSensitive))
		return TEXT("昵称或测试码有误，首次进入请先注册");
	if (!ReadPlayer(Row, Out))
		return TEXT("居民档案异常，已停止加载");
	return {};
#else
	return Unavailable;
#endif
}

bool FTownStore::RefillStamina() const
{
#if WITH_TOWN_MYSQL
	if (Password.IsEmpty())
		return false;
	TownStore::FConnection Conn;
	return Conn.Connect(Password) &&
	       Conn.Query(FString::Printf(TEXT("UPDATE players SET stamina=%d,revision=revision+1 WHERE stamina<%d"),
	                                  FTownProfile::MaxStamina, FTownProfile::MaxStamina));
#else
	return false;
#endif
}

bool FTownStore::LoadMerchant(FTownMerchant& Out) const
{
#if WITH_TOWN_MYSQL
	using namespace TownStore;
	FConnection C;
	if (!C.Connect(Password) ||
	    !C.Query(TEXT("SELECT strength,coins,inventory,safe_until,revision,market FROM merchants WHERE id=1")))
		return false;
	C.Result = mysql_store_result(C.Db);
	if (!C.Result)
		return false;
	MYSQL_ROW Row = mysql_fetch_row(C.Result);
	if (!Row)
		return false;
	return ReadMerchant(Row, Out);
#else
	return false;
#endif
}

ETownCommit FTownStore::Commit(const FTownWrite& Write) const
{
#if WITH_TOWN_MYSQL
	using namespace TownStore;
	if ((!Write.Player && !Write.Merchant) || (Write.Player && !Write.Player->Profile.IsValid()) ||
	    (Write.Merchant && !Write.Merchant->Data.IsValid()) ||
	    (Write.Raid && (!Write.Player || !Write.Merchant || !Write.Raid->Id.IsValid())))
		return ETownCommit::Rejected;
	FConnection C;
	if (!C.Connect(Password) || !C.Query(TEXT("START TRANSACTION")))
		return ETownCommit::Rejected;
	if (Write.Raid)
	{
		const auto& Loot = *Write.Raid;
		const FString Id = Loot.Id.ToString(EGuidFormats::Digits);
		const FString Key = Hex(Write.Player->Nickname.ToLower());
		if (!C.Query(FString::Printf(TEXT("INSERT INTO robberies(battle_id,login_key,npc_id,won,coins,wheat,fish) "
		                                  "VALUES('%s',X'%s',1,%d,%d,%d,%d)"),
		                             *Id, *Key, int32(Loot.Won), Loot.Coins, Loot.Wheat, Loot.Fish)))
		{
			const bool Duplicate = mysql_errno(C.Db) == 1062;
			C.Query(TEXT("ROLLBACK"));
			return Duplicate ? ETownCommit::Unknown : ETownCommit::Rejected;
		}
	}
	// All writes take row locks in the same order. No COMMIT was sent on failure.
	auto Update = [&C](const FString& Sql) { return C.Query(Sql) && mysql_affected_rows(C.Db) == 1; };
	if ((Write.Player && !Update(PlayerUpdate(*Write.Player))) ||
	    (Write.Merchant && !Update(MerchantUpdate(*Write.Merchant))))
	{
		C.Query(TEXT("ROLLBACK"));
		return ETownCommit::Conflict;
	}
	return C.Query(TEXT("COMMIT")) ? ETownCommit::Applied : ETownCommit::Unknown;
#else
	return ETownCommit::Rejected;
#endif
}

// Locking reads wait for a lost COMMIT acknowledgement to resolve. Never replay a sale.
bool FTownStore::Reconcile(FTownWrite& Write, bool& bApplied) const
{
#if WITH_TOWN_MYSQL
	using namespace TownStore;
	FConnection C;
	if (!C.Connect(Password) || !C.Query(TEXT("START TRANSACTION")))
		return false;
	auto Read = [&C](const FString& Sql) -> MYSQL_ROW
	{
		if (C.Result)
		{
			mysql_free_result(C.Result);
			C.Result = nullptr;
		}
		if (!C.Query(Sql))
			return nullptr;
		C.Result = mysql_store_result(C.Db);
		return C.Result ? mysql_fetch_row(C.Result) : nullptr;
	};
	FTownWrite Loaded = Write;
	bApplied = true;
	if (Write.Player)
	{
		const auto& Want = *Write.Player;
		const auto Row =
		    Read(FString::Printf(TEXT("SELECT "
		                              "nickname,NULL,NULL,profession,strength,skill,hearts,coins,inventory,revision,"
		                              "stamina,meals,arrested,crimes FROM players WHERE login_key=X'%s' FOR UPDATE"),
		                         *Hex(Want.Nickname.ToLower())));
		if (!Row || !ReadPlayer(Row, *Loaded.Player))
			return false;
		auto Expected = Want;
		++Expected.Revision;
		bApplied = PlayerUpdate(Expected) == PlayerUpdate(*Loaded.Player);
	}
	if (Write.Merchant)
	{
		const auto Row = Read(
		    TEXT("SELECT strength,coins,inventory,safe_until,revision,market FROM merchants WHERE id=1 FOR UPDATE"));
		if (!Row || !ReadMerchant(Row, *Loaded.Merchant))
			return false;
		auto Expected = *Write.Merchant;
		++Expected.Revision;
		bApplied = bApplied && MerchantUpdate(Expected) == MerchantUpdate(*Loaded.Merchant);
	}
	if (Write.Raid && Write.Player)
	{
		bApplied =
		    bApplied && Read(FString::Printf(TEXT("SELECT 1 FROM robberies WHERE battle_id='%s' AND login_key=X'%s'"),
		                                     *Write.Raid->Id.ToString(EGuidFormats::Digits),
		                                     *Hex(Write.Player->Nickname.ToLower()))) != nullptr;
	}
	if (!C.Query(TEXT("COMMIT")))
		return false;
	Write = MoveTemp(Loaded);
	return true;
#else
	return false;
#endif
}
