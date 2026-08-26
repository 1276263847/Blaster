#include "Blaster/AbilitySystem/Abilities/BlasterGameplayAbility.h"
#include "Blaster/AbilitySystem/BlasterAbilitySystemComponent.h"
#include "Blaster/Character/BlasterCharacter.h"
#include "Blaster/PlayerController/BlasterPlayerController.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BlasterGameplayAbility)

UBlasterGameplayAbility::UBlasterGameplayAbility(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// 默认配置:不复制(通过 ASC 同步)、每 Actor 实例化一次、本地预测
	ReplicationPolicy = EGameplayAbilityReplicationPolicy::ReplicateNo;
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ClientOrServer;

	ActivationPolicy = EBlasterAbilityActivationPolicy::OnInputTriggered;
	ActivationGroup = EBlasterAbilityActivationGroup::Independent;
}

UBlasterAbilitySystemComponent* UBlasterGameplayAbility::GetBlasterAbilitySystemComponentFromActorInfo() const
{
	return (CurrentActorInfo ? Cast<UBlasterAbilitySystemComponent>(CurrentActorInfo->AbilitySystemComponent.Get()) : nullptr);
}

ABlasterCharacter* UBlasterGameplayAbility::GetBlasterCharacterFromActorInfo() const
{
	return (CurrentActorInfo ? Cast<ABlasterCharacter>(CurrentActorInfo->AvatarActor.Get()) : nullptr);
}

ABlasterPlayerController* UBlasterGameplayAbility::GetBlasterPlayerControllerFromActorInfo() const
{
	return (CurrentActorInfo ? Cast<ABlasterPlayerController>(CurrentActorInfo->PlayerController.Get()) : nullptr);
}

void UBlasterGameplayAbility::OnPawnAvatarSet()
{
	// 蓝图可覆写此函数,用于在新 Avatar 绑定时初始化
}

bool UBlasterGameplayAbility::CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		return false;
	}

	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags))
	{
		return false;
	}

	// 检查 ActivationGroup 是否被阻止
	UBlasterAbilitySystemComponent* BlasterASC = Cast<UBlasterAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get());
	if (BlasterASC && BlasterASC->IsActivationGroupBlocked(ActivationGroup))
	{
		if (OptionalRelevantTags)
		{
			OptionalRelevantTags->AddTag(FBlasterGameplayTags::Get().Ability_ActivateFail_ActivationGroup);
		}
		return false;
	}

	return true;
}

void UBlasterGameplayAbility::OnGiveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	Super::OnGiveAbility(ActorInfo, Spec);

	TryActivateAbilityOnSpawn(ActorInfo, Spec);
}

void UBlasterGameplayAbility::OnRemoveAbility(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec)
{
	Super::OnRemoveAbility(ActorInfo, Spec);
}

void UBlasterGameplayAbility::TryActivateAbilityOnSpawn(const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilitySpec& Spec) const
{
	if (ActorInfo && !Spec.IsActive() && (ActivationPolicy == EBlasterAbilityActivationPolicy::OnSpawn))
	{
		UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
		const AActor* AvatarActor = ActorInfo->AvatarActor.Get();

		if (ASC && AvatarActor && !AvatarActor->GetTearOff() && (AvatarActor->GetLifeSpan() <= 0.0f))
		{
			const bool bIsLocalExecution = (NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::LocalPredicted) || (NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::LocalOnly);
			const bool bIsServerExecution = (NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::ServerOnly) || (NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::ServerInitiated);

			const bool bClientShouldActivate = ActorInfo->IsLocallyControlled() && bIsLocalExecution;
			const bool bServerShouldActivate = ActorInfo->IsNetAuthority() && bIsServerExecution;

			if (bClientShouldActivate || bServerShouldActivate)
			{
				ASC->TryActivateAbility(Spec.Handle);
			}
		}
	}
}
