using UnrealBuildTool;

// The fight itself: plain C++ with no Unreal types and no floats.
// Only DuelSimModule.cpp touches Unreal, so the rest also builds with CMake (see the project's Tests folder).
public class DuelSim : ModuleRules
{
	public DuelSim(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;

		PrivateDependencyModuleNames.Add("Core");

		// Defines DLLEXPORT, which DUELSIM_API expands to, so the sources need no Unreal include.
		ForceIncludeFiles.Add("HAL/Platform.h");
	}
}
