# SoC FPGA (DE10-Nano)

Système Linux embarqué construit de zéro pour la carte DE10-Nano (Intel/Altera Cyclone V SoC).

## SoC & Hardware

**HPS** (Hard Processor System):
La partie processeur **ARM** physique intégrée dans la puce Cyclone V, qui exécute le **Bootloader** et le système Linux.
_Avoid_: CPU du FPGA, processeur virtuel

**FPGA** (Field-Programmable Gate Array):
La partie logique programmable de la puce Cyclone V, vierge au démarrage tant qu'un **Bitstream** n'y est pas chargé.
_Avoid_: Carte, processeur

**Bitstream**:
Le fichier binaire (`.rbf`, *Raw Binary File*) qui décrit le circuit matériel à charger dans le **FPGA**.
_Avoid_: Firmware, exécutable

**MSEL** (Mode Select):
Les interrupteurs physiques sur la carte qui indiquent au **FPGA** qui doit lui envoyer son **Bitstream** au démarrage et dans quel format.
_Avoid_: Cavaliers, jumpers

**EPCS** (Erasable Programmable Configuration Device):
La mémoire Flash série (puce Altera/Intel) soudée sur la carte qui stocke un **Bitstream** par défaut pour configurer le **FPGA** sans passer par le **HPS** (quand **MSEL** est sur `OFF`).
_Avoid_: Carte SD, RAM

**ARM** (Advanced RISC Machine, `armhf` = *ARM Hard Float*):
L'architecture processeur 32 bits (jeu d'instructions) utilisée par le **HPS** de la DE10-Nano, incompatible avec les binaires **x86_64**.
_Avoid_: x86, langage C

**OCRAM** (On-Chip RAM, *Random Access Memory*):
La petite mémoire interne (~64 Ko) du **HPS**, directement utilisable au démarrage avant l'initialisation de la **DDR3**.
_Avoid_: RAM principale, Flash

**DDR3** (Double Data Rate 3):
La mémoire vive principale (1 Go sur la DE10-Nano), inutilisable au tout début du démarrage tant que le **SPL** ne l'a pas initialisée.
_Avoid_: OCRAM, disque

**MMU** (Memory Management Unit):
L'unité matérielle intégrée au processeur qui traduit les adresses virtuelles des programmes en adresses physiques en **DDR3** et empêche un programme en **User space** d'accéder directement au matériel.
_Avoid_: RAM, Kernel

**GPIO** (General Purpose Input/Output):
Les broches d'entrée/sortie numériques polyvalentes du **HPS** (ou du **FPGA**), contrôlées en écrivant dans des registres matériels (ex. allumer ou éteindre une **LED**).
_Avoid_: Bus série, port réseau

**LED** (Light-Emitting Diode):
Diode électroluminescente ; sur la DE10-Nano, `hps_led0` est directement reliée à un **GPIO** du **HPS**.
_Avoid_: Écran, capteur

**Bridge** (Pont **HPS**/**FPGA**):
Bus matériel reliant le **HPS** et le **FPGA** sur le Cyclone V (4 ponts : `lwhps2fpga` léger à `0xFF200000` pour les registres de contrôle, `hps2fpga` haut débit, `fpga2hps`, et `fpga2sdram` vers la **SDRAM**/**DDR3**).
_Avoid_: Câble, driver réseau

**IP** (Intellectual Property):
Bloc matériel réutilisable intégré dans le **FPGA** (ex. `button_pio`, `custom_leds`), accessible par le **HPS** via un **Bridge**.
_Avoid_: Adresse IP réseau

**GHRD** (Golden Hardware Reference Design):
Projet matériel de référence fourni par Terasic pour la DE10-Nano, contenant déjà les **IP** de base (boutons, interrupteurs, **Bridges**).
_Avoid_: Noyau Linux

**PIO** (Parallel Input/Output):
**IP** d'Intel/Altera fournissant des entrées/sorties parallèles sur bus Avalon avec registres de données (`data`), masque (`interruptmask`) et capture de front (`edgecapture`).
_Avoid_: Port série

**IRQ** (Interrupt Request):
Signal matériel envoyé par un périphérique (ou une **IP**) vers le processeur pour signaler un événement (ex. appui sur un bouton) sans attente active.
_Avoid_: Polling (scrutation en boucle)

**GIC** (Generic Interrupt Controller):
Contrôleur d'interruptions matériel du processeur **ARM** qui reçoit les lignes **IRQ** (numéros 40–71 pour `f2h_irq0` du **FPGA**) et les transmet au noyau Linux.
_Avoid_: GPIO, timer

**SDRAM** (Synchronous Dynamic Random-Access Memory):
Mémoire vive synchrone (la **DDR3** sur la DE10-Nano) à laquelle le **FPGA** peut accéder directement via son **Bridge** dédié.
_Avoid_: OCRAM, EPCS

**HDMI** (High-Definition Multimedia Interface):
Interface vidéo numérique ; sur la DE10-Nano, la sortie vidéo passe par un émetteur matériel (puce ADV7513) piloté par le **FPGA** et configuré en **I2C**.
_Avoid_: VGA, port série

**I2C** (Inter-Integrated Circuit):
Bus série synchrone à deux fils (horloge `SCL` et données `SDA`) utilisé pour configurer des composants périphériques comme l'émetteur **HDMI** ou l'accéléromètre `ADXL345`.
_Avoid_: SPI, UART

**PLL** (Phase-Locked Loop, *boucle à verrouillage de phase*):
Bloc matériel du **FPGA** qui génère une horloge à la fréquence exacte voulue (ex. 74,25 MHz pour l'horloge pixel **HDMI** 720p) à partir de l'horloge de référence à 50 MHz.
_Avoid_: Diviseur logiciel, timer

**CDC** (Clock Domain Crossing, *traversée de domaine d'horloge*):
Passage d'un signal ou d'une donnée d'une horloge à une autre non synchrone (ex. entre le bus **Avalon-MM** à 50 MHz et l'horloge pixel **HDMI** à 74,25 MHz), nécessitant une synchronisation pour éviter la métastabilité et le déchirement d'image (*tearing*).
_Avoid_: Overclocking, interruption

**Sprite**:
Objet graphique rectangulaire (dans notre **IP**, défini par position `x`/`y`, taille `width`/`height` et couleur **RGB** 24 bits) superposé à l'image vidéo sans stocker de *framebuffer* complet en **DDR3**.
_Avoid_: Texture 3D, fichier image PNG/BMP

**Avalon-MM** (*Avalon Memory-Mapped*):
Protocole de bus d'Intel/Altera reliant le **HPS** (via un **Bridge**) aux **IP** du **FPGA** par lectures et écritures à des adresses mémoire dédiées (registres de contrôle ou de *sprites*).
_Avoid_: Bus série I2C/SPI, Avalon-ST (*Streaming*)

**VSync** (*Vertical Synchronization*):
Signal de synchronisation marquant la fin d'une image vidéo (*frame*) et le début de la période de retour vertical (*blanking*), moment idéal pour basculer les registres de *sprites* et déclencher l'**IRQ** sans artefact visuel.
_Avoid_: HSync (synchronisation ligne par ligne)

**FIFO** (*First-In, First-Out*):
Mémoire tampon en file d'attente où la première donnée écrite est la première lue, souvent utilisée pour traverser deux domaines d'horloge (**CDC**) mais remplacée ici par une double banque de registres.
_Avoid_: LIFO (pile)

## Boot & Réseau

**Bootloader**:
Le programme qui s'exécute au démarrage du **HPS** pour initialiser le matériel minimal et charger le noyau Linux en mémoire.
_Avoid_: Noyau, OS

**SPL** (Secondary Program Loader):
Le tout premier étage du **Bootloader** qui tient dans l'**OCRAM**, initialise la **DDR3** et les horloges, puis charge **U-Boot**.
_Avoid_: U-Boot complet

**U-Boot** (Universal Boot Loader):
Le **Bootloader** principal exécuté en **DDR3** qui configure le **FPGA** (via le **Bitstream** sur carte SD) et démarre le noyau Linux.
_Avoid_: SPL, Kernel

**MAC** (Media Access Control):
L'identifiant matériel unique d'une interface réseau sur le réseau local, fixé dans **U-Boot** (`ethaddr`) pour éviter qu'il ne change à chaque démarrage.
_Avoid_: Adresse IP

**IP** (Internet Protocol — **IPv4** / **IPv6**):
L'adresse logique attribuée à la carte sur le réseau (**IPv4** sur 32 bits, pool local limité à ~250 adresses ; **IPv6** sur 128 bits, quasi infini).
_Avoid_: Adresse MAC

**DHCP** (Dynamic Host Configuration Protocol):
Le protocole par lequel le routeur attribue automatiquement une adresse **IP** à une adresse **MAC** donnée pour une durée limitée (bail).
_Avoid_: DNS, SSH

**ARP** (Address Resolution Protocol):
Le mécanisme réseau qui fait la correspondance entre une adresse **IP** et une adresse **MAC** sur le réseau local.
_Avoid_: DHCP

**SSH** (Secure Shell):
Le protocole réseau chiffré permettant de prendre le contrôle du terminal de la carte à distance via son adresse **IP**.
_Avoid_: Liaison série UART

## Outils & Compilation

**x86_64**:
L'architecture processeur 64 bits (jeu d'instructions) des PC Intel/AMD, utilisée par la machine hôte qui compile le système.
_Avoid_: Langage de programmation

**Cross-Toolchain**:
L'ensemble des outils de compilation exécutés sur le PC hôte (**x86_64**) pour produire des binaires destinés à l'architecture **ARM** du **HPS**.
_Avoid_: Compilateur natif

**libc** (*C Standard Library*):
La bibliothèque C standard (`printf`, `open`, `usleep`...) utilisée par les programmes en **User space**, mais indisponible dans un **Module noyau**.
_Avoid_: Fonctions noyau (`printk`, `ioremap`)

**PIC** (*Position-Independent Code*):
Un format de code relogeable activé par défaut par certains compilateurs, mais refusé par le chargeur de modules noyau **ARM** (d'où le drapeau `CFLAGS_MODULE=-fno-pic`).
_Avoid_: Exécutable statique

**Makefile**:
Le fichier texte écrit par les développeurs d'un projet pour décrire à l'outil `make` comment compiler et assembler le code source.
_Avoid_: Compilateur

**Archive**:
Un fichier unique (`.tar.xz`, `.tar.bz2`) qui regroupe et compresse une arborescence de fichiers et dossiers.
_Avoid_: Disque

**stdin** (Standard Input):
Le flux d'entrée standard d'un programme en ligne de commande (clavier ou sortie d'une autre commande), utilisé par défaut si aucun fichier n'est spécifié.
_Avoid_: Fichier sur disque

## Noyau & Drivers (Linux)

**User space** (Espace utilisateur):
Le mode d'exécution non privilégié où tournent tes programmes C et commandes shell ; toute action sur le matériel passe par la **MMU** et des appels système vers le noyau.
_Avoid_: Kernel space

**Kernel space** (Espace noyau):
Le mode d'exécution privilégié réservé au noyau Linux et à ses drivers, qui a seul le droit d'accéder directement aux registres matériels.
_Avoid_: User space

**sysfs** (System Filesystem):
Un système de fichiers virtuel en RAM (monté sur `/sys`) exposé par le noyau Linux pour représenter les périphériques et drivers sous forme de fichiers (ex. `/sys/class/leds/hps_led0/brightness`).
_Avoid_: Fichier sur carte SD, procfs

**procfs** (Process Filesystem):
Un système de fichiers virtuel en RAM (monté sur `/proc`) utilisé pour exposer et configurer des paramètres du noyau ou d'un **Module noyau** à chaud (ex. régler la période de clignotement).
_Avoid_: sysfs, fichier sur disque

**Device Tree** (`.dts` / `.dtsi`, *Device Tree Source* / *Include*):
La description textuelle du matériel de la carte (adresses des registres dans `.dtsi`, câblage des broches comme la **LED** dans `.dts`), compilée en `.dtb` (*Device Tree Blob*) pour le noyau.
_Avoid_: Code C, driver

**`/dev/mem` et `mmap()`** (*Memory Map*):
`/dev/mem` est un fichier spécial (réservé à `root`) représentant la mémoire physique ; `mmap()` permet à un programme en **User space** de projeter une page de registres matériels dans son espace d'adresses virtuelles via la **MMU**.
_Avoid_: ioremap

**Module noyau** (`.ko`, *Kernel Object*):
Une extension du noyau Linux (souvent un driver) compilée contre les sources du noyau et chargée (`insmod`) ou déchargée (`rmmod`) à chaud en **Kernel space**, sans accès à la **libc**.
_Avoid_: Exécutable user space

**`ioremap()`** (*Input/Output Remap*):
La fonction utilisée en **Kernel space** (dans un **Module noyau**, via `<linux/io.h>`) pour mapper une adresse physique de registre matériel dans l'espace d'adresses virtuelles du noyau (libérée avec `iounmap()`).
_Avoid_: mmap()

**Kernel Panic**:
Le plantage critique et irrécupérable du noyau Linux (ex. si un timer logiciel se déclenche après le déchargement `rmmod` d'un module qui a oublié de le supprimer).
_Avoid_: Erreur de segmentation user space (segfault)

**Platform Driver**:
Modèle de driver Linux pour les périphériques intégrés au **SoC** (*System on Chip*, non découverts dynamiquement comme l'USB/PCI) : le noyau lit le **Device Tree**, associe le driver via `compatible` et appelle `probe()` (au chargement) puis `remove()` (au déchargement).
_Avoid_: Driver USB/PCI

**SPI** (Shared Peripheral Interrupt):
Famille d'interruptions matérielles du **GIC** réservée aux périphériques partagés (type `0` dans la propriété `interrupts = <0 41 4>` du **Device Tree**).
_Avoid_: Bus série SPI (*Serial Peripheral Interface*)

**`devm_`** (*Device Managed*):
Préfixe des fonctions noyau (`devm_kzalloc`, `devm_platform_ioremap_resource`, `devm_request_irq`) qui libèrent automatiquement les ressources associées à un périphérique juste après l'exécution de `remove()`.
_Avoid_: `kmalloc` / `kfree` manuel

**Wait Queue** (*file d'attente noyau*):
Mécanisme du noyau Linux (`wait_queue_head_t`) permettant à un processus en **User space** de dormir sans consommer de temps **CPU** (*Central Processing Unit*, via `wait_event_interruptible()`) jusqu'à ce qu'un gestionnaire d'**IRQ** le réveille (`wake_up_interruptible()`).
_Avoid_: Boucle `while` active (*busy waiting*)

**`pwrite()` / `pread()`** (*Positional Write / Read*):
Appels système **User space** qui écrivent ou lisent à un décalage (*offset*) précis d'un descripteur de fichier (ici les adresses des *sprites* et registres de contrôle dans `/dev/game`) sans modifier la position courante du curseur.
_Avoid_: `lseek()` suivi de `write()` non atomique
