// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "BlasterPlayerState.generated.h"

class UBlasterAbilitySystemComponent;
class UBlasterHealthSet;
class UBlasterCombatSet;
class UGameplayAbility;
class UGameplayEffect;

/**
 * PlayerState 挂载 ASC,确保角色死亡重生时 Ability/属性不丢失
 */
UCLASS()
class BLASTER_API ABlasterPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ABlasterPlayerState();

	//~IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	//~End of IAbilitySystemInterface

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnRep_Score() override;
	virtual void PostInitializeComponents() override;

	UFUNCTION()
	virtual void OnRep_Defeats();

	void AddToScore(float ScoreAmount);
	void AddToDefeats(int32 DefeatAmount);

	// 获取 ASC 和 AttributeSet
	UFUNCTION(BlueprintCallable, Category = "Blaster|AbilitySystem")
	UBlasterAbilitySystemComponent* GetBlasterAbilitySystemComponent() const { return AbilitySystemComponent; }

	UFUNCTION(BlueprintCallable, Category = "Blaster|AbilitySystem")
	UBlasterHealthSet* GetHealthSet() const { return HealthSet; }

	UFUNCTION(BlueprintCallable, Category = "Blaster|AbilitySystem")
	UBlasterCombatSet* GetCombatSet() const { return CombatSet; }

protected:
	// GAS 核心组件(挂在 PlayerState 上,跨重生存活)
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Blaster|AbilitySystem")
	UBlasterAbilitySystemComponent* AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Blaster|AbilitySystem")
	UBlasterHealthSet* HealthSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Blaster|AbilitySystem")
	UBlasterCombatSet* CombatSet;

	// 默认授予的 Ability(在蓝图中配置具体的 BP_GA_xxx)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Blaster|AbilitySystem")
	TArray<TSubclassOf<UGameplayAbility>> DefaultAbilities;

	// 默认起始效果(出生时应用,如被动 buff)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Blaster|AbilitySystem")
	TArray<TSubclassOf<UGameplayEffect>> DefaultEffects;

private:
	// 授予默认 Ability
	void GrantDefaultAbilities();

	// 应用默认效果
	void ApplyDefaultEffects();

private:
	UPROPERTY()
	class ABlasterCharacter* Character;

	UPROPERTY()
	class ABlasterPlayerController* Controller;

	UPROPERTY(ReplicatedUsing = OnRep_Defeats)
	int32 Defeats = 0;
};
