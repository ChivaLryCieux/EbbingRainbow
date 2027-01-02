// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class EbbingRainbow : ModuleRules
{
	public EbbingRainbow(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"UMG",
			"Slate",
			"AssetRegistry",
			"NavigationSystem",
			"SlateCore",
			// ShaderCore.h (AddShaderSourceDirectoryMapping) lives in RenderCore in UE5.8
			"RenderCore",
			// UERUISettings (UDeveloperSettings)
			"DeveloperSettings",
			"ProceduralMeshComponent",
			// 出击部署接驳屏: 轮询 Landscape 草皮实例数判定植被构筑完成度
			"Landscape",
			"Foliage",
			"PhysicsCore",
			// 曲线粗野主义巨构参数化生成底座 (Environment/Architecture/)
			"GeometryCore",
			"GeometryFramework",
			"GeometryScriptingCore"
		});

		PrivateDependencyModuleNames.AddRange(new[] { "PCG", "Niagara" });

		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new[]
			{
				"GeometryScriptingEditor",
				"UnrealEd"
			});
		}

		// 单一包含根: 所有 #include 用模块相对路径 ("Sanctum/SanctumGameMode.h"),
		// 不再维护目录白名单, 避免同名头文件歧义
		PublicIncludePaths.Add("EbbingRainbow");

		// 旧玩法原型仅作源码备份: 保留在 Legacy/ 目录下, 但既不参与编译也不交给 UHT。
		// 需要复用时把相关实现移入现行模块 (Campaign/Sanctum/Orbital 等), 不要直接 include Legacy。
		SkipSourceDirectories.Add("Legacy");

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
