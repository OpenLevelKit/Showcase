using UnrealBuildTool;

public class Pinewater : ModuleRules
{
    public Pinewater(ReadOnlyTargetRules target) : base(target)
    {
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "RenderCore", "RHI", "SlateCore", "ProceduralMeshComponent",
            "OpenWater", "OpenImpostor", "OpenFootpaths", "OpenGrass", "OpenClouds"
        });
    }
}
