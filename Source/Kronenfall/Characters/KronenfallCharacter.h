#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "GameplayTagContainer.h"
#include "Combat/KronenfallCombatTypes.h"
#include "KronenfallCharacter.generated.h"

class UAbilitySystemComponent;
class UKronenfallAttributeSet;
class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UInputComponent;
class UInputAction;
class UInputMappingContext;
class UAnimSequence;
class AKronenfallWorldData;
struct FInputActionValue;
struct FOnAttributeChangeData;

/**
 * Player and AI knight. Server-authoritative melee combat runs through GAS:
 * - GAS abilities: LightAttack (3-step combo), HeavyAttack, Kick, Block (hold, parry window), Dodge.
 * - AttributeSet: Health, MaxHealth, Stamina, MaxStamina.
 * - State tags (loose tags on the ASC) gate abilities and hit resolution.
 * - Replicated snapshots drive HUD, movement speed and the knight clips (action cues, guard idle) on clients.
 */
UCLASS()
class AKronenfallCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	AKronenfallCharacter();

	//~ AActor / APawn
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	//~ Components
	UKronenfallAttributeSet* GetKronenfallAttributes() const { return Attributes; }
	USpringArmComponent* GetCameraBoom() const { return CameraBoom; }
	UCameraComponent* GetFollowCamera() const { return FollowCamera; }

	//~ Server combat API
	bool ActivateCombatAbilityOnServer(FGameplayTag AbilityTag);
	void SetBlockingOnServer(bool bWantsBlocking);
	void CancelBlockOnServer();
	void CancelAttackAbilities();
	void CancelAllCombatAbilities();
	bool SpendStamina(float Amount);
	void RestoreStamina(float Amount);
	bool HasEnoughStamina(float Amount) const;
	uint8 GetNextLightComboStep();
	void AddStateTag(FGameplayTag Tag);
	void RemoveStateTag(FGameplayTag Tag);
	bool HasStateTag(FGameplayTag Tag) const;
	EKronenfallHitResult ReceiveCharacterHit(AKronenfallCharacter* Attacker, float RawDamage, float BlockStaminaCost, const FVector& HitLocation, const FVector& Impulse, bool bHeavy);
	void SetStaggered(float Duration);
	void PlayCombatAction(EKronenfallCombatAction Action, uint8 Step);
	void ResetForTest();
	void SetDisplayName(const FString& InName) { DisplayName = InName; }
	FString GetDisplayName() const { return DisplayName; }
	bool IsBotControlled() const { return bBotControlled; }
	void ShowOwnerMessage(const FString& Message, const FLinearColor& Color, float Duration = 1.2f) const;

	//~ State and vitals (replicated snapshots, safe to read on server and clients)
	float GetHealth() const;
	float GetMaxHealth() const;
	float GetStamina() const;
	float GetMaxStamina() const;
	float GetReplicatedHealth() const { return ReplicatedHealth; }
	float GetReplicatedMaxHealth() const { return ReplicatedMaxHealth; }
	float GetReplicatedStamina() const { return ReplicatedStamina; }
	float GetHealthFraction() const;
	float GetStaminaFraction() const;
	bool IsDead() const;
	bool IsBlocking() const;
	bool IsInParryWindow() const;
	bool IsDodging() const;
	bool IsAttackingState() const;
	bool IsInComboWindow() const;
	bool IsStaggered() const;
	bool IsSwimming() const { return bSwimming; }
	bool IsCrawling() const;

	/** Short procedural camera shake (pitch/roll offsets on the camera boom). */
	void AddCameraKick(float PitchDeg, float RollDeg);

protected:
	//~ Components
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FollowCamera;

	// Longsword of the Dark Fantasy Knight pack: skinned mesh on the same skeleton, copies the body pose.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USkeletalMeshComponent> SwordMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> GuardShield;

	// Kite shield from Poly Haven is split into three static meshes that share one pivot.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> ShieldTrim;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> ShieldClamps;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAbilitySystemComponent> AbilitySystem;

	UPROPERTY()
	TObjectPtr<UKronenfallAttributeSet> Attributes;

	// Clips of the Dark Fantasy Knight pack (played by a single node animation instance).
	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightIdle;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightWalk;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightRun;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightGuard;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightBlock;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightParry;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightDodge;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightHitLight;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightHitHeavy;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightKick;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightHeavyAttack;

	// Self-authored clips (baked with ozz-animation, A_KF_*). Replace the pack clips when present.
	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightSwim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightClimb;

	UPROPERTY()
	TObjectPtr<UAnimSequence> KnightCrawl;

	bool bCustomClips = false;

	// Light attack combo, one clip per step (slash, thrust, spin slash).
	UPROPERTY()
	TArray<TObjectPtr<UAnimSequence>> KnightCombo;

	//~ Replicated combat snapshot
	UPROPERTY(Replicated)
	FString DisplayName;

	UPROPERTY(ReplicatedUsing = OnRep_CombatVitals)
	float ReplicatedHealth = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_CombatVitals)
	float ReplicatedMaxHealth = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_CombatVitals)
	float ReplicatedStamina = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_CombatFlags)
	uint8 ReplicatedFlags = 0;

	UPROPERTY(ReplicatedUsing = OnRep_CombatAction)
	FKronenfallCombatActionState CombatAction;

	//~ Runtime input (created in code; no input assets required)
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> RuntimeMappingContext;

	// Subsystem the runtime mapping context was added to; used to remove it on EndPlay.
	TWeakObjectPtr<class UEnhancedInputLocalPlayerSubsystem> AppliedInputSubsystem;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveForwardAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> MoveRightAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookYawAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LookPitchAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> LightAttackAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> HeavyAttackAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> KickAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> BlockAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> DodgeAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> CrawlAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> SprintAction;

	//~ Input handlers
	void CreateRuntimeInput();
	void Input_MoveForward(const FInputActionValue& Value);
	void Input_MoveRight(const FInputActionValue& Value);
	void Input_LookYaw(const FInputActionValue& Value);
	void Input_LookPitch(const FInputActionValue& Value);
	void Input_LightAttack();
	void Input_HeavyAttack();
	void Input_Kick();
	void Input_BlockStart();
	void Input_BlockEnd();
	void Input_Dodge();
	void Input_Jump();
	void Input_Crawl();
	void Input_SprintStart();
	void Input_SprintEnd();
	void DoMove(float Right, float Forward);

	//~ Swimming (deep water, see AKronenfallWorldData), footprints and camera kick.
	void UpdateSwimming(float DeltaSeconds);
	void UpdateFootprints(float DeltaSeconds);
	void UpdateCameraKick(float DeltaSeconds);

	UFUNCTION()
	void OnRep_bSwimming();

	//~ Climbing: jump at a wall or rock ledge and the character pulls itself up.
	// The check and the pull-up run on the server; clients request a climb with their look yaw.
	bool TryStartClimb(float LookYaw);
	void UpdateClimb(float DeltaSeconds);
	float GetClimbYaw() const;

	UFUNCTION(Server, Reliable)
	void ServerRequestClimb(float LookYaw);

	UFUNCTION()
	void OnRep_bClimbing();

	UFUNCTION(Server, Reliable)
	void ServerRequestAbility(EKronenfallAbilityInput Ability);

	UFUNCTION(Server, Reliable)
	void ServerSetBlocking(bool bWantsBlocking);

	UFUNCTION(Server, Reliable)
	void ServerSetSprinting(bool bWantsSprint);

	UFUNCTION()
	void OnRep_bSprinting();

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnDeath(const FVector& Impulse);

	UFUNCTION()
	void OnRep_CombatVitals();

	UFUNCTION()
	void OnRep_CombatFlags();

	UFUNCTION()
	void OnRep_CombatAction();

	//~ Internal combat helpers (server)
	void InitializeAbilitySystem();
	void OnHealthAttributeChanged(const FOnAttributeChangeData& Data);
	void OnMaxHealthAttributeChanged(const FOnAttributeChangeData& Data);
	void OnStaminaAttributeChanged(const FOnAttributeChangeData& Data);
	void RefreshReplicatedFlags();
	void RefreshVisualState();
	void UpdateMovementSpeedFromFlags();
	void PlayCombatActionVisual();
	void SetupKnightVisuals();
	void AttachKnightEquipment();
	void UpdateKnightVisual(float DeltaSeconds);
	void PlayKnightClip(UAnimSequence* Clip, float StartTime, float Rate, float Duration);
	void ApplyHealthDamage(float RawDamage, const FVector& HitLocation, const FVector& Impulse, AKronenfallCharacter* Attacker);
	void Die(const FVector& Impulse);
	void ClearStaggered();

	//~ Server state
	bool bAbilitySystemInitialized = false;
	bool bAbilitiesGranted = false;
	bool bBotControlled = false;
	FVector PendingDeathImpulse = FVector::ZeroVector;
	FTimerHandle StaggerTimerHandle;
	uint8 LastLightComboStep = 0;
	float LastLightAttackTime = -100.f;
	float ComboResetTime = 1.2f;
	float LastStaminaSpendTime = -100.f;
	float KnightActionEndTime = 0.f;
	uint8 KnightAnimState = 0;
	float StaminaRegenDelay = 0.85f;
	float StaminaRegenRate = 16.f;
	float StaminaRegenAccumulator = 0.f;
	// Matches the engine Third Person template: legacy input scales are enabled by default
	// (InputYawScale = 2.5, InputPitchScale = -2.5), so raw mouse Y already produces natural pitch.
	float LookSensitivity = 1.0f;
	float PitchSign = 1.0f;
	int32 LastPlayedCombatActionSequence = 0;

	//~ Climb state (server). bClimbing replicates so clients stop their local movement.
	UPROPERTY(ReplicatedUsing = OnRep_bClimbing)
	bool bClimbing = false;
	float ClimbElapsed = 0.f;
	float ClimbDuration = 0.6f;
	FVector ClimbStart = FVector::ZeroVector;
	FVector ClimbEnd = FVector::ZeroVector;

	//~ Sprint (hold Ctrl): replicated so client prediction and server simulation use the same top speed.
	UPROPERTY(ReplicatedUsing = OnRep_bSprinting)
	bool bSprinting = false;
	bool bSprintHeld = false;

	//~ Swim, footprint and camera state.
	UPROPERTY(ReplicatedUsing = OnRep_bSwimming)
	bool bSwimming = false;
	float StepAccumulator = 0.f;
	bool bNextStepLeft = true;
	float SwimSplashTimer = 0.f;
	float CameraKickTime = 0.f;

	// Diagnostic -KFAutoWalk: remaining walk time and log timer (see BeginPlay/Tick).
	float AutoWalkRemaining = 0.f;
	float AutoWalkLogTimer = 0.f;
	float CameraKickPitch = 0.f;
	float CameraKickRoll = 0.f;
	float CameraKickPitchBase = 0.f;
	float CameraKickRollBase = 0.f;
	bool bCameraKickWasActive = false;
	TWeakObjectPtr<AKronenfallWorldData> WorldData;
};
