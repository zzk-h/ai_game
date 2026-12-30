#include "Server/AI/Model/DeepSeekProvider.h"
#include "Server/AI/Core/AgentTrace.h"
#include "Misc/Guid.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"

namespace AgentCore
{
	// Save only the exact chat JSON, never the request handle, headers or response.
	// The random file ID disambiguates tickets reused by different worlds.
	static void CapturePrompt(uint64 Id,const FString& Body,bool Local)
	{
		if (!Audit::Enabled() || !FParse::Param(FCommandLine::Get(),TEXT("TownAgentPrompts"))) return;
		const FString Folder=FPaths::ProjectLogDir()/TEXT("AgentPrompts");
		const FString File=FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".json");
		if (!IFileManager::Get().MakeDirectory(*Folder,true) ||
		    !FFileHelper::SaveStringToFile(Body,*(Folder/File),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogTemp,Warning,TEXT("[AgentPrompt] ticket=%llu capture failed"),Id);
			return;
		}
		UE_LOG(LogTemp,Display,TEXT("[AgentPrompt] ticket=%llu source=%s file=%s"),
		       Id,Local ? TEXT("Loopback") : TEXT("DeepSeek"),*File);
	}

	// Neither delegate references the provider, a world, an agent or a pawn.
	struct FDeepSeekBuffer
	{
		FCriticalSection Lock;
		TArray<uint8> Data;
		bool Overflow=false, Done=false, Connected=false;
		int32 Status=0;
	};

	static bool ReadServerKey(FString& Key)
	{
		if (!IsRunningDedicatedServer()) return false;
		const FString Home=FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA"));
		if (Home.IsEmpty()) return false;
		const auto Path=FPaths::Combine(Home,TEXT("AITown/Server/DeepSeekKey.txt"));
		const int64 Bytes=IFileManager::Get().FileSize(*Path);
		if (Bytes<=0 || Bytes>512 || !FFileHelper::LoadFileToString(Key,*Path)) return false;
		Key.TrimStartAndEndInline();
		for (TCHAR C : Key) if (C<33 || C>126) return false;
		return Key.Len()>=12;
	}

	class FDeepSeekHttp final : public IDeepSeekTransport
	{
		struct FActive
		{
			FHttpRequestPtr Handle;
			TSharedPtr<FDeepSeekBuffer,ESPMode::ThreadSafe> Buffer;
		};
		TMap<uint64,FActive> Pending;
	public:
		bool IsLoopback() const override
		{
#if WITH_DEV_AUTOMATION_TESTS
			return FParse::Param(FCommandLine::Get(),TEXT("TownDeepSeekWire"));
#else
			return false;
#endif
		}

		FString Begin(uint64 Id,const FString& Body,float Timeout,bool bPrivate) override
		{
			if (!IsRunningDedicatedServer()) return TEXT("server-only");
			FString Key;
			const bool Local=IsLoopback();
			if (Local)
			{
				int32 Port=0;
				if (!FParse::Param(FCommandLine::Get(),TEXT("TownTestClock")) ||
					!FParse::Param(FCommandLine::Get(),TEXT("TownMarketTestDB")) ||
					!FParse::Value(FCommandLine::Get(),TEXT("-port="),Port) || Port!=17893)
					return TEXT("qa-only");
				Key=TEXT("local-test-only");
			}
			else if (!ReadServerKey(Key)) return TEXT("missing-key");

			const auto Request=FHttpModule::Get().CreateRequest();
			Request->SetURL(Local ? TEXT("http://127.0.0.1:17894/chat/completions") : TEXT("https://api.deepseek.com/chat/completions"));
			Request->SetVerb(TEXT("POST"));
			Request->SetHeader(TEXT("Content-Type"),TEXT("application/json"));
			Request->SetHeader(TEXT("Authorization"),FString(TEXT("Bearer "))+Key);
			Request->SetContentAsString(Body);
			Request->SetTimeout(Timeout);
			Request->SetDelegateThreadPolicy(EHttpRequestDelegateThreadPolicy::CompleteOnGameThread);
			const auto Buffer=MakeShared<FDeepSeekBuffer,ESPMode::ThreadSafe>();
			const bool Streaming=Request->SetResponseBodyReceiveStreamDelegateV2(
				FHttpRequestStreamDelegateV2::CreateLambda([Buffer](void* Bytes,int64& Count) {
					FScopeLock Guard(&Buffer->Lock);
					if (Count<0 || Count>65536-Buffer->Data.Num())
					{
						Buffer->Overflow=true;
						Count=0;
						return;
					}
					if (Count) Buffer->Data.Append(static_cast<const uint8*>(Bytes),int32(Count));
				}));
			if (!Streaming) return TEXT("stream-unavailable");
			Request->OnProcessRequestComplete().BindLambda([Buffer](FHttpRequestPtr,FHttpResponsePtr Response,bool OK) {
				FScopeLock Guard(&Buffer->Lock);
				Buffer->Status=Response ? Response->GetResponseCode() : 0;
				Buffer->Connected=OK && Response.IsValid();
				Buffer->Done=true;
			});
			if (!Request->ProcessRequest()) return TEXT("http-start");
			Pending.Add(Id,FActive{Request,Buffer});
			if (!bPrivate) CapturePrompt(Id,Body,Local);
			return {};
		}

		bool Poll(uint64 Id,FDeepSeekResponse& Response) override
		{
			const auto* Entry=Pending.Find(Id);
			if (!Entry) return false;
			const auto Buffer=Entry->Buffer;
			{
				FScopeLock Guard(&Buffer->Lock);
				if (!Buffer->Done) return false;
				Response.Status=Buffer->Status;
				if (Buffer->Overflow) Response.Error=TEXT("response-limit");
				else if (!Buffer->Connected) Response.Error=TEXT("network");
				else if (Response.Status==200 && !Buffer->Data.IsEmpty())
				{
					const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Buffer->Data.GetData()),Buffer->Data.Num());
					Response.Body=FString(Text.Length(),Text.Get());
				}
			}
			Pending.Remove(Id);
			return true;
		}

		void Cancel(uint64 Id) override
		{
			FActive Entry;
			if (!Pending.RemoveAndCopyValue(Id,Entry)) return;
			Entry.Handle->OnProcessRequestComplete().Unbind();
			Entry.Handle->CancelRequest();
		}
	};

	TUniquePtr<IDeepSeekTransport> CreateDeepSeekHttp()
	{
		return MakeUnique<FDeepSeekHttp>();
	}
}
