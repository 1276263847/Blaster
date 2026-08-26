// Fill out your copyright notice in the Description page of Project Settings.

#include "Blaster/PlayerState/BlasterPlayerState.h"
#include "Blaster/Character/BlasterCharacter.h"
#include "Blaster/PlayerController/BlasterPlayerController.h"
#include "Blaster/AbilitySystem/BlasterAbilitySystemComponent.h"
#include "Blaster/AbilitySystem/Attributes/BlasterHealthSet.h"
#include "Blaster/AbilitySystem/Attributes/BlasterCombatSet.h"
#include "Net/UnrealNetwork.h"

ABlasterPlayerState::ABlasterPlayerState()
{
	// 创建 ASC(在 PlayerState 上,而非 Character 上)
	AbilitySystemComponent = CreateDefaultSubobject<UBlasterAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	// 创建 AttributeSet
	HealthSet = CreateDefaultSubobject<UBlasterHealthSet>(TEXT("HealthSet"));
	CombatSet = CreateDefaultSubobject<UBlasterCombatSet>(TEXT("CombatSet"));
}

UAbilitySystemComponent* ABlasterPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void ABlasterPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ABlasterPlayerState, Defeats);
}

void ABlasterPlayerState::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (AbilitySystemComponent)
	{
		// 1. 初始化 ASC:OwnerActor=this(PlayerState), AvatarActor=GetPawn(Character)
		AbilitySystemComponent->InitAbilityActorInfo(this, GetPawn());

		// 2. 授予默认 Ability
		GrantDefaultAbilities();

		// 3. 应用默认效果(如出生 buff)
		ApplyDefaultEffects();
	}
}

void ABlasterPlayerState::OnRep_Score()
{
	Super::OnRep_Score();

	Character = Character ? Character : Cast<ABlasterCharacter>(GetPawn());
	if (Character)
	{
		Controller = Controller ? Controller : Cast<ABlasterPlayerController>(Character->GetController());
		if (Controller)
		{
			Controller->SetHUDScore(GetScore());
		}
	}
}

void ABlasterPlayerState::OnRep_Defeats()
{
	Character = Character ? Character : Cast<ABlasterCharacter>(GetPawn());
	if (Character)
	{
		Controller = Controller ? Controller : Cast<ABlasterPlayerController>(Character->GetController());
		if (Controller)
		{
			Controller->SetHUDDefeats(Defeats);
		}
	}
}

void ABlasterPlayerState::AddToScore(float ScoreAmount)
{
	SetScore(GetScore() + ScoreAmount);
	Character = Character ? Character : Cast<ABlasterCharacter>(GetPawn());
	if (Character)
	{
		Controller = Controller ? Controller : Cast<ABlasterPlayerController>(Character->GetController());
		if (Controller)
		{
			Controller->SetHUDScore(GetScore());
		}
	}
}

void ABlasterPlayerState::AddToDefeats(int32 DefeatAmount)
{
	Defeats += DefeatAmount;
	Character = Character ? Character : Cast<ABlasterCharacter>(GetPawn());
	if (Character)
	{
		Controller = Controller ? Controller : Cast<ABlasterPlayerController>(Character->GetController());
		if (Controller)
		{
			Controller->SetHUDDefeats(Defeats);
		}
	}
}

void ABlasterPlayerState::GrantDefaultAbilities()
{
	if (!AbilitySystemComponent || !GetWorld() || !GetWorld()->GetAuthGameMode())
	{
		// 客户端不授予,只在服务器执行 GiveAbility
		return;
	}

	// 避免重复授予(重生时 PlayerState 不销毁,PostInit 不会再调)
	static TArray<TSubclassOf<UGameplayAbility>> AlreadyGranted;
	if (AlreadyGranted.Num() > 0) return;

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : DefaultAbilities)
	{
		if (AbilityClass)
		{
			// InputID 暂时用 0,后续可以映射到 InputTag
			FGameplayAbilitySpec Spec(AbilityClass, 1, 0, this);
			AbilitySystemComponent->GiveAbility(Spec);
			AlreadyGranted.Add(AbilityClass);
		}
	}
}

void ABlasterPlayerState::ApplyDefaultEffects()
{
	if (!AbilitySystemComponent || !GetWorld() || !GetWorld()->GetAuthGameMode())
	{
		return;
	}

	// 避免重复应用
	static bool bEffectsApplied = false;
	if (bEffectsApplied) return;

	for (const TSubclassOf<UGameplayEffect>& EffectClass : DefaultEffects)
	{
		if (EffectClass)
		{
			FGameplayEffectContextHandle ContextHandle = AbilitySystemComponent->MakeEffectContext();
			FGameplayEffectSpecHandle SpecHandle = AbilitySystemComponent->MakeOutgoingSpec(EffectClass, 1.0f, ContextHandle);
			if (SpecHandle.IsValid())
			{
				AbilitySystemComponent->ApplyGameplayEffectSpecToSelf(*SpecHandle.Data.Get());
			}
		}
	}

	bEffectsApplied = true;
}
