// Copyright (c) 2015 Jussi Saarivirta 2016 conflict.industries MIT License (MIT)

using UnrealBuildTool;

public class CISQLite3 : ModuleRules
{
  public CISQLite3(ReadOnlyTargetRules Target) : base(Target)
  {
    PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
    DefaultBuildSettings = BuildSettingsVersion.V6;

    // The vendored SQLite amalgamation (Private/sqlite3.c) tests many optional
    // macros with plain #if; UE 5.7 turns that (C4668 / -Wundef) into an error.
    // The amalgamation is compiled as-is, so relax the check for this module.
    CppCompileWarningSettings.UndefinedIdentifierWarningLevel = WarningLevel.Off;

    PublicDependencyModuleNames.AddRange(
      new string[] {
        "Engine",
        "Core",
        "CoreUObject"
      }
    );

    PrivateDependencyModuleNames.AddRange(
      new string[] {}
    );

    DynamicallyLoadedModuleNames.AddRange(
      new string[] {}
    );
  }
}
