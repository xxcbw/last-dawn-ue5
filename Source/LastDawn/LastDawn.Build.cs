using UnrealBuildTool;

public class LastDawn : ModuleRules
{
	public LastDawn(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// 关 Unity Build（2027-01-02 首次编译前深查定案）：全工程大量
		// .cpp 在匿名命名空间定义同名同签名助手（如 ColorForPart 出现在
		// 19 个文件、SetFontSize 16 个），UE5.5 默认 Unity 合并翻译单元
		// 后在 CI 干净 checkout 下必重定义报错（Adaptive Unity 对刚改
		// 文件的豁免在 CI 不适用）。关掉后编译稍慢但结果确定；
		// 不要删这一行，除非先把所有同名助手改唯一名。
		bUseUnityBuild = false;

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
