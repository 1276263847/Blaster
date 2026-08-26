#include "Blaster/AbilitySystem/BlasterAbilitySystemComponent.h"
#include "Blaster/AbilitySystem/BlasterGameplayTags.h"
#include "AbilitySystemGlobals.h"
#include "NativeGameplayTags.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BlasterAbilitySystemComponent)

// 动态 Tag 用的 GE 类路径(蓝图创建后填写)
UE_DEFINE_GAMEPLAY_TAG(TAG_Gameplay_DynamicTagGE, "GameplayEffect.DynamicTag");

UBlasterAbilitySystemComponent::UBlasterAbilitySystemComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	FMemory::Memzero(ActivationGroupCounts, sizeof(ActivationGroupCounts));
}

void UBlasterAbilitySystemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearAbilityInput();
	Super::EndPlay(EndPlayReason);
}

void UBlasterAbilitySystemComponent::InitAbilityActorInfo(AActor* InOwnerActor, AActor* InAvatarActor)
{
	const bool bHasNewPawnAvatar = Cast<APawn>(InAvatarActor) && (InAvatarActor != ActorInfo->AvatarActor);
	Super::InitAbilityActorInfo(InOwnerActor, InAvatarActor);

	if (bHasNewPawnAvatar)
	{
		// 通知所有 Ability:新的 Avatar 已绑定
		for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
		{
			if (UBlasterGameplayAbility* BlasterAbilityCDO = Cast<UBlasterGameplayAbility>(AbilitySpec.Ability))
			{
				if (AbilitySpec.IsActive())
				{
					// 已激活的 Ability 实例
					TArray<UGameplayAbility*> Instances;
					AbilitySpec.Ability->GetInstances(Instances);
					for (UGameplayAbility* Instance : Instances)
					{
						if (UBlasterGameplayAbility* BlasterAbility = Cast<UBlasterGameplayAbility>(Instance))
						{
							BlasterAbility->OnPawnAvatarSet();
						}
					}
				}
			}
		}

		TryActivateAbilitiesOnSpawn();
	}
}

// === 输入处理 ===

void UBlasterAbilitySystemComponent::AbilityInputTagPressed(const FGameplayTag& InputTag)
{
	if (InputTag.IsValid())
	{
		for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
		{
			if (AbilitySpec.Ability && (AbilitySpec.GetDynamicSpecSourceTags().HasTagExact(InputTag)))
			{
				InputPressedSpecHandles.AddUnique(AbilitySpec.Handle);
				InputHeldSpecHandles.AddUnique(AbilitySpec.Handle);
			}
		}
	}
}

void UBlasterAbilitySystemComponent::AbilityInputTagReleased(const FGameplayTag& InputTag)
{
	if (InputTag.IsValid())
	{
		for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
		{
			if (AbilitySpec.Ability && (AbilitySpec.GetDynamicSpecSourceTags().HasTagExact(InputTag)))
			{
				InputReleasedSpecHandles.AddUnique(AbilitySpec.Handle);
			}
		}
	}
}

void UBlasterAbilitySystemComponent::ProcessAbilityInput(float DeltaTime, bool bGamePaused)
{
	static TArray<FGameplayAbilitySpecHandle> AbilitiesToActivate;
	AbilitiesToActivate.Reset();

	// 1. WhileInputActive:按住期间每帧尝试激活
	for (const FGameplayAbilitySpecHandle& SpecHandle : InputHeldSpecHandles)
	{
		if (const FGameplayAbilitySpec* AbilitySpec = FindAbilitySpecFromHandle(SpecHandle))
		{
			if (AbilitySpec->Ability)
			{
				const UBlasterGameplayAbility* BlasterAbilityCDO = Cast<UBlasterGameplayAbility>(AbilitySpec->Ability);
				if (BlasterAbilityCDO && BlasterAbilityCDO->GetActivationPolicy() == EBlasterAbilityActivationPolicy::WhileInputActive)
				{
					if (!AbilitySpec->IsActive())
					{
						AbilitiesToActivate.AddUnique(AbilitySpec->Handle);
					}
				}
			}
		}
	}

	// 2. OnInputTriggered:按下时激活一次
	for (const FGameplayAbilitySpecHandle& SpecHandle : InputPressedSpecHandles)
	{
		if (FGameplayAbilitySpec* AbilitySpec = FindAbilitySpecFromHandle(SpecHandle))
		{
			if (AbilitySpec->Ability)
			{
				const UBlasterGameplayAbility* BlasterAbilityCDO = Cast<UBlasterGameplayAbility>(AbilitySpec->Ability);

				if (AbilitySpec->IsActive())
				{
					// 已激活:传递 InputPressed 事件(让 Ability 自己处理)
					AbilitySpecInputPressed(*AbilitySpec);
				}
				else if (BlasterAbilityCDO && BlasterAbilityCDO->GetActivationPolicy() == EBlasterAbilityActivationPolicy::OnInputTriggered)
				{
					AbilitiesToActivate.AddUnique(AbilitySpec->Handle);
				}
			}
		}
	}

	// 3. 统一激活
	for (const FGameplayAbilitySpecHandle& AbilitySpecHandle : AbilitiesToActivate)
	{
		TryActivateAbility(AbilitySpecHandle);
	}

	// 4. 处理 Released
	for (const FGameplayAbilitySpecHandle& SpecHandle : InputReleasedSpecHandles)
	{
		if (FGameplayAbilitySpec* AbilitySpec = FindAbilitySpecFromHandle(SpecHandle))
		{
			if (AbilitySpec->IsActive())
			{
				AbilitySpecInputReleased(*AbilitySpec);
			}
		}
	}

	// 5. 清空缓冲
	InputPressedSpecHandles.Reset();
	InputReleasedSpecHandles.Reset();
}

void UBlasterAbilitySystemComponent::ClearAbilityInput()
{
	InputPressedSpecHandles.Reset();
	InputReleasedSpecHandles.Reset();
	InputHeldSpecHandles.Reset();
}

// === ActivationGroup ===

bool UBlasterAbilitySystemComponent::IsActivationGroupBlocked(EBlasterAbilityActivationGroup Group) const
{
	switch (Group)
	{
	case EBlasterAbilityActivationGroup::Independent:
		return false;
	case EBlasterAbilityActivationGroup::Exclusive_Replaceable:
	case EBlasterAbilityActivationGroup::Exclusive_Blocking:
		return (ActivationGroupCounts[(uint8)EBlasterAbilityActivationGroup::Exclusive_Blocking] > 0);
	default:
		return false;
	}
}

void UBlasterAbilitySystemComponent::AddAbilityToActivationGroup(EBlasterAbilityActivationGroup Group, UBlasterGameplayAbility* BlasterAbility)
{
	check(BlasterAbility);
	check(Group != EBlasterAbilityActivationGroup::MAX);

	ActivationGroupCounts[(uint8)Group]++;

	switch (Group)
	{
	case EBlasterAbilityActivationGroup::Exclusive_Replaceable:
	case EBlasterAbilityActivationGroup::Exclusive_Blocking:
		CancelActivationGroupAbilities(EBlasterAbilityActivationGroup::Exclusive_Replaceable, BlasterAbility, false);
		break;
	}

	ensure(ActivationGroupCounts[(uint8)EBlasterAbilityActivationGroup::Exclusive_Blocking] <= 1);
}

void UBlasterAbilitySystemComponent::RemoveAbilityFromActivationGroup(EBlasterAbilityActivationGroup Group, UBlasterGameplayAbility* BlasterAbility)
{
	check(BlasterAbility);
	check(Group != EBlasterAbilityActivationGroup::MAX);

	ActivationGroupCounts[(uint8)Group]--;
}

void UBlasterAbilitySystemComponent::CancelActivationGroupAbilities(EBlasterAbilityActivationGroup Group, UBlasterGameplayAbility* IgnoreAbility, bool bReplicateCancelAbility)
{
	// 收集需要取消的 Ability
	TArray<FGameplayAbilitySpecHandle> AbilitiesToCancel;
	for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
	{
		if (!AbilitySpec.IsActive())
			continue;

		const UBlasterGameplayAbility* BlasterAbilityCDO = Cast<UBlasterGameplayAbility>(AbilitySpec.Ability);
		if (!BlasterAbilityCDO || BlasterAbilityCDO->GetActivationGroup() != Group)
			continue;

		if (IgnoreAbility && AbilitySpec.Handle == IgnoreAbility->GetCurrentAbilitySpecHandle())
			continue;

		TArray<UGameplayAbility*> Instances;
		AbilitySpec.Ability->GetInstances(Instances);
		for (UGameplayAbility* Instance : Instances)
		{
			AbilitiesToCancel.AddUnique(AbilitySpec.Handle);
		}
	}

	// 取消
	for (const FGameplayAbilitySpecHandle& Handle : AbilitiesToCancel)
	{
		CancelAbilityHandle(Handle);
	}
}

// === 动态 Tag ===

void UBlasterAbilitySystemComponent::AddDynamicTagGameplayEffect(const FGameplayTag& Tag)
{
	// 创建一个 Infinite GE,只用于添加 Tag
	const TSubclassOf<UGameplayEffect> DynamicTagGE = UGameplayEffect::StaticClass();

	const FGameplayEffectSpecHandle SpecHandle = MakeOutgoingSpec(DynamicTagGE, 1.0f, MakeEffectContext());
	if (SpecHandle.IsValid())
	{
		FGameplayEffectSpec* Spec = SpecHandle.Data.Get();
		if (Spec)
		{
			Spec->DynamicGrantedTags.AddTag(Tag);
			ApplyGameplayEffectSpecToSelf(*Spec);
		}
	}
}

void UBlasterAbilitySystemComponent::RemoveDynamicTagGameplayEffect(const FGameplayTag& Tag)
{
	const TSubclassOf<UGameplayEffect> DynamicTagGE = UGameplayEffect::StaticClass();

	FGameplayEffectQuery Query;
	Query.DynamicGrantedTags = FGameplayTagContainer(Tag);
	RemoveActiveEffects(Query);
}

// === 内部 ===

void UBlasterAbilitySystemComponent::TryActivateAbilitiesOnSpawn()
{
	for (const FGameplayAbilitySpec& AbilitySpec : ActivatableAbilities.Items)
	{
		if (const UBlasterGameplayAbility* BlasterAbilityCDO = Cast<UBlasterGameplayAbility>(AbilitySpec.Ability))
		{
			if (BlasterAbilityCDO->GetActivationPolicy() == EBlasterAbilityActivationPolicy::OnSpawn)
			{
				if (!AbilitySpec.IsActive())
				{
					TryActivateAbility(AbilitySpec.Handle);
				}
			}
		}
	}
}

void UBlasterAbilitySystemComponent::AbilitySpecInputPressed(FGameplayAbilitySpec& Spec)
{
	Super::AbilitySpecInputPressed(Spec);
}

void UBlasterAbilitySystemComponent::AbilitySpecInputReleased(FGameplayAbilitySpec& Spec)
{
	Super::AbilitySpecInputReleased(Spec);
}

void UBlasterAbilitySystemComponent::NotifyAbilityActivated(const FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability)
{
	Super::NotifyAbilityActivated(Handle, Ability);

	if (UBlasterGameplayAbility* BlasterAbility = Cast<UBlasterGameplayAbility>(Ability))
	{
		AddAbilityToActivationGroup(BlasterAbility->GetActivationGroup(), BlasterAbility);
	}
}

void UBlasterAbilitySystemComponent::NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled)
{
	Super::NotifyAbilityEnded(Handle, Ability, bWasCancelled);

	if (UBlasterGameplayAbility* BlasterAbility = Cast<UBlasterGameplayAbility>(Ability))
	{
		RemoveAbilityFromActivationGroup(BlasterAbility->GetActivationGroup(), BlasterAbility);
	}
}
