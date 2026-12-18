# TP4 : Projet de synthèse

**Objectif :** Jeu vidéo type casse-brique à deux joueurs, piloté par les deux encodeurs de la carte avec sortie sur HDMI.

**Découpage :** 
1. FPGA :
    * Encodeurs (code fourni),
    * Driver HDMI et config I2C (vu en 2A, code fourni),
    * PLL à générer
    * Gestion des "sprites" : écriture depuis le HPS, lecture depuis le FPGA avec l'aide des x/y du FPGA (à écrire!) ;
2. Driver Linux :
    * Interruption frame,
    * Accès au sprites ;
3. Code user :
    * Logique du jeu : déplacement de la balle, collisions,
    * Attendre les nouvelles frames avec un `read()` débloqué par interruption ;

## Étape 1 : Lecture des encodeurs

* Un periphérique avalon-MM permet de lire le delta d'un encodeur,
    * Se remet à zéro à chaque mesure ;
* 2 instances dans le SOC pour 2 encodeurs ;
* Un driver unique pour deux composants identiques,
    * 1 platform device _probé_ deux fois, attention à la réentrance ;
* Lecture d'un fichier par encodeur (/dev/encoder0 et /dev/encoder1).

## Étape 2 : Contrôleur HDMI en stand-alone

* Configurer une pll à 74,25MHz,
* Ajouter la configuration I2C,
* Tester avec une mire x,y -> RGB.

## Étape 3 : IP Sprites

* Chaque sprite est définie par ses coordonnées (2x16 bits), sa taille (2x16 bits) et sa couleur (24 bits),
    * Pas de bitmap, juste un rectangle de couleur unie,
    * Reserver 4 adresses pour 1 sprite pour simplifier le décodage ;
* Jusqu'à 64 sprites (= 1KB d'espace adressable, 704B réel),
    * Stocker dans des registres pour l'affichage,
    * Penser à ajouter des registres de contrôle : on peut augmenter l'espace d'adressage,
* Deux domaines d'horloge (50 MHz Avalon, horloge pixel) : 
    * Penser à la synchronisation

## Étape 4 : Le jeu

* Boucle d'une frame : `read()` frame -> lire les deux encodeurs -> -> écrire les sprites,


## Annexe 1 : Attendre interruption en user

* Le handler acquitte, incrémente un compteur et réveille la file d'attente,
* `read()` dort (`wait_event_interruptible`) jusqu'à la prochaine frame et renvoie le numéro de frame,
* Un `last_seen` **par descripteur ouvert** (struct allouée dans `open()`), sinon deux lecteurs se volent les frames,
* Le premier `read()` après `open()` attend la frame _suivante_ ; deux `read()` ne rendent jamais la même frame,
* Si le programme est trop lent, le numéro saute : on peut compter les frames manquées,
* `O_NONBLOCK` → `-EAGAIN` ; `poll()` pour l'intégrer dans une boucle d'événements.

### Côté driver

```C
struct game_dev {
    void __iomem *regs;
    wait_queue_head_t wq;
    atomic_t frame;              // compteur de frames (incrémenté dans le handler)
    struct miscdevice misc;
};

struct game_file {               // une par open()
    struct game_dev *dev;
    u32 last_seen;
};

static irqreturn_t frame_irq_handler(int irq, void *dev_id) {
    struct game_dev *dev = dev_id;

    iowrite32(1, dev->regs + REG_IRQ_ACK);   // acquitter, comme edgecapture au TP3
    ioread32(dev->regs + REG_IRQ_ACK);       // relire : l'écriture est partie avant de quitter le handler (irq niveau)
    atomic_inc(&dev->frame);
    wake_up_interruptible(&dev->wq);         // autorisé en contexte d'interruption
    return IRQ_HANDLED;
}

static int game_open(struct inode *i, struct file *f) {
    struct game_dev *dev = container_of(f->private_data, struct game_dev, misc);
    struct game_file *gf = kzalloc(sizeof(*gf), GFP_KERNEL);

    if (!gf)
        return -ENOMEM;
    gf->dev = dev;
    gf->last_seen = atomic_read(&dev->frame);   // le premier read() attend la frame suivante
    f->private_data = gf;
    return 0;
}

static int game_release(struct inode *i, struct file *f) {
    kfree(f->private_data);
    return 0;
}

static ssize_t game_read(struct file *f, char __user *buf, size_t len, loff_t *off) {
    struct game_file *gf = f->private_data;
    struct game_dev *dev = gf->dev;
    u32 cur;

    if (atomic_read(&dev->frame) == gf->last_seen) {
        if (f->f_flags & O_NONBLOCK)
            return -EAGAIN;
        if (wait_event_interruptible(dev->wq, atomic_read(&dev->frame) != gf->last_seen))
            return -ERESTARTSYS;             // Ctrl-C pendant l'attente
    }
    cur = atomic_read(&dev->frame);
    gf->last_seen = cur;
    return copy_to_user(buf, &cur, sizeof(cur)) ? -EFAULT : sizeof(cur);
}

static __poll_t game_poll(struct file *f, poll_table *wait) {
    struct game_file *gf = f->private_data;
    poll_wait(f, &gf->dev->wq, wait);
    return (atomic_read(&gf->dev->frame) != gf->last_seen) ? EPOLLIN | EPOLLRDNORM : 0;
}
```

### Côté user

```C
uint32_t frame;
while (running) {
    read(fd, &frame, sizeof frame);   // dort jusqu'au prochain vsync
    update_game();                    // balle, collisions, lecture des encodeurs
    write_sprites();                  // pwrite() des sprites modifiés
    commit();                         // écrire COMMIT : appliqué au blanking suivant
}
```

## Annexe 2 : Contraintes carte TELECRAN

J2 correspond à GPIO0
J1 correspond à GPIO1

### LEDs
| Nom  | GPIO  | FPGA |
| :--- |:-----:| ----:|
| LED0 | J1:5  | AG28 |
| LED1 | J1:7  | AE25 |
| LED2 | J1:9  | AG26 |
| LED3 | J1:13 | AG25 |
| LED4 | J1:17 | AG23 |
| LED5 | J1:21 | AH21 |
| LED6 | J1:25 | AF22 |
| LED7 | J1:27 | AG20 |
| LED8 | J1:33 | AG18 |
| LED9 | J1:37 | AG15 |

### Encodeurs
| Nom      | GPIO  | FPGA |
| :------- |:-----:| ----:|
| LEFT_PB  | J1:10 | AH27 |
| LEFT_A   | J1:8  | AF27 |
| LEFT_B   | J1:6  | AF28 |
| RIGHT_PB | J2:40 | AA11 |
| RIGHT_A  | J2:38 | AA26 |
| RIGHT_B  | J2:39 | AA13 |

### ADXL345
| Nom  | GPIO  | FPGA |
| :--- |:-----:| ----:|
| INT1 | J2:33 | Y18  |
| INT2 | J2:34 | Y17  |
| nCS  | J2:32 | W14  |
| SCL  | J2:37 | Y11  |
| SDA  | J2:36 | AB26 |
| SDO  | J2:35 | AB25 |
