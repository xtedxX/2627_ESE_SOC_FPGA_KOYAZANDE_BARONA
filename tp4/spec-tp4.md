# Spécification — TP4 : Jeu Casse-Brique à Deux Joueurs sur SoC FPGA (DE10-Nano)

## Problem Statement

Sur la carte DE10-Nano (Intel/Altera Cyclone V **SoC** *System on Chip*), les travaux pratiques précédents ont permis de construire un système Linux embarqué complet (**U-Boot**, noyau Linux, système de fichiers Debian) et de valider des périphériques simples en **User space** et **Kernel space** (accès registres, interruptions matérielles **IRQ**, *Interrupt Request*). Il manque maintenant un projet de synthèse complet combinant des **IP** (*Intellectual Property*) **FPGA** (*Field-Programmable Gate Array*) personnalisées à double domaine d'horloge, des pilotes Linux (**Platform Driver** réentrant et synchronisation par **Wait Queue**), et une application interactive en **User space** à 60 images par seconde avec sortie vidéo **HDMI** (*High-Definition Multimedia Interface*) et entrées physiques (encodeurs rotatifs, boutons poussoirs, **LED** *Light-Emitting Diode*).

## Solution

Construire un jeu vidéo de type casse-brique à deux joueurs (modes compétitif face-à-face haut/bas et coopératif) affiché en **720p60** (`1280 × 720 @ 60 Hz`) sur **HDMI**, piloté par deux encodeurs en quadrature et leurs boutons poussoirs sur la carte d'extension TELECRAN, et affichant les scores/vies à l'écran et sur les 10 **LED**s de la carte. L'architecture sépare clairement :
1. Le matériel **FPGA** (génération vidéo **HDMI**, lecture des deux encodeurs, **IP** *Sprites* à 64 rectangles avec double banque de registres sur **VSync**, *Vertical Synchronization*, et gestion des boutons/**LED**s),
2. Deux **Modules noyau** Linux distincts exposant `/dev/encoder0`, `/dev/encoder1` et `/dev/game`,
3. Un programme C en **User space** cadencé sur l'interruption **VSync** via `read()` et `pwrite()`/`pread()`.

## User Stories

1. En tant que joueur, je veux tourner l'encodeur gauche ou droit pour déplacer ma raquette de manière fluide et proportionnelle à la vitesse de rotation, afin de contrôler précisément le renvoi de la balle.
2. En tant que développeur noyau, je veux qu'un unique **Platform Driver** gère les deux instances matérielles d'encodeur sans état global partagé, afin que `/dev/encoder0` et `/dev/encoder1` restent indépendants et sûrs face à la réentrance lors de `probe()`.
3. En tant que programme de jeu en **User space**, je veux lire le delta signé sur 32 bits (`int32_t`) depuis `/dev/encoder0` et `/dev/encoder1` avec remise à zéro automatique côté matériel, afin d'intégrer directement le déplacement à chaque image sans calcul d'overflow.
4. En tant que développeur **FPGA**, je veux générer une horloge pixel à 74,25 MHz via une **PLL** (*Phase-Locked Loop*) et configurer l'émetteur vidéo **ADV7513** en **I2C** (*Inter-Integrated Circuit*) depuis le **FPGA**, afin d'obtenir une sortie **HDMI** **720p60** autonome.
5. En tant que développeur **FPGA**, je veux pouvoir afficher une mire **RGB** (*Red Green Blue*) générée depuis les coordonnées `(x, y)` avant d'intégrer l'**IP** *Sprites*, afin de valider isolément la chaîne **PLL** + générateur vidéo + **I2C** sur un écran physique.
6. En tant que programme de jeu en **User space**, je veux disposer de jusqu'à 64 **Sprites** rectangulaires (position `x`/`y`, taille `width`/`height`, couleur **RGB** 24 bits) sans gérer de *framebuffer* en **DDR3** (*Double Data Rate 3*), afin de dessiner raquettes, balle, briques et indicateurs de score à faible coût matériel.
7. En tant que programme de jeu en **User space**, je veux masquer un **Sprite** (par exemple une brique détruite) simplement en mettant sa largeur ou sa hauteur à zéro, afin de ne pas gaspiller de registres de contrôle supplémentaires.
8. En tant que programme de jeu en **User space**, je veux que l'indice de **Sprite** le plus faible soit prioritaire lors d'un chevauchement (fond noir par défaut), afin de garantir que la balle reste toujours visible devant les autres éléments.
9. En tant que joueur, je veux une image sans déchirement (*tearing*) ni clignotement, même lorsque le **HPS** (*Hard Processor System*) met à jour plusieurs **Sprites** en cours de rafraîchissement, afin d'avoir un rendu vidéo propre.
10. En tant que développeur **FPGA**, je veux que les écritures du bus **Avalon-MM** (*Avalon Memory-Mapped*) à 50 MHz soient stockées dans une banque d'écriture et basculées de façon atomique vers la banque d'affichage au début du **VSync** (74,25 MHz) via un ordre `COMMIT`, afin de résoudre proprement le **CDC** (*Clock Domain Crossing*).
11. En tant que développeur noyau, je veux que l'**IP** *Sprites* émette une **IRQ** au début de chaque **VSync** et fournisse un registre d'acquittement relu après écriture, afin de réveiller la **Wait Queue** du driver à 60 Hz sans perte d'interruption.
12. En tant que programme de jeu en **User space**, je veux bloquer dans `read()` sur `/dev/game` jusqu'au prochain **VSync** et recevoir le numéro de *frame* courant, afin de cadencer la boucle de jeu exactement à 60 Hz sans attente active (*polling* **CPU**, *Central Processing Unit*).
13. En tant que programme de jeu en **User space**, je veux que chaque descripteur ouvert (`open()`) sur `/dev/game` conserve son propre compteur `last_seen`, afin que deux lecteurs concurrents ne se volent pas de *frames* et que deux `read()` consécutifs ne retournent jamais la même *frame*.
14. En tant que programme de jeu en **User space**, je veux pouvoir utiliser `O_NONBLOCK` (`-EAGAIN`) et `poll()` (`EPOLLIN`) sur `/dev/game`, afin d'intégrer l'attente de *frame* dans une boucle d'événements non bloquante si besoin.
15. En tant que programme de jeu en **User space**, je veux détecter d'éventuelles *frames* manquées grâce au saut du compteur renvoyé par `read()`, afin de mesurer ou compenser un ralentissement applicatif.
16. En tant que programme de jeu en **User space**, je veux mettre à jour sélectivement les **Sprites** modifiés et déclencher `COMMIT` via **`pwrite()`** sur `/dev/game`, sans pouvoir accéder aux registres sensibles d'acquittement ou de masquage d'**IRQ**, afin de préserver la sécurité du noyau.
17. En tant que joueur, je veux utiliser les boutons poussoirs des deux encodeurs pour lancer la balle, mettre la partie en pause ou redémarrer une manche, afin de contrôler le déroulement du jeu sans clavier **SSH** (*Secure Shell*).
18. En tant que programme de jeu en **User space**, je veux lire l'état des deux boutons poussoirs via **`pread()`** sur `/dev/game`, afin d'éviter de multiplier les **IP** **PIO** (*Parallel Input/Output*) et les fichiers de périphériques.
19. En tant que joueur, je veux voir les vies restantes ou le score des deux joueurs sur les 10 **LED**s de la carte TELECRAN en plus des barres de score affichées à l'écran, afin d'avoir un retour matériel immédiat sur la carte.
20. En tant que joueur, je veux pouvoir lancer le jeu en mode compétitif face-à-face (une raquette en haut, une raquette en bas, mur de briques au centre) par défaut ou en mode coopératif (deux raquettes en bas face à un mur de briques en haut) via un argument en ligne de commande, afin de varier les parties à deux.

## Implementation Decisions

- **Base matérielle et intégration Quartus / Platform Designer** : Le projet repart du **GHRD** (*Golden Hardware Reference Design*) du TP3 sur le **Bridge** léger `lwhps2fpga`. Le générateur de *timings* vidéo **720p60** (horloge pixel 74,25 MHz issue d'une **PLL**) et le configurateur **I2C** de l'**ADV7513** restent dans le *top-level* matériel, ce qui permet de valider l'affichage autonome avec une mire **RGB** avant de raccorder par conduit l'**IP** *Sprites*.
- **IP Encodeurs** : Deux instances indépendantes du périphérique **Avalon-MM** d'encodeur en quadrature (registre unique 32 bits, `readLatency = 0`, remise à zéro à la lecture, anti-rebond matériel intégré) sont instanciées dans le **SoC**. Les boutons poussoirs physiques n'étant pas gérés par cette **IP**, ils sont câblés sur l'**IP** *Sprites*.
- **Plan d'adressage de l'IP Sprites (2 Ko sur Avalon-MM)** :
  - `0x000`–`0x3FF` : 64 **Sprites** × 4 mots de 32 bits (16 octets par *sprite* pour simplifier le décodage : `+0x00` = `(x, y)` sur `2×16 bits`, `+0x04` = `(width, height)` sur `2×16 bits`, `+0x08` = couleur **RGB** 24 bits, `+0x0C` = réservé).
  - `0x400` (`REG_COMMIT`) : écriture de `1` pour demander le basculement des registres au prochain **VSync**.
  - `0x404` (`REG_IRQ_ACK`) : écriture de `1` pour acquitter l'**IRQ** *frame*, suivie d'une relecture côté driver pour garantir le départ de l'écriture sur le bus avant de quitter le *handler*.
  - `0x408` (`REG_IRQ_MASK`) : activation/masquage de l'**IRQ** *frame*.
  - `0x40C` (`REG_BUTTONS`, lecture seule) : état des boutons poussoirs gauche et droit (bits 0 et 1).
  - `0x410` (`REG_LEDS`, lecture/écriture) : pilotage des 10 **LED**s de la carte TELECRAN (bits 0..9).
- **Pipeline pixel et CDC de l'IP Sprites** : Double banque de registres (banque d'écriture à 50 MHz, banque d'affichage à 74,25 MHz) avec transfert synchronisé sur l'impulsion `new_frame` du **VSync** via synchronisation à deux bascules sur le signal de validation `COMMIT`. Un étage de registre est ajouté sur la sortie **RGB** (aligné avec `PIXEL_LATENCY = 1` du générateur vidéo). Priorité croissante (`sprite 0` prioritaire), masquage si `width == 0` ou `height == 0`, fond noir `0x000000`.
- **Module noyau encodeurs (`encoder.ko`)** : **Platform Driver** unique associé via le **Device Tree** aux deux nœuds d'encodeurs. Chaque appel à `probe()` alloue une structure privée via **`devm_`** (`devm_kzalloc`) et enregistre un périphérique caractère numéroté dynamiquement (`/dev/encoder0`, `/dev/encoder1`) sans variable globale mutable partagée. `read()` renvoie un `int32_t` binaire (4 octets).
- **Module noyau jeu/sprites (`game_sprites.ko`)** : **Platform Driver** exposant un unique périphérique `miscdevice` (`/dev/game`).
  - `open()` alloue une structure par descripteur contenant un pointeur vers le périphérique et `last_seen` initialisé au compteur courant de *frames* (libéré dans `release()`).
  - `read()` dort sur `wait_event_interruptible()` tant que le compteur atomique de *frames* égale `last_seen`, gère `O_NONBLOCK` (`-EAGAIN`) et `-ERESTARTSYS`, puis renvoie la `u32` courante. `poll()` implémente `poll_wait()` et retourne `EPOLLIN | EPOLLRDNORM`.
  - `write()` (utilisé via **`pwrite()`**) vérifie l'alignement sur 4 octets et restreint la plage d'offsets autorisée aux **Sprites** (`0x000`–`0x3FF`), à `REG_COMMIT` (`0x400`) et à `REG_LEDS` (`0x410`), en interdisant l'accès direct à `REG_IRQ_ACK` et `REG_IRQ_MASK`.
  - `read` ou `pread()` sur les offsets contrôles : l'attente **VSync** se fait par `read()` à offset 0 (`len == 4`), tandis que **`pread()`** à l'offset `0x40C` permet de lire `REG_BUTTONS` sans bloquer sur la **Wait Queue**.
- **Application User space (`breakout`)** : Binaire C acceptant un argument **CLI** (*Command-Line Interface*) pour choisir le mode (`vs` compétitif haut/bas par défaut, ou `coop` coopératif deux raquettes en bas). Boucle principale à 60 Hz : `read()` de la *frame* -> lecture des deux encodeurs et de `REG_BUTTONS` (avec anti-rebond logiciel sur front) -> mise à jour physique (balle, collisions raquettes/briques/murs, score, vies) -> **`pwrite()`** des *sprites* modifiés + `REG_LEDS` -> `pwrite()` sur `REG_COMMIT`.

## Testing Decisions

Les tests valident uniquement le comportement externe aux 4 coutures (*testing seams*) définies sur la carte DE10-Nano, sans dépendre de l'implémentation interne :
- **Couture 1 (`/dev/encoder0` et `/dev/encoder1`)** : Un utilitaire de test en **User space** ouvre les deux périphériques, lit des `int32_t` pendant la rotation physique de chaque encodeur et vérifie le signe, l'incrément/décrément, la remise à zéro entre deux lectures et l'absence d'interférence entre les deux instances.
- **Couture 2 (Sortie vidéo HDMI 720p60)** : Test *stand-alone* avec mire **RGB** fonction de `(x, y)` sur moniteur **HDMI** ; vérification de la stabilité de l'image `1280 × 720 @ 60 Hz` et de l'état `ready` de la configuration **I2C**.
- **Couture 3 (`/dev/game`)** : Un programme de test C vérifie que `read()` bloque jusqu'au **VSync** (~16,67 ms) et retourne des numéros de *frame* strictement croissants, que `O_NONBLOCK` renvoie `-EAGAIN` quand aucune nouvelle *frame* n'est prête, que **`pwrite()`** d'un *sprite* + `REG_COMMIT` affiche un rectangle exact à l'écran sans *tearing*, que **`pwrite()`** sur `REG_LEDS` allume les **LED**s `LED0..LED9`, et que **`pread()`** sur `REG_BUTTONS` reflète l'état de `LEFT_PB` et `RIGHT_PB`.
- **Couture 4 (Application `breakout` complète)** : Tests manuels de bout en bout sur carte dans les deux modes (`vs` et `coop`) : déplacement des raquettes, lancement/pause par boutons poussoirs, rebonds, destruction des briques, mise à jour des barres de score à l'écran et des **LED**s TELECRAN.

## Out of Scope

- Utilisation de l'accéléromètre `ADXL345` présent sur la carte TELECRAN.
- Génération audio sur **HDMI** (seule la vidéo **RGB** 24 bits est gérée).
- Rendu de texte par police bitmap ou *framebuffer* complet en **DDR3** (les scores et vies utilisent uniquement des **Sprites** rectangulaires et les **LED**s).
- Multijoueur en réseau ou sauvegarde persistante des scores sur carte SD.

## Further Notes

- L'ensemble des termes techniques associés est maintenu à jour dans le glossaire du projet.
- L'intégration suit strictement l'ordre incrémental de validation : Encodeurs -> **HDMI** autonome -> **IP** *Sprites* + driver `/dev/game` -> Jeu `breakout`.
