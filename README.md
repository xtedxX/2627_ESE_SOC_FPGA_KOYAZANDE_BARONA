# SoC FPGA — DE10-Nano (ENSEA 3A ESE)

![Platform](https://img.shields.io/badge/Platform-DE10--Nano%20(Cyclone%20V)-0071C5?style=flat-square)
![OS](https://img.shields.io/badge/OS-Embedded%20Linux%20(Debian%20%2B%20U--Boot)-FCC624?style=flat-square&logo=linux&logoColor=black)
![Languages](https://img.shields.io/badge/Stack-VHDL%20%7C%20C%20%7C%20Device%20Tree-blue?style=flat-square)

Conception d'un système **Linux embarqué sur SoC FPGA** (Intel/Altera Cyclone V — Terasic DE10-Nano) : de la génération de l'image bootable (SPL, U-Boot, noyau `socfpga-7.0`, Debian `armhf`) jusqu'au développement d'IP matérielles en VHDL, de drivers noyau Linux et d'un jeu **Casse-Brique 2 joueurs sur HDMI 720p60** piloté par encodeurs rotatifs.

> Les définitions des termes matériels et logiciels sont regroupées dans [GLOSSARY.md](GLOSSARY.md).

---

## État d'avancement

| TP | Thème | Statut | Résumé |
| :--- | :--- | :---: | :--- |
| **TP1** | Système Linux embarqué | ✅ Terminé | Bootloader U-Boot, noyau Linux, rootfs Debian `trixie` et carte SD bootable |
| **TP2** | Accès LED HPS | ✅ Terminé | Contrôle de `hps_led0` via `sysfs`, `/dev/mem` (`mmap`) et module noyau (`ioremap`, timer, `procfs`) |
| **TP3** | IP Custom, Bridges & IRQ | ✅ Terminé | Bitstream FPGA, activation des bridges, IP `custom_leds`, Device Tree et driver IRQ `button_counter` |
| **TP4** | Projet Breakout HDMI | ✅ Terminé | IP `sprites_avalon` (64 sprites, CDC, IRQ VSync), driver `/dev/game`, boutons/LEDs TELECRAN et jeu Breakout 2 joueurs (`vs` et `coop`) validés sur carte |

---

## Project Structure

> Les builds Quartus, le noyau `linux-socfpga` et la toolchain ARM résident sur les postes Linux de l'école (`emb/`). Les dossiers `tp1/` à `tp4/` ci-dessous rassemblent les fichiers sources, drivers et configurations correspondants.

```text
.
├── README.md                              # Présentation du projet, architecture et suivi des TPs
├── GLOSSARY.md                            # Glossaire SoC / FPGA / Linux embarqué du projet
├── docs/
│   └── images/                            # Captures d'écran issues du développement (Qsys, SD)
│       ├── tp3_qsys_button_pio.jpg        # Câblage de button_pio et de f2h_irq0 dans Platform Designer
│       ├── tp4_qsys_bridge_conflict.jpg   # Erreur d'adressage mm_bridge_0 vs h2f_lw_axi_master
│       └── tp4_sdcard_boot_partition.jpg  # Partition FAT32 de la carte SD (soc_system.rbf + .dtb)
├── tp1/                                   # TP1 : Bring-up Linux embarqué sur DE10-Nano
│   ├── tp1.md                             # Sujet et notes de réalisation du TP1
│   ├── extlinux.conf                      # Configuration de boot U-Boot (zImage, .dtb, console ttyS0)
│   ├── u-boot-env.h                       # Extrait socfpga_common.h (adresse MAC fixe ethaddr)
│   └── hello.c                            # Programme C de test de cross-compilation ARM
├── tp2/                                   # TP2 : Accès registres HPS (User space & Kernel space)
│   ├── tp2.md                             # Sujet et notes de réalisation du TP2
│   ├── user_sysfs/led_sysfs.c             # Clignotement de hps_led0 via /sys/class/leds/
│   ├── user_mmap/led_mmap.c               # Accès direct aux registres GPIO1 (0xFF709000) via mmap()
│   └── module_led/                        # Module noyau avec timer logiciel et interface /proc
│       ├── led_timer_proc.c               # Driver ioremap + timer_setup + proc_ops + module_param
│       └── Makefile                       # Compilation croisée module (-fno-pic)
├── tp3/                                   # TP3 : IP FPGA sur Avalon-MM, Device Tree et interruptions
│   ├── tp3.md                             # Sujet et notes de réalisation du TP3
│   ├── blink/                             # Test FPGA autonome (chenillard sans HPS)
│   │   ├── blink.vhd                      # Entité VHDL de test sur horloge 50 MHz
│   │   └── blink.qsf                      # Assignations de broches DE10-Nano (3.3-V LVTTL)
│   ├── custom_leds/custom_leds.vhd        # IP esclave Avalon-MM pilotant 8 LEDs FPGA
│   ├── hps_fpga/blink_leds.c              # Test user-space sur lwhps2fpga (0xFF200000) via mmap()
│   ├── dts/soc_nodes.dtsi                 # Nœuds Device Tree (fpga_bridge0..3, custom_leds_0, button_counter)
│   ├── driver_leds/                       # Driver platform /dev/custom_leds (miscdevice)
│   │   ├── driver_leds.c                  # Probe/remove + read/write vers l'IP custom_leds
│   │   └── Makefile
│   └── button_counter/                    # Driver platform avec gestion d'IRQ sur button_pio
│       ├── button_counter.c               # Handler IRQ (SPI 41) et acquittement edgecapture
│       └── Makefile
└── tp4/                                   # TP4 : Console Casse-Brique 2 joueurs sur HDMI 720p60
    ├── tp4.md                             # Sujet du projet TP4
    ├── spec-tp4.md                        # Spécification technique (architecture, registres, CDC, IRQ)
    ├── vhdl/                              # IPs VHDL et top-level du projet
    │   ├── encoder_avalon.vhd             # Décodeur quadratique + anti-rebond sur bus Avalon-MM (validé)
    │   ├── sprites_avalon.vhd             # IP 64 sprites double banque CDC, IRQ VSync, boutons & LEDs (validé)
    │   ├── hdmi_generator.vhd             # Générateur de synchro HDMI 720p60 CEA-861 VIC 4 (validé)
    │   ├── adv7513_config.vhd             # Séquenceur d'initialisation de l'émetteur HDMI ADV7513 (validé)
    │   ├── i2c_write3.vhd                 # Maître I2C open-drain pour la configuration ADV7513 (validé)
    │   ├── hdmi_standalone.vhd            # Wrapper Ticket 02 : mire RGB 720p60 + diagnostic LEDs (validé)
    │   └── DE10_NANO_SoC_GHRD.v           # Top-level Quartus avec PLL 74,25 MHz, chaîne HDMI et TELECRAN
    ├── driver_encoder/                    # Driver noyau multi-instances (/dev/encoder0, /dev/encoder1)
    │   ├── encoder.c                      # Platform driver (devm_kzalloc + IDA, read delta avec RAZ)
    │   └── Makefile
    ├── driver_game/                       # Driver noyau /dev/game (IRQ VSync, sprites, boutons, LEDs)
    │   ├── game_sprites.c                 # Wait queue VSync, pwrite sprites/COMMIT/LEDs, pread boutons
    │   └── Makefile
    ├── test_encoder/                      # Programme C de validation bout-en-bout des encodeurs
    │   ├── test_encoder.c                 # Lecture temps réel de /dev/encoder0 et /dev/encoder1
    │   └── Makefile
    ├── test_game/                         # Programme C de validation /dev/game (VSync, IRQ, boutons, LEDs)
    │   ├── test_game.c
    │   └── Makefile
    └── breakout/                          # Jeu Breakout 2 joueurs HDMI 720p60 (modes vs et coop)
        ├── breakout.c                     # Boucle 60 Hz, physique, collisions, HUD et LEDs TELECRAN
        └── Makefile
```

---

## Problèmes rencontrés et solutions

| Domaine | Problème rencontré | Cause & Solution |
| :--- | :--- | :--- |
| **Boot & Réseau (TP1)** | Adresse MAC aléatoire à chaque démarrage ; boot SPL bloqué | Fixer `ethaddr` dans `socfpga_common.h` ; utiliser le type de partition MBR `0xa2` pour U-Boot/SPL et `partprobe` après `fdisk`. |
| **Bridges & DTS (TP3)** | Freeze complet du SoC lors d'un `insmod` ou `mmap` ; `sopc2dts` inutilisable | Vérifier que le FPGA est configuré et `fpga_bridge0..3` activés ; écrire les nœuds manuellement sous `/ { soc { ... }; };` en `0xff200000` (et non `0x100000000`). |
| **Conflit Driver (TP3)** | Le driver `button_counter` n'est jamais appelé (`probe` ignoré) | `compatible = "altr,pio-1.0"` est capturé par `gpio-altera` intégré au noyau ; utiliser un `compatible` dédié (`nca,button-counter`). |
| **Noyau & IRQ (TP2–TP4)** | Erreurs de compilation module ARM ; tempête d'interruptions figeant la carte | Ajouter `CFLAGS_MODULE = -fno-pic` ; mapper `f2h_irq0` en `40 + irq_num` (`interrupts = <0 41 4>`) et acquitter `edgecapture` dans le handler. |
| **Quartus Qsys (TP4)** | Conflit d'adresses `0x0000..0x3ffff` et erreurs Component Editor | Connecter `encoder_0`/`encoder_1` sur `mm_bridge_0.m0` (pas directement sur `h2f_lw_axi_master`) et associer horloge/reset à `avalon_slave`. |
| **Adressage Qsys / DTS (TP4)** | `/dev/encoder*` lisait les coordonnées des sprites au lieu du delta | `sprites_0` était en `0x0000` et `encoder_0/1` en `0x0808`/`0x080c` dans Qsys, alors que le DTS pointait sur `0xff240000` et `0xff206000` (aliasing). Aligner le DTS sur `0xff200000`, `0xff200808` et `0xff20080c`, recompiler le `.dtb` et le copier sur `/dev/mmcblk0p1`. |

---

## Utilisation du jeu Breakout (TP4)

Compilation croisée (depuis `tp4/`) et déploiement :

```bash
export ARCH=arm
export CROSS_COMPILE=arm-none-linux-gnueabihf-

make -C driver_encoder && make -C driver_game
make -C test_encoder   && make -C test_game && make -C breakout

scp driver_encoder/encoder.ko driver_game/game_sprites.ko \
    test_encoder/test_encoder test_game/test_game breakout/breakout root@<IP_CARTE>:~
```

Sur la DE10-Nano :

```bash
insmod /root/encoder.ko
insmod /root/game_sprites.ko

/root/breakout vs     # Mode compétitif face-à-face (par défaut)
/root/breakout coop   # Mode coopératif à deux raquettes en bas
```

- **Encodeurs (`/dev/encoder0`, `/dev/encoder1`)** : déplacent les deux raquettes (haut/bas en `vs`, bas-gauche/bas-droite en `coop`).
- **Boutons (`LEFT_PB`, `RIGHT_PB`)** : lancer la balle, mettre en pause / reprendre, ou relancer une manche après *Game Over*.
- **LEDs TELECRAN (`LED0..LED9`)** : affichent les vies restantes (`LED0..4` / `LED5..9` en `vs`, 2 LEDs par vie partagée en `coop`) et clignotent en pause.

---

## Aperçus

| Câblage `button_pio` & `f2h_irq0` (TP3) | Conflit d'adresses `mm_bridge_0` (TP4) | Partition boot SD `.rbf` + `.dtb` (TP4) |
| :---: | :---: | :---: |
| ![Qsys button_pio](docs/images/tp3_qsys_button_pio.jpg) | ![Qsys bridge conflict](docs/images/tp4_qsys_bridge_conflict.jpg) | ![SD card boot partition](docs/images/tp4_sdcard_boot_partition.jpg) |
