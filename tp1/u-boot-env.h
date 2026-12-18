/*
 * Extrait de include/configs/socfpga_common.h (U-Boot v2021.07)
 * Permet de fixer l'adresse MAC (ethaddr) et la compatibilité reset Cyclone V.
 */
#define CONFIG_EXTRA_ENV_SETTINGS \
	"fdtfile=" CONFIG_DEFAULT_FDT_FILE "\0" \
	"bootm_size=0xa000000\0" \
	"kernel_addr_r="__stringify(CONFIG_SYS_LOAD_ADDR)"\0" \
	"fdt_addr_r=0x02000000\0" \
	"scriptaddr=0x02100000\0" \
	"pxefile_addr_r=0x02200000\0" \
	"ramdisk_addr_r=0x02300000\0" \
	"socfpga_legacy_reset_compat=1\0" \
	"ethaddr=22:d6:5c:3d:93:4b\0" \
	BOOTENV
