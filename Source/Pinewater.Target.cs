using UnrealBuildTool;

public class PinewaterTarget : TargetRules
{
    public PinewaterTarget(TargetInfo target) : base(target)
    {
        Type = TargetType.Game;
        DefaultBuildSettings = BuildSettingsVersion.V8;
        IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_9;
        ExtraModuleNames.Add("Pinewater");
        if (target.Platform == UnrealTargetPlatform.Win64)
        {
            WindowsPlatform.PdbAlternatePath = "%_PDB%";
        }
    }
}
