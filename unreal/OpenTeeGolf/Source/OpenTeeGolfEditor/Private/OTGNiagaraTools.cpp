// SPDX-License-Identifier: MIT
// From uopengolf (https://github.com/digitalhand/uopengolf, Copyright (c) 2026 uopengolf contributors, MIT):
// its OpenGolfNiagaraAuthoring, renamed. See NOTICE.md.
#include "OTGNiagaraTools.h"

#include "NiagaraEmitter.h"
#include "NiagaraRendererProperties.h"
#include "NiagaraExternalSystemEditorUtilities.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphNode.h"
#include "EdGraph/EdGraphPin.h"
#include "NiagaraGraph.h"
#include "NiagaraScript.h"
#include "NiagaraScriptSource.h"
#include "NiagaraSystem.h"
#include "NiagaraTypes.h"

namespace
{
    using FEdit = UNiagaraExternalEditUtilities;

    /** The context's errors as one string; empty when there are none. */
    FString Errors(const FNiagaraExternalEditContext& Context)
    {
        TArray<FString> Lines;
        for (const FText& Error : Context.Errors)
            Lines.Add(Error.ToString());
        return FString::Join(Lines, TEXT("; "));
    }

    FNiagaraExt_StackItemReference InputRef(UNiagaraSystem* System, FName Emitter, FName Script, FName Module, const FString& Input)
    {
        FNiagaraExt_StackItemReference Ref(System, Emitter, Script, Module);
        TArray<FString> Names;
        Input.ParseIntoArray(Names, TEXT("/"));
        for (const FString& Name : Names)
            Ref.InputNameStack.Add(FName(*Name));
        return Ref;
    }

    FString SetInput(UNiagaraSystem* System, FName Emitter, FName Script, FName Module, const FString& Input, const FNiagaraExt_StackInputValue& Value)
    {
        if (!System)
            return TEXT("no system");
        const FNiagaraExt_StackItemReference Ref = InputRef(System, Emitter, Script, Module, Input);
        FNiagaraExternalEditContext Context(Ref);
        FEdit::SetStackInputData(Ref, Value, Context);
        System->MarkPackageDirty();
        return Errors(Context);
    }

    template <typename T>
    FString SetValue(UNiagaraSystem* System, FName Emitter, FName Script, FName Module, const FString& Input, const T& Value)
    {
        FNiagaraExt_StackInputValue Data;
        // The float vectors have only a variant structure, not a base one.
        if constexpr (std::is_same_v<T, FVector3f> || std::is_same_v<T, FVector2f>)
            Data.InitializeAs(TVariantStructure<T>::Get(), reinterpret_cast<const uint8*>(&Value));
        else
            Data.InitializeAs<T>(Value);
        return SetInput(System, Emitter, Script, Module, Input, Data);
    }

    /** The input's type as the stack has it. */
    bool InputType(UNiagaraSystem* System, FName Emitter, FName Script, FName Module, const FString& Input, FNiagaraTypeDefinition& OutType, FString& OutError)
    {
        const FNiagaraExt_StackItemReference Ref = InputRef(System, Emitter, Script, Module, Input);
        FNiagaraExternalEditContext Context(Ref);
        FNiagaraExt_StackInputTopology Topology;
        FEdit::GetStackInputTopology(Ref, Topology, Context);
        OutError = Errors(Context);
        OutType = Topology.Type;
        return OutError.IsEmpty();
    }

    FString AddUser(UNiagaraSystem* System, FName Name, const FNiagaraTypeDefinition& Type, const FNiagaraExt_VariableValue& Default)
    {
        if (!System)
            return TEXT("no system");
        FNiagaraExt_UserVariable Variable;
        Variable.Name = Name;
        Variable.Type = Type;
        Variable.DefaultValue = Default;
        FNiagaraExternalEditContext Context(System);
        FEdit::AddUserVariable(System, Variable, Context);
        System->MarkPackageDirty();
        return Errors(Context);
    }

    FString Export(const FInstancedStruct& Value)
    {
        const UScriptStruct* Struct = Value.GetScriptStruct();
        if (!Struct)
            return TEXT("(unset)");
        FString Text;
        Struct->ExportText(Text, Value.GetMemory(), nullptr, nullptr, PPF_None, nullptr);
        return Struct->GetName() + Text;
    }
}

UNiagaraSystem* UOTGNiagaraTools::CreateSystem(const FString& AssetName, const FString& PackagePath, UNiagaraSystem* Template)
{
    FNiagaraExternalEditContext Context;
    UNiagaraSystem* System = FEdit::CreateNiagaraSystem(AssetName, PackagePath, Template, Context);
    if (Context.HasErrors())
        UE_LOG(LogTemp, Warning, TEXT("CreateSystem %s: %s"), *AssetName, *Errors(Context));
    return System;
}

FString UOTGNiagaraTools::AddEmitter(UNiagaraSystem* System, UNiagaraEmitter* Template, FName EmitterName)
{
    if (!System || !Template)
        return TEXT("no system or template");
    FNiagaraExternalEditContext Context(System);
    FNiagaraExt_EmitterTopology Topology;
    FEdit::AddEmitter(Template, EmitterName, Topology, Context);
    System->MarkPackageDirty();
    return Errors(Context);
}

FString UOTGNiagaraTools::RemoveEmitter(UNiagaraSystem* System, FName EmitterName)
{
    const FNiagaraExt_StackItemReference Ref(System, EmitterName);
    FNiagaraExternalEditContext Context(Ref);
    FEdit::RemoveEmitter(Ref, Context);
    return Errors(Context);
}

FString UOTGNiagaraTools::Clear(UNiagaraSystem* System)
{
    if (!System)
        return TEXT("no system");
    TArray<FName> Emitters;
    for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
        Emitters.Add(Handle.GetName());
    for (const FName Emitter : Emitters)
        if (FString Error = RemoveEmitter(System, Emitter); !Error.IsEmpty())
            return FString::Printf(TEXT("remove %s: %s"), *Emitter.ToString(), *Error);
    FNiagaraExternalEditContext Context(System);
    FNiagaraExt_UserVariables Users;
    FEdit::GetUserVariables(System, Users, Context);
    for (const FNiagaraExt_UserVariable& User : Users.UserVariables)
        FEdit::RemoveUserVariable(System, User, Context);
    System->MarkPackageDirty();
    return Errors(Context);
}

FString UOTGNiagaraTools::AddModule(UNiagaraSystem* System, FName EmitterName, FName ScriptName, UNiagaraScript* Module)
{
    if (!Module)
        return TEXT("no module");
    const FNiagaraExt_StackItemReference Ref(System, EmitterName, ScriptName);
    FNiagaraExternalEditContext Context(Ref);
    FNiagaraExt_ModuleTopology Topology;
    FEdit::AddModule(Ref, Module, Topology, Context);
    return Errors(Context);
}

FString UOTGNiagaraTools::SetModuleEnabled(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, bool bEnabled)
{
    const FNiagaraExt_StackItemReference Ref(System, EmitterName, ScriptName, ModuleName);
    FNiagaraExternalEditContext Context(Ref);
    FEdit::SetModuleEnabled(Ref, bEnabled, Context);
    return Errors(Context);
}

FString UOTGNiagaraTools::AddUserFloat(UNiagaraSystem* System, FName Name, float Default)
{
    FNiagaraExt_VariableValue Value;
    Value.InitializeAs<FNiagaraFloat>(FNiagaraFloat{Default});
    return AddUser(System, Name, FNiagaraTypeDefinition::GetFloatDef(), Value);
}

FString UOTGNiagaraTools::AddUserBool(UNiagaraSystem* System, FName Name, bool bDefault)
{
    FNiagaraExt_VariableValue Value;
    Value.InitializeAs<FNiagaraBool>(FNiagaraBool(bDefault));
    return AddUser(System, Name, FNiagaraTypeDefinition::GetBoolDef(), Value);
}

FString UOTGNiagaraTools::AddUserVector(UNiagaraSystem* System, FName Name, FVector Default)
{
    FNiagaraExt_VariableValue Value;
    Value.InitializeAs<FVector>(Default);
    return AddUser(System, Name, FNiagaraTypeDefinition::GetVec3Def(), Value);
}

FString UOTGNiagaraTools::SetFloat(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, float Value)
{
    return SetValue(System, EmitterName, ScriptName, ModuleName, Input, FNiagaraFloat{Value});
}

FString UOTGNiagaraTools::SetInt(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, int32 Value)
{
    return SetValue(System, EmitterName, ScriptName, ModuleName, Input, FNiagaraInt32{Value});
}

FString UOTGNiagaraTools::SetBool(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, bool bValue)
{
    return SetValue(System, EmitterName, ScriptName, ModuleName, Input, FNiagaraBool(bValue));
}

FString UOTGNiagaraTools::SetVector(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, FVector Value)
{
    return SetValue(System, EmitterName, ScriptName, ModuleName, Input, FVector3f(Value));
}

FString UOTGNiagaraTools::SetVector2(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, FVector2D Value)
{
    return SetValue(System, EmitterName, ScriptName, ModuleName, Input, FVector2f(Value));
}

FString UOTGNiagaraTools::SetColor(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, FLinearColor Value)
{
    return SetValue(System, EmitterName, ScriptName, ModuleName, Input, Value);
}

FString UOTGNiagaraTools::SetEnum(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, const FString& Value)
{
    FNiagaraTypeDefinition Type;
    FString Error;
    if (!InputType(System, EmitterName, ScriptName, ModuleName, Input, Type, Error))
        return Error;
    UEnum* Enum = Type.GetEnum();
    if (!Enum)
        return FString::Printf(TEXT("%s is not an enum"), *Input);
    for (int32 Index = 0; Index < Enum->NumEnums(); ++Index)
    {
        const FName Name = Enum->GetNameByIndex(Index);
        if (Name.ToString() == Value || Enum->GetNameStringByIndex(Index) == Value || Enum->GetDisplayNameTextByIndex(Index).ToString() == Value)
        {
            FNiagaraExt_StackInputValue Data;
            FNiagaraExt_StackInputData_Enum& Choice = Data.InitializeAs<FNiagaraExt_StackInputData_Enum>();
            Choice.Enum = Enum;
            Choice.EnumName = Name;
            Choice.DisplayName = Enum->GetDisplayNameTextByIndex(Index);
            return SetInput(System, EmitterName, ScriptName, ModuleName, Input, Data);
        }
    }
    TArray<FString> Known;
    for (int32 Index = 0; Index < Enum->NumEnums(); ++Index)
        Known.Add(Enum->GetDisplayNameTextByIndex(Index).ToString());
    return FString::Printf(TEXT("%s has no value %s (%s)"), *Input, *Value, *FString::Join(Known, TEXT(", ")));
}

FString UOTGNiagaraTools::Link(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, FName Parameter)
{
    FNiagaraTypeDefinition Type;
    FString Error;
    if (!InputType(System, EmitterName, ScriptName, ModuleName, Input, Type, Error))
        return Error;
    FNiagaraExt_StackInputValue Data;
    FNiagaraExt_StackInputData_Linked& Linked = Data.InitializeAs<FNiagaraExt_StackInputData_Linked>();
    Linked.LinkedVariable.Name = Parameter;
    Linked.LinkedVariable.Type = Type;
    return SetInput(System, EmitterName, ScriptName, ModuleName, Input, Data);
}

FString UOTGNiagaraTools::SetExpression(UNiagaraSystem* System, FName EmitterName, FName ScriptName, FName ModuleName, const FString& Input, const FString& Hlsl)
{
    FNiagaraExt_StackInputValue Data;
    Data.InitializeAs<FNiagaraExt_StackInputData_HlslExpression>().HlslExpression = Hlsl;
    return SetInput(System, EmitterName, ScriptName, ModuleName, Input, Data);
}

FString UOTGNiagaraTools::GetRendererProperties(UNiagaraSystem* System, FName EmitterName, int32 RendererIndex)
{
    FNiagaraExt_StackItemReference Ref(System, EmitterName);
    Ref.RendererIndex = RendererIndex;
    FNiagaraExternalEditContext Context(Ref);
    FNiagaraExt_RendererData Data;
    FEdit::GetRendererData(Ref, Data, Context);
    return Context.HasErrors() ? Errors(Context) : Data.PropertyValues;
}

FString UOTGNiagaraTools::AddRenderer(UNiagaraSystem* System, FName EmitterName, UClass* RendererClass)
{
    if (!RendererClass || !RendererClass->IsChildOf(UNiagaraRendererProperties::StaticClass()))
        return TEXT("not a renderer class");
    const FNiagaraExt_StackItemReference Ref(System, EmitterName);
    FNiagaraExternalEditContext Context(Ref);
    FNiagaraExt_RendererRef Out;
    FEdit::AddRenderer(Ref, TSubclassOf<UNiagaraRendererProperties>(RendererClass), Out, Context);
    return Errors(Context);
}

FString UOTGNiagaraTools::RemoveRenderer(UNiagaraSystem* System, FName EmitterName, int32 RendererIndex)
{
    FNiagaraExt_StackItemReference Ref(System, EmitterName);
    Ref.RendererIndex = RendererIndex;
    FNiagaraExternalEditContext Context(Ref);
    FEdit::RemoveRenderer(Ref, Context);
    return Errors(Context);
}

FString UOTGNiagaraTools::SetEmitterProperties(UNiagaraSystem* System, FName EmitterName, const FString& Json)
{
    const FNiagaraExt_StackItemReference Ref(System, EmitterName);
    FNiagaraExternalEditContext Context(Ref);
    FNiagaraExt_EmitterData Data;
    Data.PropertyValues = Json;
    FEdit::SetEmitterData(Ref, Data, Context);
    return Errors(Context);
}

FString UOTGNiagaraTools::SetRendererProperties(UNiagaraSystem* System, FName EmitterName, int32 RendererIndex, const FString& Json)
{
    FNiagaraExt_StackItemReference Ref(System, EmitterName);
    Ref.RendererIndex = RendererIndex;
    FNiagaraExternalEditContext Context(Ref);
    FNiagaraExt_RendererData Data;
    Data.PropertyValues = Json;
    FEdit::SetRendererData(Ref, Data, Context);
    return Errors(Context);
}

FString UOTGNiagaraTools::Describe(UNiagaraSystem* System, FName EmitterName)
{
    if (!System)
        return TEXT("no system");
    TArray<FString> Lines;
    static const FName Scripts[] = {TEXT("EmitterSpawnScript"), TEXT("EmitterUpdateScript"), TEXT("ParticleSpawnScript"), TEXT("ParticleUpdateScript")};
    for (const FName Script : Scripts)
    {
        const FNiagaraExt_StackItemReference Ref(System, EmitterName, Script);
        FNiagaraExternalEditContext Context(Ref);
        TArray<FNiagaraExt_ModuleInputValues> Values;
        FEdit::GetScriptStackInputValues(Ref, Values, Context);
        if (Context.HasErrors())
            Lines.Add(FString::Printf(TEXT("%s: %s"), *Script.ToString(), *Errors(Context)));
        for (const FNiagaraExt_ModuleInputValues& Module : Values)
        {
            Lines.Add(FString::Printf(TEXT("%s / %s"), *Script.ToString(), *Module.ModuleName.ToString()));
            for (const FNiagaraExt_StackInputValueEntry& Entry : Module.Inputs)
            {
                FNiagaraExt_StackItemReference InputRef(System, EmitterName, Script, Module.ModuleName);
                InputRef.InputNameStack.Add(Entry.Name);
                FNiagaraExternalEditContext InputContext(InputRef);
                FNiagaraExt_StackInputTopology Topology;
                FEdit::GetStackInputTopology(InputRef, Topology, InputContext);
                if (!Topology.bIsVisible)
                    continue;
                Lines.Add(FString::Printf(TEXT("    %s%s%s = %s"), *Entry.Name.ToString(), Topology.bIsEditable ? TEXT("") : TEXT(" (locked)"),
                    Topology.bIsStaticSwitch ? TEXT(" [switch]") : TEXT(""), *Export(Entry.Value)));
            }
        }
    }
    return FString::Join(Lines, TEXT("\n"));
}

FString UOTGNiagaraTools::CheckGraphs(UNiagaraSystem* System)
{
    if (!System)
        return TEXT("no system");
    TArray<TPair<FString, const UEdGraph*>> Graphs;
    if (const UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(System->GetSystemSpawnScript()->GetLatestSource()))
        Graphs.Emplace(TEXT("System"), Source->NodeGraph);
    for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
        if (const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
            if (const UNiagaraScriptSource* Source = Cast<UNiagaraScriptSource>(Data->GraphSource))
                Graphs.Emplace(Handle.GetName().ToString(), Source->NodeGraph);
    TArray<FString> Bad;
    auto Name = [](const UEdGraphNode* Node)
    {
        return Node ? FString::Printf(TEXT("%s '%s'"), *Node->GetClass()->GetName(), *Node->GetNodeTitle(ENodeTitleType::ListView).ToString()) : FString(TEXT("(none)"));
    };
    for (const auto& [Label, Graph] : Graphs)
    {
        if (!Graph)
            continue;
        for (const UEdGraphNode* Node : Graph->Nodes)
        {
            if (!Node)
            {
                Bad.Add(Label + TEXT(": a null node"));
                continue;
            }
            for (const UEdGraphPin* Pin : Node->Pins)
                for (const UEdGraphPin* Linked : Pin->LinkedTo)
                {
                    const UEdGraphNode* Other = Linked ? Linked->GetOwningNodeUnchecked() : nullptr;
                    FString Problem;
                    if (!Linked)
                        Problem = TEXT("links to nothing");
                    else if (!Other || Other->GetOutermost() != System->GetOutermost())
                        Problem = FString::Printf(TEXT("links to %s outside the asset (%s)"), *Name(Other), Other ? *Other->GetPathName() : TEXT("no node"));
                    else if (!Graph->Nodes.Contains(Other))
                        Problem = FString::Printf(TEXT("links to %s, not in the graph"), *Name(Other));
                    else if (!Linked->LinkedTo.Contains(Pin))
                        Problem = FString::Printf(TEXT("links one way to %s.%s"), *Name(Other), *Linked->PinName.ToString());
                    if (!Problem.IsEmpty())
                        Bad.Add(FString::Printf(TEXT("%s: %s.%s %s"), *Label, *Name(Node), *Pin->PinName.ToString(), *Problem));
                }
        }
    }
    return FString::Join(Bad, TEXT("\n"));
}

FString UOTGNiagaraTools::Compile(UNiagaraSystem* System)
{
    if (!System)
        return TEXT("no system");
    System->RequestCompile(true);
    System->WaitForCompilationComplete(true, false);
    TArray<FString> Failed;
    TArray<UNiagaraScript*> Scripts{System->GetSystemSpawnScript(), System->GetSystemUpdateScript()};
    for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
        if (const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
            Data->GetScripts(Scripts, true, true);
    for (const UNiagaraScript* Script : Scripts)
        if (Script && Script->GetLastCompileStatus() == ENiagaraScriptCompileStatus::NCS_Error)
        {
            const FNiagaraVMExecutableData& Data = Script->GetVMExecutableData();
            TArray<FString> Messages;
            if (!Data.ErrorMsg.IsEmpty())
                Messages.Add(Data.ErrorMsg);
            for (const FNiagaraCompileEvent& Event : Data.LastCompileEvents)
                if (Event.Severity == FNiagaraCompileEventSeverity::Error)
                    Messages.Add(Event.Message);
            Failed.Add(Script->GetPathName() + TEXT(" (") + FString::Join(Messages, TEXT(" | ")) + TEXT(")"));
        }
    // Compiled is not yet ready: the game quietly starts no system whose two system scripts disagree on their attributes,
    // or their order. (IsReadyToRun itself always says no here: a commandlet doesn't render.)
    if (Failed.IsEmpty())
    {
        const TArray<FNiagaraVariableBase>& Spawn = reinterpret_cast<const TArray<FNiagaraVariableBase>&>(System->GetSystemSpawnScript()->GetVMExecutableData().Attributes);
        const TArray<FNiagaraVariableBase>& Update = reinterpret_cast<const TArray<FNiagaraVariableBase>&>(System->GetSystemUpdateScript()->GetVMExecutableData().Attributes);
        TArray<FString> Only;
        for (const FNiagaraVariableBase& V : Spawn) if (!Update.Contains(V)) Only.Add(TEXT("spawn ") + V.GetName().ToString());
        for (const FNiagaraVariableBase& V : Update) if (!Spawn.Contains(V)) Only.Add(TEXT("update ") + V.GetName().ToString());
        for (int32 i = 0; i < FMath::Min(Spawn.Num(), Update.Num()) && Only.Num() < 6; i++)
            if (Spawn[i] != Update[i]) Only.Add(FString::Printf(TEXT("#%d %s / %s"), i, *Spawn[i].GetName().ToString(), *Update[i].GetName().ToString()));
        for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
            if (const FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData())
                if (!Data->IsReadyToRun()) Only.Add(Handle.GetName().ToString() + TEXT(" not ready"));
        if (Spawn.Num() != Update.Num() || !Only.IsEmpty() || System->GetEmitterHandles().Num() != System->GetEmitterCompiledData().Num() || System->HasOutstandingCompilationRequests(true))
            return FString::Printf(TEXT("compiled, but not ready to run (%d attributes at spawn, %d at update; %d emitters, %d compiled; pending %d %d %d; differing: %s)"), Spawn.Num(), Update.Num(),
            System->GetEmitterHandles().Num(), System->GetEmitterCompiledData().Num(), System->HasOutstandingCompilationRequests(true), System->GetSystemSpawnScript()->IsScriptCompilationPending(false),
            System->GetSystemUpdateScript()->IsScriptCompilationPending(false), *FString::Join(Only, TEXT(", ")));
    }
    return Failed.IsEmpty() ? FString() : TEXT("failed to compile: ") + FString::Join(Failed, TEXT(", "));
}
