using UnrealBuildTool;

public class LastDawn : ModuleRules
{
	public LastDawn(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore",
			"AIModule", "NavigationSystem", "GameplayTasks",
			"UMG", "Slate", "SlateCore",
			"EnhancedInput",
			// UE5.5 起相机震屏（ULegacyCameraShake 等）从 Engine 模块
			// 迁到 EngineCameras 插件：Combat/LDCameraShake 继承
			// ULegacyCameraShake 且头文件暴露基类，故公开依赖；
			// 不声明会在干净构建时链接报错（编辑器里可能不暴露）。
			"EngineCameras"
		});

		// LDThermalMonitor.cpp 在 PLATFORM_ANDROID 下 include
		// "Android/AndroidApplication.h" / "Android/AndroidJNI.h" 并调用
		// FAndroidApplication::GetJavaEnv/GetGameActivityThis，这两个头文件
		// 属于 Launch 模块，不声明依赖安卓构建找不到头文件/链接符号。
		// 只在安卓目标加，避免编辑器/桌面目标无谓依赖可执行模块。
		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			PrivateDependencyModuleNames.Add("Launch");
		}
	}
}
