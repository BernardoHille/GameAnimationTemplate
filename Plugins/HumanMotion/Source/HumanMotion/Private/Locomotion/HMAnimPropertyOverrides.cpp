// Copyright (c) 2026 BernardoHille. Todos os direitos reservados.

#include "Locomotion/HMAnimPropertyOverrides.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "HumanMotionLog.h"
#include "Misc/OutputDeviceNull.h"
#include "UObject/UnrealType.h"

namespace HumanMotion::AnimPropertyOverridesPrivate
{
	/** Onde procurar a propriedade: a própria instância ou um de seus nós. */
	struct FScope
	{
		const UStruct* Struct = nullptr;
		void* Memory = nullptr;
	};

	/** Uma propriedade encontrada e o endereço do seu valor. */
	struct FTarget
	{
		const FProperty* Property = nullptr;
		void* Value = nullptr;
	};

	using FScopeArray = TArray<FScope, TInlineAllocator<4>>;

	/** Os nós vivem dentro da instância, como propriedades dela. A lista da classe já traz os das classes-pai. */
	FScopeArray FindScopes(const UAnimInstance& Instance, FName NodeStruct)
	{
		FScopeArray Scopes;
		// O const é da assinatura de leitura; quem escreve passa uma instância mutável.
		UAnimInstance* Mutable = const_cast<UAnimInstance*>(&Instance);
		if (NodeStruct.IsNone())
		{
			Scopes.Add({ Instance.GetClass(), Mutable });
			return Scopes;
		}
		const IAnimClassInterface* AnimClass = IAnimClassInterface::GetFromClass(Instance.GetClass());
		if (!AnimClass)
		{
			return Scopes;
		}
		for (const FStructProperty* Node : AnimClass->GetAnimNodeProperties())
		{
			if (Node && Node->Struct && Node->Struct->GetFName() == NodeStruct)
			{
				Scopes.Add({ Node->Struct, Node->ContainerPtrToValuePtr<void>(Mutable) });
			}
		}
		return Scopes;
	}

	const FProperty* FindByName(const UStruct& Struct, const FString& Name)
	{
		if (const FProperty* Exact = FindFProperty<FProperty>(&Struct, FName(*Name)))
		{
			return Exact;
		}
		// Os campos de um struct de Blueprint têm um GUID no nome interno; quem escreve o perfil só conhece o nome autorado.
		for (TFieldIterator<FProperty> It(&Struct); It; ++It)
		{
			if (It->GetAuthoredName().Equals(Name, ESearchCase::IgnoreCase))
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** Desce pelos structs do caminho. Property fica nulo se algum trecho não existir. */
	FTarget Resolve(const FScope& Scope, const FString& Path)
	{
		TArray<FString> Names;
		Path.ParseIntoArray(Names, TEXT("."));

		const UStruct* Struct = Scope.Struct;
		void* Memory = Scope.Memory;
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			const FProperty* Property = FindByName(*Struct, Names[Index].TrimStartAndEnd());
			if (!Property)
			{
				return FTarget();
			}
#if WITH_METADATA
			// Um campo dobrado é lido das constantes da classe: escrever na instância pareceria funcionar e não mudaria nada.
			if (Property->HasMetaData(TEXT("FoldProperty")))
			{
				return FTarget();
			}
#endif
			Memory = Property->ContainerPtrToValuePtr<void>(Memory);
			if (Index == Names.Num() - 1)
			{
				return { Property, Memory };
			}
			const FStructProperty* Nested = CastField<FStructProperty>(Property);
			if (!Nested || !Nested->Struct)
			{
				return FTarget();
			}
			Struct = Nested->Struct;
		}
		return FTarget();
	}

	FString Export(const FTarget& Target, UAnimInstance* Owner)
	{
		FString Text;
		Target.Property->ExportTextItem_Direct(Text, Target.Value, nullptr, Owner, PPF_None);
		return Text;
	}

	/** Importa para uma cópia: um texto ruim não pode deixar o valor pela metade. */
	bool Import(const FTarget& Target, const FString& Text, UAnimInstance* Owner)
	{
		void* Scratch = Target.Property->AllocateAndInitializeValue();
		Target.Property->CopyCompleteValue(Scratch, Target.Value);

		FOutputDeviceNull Silent;
		const TCHAR* End = Target.Property->ImportText_Direct(*Text, Scratch, Owner, PPF_None, &Silent);
		while (End && FChar::IsWhitespace(*End))
		{
			++End;
		}
		// Números aceitam qualquer texto e viram zero: só vale se o texto inteiro foi lido.
		const bool bValid = End && *End == TEXT('\0');
		if (bValid)
		{
			Target.Property->CopyCompleteValue(Target.Value, Scratch);
		}
		Target.Property->DestroyAndFreeValue(Scratch);
		return bValid;
	}
}

int32 FHMAnimPropertyOverrides::Apply(UAnimInstance* Instance, TConstArrayView<FHMAnimPropertyOverride> Overrides, TFunctionRef<bool(EHMLocomotionFeature)> IsEnabled)
{
	using namespace HumanMotion::AnimPropertyOverridesPrivate;

	Restore();
	if (!Instance)
	{
		return 0;
	}

	int32 NumFailures = 0;
	for (const FHMAnimPropertyOverride& Override : Overrides)
	{
		if (!IsEnabled(Override.Feature))
		{
			continue;
		}

		const FScopeArray Scopes = FindScopes(*Instance, Override.NodeStruct);
		bool bApplied = !Scopes.IsEmpty() && !Override.Value.IsEmpty();
		for (int32 Index = 0; Index < Scopes.Num() && bApplied; ++Index)
		{
			const FTarget Found = Resolve(Scopes[Index], Override.Property);
			if (!Found.Property)
			{
				bApplied = false;
				break;
			}
			FSavedValue Previous{ Override.NodeStruct, Index, Override.Property, Export(Found, Instance) };
			bApplied = Import(Found, Override.Value, Instance);
			if (bApplied)
			{
				Saved.Add(MoveTemp(Previous));
			}
		}

		if (!bApplied)
		{
			++NumFailures;
			const FString Item = FString::Printf(TEXT("%s: %s.%s = '%s'"), *Instance->GetClass()->GetName(),
				Override.NodeStruct.IsNone() ? TEXT("(instância)") : *Override.NodeStruct.ToString(), *Override.Property, *Override.Value);
			if (!Reported.Contains(Item))
			{
				Reported.Add(Item);
				UE_LOG(LogHumanMotion, Warning, TEXT("Ajuste do perfil ignorado, propriedade ausente ou valor inválido. %s"), *Item);
			}
		}
	}

	if (!Saved.IsEmpty())
	{
		Target = Instance;
	}
	return NumFailures;
}

void FHMAnimPropertyOverrides::Restore()
{
	using namespace HumanMotion::AnimPropertyOverridesPrivate;

	if (UAnimInstance* Instance = Target.Get())
	{
		// De trás para a frente: se dois ajustes tocam a mesma propriedade, o original é o que o primeiro guardou.
		for (int32 Index = Saved.Num() - 1; Index >= 0; --Index)
		{
			const FSavedValue& Value = Saved[Index];
			const FScopeArray Scopes = FindScopes(*Instance, Value.NodeStruct);
			if (Scopes.IsValidIndex(Value.NodeIndex))
			{
				const FTarget Found = Resolve(Scopes[Value.NodeIndex], Value.Property);
				if (Found.Property)
				{
					Import(Found, Value.Value, Instance);
				}
			}
		}
	}
	Saved.Reset();
	Target.Reset();
}

bool FHMAnimPropertyOverrides::WriteText(UAnimInstance& Instance, FName NodeStruct, const FString& Property, const FString& Value, FString* OutPrevious)
{
	using namespace HumanMotion::AnimPropertyOverridesPrivate;

	bool bWritten = false;
	for (const FScope& Scope : FindScopes(Instance, NodeStruct))
	{
		const FTarget Found = Resolve(Scope, Property);
		if (!Found.Property)
		{
			return false;
		}
		const FString Previous = Export(Found, &Instance);
		// O texto é o mesmo e os nós são do mesmo tipo: se não servir, falha já no primeiro, antes de alterar qualquer um.
		if (!Import(Found, Value, &Instance))
		{
			return false;
		}
		if (OutPrevious && !bWritten)
		{
			*OutPrevious = Previous;
		}
		bWritten = true;
	}
	return bWritten;
}

bool FHMAnimPropertyOverrides::ReadText(const UAnimInstance& Instance, FName NodeStruct, const FString& Property, FString& OutValue)
{
	using namespace HumanMotion::AnimPropertyOverridesPrivate;

	const FScopeArray Scopes = FindScopes(Instance, NodeStruct);
	const FTarget Found = Scopes.IsEmpty() ? FTarget() : Resolve(Scopes[0], Property);
	if (!Found.Property)
	{
		return false;
	}
	OutValue = Export(Found, const_cast<UAnimInstance*>(&Instance));
	return true;
}
