#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ERWeaponCatalog.generated.h"

UENUM(BlueprintType)
enum class EERWeaponKind : uint8
{
	Rifle,
	Pistol,
	LongGun
};

/** 只选择弹丸和枪口的外观。所有样式使用相同的发射时序和惯性。 */
UENUM(BlueprintType)
enum class EERProjectileStyle : uint8
{
	Standard,
	Crescent
};

/** 武器元信息行 (对应 Content/Weapons/Data/DT_Weapons.csv) */
USTRUCT(BlueprintType)
struct EBBINGRAINBOW_API FERWeaponRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FString DisplayName;

	/** 出产地 / 来源 (如 赤砾星) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FString Origin;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	EERWeaponKind Kind = EERWeaponKind::Rifle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FString ShortDesc;

	/** 全部部件网格路径, 分号分隔, 第一项为主体 Body, 其余为活动/签名件 (静止姿态拼装) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	FString MeshPaths;

	/** 表现变换: 部件网格相对武器枢轴 (HandGrip_R 挂点) 的位置 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float VisualLocX = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float VisualLocY = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float VisualLocZ = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float VisualRotPitch = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float VisualRotYaw = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float VisualRotRoll = 0.f;

	/** 枪口位置 (主体网格局部空间, 与网格同文件导出的锚点) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float MuzzleX = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float MuzzleY = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float MuzzleZ = 0.f;

	/** 每颗弹丸伤害 (藏品棱镜的 +9 总加值由持枪 Actor 按弹丸数均分) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float Damage = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	int32 PelletCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float RefireRate = 0.115f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	int32 MagazineSize = 30;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float ReloadDuration = 1.65f;

	/** 弹束半锥角 (度), 0 为精确直射 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float SpreadDeg = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	bool bFullAuto = true;

	/** 相对枪口的速度（cm/s），不含角色和天体的速度。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float ProjectileSpeed = 6800.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	EERProjectileStyle ProjectileStyle = EERProjectileStyle::Standard;

	/** 每发视角俯仰后坐 (控制器俯仰输入增量) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	float ViewKickPitch = -0.22f;

	/** 新局默认是否解锁 (当前基础版全部为 true) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	bool bDefaultUnlocked = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	int32 SortOrder = 0;

	FVector GetVisualLocation() const { return FVector(VisualLocX, VisualLocY, VisualLocZ); }
	FRotator GetVisualRotation() const { return FRotator(VisualRotPitch, VisualRotYaw, VisualRotRoll); }
	FVector GetMuzzleLocal() const { return FVector(MuzzleX, MuzzleY, MuzzleZ); }
	float GetTotalDamage() const { return Damage * float(FMath::Max(1, PelletCount)); }

	TArray<FString> GetMeshPathList() const
	{
		TArray<FString> Paths;
		if (MeshPaths.IsEmpty())
		{
			return Paths;
		}
		TArray<FString> Parts;
		MeshPaths.ParseIntoArray(Parts, TEXT(";"), true);
		for (const FString& Part : Parts)
		{
			const FString Trimmed = Part.TrimStartAndEnd();
			if (!Trimmed.IsEmpty())
			{
				Paths.Add(Trimmed);
			}
		}
		return Paths;
	}
};

namespace ER::Campaign
{
	/**
	 * 跨关公共武器注册表（位于 Campaign/ 底座，消除对 Sanctum/ 目录的反向依赖）。
	 * 非 Shipping 下优先热读 Content/Weapons/Data/DT_Weapons.csv，
	 * 其次读取已烹饪的 /Game/Weapons/Data/DT_Weapons DataTable，
	 * 并保留 C++ 内置默认表作零空指针兜底（与遗物目录同款三级加载）。
	 * 解锁/装备运行时状态由 UERWeaponSubsystem 持有，不在此表。
	 */
	class EBBINGRAINBOW_API FERWeaponCatalog
	{
	public:
		static const FERWeaponCatalog& Get();
		static void Reload();
		static FSimpleMulticastDelegate OnCatalogReloaded;

		const FERWeaponRow* FindWeapon(FName WeaponId) const;
		const TArray<FERWeaponRow>& GetWeapons() const { return Weapons; }
		const TArray<FName>& GetWeaponIds() const { return WeaponIds; }
		int32 GetWeaponCount() const { return Weapons.Num(); }

		bool Validate(FString& OutError) const;
		const FString& GetSource() const { return WeaponSource; }

	private:
		FERWeaponCatalog();
		static FERWeaponCatalog& Mutable();
		void Load();
		void InitDefaults();

		TArray<FName> WeaponIds;
		TArray<FERWeaponRow> Weapons;
		TMap<FName, int32> WeaponIndexById;
		FString WeaponSource;
	};
}
