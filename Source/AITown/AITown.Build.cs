using UnrealBuildTool;
using System.IO;

public class AITown : ModuleRules
{
	public AITown(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PrivateIncludePaths.Add(ModuleDirectory);

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput" });

		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore", "RHI", "Json", "ImageCore", "HTTP" });

		string MySql = System.Environment.GetEnvironmentVariable("AITOWN_MYSQL_HOME") ?? @"C:\Program Files\MySQL\MySQL Server 8.4";
		bool EnableStore = Target.Platform == UnrealTargetPlatform.Win64 && Target.Type != TargetType.Client
			&& File.Exists(Path.Combine(MySql, "include", "mysql.h")) && File.Exists(Path.Combine(MySql, "lib", "libmysql.lib"));
		PrivateDefinitions.Add("WITH_TOWN_MYSQL=" + (EnableStore ? "1" : "0"));
		if (EnableStore)
		{
			PrivateIncludePaths.Add(Path.Combine(MySql, "include"));
			PublicAdditionalLibraries.Add(Path.Combine(MySql, "lib", "libmysql.lib"));
			PublicSystemLibraries.Add("bcrypt.lib");
			PublicDelayLoadDLLs.Add("libmysql.dll");
		}
	}
}
