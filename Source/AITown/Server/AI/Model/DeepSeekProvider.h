#pragma once

#include "Server/AI/Model/MockProvider.h"

namespace AgentCore
{
	struct FDeepSeekResponse
	{
		int32 Status=0;
		FString Body, Error;
	};

	class IDeepSeekTransport
	{
	public:
		virtual ~IDeepSeekTransport()=default;
		virtual FString Begin(uint64 Id,const FString& Body,float Timeout,bool bPrivate)=0;
		virtual bool Poll(uint64 Id,FDeepSeekResponse& Response)=0;
		virtual void Cancel(uint64 Id)=0;
		virtual bool IsLoopback() const=0;
	};

	TUniquePtr<IDeepSeekTransport> CreateDeepSeekHttp();

	// One per authoritative world. The scheduler owns global admission and ticket identity.
	class FDeepSeekProvider final : public IAgentModelProvider
	{
	public:
		FDeepSeekProvider(FMockProvider::FGenerate Local,TUniquePtr<IDeepSeekTransport> Transport);
		~FDeepSeekProvider() override;
		static bool Supports(const FString& Model);
		void Request(FModelRequest Input,double Now) override;
		void Tick(double Now,TArray<FModelReply>& Out) override;
		void Cancel(uint64 Id) override;

	private:
		struct FCall { FModelRequest Input; double Start, Deadline; };
		FMockProvider::FGenerate Generate;
		FMockProvider Mock;
		TUniquePtr<IDeepSeekTransport> Http;
		TMap<uint64,FCall> Calls;
		TArray<FModelReply> Ready;
		TArray<double> Starts;
		double ResumeAt=0;
		int32 Failures=0;
		void Fallback(const FModelRequest& Input,const FString& Why);
		void Failure(const FModelRequest& Input,const FString& Why,int32 Status,double Now);
	};
}
