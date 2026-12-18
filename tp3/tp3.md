# TP3 : IP Custom

## Configurer le FPGA

[https://github.com/zangman/de10-nano/blob/master/docs/Flash-FPGA-from-HPS-running-Linux.md](https://github.com/zangman/de10-nano/blob/master/docs/Flash-FPGA-from-HPS-running-Linux.md)

1. Créez un dossier `blink`,
2. Ouvrez le logiciel `quartus`,
3. Créez un projet dans le dossier `blink` avec le FPGA `5CSEBA6U23I7`,
4. Créez un nouveau composant. Exemple code vhdl :

```vhdl
library ieee;
use ieee.std_logic_1164.all;

entity blink is
	port (
		i_clk : in std_logic;
		i_key : in std_logic_vector(1 downto 0);
		o_leds : out std_logic_vector(7 downto 0)
	);
end entity blink;

architecture rtl of blink is
	constant counter_max : integer := 10000000;
	signal rst_n : std_logic;
	signal leds : std_logic_vector(7 downto 0) := x"01";
begin
	rst_n <= i_key(0);
	o_leds <= leds;

	process(i_clk, rst_n)
		variable counter : integer range 0 to counter_max := 0;
	begin
		if rst_n = '0' then
			counter := 0;
			leds <= x"01";
		elsif rising_edge(i_clk) then
			if counter = counter_max then
				leds(7 downto 1) <= leds(6 downto 0);
				leds(0) <= leds(7);
				counter := 0;
			else
				counter := counter + 1;
			end if;
		end if;
	end process;

end architecture rtl;
```

> **Note :** Le top module doit avoir le même nom que le nom du projet (ici blink).

5. Ajoutez les lignes suivantes au fichier de contraintes `blink.qsf`

```tcl
set_location_assignment PIN_V11 -to i_clk
set_location_assignment PIN_AH16 -to i_key[1]
set_location_assignment PIN_AH17 -to i_key[0]
set_location_assignment PIN_AA23 -to o_leds[7]
set_location_assignment PIN_Y16 -to o_leds[6]
set_location_assignment PIN_AE26 -to o_leds[5]
set_location_assignment PIN_AF26 -to o_leds[4]
set_location_assignment PIN_V15 -to o_leds[3]
set_location_assignment PIN_V16 -to o_leds[2]
set_location_assignment PIN_AA24 -to o_leds[1]
set_location_assignment PIN_W15 -to o_leds[0]

set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to i_key[0]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to i_key[1]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to i_clk
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to o_leds[7]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to o_leds[6]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to o_leds[5]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to o_leds[4]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to o_leds[3]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to o_leds[2]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to o_leds[1]
set_instance_assignment -name IO_STANDARD "3.3-V LVTTL" -to o_leds[0]
```

6. Compilez le projet comme d'habitude,

7. Convertissez le fichier `.sof` (serial output file) en `.rbf` (raw binary file) : `File` > `Convert Programming Files`

![generate a rbf](figures/generate_rbf.png)

8. Copiez le fichier rbf sur la de10-nano :

```bash
scp blink.rbf root@<ipaddress>:~
```

9. Sur la de10-nano :

```bash
mount /dev/mmcblk0p1 /mnt
cp blink.rbf /mnt/soc_system.rbf
umount /mnt
reboot
```

10. TADA!

## Communication HPS/FPGA

### Activer les bridges FPGA

1. Dans le dossier `linux-socfpga/arch/arm/boot/dts/intel/socfpga/`, sauvegarder le device-tree :

```bash
cp socfpga_cyclone5_de0_nano_soc.dts socfpga_cyclone5_de0_nano_soc_orig.dts
```

2. Ajoutez les lignes suivantes à la fin du fichier `socfpga_cyclone5_de0_nano_soc.dts` :

```dts
&fpga_bridge0 {
  status = "okay";
  bridge-enable = <1>;
};

&fpga_bridge1 {
  status = "okay";
  bridge-enable = <1>;
};

&fpga_bridge2 {
  status = "okay";
  bridge-enable = <1>;
};

&fpga_bridge3 {
  status = "okay";
  bridge-enable = <1>;
};
```

3. Ces lignes viennent modifier les _properties_ des `fpga_bridgeX`. Mais où sont-ils initialement définis ?

4. Dans le dossier `linux-socfpga`, compilez le nouveau device-tree :

```bash
make ARCH=arm dtbs
```

5. Copiez le nouveau `.dtb` sur la de10-nano :

```bash
scp arch/arm/boot/dts/intel/socfpga/socfpga_cyclone5_de0_nano_soc.dtb root@<ipaddress>:~
```

6. Puis sur la carte SD :

```bash
ssh root@<ipaddress>

mount /dev/mmcblk0p1 /mnt

# Backup the current device tree.
cp /mnt/socfpga_cyclone5_de0_nano_soc.dtb /mnt/socfpga_cyclone5_de0_nano_soc_orig.dtb

# Copy the new device tree, it should match the name defined in extlinux.
cp socfpga_cyclone5_de0_nano_soc.dtb /mnt/

# Unmount
umount /mnt

reboot
```

7. Après le _reboot_, vérifiez que les bridges sont bien `enabled` :

```bash
cat /sys/class/fpga_bridge/*/state
```

### Import du Golden Hardware Reference Design

1. Utilisez le lien suivant pour vérifier la révision de votre carte : [[Lien](https://www.terasic.com.tw/cgi-bin/page/archive_download.pl?Language=English&No=1046&FID=5651e4e0b7a3671ffb4494a46a338bf3)]
	* J'ai une rev C, mais vous pourriez avoir une autre version.

2. Téléchargez le CD-ROM correspondant à la révision de votre carte sur la page suivante : [[Lien](https://www.terasic.com.tw/cgi-bin/page/archive.pl?Language=English&CategoryNo=205&No=1046&PartNo=4)]

3. Dans le dossier `emb` :

```bash
mkdir -p cdrom
mv /path/to/DE10-Nano_*_SystemCD.zip cdrom
cd cdrom
unzip *.zip
```

> **Note :** Pensez à changer `/path/to` par le chemin de téléchargement du fichier `.zip`

4. Dans `emb`, copiez le _Golden Hardware Reference Design_ (GHRD) :

```bash
cp -r cdrom/Demonstrations/SoC_FPGA/DE10_NANO_SoC_GHRD .
```

5. Dans `quartus`, ouvrez le projet `.qpf` du dossier `GHRD`. 
	* Pour des captures d'écran (d'une ancienne version), vous pouvez vous référer au [tuto originel](https://github.com/zangman/de10-nano/blob/master/docs/Building-SoC-Design.md).

6. Mettez les IP à jour : `Launch IP Upgrade Tool` puis `Perform Automatic Upgrade`. Ignorez les erreurs (j'en ai pas eu).

7. Lancez `Tools -> Platform Designer`, ouvrez `soc_system.qsys`

8. Supprimez `led_pio` (nous allons créer le notre), sauvegardez.

### Création d'une IP Custom

1. Dans le dossier `emb` : 

```bash
mkdir -p DE10_NANO_SoC_GHRD/ip/custom_leds
touch DE10_NANO_SoC_GHRD/ip/custom_leds/custom_leds.vhd
```

2. Ouvrez le fichier custom_leds.vhd et collez-y le code suivant :

```vhdl
library ieee;
use ieee.std_logic_1164.all;

entity custom_leds is
    port (
        clk              : in  std_logic;                       -- clock.clk
        reset            : in  std_logic;                       -- reset.reset

        -- Memory mapped read/write slave interface
        avs_s0_address   : in  std_logic;                       -- avs_s0.address
        avs_s0_read      : in  std_logic;                       -- avs_s0.read
        avs_s0_write     : in  std_logic;                       -- avs_s0.write
        avs_s0_readdata  : out std_logic_vector(31 downto 0);   -- avs_s0.readdata
        avs_s0_writedata : in  std_logic_vector(31 downto 0);   -- avs_s0.writedata

        -- The LED outputs
        leds             : out std_logic_vector(7 downto 0)
    );
end entity custom_leds;

architecture rtl of custom_leds is
    -- Internal copy of the output, so it can be read (VHDL-93 compatible)
    signal leds_reg : std_logic_vector(7 downto 0);
begin

    leds <= leds_reg;

    -- Read operations performed on the Avalon-MM Slave interface
    process (avs_s0_read, avs_s0_address, leds_reg)
    begin
        if avs_s0_read = '1' then
            case avs_s0_address is
                when '0'    => avs_s0_readdata <= x"000000" & leds_reg;
                when others => avs_s0_readdata <= (others => 'X');
            end case;
        else
            avs_s0_readdata <= (others => 'X');
        end if;
    end process;

    -- Write operations performed on the Avalon-MM Slave interface
    process (clk)
    begin
        if rising_edge(clk) then
            if reset = '1' then
                leds_reg <= (others => '0');
            elsif avs_s0_write = '1' then
                case avs_s0_address is
                    when '0'    => leds_reg <= avs_s0_writedata(7 downto 0);
                    when others => leds_reg <= leds_reg;
                end case;
            end if;
        end if;
    end process;

end architecture rtl;
```

3. Dans `Platform Designer`, créez un nouveau composant : `File > New Component`.
* Name: custom_leds
* Display name: Custom LEDs
* Version: 1.0
* Description: Custom LED Driver
* Created by: you

4. Dans l'onglet `Files`, cliquez sur `Add File...` et ajoutez le fichier `custom_leds.vhd`. Cliquez sur `Analyze Synthesis Files`. 
Vérifiez qu'il n'y ai pas d'erreur.

5. Click on the `Signals & Interfaces` tab at the top. Here is what mine looks like when I open it:

![](figures/quartus_qsys_component3.png)

Rename `avalon_slave` to `leds`, change the `Type` to `Conduit` and set the `Associated Reset` to `reset`:

![](figures/quartus_qsys_component4.png)

Click on the signal `leds [8]` and change the `Signal Type` to `new_signal`. It won't be in the dropdown, you'll need to type it in.

![](figures/quartus_qsys_component5.png)

Next rename `s0` to `avs_s0` and assign the reset:

![](figures/quartus_qsys_component6.png)

Once done, check that there are no errors in the messages panel and click on the button `Finish...`. In the pop-up dialog, click on `Yes, Save` and that completes our custom component.

6. Ajoutez votre IP `Custom LEDs` et connectez le de la manière suivante :

![](figures/quartus_qsys_component8.png)

7. Exportez le port des leds en double-cliquant sur `Double-click to export`,

8. Sauvegardez et générez le HDL. Laissez les paramètres par défaut.

9. De retour dans `quartus`, ouvrez le fichier verilog _top-level_. Commentez la connexion à `led_pio` et ajoutez-y la votre :

```verilog
    //.led_pio_external_connection_export(fpga_led_internal),      //    led_pio_external_connection.export
	.custom_leds_0_leds_new_signal(fpga_led_internal),
```

10. Sauvegardez, compilez, apportez-moi un café.

11. Créez le fichier `.rbf` et copiez-le sur la carte comme précédemment.

12. Rebootez la carte. Si tout s'est bien passé, la LED0 clignote. Repérez dans le fichier verilog où ce clignotement à lieu.

### Test rapide de l'IP custom

1. Dans le dossier `emb/` :

```bash
mkdir -p hps_fpga
cd hps_fpga
```

2. Créez un fichier `blink_leds.c` :

```C
#include <stdio.h>
#include <fcntl.h>
#include <stdlib.h>
#include <unistd.h>
#include <error.h>
#include <stdint.h>
#include <sys/mman.h>

#include "hps_0.h"

// The start address and length of the Lightweight bridge
#define HPS_TO_FPGA_LW_BASE 0xFF200000
#define HPS_TO_FPGA_LW_SPAN 0x0020000

int main(int argc, char ** argv)
{
    void * lw_bridge_map = 0;
    uint32_t * custom_led_map = 0;
    int devmem_fd = 0;
    int result = 0;
    int blink_times = 0;

    // Check to make sure they entered a valid input value
    if(argc != 2)
    {
        printf("Please enter only one argument that specifies the number of times to blink the LEDs\n");
        exit(EXIT_FAILURE);
    }

    // Get the number of times to blink the LEDS from the passed in arguments
    blink_times = atoi(argv[1]);

    // Open up the /dev/mem device (aka, RAM)
    devmem_fd = open("/dev/mem", O_RDWR | O_SYNC);
    if(devmem_fd < 0) {
        perror("devmem open");
        exit(EXIT_FAILURE);
    }

    // mmap() the entire address space of the Lightweight bridge so we can access our custom module
    lw_bridge_map = (uint32_t*)mmap(NULL, HPS_TO_FPGA_LW_SPAN, PROT_READ|PROT_WRITE, MAP_SHARED, devmem_fd, HPS_TO_FPGA_LW_BASE);
    if(lw_bridge_map == MAP_FAILED) {
        perror("devmem mmap");
        close(devmem_fd);
        exit(EXIT_FAILURE);
    }

    // Set the custom_led_map to the correct offset within the RAM (CUSTOM_LEDS_0_BASE is from "hps_0.h")
    custom_led_map = (uint32_t*)(lw_bridge_map + CUSTOM_LEDS_0_BASE);

    // Blink the LED ten times
    printf("Blinking LEDs %d times...\n", blink_times);
    for(int i = 0; i < blink_times; ++i) {
        // Turn all LEDs on
        *custom_led_map = 0xFF;

        // Wait half a second
        usleep(500000);

        // Turn all the LEDS off
        *custom_led_map = 0x00;

        // Wait half a second
        usleep(500000);
    }

    printf("Done!\n");

    // Unmap everything and close the /dev/mem file descriptor
    result = munmap(lw_bridge_map, HPS_TO_FPGA_LW_SPAN);
    if(result < 0) {
        perror("devmem munmap");
        close(devmem_fd);
        exit(EXIT_FAILURE);
    }

    close(devmem_fd);
    exit(EXIT_SUCCESS);
}
```

3. Dans le dossier `DE10_NANO_SoC_GHRD` :

> TODO vérifier que export QUARTUS_ROOTDIR=/opt/intelFPGA/25.1/quartus est présent dans .bashrc/.zshrc

```bash
/opt/intelFPGA/20.1/embedded/embedded_command_shell.sh

sopc-create-header-files soc_system.sopcinfo --single hps_0.h --module hps_0
cp hps_0.h ../hps_fpga

exit
```

4. Dans le dossier `hps_fpga` :

```bash
${CROSS_COMPILE}gcc blink_leds.c -o blink_leds
```

5. Copiez sur la carte et testez.

### Préparer un nouveau device-tree

1. Lors de la génération de l'IP custom_leds, un script `custom_leds_hw.tcl` a été créé dans le dossier `DE10_NANO_SoC_GHRD`. Ajoutez-y les lignes suivantes :

```tcl
# Device tree generation
set_module_assignment embeddedsw.dts.vendor "nca"
set_module_assignment embeddedsw.dts.compatible "nca,custom-leds"
set_module_assignment embeddedsw.dts.group "leds"
```

2. Ouvrez le fichier `soc_system.qsys` dans `Platform Designer`, générez le HDL et fermez.

3. Dans le dossier `DE10_NANO_SoC_GHRD` :

```bash
/opt/intelFPGA/20.1/embedded/embedded_command_shell.sh

sopc2dts --input soc_system.sopcinfo --output soc_system.dts --type dts --board soc_system_board_info.xml --board hps_common_board_info.xml --bridge-removal all --clocks

exit
```

Dans le fichier `soc_system.dts`, vous devriez voir les lignes suivantes :

```dts
custom_leds_0: leds@0x100000000 {
	compatible = "nca,custom_leds-1.0", "nca,custom-leds";
	reg = <0x00000001 0x00000000 0x00000008>;
	clocks = <&clk_0>;
}; //end leds@0x100000000 (custom_leds_0)
```

Les informations ne sont pas compatibles avec le `.dtsi` du noyau, mais c'est une bonne base de départ.

4. Dans le dossier `DE10_NANO_SoC_GHRD` :

```bash
/opt/intelFPGA/20.1/embedded/embedded_command_shell.sh

mkdir qsys_headers 
sopc-create-header-files soc_system.sopcinfo --output-dir qsys_headers

exit

cd qsys_headers 
ls

cat soc_system.h | grep -E -e "#define HPS_0_ARM_A9_0_" | grep -v -E -e "HPS_0_ARM_A9_0_HPS_0_" | grep -E -e "_BASE\s"
cat soc_system.h | grep -E -e "#define HPS_0_ARM_A9_0_" | grep -v -E -e "HPS_0_ARM_A9_0_HPS_0_" | grep -E -e "_SPAN\s"
```

Les deux dernières commandes devraient vous renvoyer quelque chose comme ça :

```C
#define HPS_0_ARM_A9_0_CUSTOM_LEDS_0_BASE 0xff200000
#define HPS_0_ARM_A9_0_SYSID_QSYS_BASE 0xff201000
#define HPS_0_ARM_A9_0_JTAG_UART_BASE 0xff202000
#define HPS_0_ARM_A9_0_DIPSW_PIO_BASE 0xff204000
#define HPS_0_ARM_A9_0_BUTTON_PIO_BASE 0xff205000
#define HPS_0_ARM_A9_0_ILC_BASE 0xff230000
```

et

```C
#define HPS_0_ARM_A9_0_CUSTOM_LEDS_0_SPAN 8
#define HPS_0_ARM_A9_0_SYSID_QSYS_SPAN 8
#define HPS_0_ARM_A9_0_JTAG_UART_SPAN 8
#define HPS_0_ARM_A9_0_DIPSW_PIO_SPAN 16
#define HPS_0_ARM_A9_0_BUTTON_PIO_SPAN 16
#define HPS_0_ARM_A9_0_ILC_SPAN 256
```

Notez ces informations quelque part.

5. Dans le dossier `linux-socfpga`, ouvrez le device-tree de la carte `arch/arm/boot/dts/intel/socfpga/socfpga_cyclone5_de0_nano_soc.dts` (celui où vous avez déjà activé les bridges) et ajoutez-y à la fin les lignes suivantes :

```dts
/ {
	soc {
		custom_leds_0: leds@ff200000 {
			compatible = "nca,custom-leds";
			reg = <0xff200000 0x8>;
		};
	};
};
```

> **Note :** On décrit ici l'IP dans le device-tree de *notre* carte, et non dans `socfpga.dtsi`, qui est partagé par toutes les cartes SoCFPGA : l'IP n'existe que dans notre design FPGA. Le nœud `soc` existe déjà dans `socfpga.dtsi`, les deux déclarations sont fusionnées par le compilateur de device-tree.

> **Note :** Dans le nom du nœud `leds@ff200000`, la partie après le `@` est l'adresse du premier registre, écrite en hexadécimal **sans** préfixe `0x`. Elle doit correspondre à la première valeur de `reg`.

6. Générez les device-tree : 

```bash
make ARCH=arm dtbs
```

7. Copiez le nouveau `.dtb` sur la de10-nano :

```bash
scp arch/arm/boot/dts/intel/socfpga/socfpga_cyclone5_de0_nano_soc.dtb root@<ipaddress>:~
```

Puis sur la carte SD :

```bash
ssh root@<ipaddress>

mount /dev/mmcblk0p1 /mnt

# Backup the current device tree.
cp /mnt/socfpga_cyclone5_de0_nano_soc.dtb /mnt/socfpga_cyclone5_de0_nano_soc_orig.dtb

# Copy the new device tree, it should match the name defined in extlinux.
cp socfpga_cyclone5_de0_nano_soc.dtb /mnt/

# Unmount
umount /mnt

reboot
```

### Écrire un driver

[https://github.com/zangman/de10-nano/blob/master/docs/Write-Linux-Driver.md#write-the-simple-linux-driver](https://github.com/zangman/de10-nano/blob/master/docs/Write-Linux-Driver.md#write-the-simple-linux-driver)

1. Dans le dossier `emb` :

```bash
mkdir -p driver_leds
cd driver_leds
```

2. Créez un fichier `driver_leds.c` :

```C
// SPDX-License-Identifier: GPL-2.0
/*
 * Driver pour l'IP custom_leds (DE10-Nano).
 * Adapté du tutoriel de zangman : https://github.com/zangman/de10-nano
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/mod_devicetable.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("ENSEA");
MODULE_DESCRIPTION("Driver Linux pour l'IP custom_leds de la DE10-Nano");
MODULE_VERSION("0.2");

// Une instance de cette structure est créée pour chaque IP custom_leds du système
struct custom_leds_dev {
    struct miscdevice miscdev;
    void __iomem *regs;
    u8 leds_value;
};

// Récupère la structure custom_leds_dev à partir du fichier ouvert.
//
// Le sous-système misc enregistre automatiquement le miscdevice dans
// file->private_data à l'ouverture du fichier. On utilise ensuite container_of
// pour remonter à la structure qui contient ce miscdevice (la nôtre).
// Plus d'infos sur container_of : http://linuxwell.com/2012/11/10/magical-container_of-macro/
static struct custom_leds_dev *file_to_leds(struct file *file)
{
    return container_of(file->private_data, struct custom_leds_dev, miscdev);
}

// Appelée à chaque read() sur /dev/custom_leds : renvoie la valeur courante, ex. "0xaa\n"
static ssize_t leds_read(struct file *file, char __user *buffer, size_t len, loff_t *offset)
{
    struct custom_leds_dev *dev = file_to_leds(file);
    char str[8];
    int n;

    n = scnprintf(str, sizeof(str), "0x%02x\n", dev->leds_value);

    // Gère len et offset : le 2e read() d'un "cat" renverra 0 (fin de fichier)
    return simple_read_from_buffer(buffer, len, offset, str, n);
}

// Appelée à chaque write() sur /dev/custom_leds : attend une valeur comme "0xAA" ou "170"
static ssize_t leds_write(struct file *file, const char __user *buffer, size_t len, loff_t *offset)
{
    struct custom_leds_dev *dev = file_to_leds(file);
    u8 value;
    int ret;

    // Convertit la chaîne écrite par l'utilisateur en entier (base 0 : décimal, 0x... hexa)
    // Le '\n' final ajouté par "echo" est accepté.
    ret = kstrtou8_from_user(buffer, len, 0, &value);
    if (ret)
        return ret;

    dev->leds_value = value;
    iowrite32(dev->leds_value, dev->regs);

    // On a consommé tous les octets envoyés par l'utilisateur
    return len;
}

// Les opérations possibles sur le fichier /dev/custom_leds
static const struct file_operations custom_leds_fops = {
    .owner = THIS_MODULE,
    .read = leds_read,
    .write = leds_write,
};

// Appelée quand le noyau trouve un device compatible avec notre driver
// (ici : une seule fois, pour l'unique IP custom_leds)
static int leds_probe(struct platform_device *pdev)
{
    struct custom_leds_dev *dev;
    int ret;

    dev_info(&pdev->dev, "leds_probe\n");

    // Structure contenant les informations propres à ce device
    dev = devm_kzalloc(&pdev->dev, sizeof(*dev), GFP_KERNEL);
    if (!dev)
        return -ENOMEM;

    // Demande la réservation de la 1re zone mémoire du nœud device-tree (propriété "reg")
    // et la mappe dans l'espace d'adressage du noyau. Libéré automatiquement (devm_).
    dev->regs = devm_platform_ioremap_resource(pdev, 0);
    if (IS_ERR(dev->regs))
        return PTR_ERR(dev->regs);

    // Allume les LEDs (registre 0 de l'IP)
    dev->leds_value = 0xFF;
    iowrite32(dev->leds_value, dev->regs);

    // Mémorise notre structure dans le platform_device, pour la retrouver dans remove()
    platform_set_drvdata(pdev, dev);

    // Crée le fichier /dev/custom_leds. À faire en dernier : dès cet appel, l'utilisateur
    // peut ouvrir le fichier.
    dev->miscdev.minor = MISC_DYNAMIC_MINOR;
    dev->miscdev.name = "custom_leds";
    dev->miscdev.fops = &custom_leds_fops;

    ret = misc_register(&dev->miscdev);
    if (ret) {
        dev_err(&pdev->dev, "Impossible d'enregistrer le misc device (%d)\n", ret);
        return ret;
    }

    return 0;
}

// Appelée quand un device géré par ce driver disparaît, et pour chaque device
// quand le driver est déchargé (rmmod)
static void leds_remove(struct platform_device *pdev)
{
    struct custom_leds_dev *dev = platform_get_drvdata(pdev);

    dev_info(&pdev->dev, "leds_remove\n");

    // Éteint les LEDs
    iowrite32(0x00, dev->regs);

    // Supprime le fichier /dev/custom_leds
    misc_deregister(&dev->miscdev);
}

// Liste des devices du device-tree gérés par ce driver (propriété "compatible")
static const struct of_device_id custom_leds_dt_ids[] = {
    { .compatible = "nca,custom-leds" },
    { /* fin de table */ }
};
MODULE_DEVICE_TABLE(of, custom_leds_dt_ids);

static struct platform_driver leds_platform = {
    .probe = leds_probe,
    .remove = leds_remove,
    .driver = {
        .name = "custom-leds",
        .of_match_table = custom_leds_dt_ids,
    },
};

// Macro qui génère les fonctions init/exit du module : elles se contentent
// d'enregistrer/désenregistrer le driver sur le bus "platform".
module_platform_driver(leds_platform);
```

3. Et un `Makefile` :

```Makefile
obj-m := driver_leds.o
KERNEL_SOURCE ?= $(CURDIR)/../linux-socfpga
CFLAGS_MODULE = -fno-pic

all:
	$(MAKE) -C $(KERNEL_SOURCE) M=$(CURDIR) modules
clean:
	$(MAKE) -C $(KERNEL_SOURCE) M=$(CURDIR) clean
install:
	$(MAKE) -C $(KERNEL_SOURCE) M=$(CURDIR) install
```

> **Note :** Ce `Makefile` suppose que `linux-socfpga` est dans le même dossier `emb` que `driver_leds`. Sinon, ajustez `KERNEL_SOURCE`.

4. Puis compilez (les variables `ARCH` et `CROSS_COMPILE` doivent être exportées, comme dans le TP2) :

```bash
export CROSS_COMPILE=$PWD/../arm-gnu-toolchain-15.2.rel1-x86_64-arm-none-linux-gnueabihf/bin/arm-none-linux-gnueabihf-
export ARCH=arm
make
```

5. Copiez le fichier `driver_leds.ko` sur la carte, puis chargez-le :

```bash
insmod driver_leds.ko
```

> **Attention :** n'insérez le module que si le FPGA est configuré et le bridge activé (`cat /sys/class/fpga_bridge/*/state`). Un accès à une IP qui n'existe pas fige complètement la carte.

6. Vérifiez que le driver a bien été associé au device :

```bash
dmesg | tail                                   # "leds_probe" apparaît-il ?
ls /sys/bus/platform/devices/ | grep ff200000  # le device existe : le device-tree est bien chargé
ls /sys/bus/platform/drivers/custom-leds       # le device est lié à notre driver
ls -l /dev/custom_leds                         # le fichier a été créé
```

Si quelque chose manque :

| Symptôme | Cause probable |
|---|---|
| Pas de `ff200000` dans `/sys/bus/platform/devices/` | Le `.dtb` n'a pas été mis à jour sur la carte, ou le nœud n'est pas dans le device-tree utilisé par `extlinux.conf` |
| Le device existe mais pas de `leds_probe` dans `dmesg` | La propriété `compatible` du `.dts` ne correspond pas à celle du driver (`nca,custom-leds`) |
| `leds_probe` OK, mais les LEDs ne réagissent pas | Le FPGA n'est pas configuré avec la bonne image (`.rbf`) ou le design ne contient pas l'IP |
| La carte se fige à l'`insmod` | Accès au bridge alors que le FPGA n'est pas configuré ou que le bridge n'est pas activé |

7. Testez le driver en lisant et en écrivant dans le fichier virtuel `/dev/custom_leds` :

```bash
echo 0xAA > /dev/custom_leds
cat /dev/custom_leds
echo 85 > /dev/custom_leds
cat /dev/custom_leds
```

> **Remarque :** le driver convertit la chaîne de caractères écrite en entier avec `kstrtou8_from_user`, comme vous l'avez fait avec `kstrtol` dans le TP2. Les valeurs décimales (`85`) et hexadécimales (`0x55`) sont acceptées.

### Interruptions

L'objectif de cette partie est d'écrire **un nouveau module, de zéro**, qui compte les appuis sur les boutons poussoirs de la carte. À chaque interruption, le module affiche le compteur dans `dmesg`.

Vous allez refaire, de bout en bout, la démarche qu'il faudra suivre pour n'importe quelle IP : comprendre le matériel, le décrire dans le device-tree, puis écrire le driver.

Nous utilisons l'IP `button_pio` qui existe déjà dans le GHRD (nous n'avons donc pas besoin de refaire de design Quartus).

#### 1. Comprendre le matériel

Le chemin d'un appui sur un bouton jusqu'au processeur est le suivant :

```text
bouton (KEY0/KEY1) -> button_pio (registre edgecapture) -> ligne IRQ -> HPS (GIC) -> handler dans votre module
```

L'IP `button_pio` est un PIO Avalon d'Intel. Elle possède 4 registres de 32 bits (taille totale `0x10`, vous l'avez vue dans la sortie de `sopc-create-header-files`) :

| Offset | Registre | Rôle |
|---|---|---|
| `0x0` | `data` | État actuel des boutons (lecture) |
| `0x4` | `direction` | Inutilisé (le PIO est en entrée seule) |
| `0x8` | `interruptmask` | Un bit à 1 = l'interruption du bouton correspondant est activée |
| `0xC` | `edgecapture` | Un bit passe à 1 quand un front est détecté sur le bouton. Écrire un 1 dans un bit le remet à 0. |

Deux choses à retenir :

* La ligne d'interruption vers le HPS reste **active tant qu'un bit de `edgecapture` est à 1 (et non masqué)**. Le handler doit donc *acquitter* l'interruption en écrivant dans `edgecapture`, sinon elle se redéclenche immédiatement, en boucle.
* Les boutons de la carte sont actifs à l'état bas. Le PIO est configuré (dans Platform Designer) pour capturer les fronts descendants : une interruption est donc générée **à l'appui**.

Questions :

1. Dans `soc_system.dts`, retrouvez le nœud `button_pio`. Quelle est son adresse ? Quel est son numéro d'interruption ?
2. Dans le dossier `DE10_NANO_SoC_GHRD`, ouvrez `soc_system.qsys` dans `Platform Designer`. À quoi la sortie `irq` de `button_pio` est-elle connectée ?

> **Note :** Les interruptions de l'IP FPGA arrivent sur le HPS par deux bus de 32 lignes, `f2h_irq0` et `f2h_irq1`. Les 32 lignes de `f2h_irq0` correspondent aux interruptions numéros **40 à 71** du contrôleur d'interruptions (GIC), celles de `f2h_irq1` aux numéros 72 à 103. Le numéro d'une interruption est donc **40 + le numéro d'IRQ attribué dans Platform Designer** (colonne *IRQ* de la connexion). Le numéro 41 que vous avez trouvé dans le `.dts` n'est pas arbitraire : `button_pio` est sur l'IRQ n°1 de `f2h_irq0`. Dans le GHRD, il y a un composant `ILC` sur le chemin ; vous pouvez l'ignorer, il ne fait que relayer les interruptions.

#### 2. Décrire l'IP dans le device-tree

Un driver `platform` n'est appelé que si le device-tree contient un nœud dont la propriété `compatible` correspond. C'est ce nœud qui donne au driver ce qu'il ne peut pas deviner : l'adresse des registres (`reg`) et le numéro de l'interruption (`interrupts`).

1. Dans `linux-socfpga`, ouvrez le device-tree de la carte `arch/arm/boot/dts/intel/socfpga/socfpga_cyclone5_de0_nano_soc.dts` et ajoutez le nœud des boutons, **à l'intérieur du bloc `soc`** que vous avez écrit pour `custom_leds_0` :

```dts
/ {
	soc {
		custom_leds_0: leds@ff200000 {
			compatible = "nca,custom-leds";
			reg = <0xff200000 0x8>;
		};

		button_counter: buttons@ff205000 {
			compatible = "nca,button-counter";
			reg = <0xff205000 0x10>;
			interrupts = <0 41 4>;
		};
	};
};
```

2. Que signifient les valeurs de `reg` ? Retrouvez dans `soc_system.dts` d'où viennent les deux valeurs. L'adresse `0xff205000` est-elle la même que dans `soc_system.dts` ?

3. La propriété `interrupts` contient 3 valeurs (c'est le format du GIC de l'ARM) :
   * `0` : interruption de type **SPI** (*Shared Peripheral Interrupt*, c'est-à-dire une interruption de périphérique),
   * `41` : le numéro de l'interruption dans la famille SPI,
   * `4` : déclenchement sur **niveau haut** (`1` correspond à un front montant). L'IP PIO maintient sa sortie à 1 tant que `edgecapture` n'est pas acquitté : c'est un niveau.

   Vous pouvez comparer avec les autres nœuds de `socfpga.dtsi` (par exemple `gmac1` ou `uart0`) : vous y retrouverez la même syntaxe.

4. Pourquoi ne met-on pas `altr,pio-1.0` dans `compatible` ? Cherchez dans les sources du noyau (`drivers/gpio/gpio-altera.c`) quel driver est déjà associé à cette chaîne.

> **Note :** Le driver `gpio-altera` est compilé dans le noyau. Si on déclarait `altr,pio-1.0`, c'est lui qui prendrait le matériel et notre module ne serait jamais appelé. En choisissant notre propre chaîne `nca,button-counter`, c'est notre driver qui sera lié.

5. Compilez et installez le nouveau `.dtb` comme précédemment, puis redémarrez la carte.

6. Vérifiez que le noyau a bien créé le device. Le driver n'existe pas encore, il ne doit donc pas être lié :

```bash
ls /sys/bus/platform/devices/ | grep ff205000
ls /sys/bus/platform/devices/ff205000.buttons/    # pas de lien "driver" pour l'instant
cat /proc/interrupts                              # votre interruption n'y est pas encore
```

#### 3. Écrire le module

Vous allez maintenant écrire le driver. Il reprend la structure de `driver_leds.c`, avec ce qui change :

| `driver_leds.c` | `button_counter.c` |
|---|---|
| `compatible = "nca,custom-leds"` | `compatible = "nca,button-counter"` |
| écrit un registre | **reçoit une interruption**, lit et écrit des registres |
| fichier `/dev/custom_leds` | pas de fichier, on affiche dans `dmesg` |

1. Dans le dossier `emb` :

```bash
mkdir -p button_counter
cd button_counter
```

2. Créez un fichier `button_counter.c`. On l'écrit par étapes, en commençant par le squelette :

```C
// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/mod_devicetable.h>
#include <linux/interrupt.h>
#include <linux/io.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("ENSEA");
MODULE_DESCRIPTION("Compte les interruptions des boutons de la DE10-Nano");

// Offsets des registres du PIO Altera
#define PIO_DATA          0x0
#define PIO_IRQ_MASK      0x8
#define PIO_EDGE_CAPTURE  0xC

// Bits des boutons KEY0 et KEY1
#define BUTTONS_MASK      0x3

struct button_counter_dev {
    void __iomem *regs;
    unsigned int count;
};
```

3. Le **handler d'interruption** est la fonction appelée par le noyau à chaque interruption. Ajoutez-le :

```C
static irqreturn_t button_irq_handler(int irq, void *dev_id)
{
    struct button_counter_dev *dev = dev_id;
    u32 edge;

    // Quels boutons ont déclenché l'interruption ?
    edge = ioread32(dev->regs + PIO_EDGE_CAPTURE);
    if (!(edge & BUTTONS_MASK))
        return IRQ_NONE;    // ce n'était pas pour nous

    // Acquitte l'interruption : écrire 1 dans un bit de edgecapture le remet à 0.
    // Sans cela, l'interruption se redéclencherait immédiatement et en boucle !
    iowrite32(edge, dev->regs + PIO_EDGE_CAPTURE);

    dev->count++;
    pr_info("button_counter: interruption n°%u (boutons : 0x%x)\n", dev->count, edge);

    return IRQ_HANDLED;
}
```

> **Attention :** un handler s'exécute en *contexte d'interruption* : il ne peut pas dormir (pas de `msleep`, pas d'allocation bloquante...) et doit être rapide. Ici, `pr_info` est autorisé, mais on n'en abuserait pas dans un vrai driver.

4. La fonction `probe` est appelée quand le noyau trouve le nœud du device-tree. C'est elle qui prépare tout :

```C
static int button_probe(struct platform_device *pdev)
{
    struct button_counter_dev *dev;
    int irq;
    int ret;

    dev = devm_kzalloc(&pdev->dev, sizeof(*dev), GFP_KERNEL);
    if (!dev)
        return -ENOMEM;

    // Registres : propriété "reg" du device-tree
    dev->regs = devm_platform_ioremap_resource(pdev, 0);
    if (IS_ERR(dev->regs))
        return PTR_ERR(dev->regs);

    // Interruption : propriété "interrupts" du device-tree.
    // Le noyau a déjà converti "SPI 41" en un numéro d'interruption Linux "virtuel".
    irq = platform_get_irq(pdev, 0);
    if (irq < 0)
        return irq;

    platform_set_drvdata(pdev, dev);

    // Met le matériel dans un état connu avant d'activer l'interruption :
    // aucune interruption activée, et on efface les éventuels événements en attente
    iowrite32(0, dev->regs + PIO_IRQ_MASK);
    iowrite32(BUTTONS_MASK, dev->regs + PIO_EDGE_CAPTURE);

    // Associe notre handler à l'interruption. "dev" sera repassé en paramètre "dev_id" du handler.
    // devm_ : l'interruption sera libérée automatiquement au retrait du driver.
    ret = devm_request_irq(&pdev->dev, irq, button_irq_handler, 0,
                           dev_name(&pdev->dev), dev);
    if (ret) {
        dev_err(&pdev->dev, "Impossible d'obtenir l'IRQ %d (%d)\n", irq, ret);
        return ret;
    }

    // Tout est prêt : on autorise les interruptions des 2 boutons au niveau du PIO
    iowrite32(BUTTONS_MASK, dev->regs + PIO_IRQ_MASK);

    dev_info(&pdev->dev, "probe OK, irq %d\n", irq);
    return 0;
}
```

> **Remarque :** Notez l'ordre : on configure le matériel (masque, acquittement) **avant** d'enregistrer le handler, et on n'active les interruptions **qu'à la fin**. Si on activait d'abord l'interruption, une interruption pourrait arriver avant que tout ne soit prêt.

5. Pour finir, `remove` et l'enregistrement du driver :

```C
static void button_remove(struct platform_device *pdev)
{
    struct button_counter_dev *dev = platform_get_drvdata(pdev);

    // On coupe les interruptions au niveau du matériel
    iowrite32(0, dev->regs + PIO_IRQ_MASK);

    dev_info(&pdev->dev, "remove : %u interruption(s) comptée(s)\n", dev->count);
}

static const struct of_device_id button_dt_ids[] = {
    { .compatible = "nca,button-counter" },
    { /* fin de table */ }
};
MODULE_DEVICE_TABLE(of, button_dt_ids);

static struct platform_driver button_platform = {
    .probe = button_probe,
    .remove = button_remove,
    .driver = {
        .name = "button-counter",
        .of_match_table = button_dt_ids,
    },
};

module_platform_driver(button_platform);
```

6. Créez un `Makefile` (identique à celui de `driver_leds`, seul le nom de l'objet change) :

```Makefile
obj-m := button_counter.o
KERNEL_SOURCE ?= $(CURDIR)/../linux-socfpga
CFLAGS_MODULE = -fno-pic

all:
	$(MAKE) -C $(KERNEL_SOURCE) M=$(CURDIR) modules
clean:
	$(MAKE) -C $(KERNEL_SOURCE) M=$(CURDIR) clean
```

7. Compilez (avec `ARCH` et `CROSS_COMPILE` exportés), copiez `button_counter.ko` sur la carte, puis testez :

```bash
insmod button_counter.ko
dmesg | tail                 # "probe OK, irq ..." ?
```

Appuyez sur KEY0 et KEY1, puis :

```bash
dmesg | tail
cat /proc/interrupts         # une ligne "ff205000.buttons" avec le nombre d'interruptions
rmmod button_counter
dmesg | tail                 # le compteur final
```

#### 4. Questions

1. Comparez le compteur de votre module avec le nombre d'interruptions affiché dans `/proc/interrupts`. Sont-ils identiques ?
2. Vous avez appuyé *une fois* sur un bouton, mais le compteur a augmenté de plus de 1 ? Pourquoi ? (Indice : regardez la pression d'un bouton mécanique à l'oscilloscope.) Comment y remédier, en matériel et en logiciel ?
3. Que se passerait-il si le handler n'acquittait pas `edgecapture` ?
4. Pourquoi le numéro d'interruption (41) n'apparaît-il pas dans le code du driver ? Que faudrait-il changer si l'IP était connectée à l'IRQ n°3 de `f2h_irq0` dans Platform Designer ?
5. Pourquoi le module affiche-t-il son compteur dans `remove` plutôt que dans `exit` ?

#### Si ça ne marche pas

| Symptôme | Cause probable |
|---|---|
| Pas de `ff205000` dans `/sys/bus/platform/devices/` | Le `.dtb` n'est pas à jour sur la carte |
| Le device existe, mais pas de `probe OK` dans `dmesg` | `compatible` différent entre le `.dts` et le driver |
| `probe` échoue avec `-ENXIO` ou `-EINVAL` | La propriété `interrupts` manque ou est mal formée dans le nœud |
| `probe OK`, mais aucune interruption quand on appuie | Vérifiez dans Platform Designer que l'IRQ de `button_pio` est bien connectée côté HPS, et que le masque `interruptmask` a bien été écrit |
| Interruptions en boucle, carte figée | L'interruption n'est pas acquittée dans le handler |

#### À retenir

Pour écrire vos propres IP avec leur propre driver (TP suivant), vous suivrez toujours les mêmes étapes :

1. **Matériel** : l'IP dans Platform Designer (registres, ligne d'interruption), avec sa carte mémoire,
2. **Device-tree** : un nœud avec `compatible`, `reg` (adresse et taille), et `interrupts` si besoin,
3. **Driver** : un `platform_driver` dont `of_match_table` contient le même `compatible`, et dont `probe` récupère les ressources du nœud (`devm_platform_ioremap_resource`, `platform_get_irq`),
4. **Vérification** : `/sys/bus/platform/devices`, `dmesg`, `/proc/interrupts`.
