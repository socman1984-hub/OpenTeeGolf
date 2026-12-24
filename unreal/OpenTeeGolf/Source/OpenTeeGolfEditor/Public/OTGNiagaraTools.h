// SPDX-License-Identifier: MIT
// From uopengolf (https://github.com/digitalhand/uopengolf, Copyright (c) 2026 uopengolf contributors, MIT):
// its OpenGolfNiagaraAuthoring, renamed. See NOTICE.md.
#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "OTGNiagaraTools.generated.h"

class UNiagaraEmitter;
class UNiagaraScript;
class UNiagaraSystem;

/**
 * Builds Niagara systems from editor scripts (make_splash.py's NS_WaterSplash) over the engine's external-edit API,
 * whose stack input values Python cannot construct. Inputs are named by emitter, script ("ParticleSpawnScript",
 * "ParticleUpdateScript", "EmitterUpdateScript"), module and input as the Niagara stack shows them; an input inside a
 * dynamic input is "Outer/Inner". Every call returns an empty string on success, otherwise what went wrong.
 */
UCLASS()
class OPENTEEGOLFEDITOR_API UOTGNiagaraTools : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** A new system asset, empty or a copy of Template; null on failure. */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static UNiagaraSystem* CreateSystem(const FString& AssetName, const FString& PackagePath, UNiagaraSystem* Template);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString AddEmitter(UNiagaraSystem* System, UNiagaraEmitter* Template, FName EmitterName);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString RemoveEmitter(UNiagaraSystem* System, FName EmitterName);

    /**
     * Empties the system of its emitters and user parameters, to rebuild it in place. A system deleted and made again
     * under the same name in one editor session saves graph links that break when it next loads.
     */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString Clear(UNiagaraSystem* System);

    /** Adds a module asset to the end of one of the emitter's scripts. */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString AddModule(UNiagaraSystem* System, FName EmitterName, FName ScriptName, UNiagaraScript* Module);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetModuleEnabled(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, bool bEnabled);

    /** User parameters, named with their namespace ("User.SpeedMps"). */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString AddUserFloat(UNiagaraSystem* System, FName Name, float Default);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString AddUserBool(UNiagaraSystem* System, FName Name, bool bDefault);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString AddUserVector(UNiagaraSystem* System, FName Name, FVector Default);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetFloat(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, float Value);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetInt(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, int32 Value);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetBool(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, bool bValue);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetVector(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, FVector Value);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetVector2(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, FVector2D Value);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetColor(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, FLinearColor Value);

    /** An enum input or static switch, by the value's name as the stack shows it (its display name) or its internal name. */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetEnum(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, const FString& Value);

    /** Reads the input from a parameter, such as "User.Direction". */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString Link(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, FName Parameter);

    /** The input as a single HLSL expression, which may read parameters ("lerp(2.0, 6.0, saturate(User.SpeedMps / 50.0))"). */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetExpression(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, const FString& Hlsl);

    /** The renderer's properties as JSON, to find their names. */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString GetRendererProperties(UNiagaraSystem* System, FName EmitterName, int32 RendererIndex);

    /** Adds a renderer of RendererClass (such as NiagaraMeshRendererProperties) to the emitter. */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString AddRenderer(UNiagaraSystem* System, FName EmitterName, UClass* RendererClass);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString RemoveRenderer(UNiagaraSystem* System, FName EmitterName, int32 RendererIndex);

    /** Emitter or renderer properties as JSON, merged over the current ones (the toolset's EmitterData and RendererData). */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetEmitterProperties(UNiagaraSystem* System, FName EmitterName, const FString& Json);

    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString SetRendererProperties(UNiagaraSystem* System, FName EmitterName, int32 RendererIndex, const FString& Json);

    /** Every module and input of the emitter with its current value, one per line, to check a build. */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString Describe(UNiagaraSystem* System, FName EmitterName);

    /**
     * The system's node graphs checked for links that would not survive saving: links to nothing, to nodes outside the
     * asset, or that the other end does not return. Empty when sound; otherwise one line per bad link.
     */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString CheckGraphs(UNiagaraSystem* System);

    /** Compiles the system and waits: empty when every script compiled, otherwise the errors. */
    UFUNCTION(BlueprintCallable, Category = "OpenTeeGolf|Niagara")
    static FString Compile(UNiagaraSystem* System);
};
