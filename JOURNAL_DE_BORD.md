# Journal de bord — Bras robot STM32F103 + PCA9685

Liste des trucs à réparer, **dans l'ordre**. On ne touche pas aux poses tant que les étapes 1 à 3 ne sont pas validées : tant que l'angle demandé n'est pas l'angle obtenu, chaque pose réglée à la main sera à refaire.

Dernière revue du code : **2026-12-04 (soir)**. Le firmware compile **sans aucun warning** (3204 o de flash, 16 o de `.data`, 1032 o de `.bss`).

---

## Historique

### 2026-12-04
- ✅ **Bug « 90° → 160° à l'écran » corrigé** : `PCA9685_SetAngle` limite maintenant à 180 et divise par 180 → même unité que `ReadCanal`.
- ✅ `LCD_SendString` prend un `const char *`.
- ✅ Textes fixes de l'écran dans `static const char screen_static_info[4][21]`, positions dans `static const screen_loc screen_loc_arr[]`.
- ✅ Position du poids corrigée (`{22,1}` → `{15,1}`).
- ✅ **`LCD_ValueToString` écrite** (`src/lcd.c`) : remplit `len` chiffres de droite à gauche, saute le `.` (donc 198 sur `"-.--g"` → `1.98g`). Corrigé en route : boucle infinie (`uint8_t i >= 0`), `=` au lieu de `==`, `uint8_t` trop petit, départ à `len` au lieu de `len-1`.
- ✅ La boucle d'affichage ne convertit que les 6 valeurs numériques (i < 6), l'état (`"Repos"`) est affiché tel quel. Plus de lecture hors des tableaux `value_buff` / `len`.
- ✅ `value_buff` corrigé : plus de `090` / `055` (lus en octal).
- ✅ `buf_buff` supprimé → 0 warning.
- ✅ **Servos calibrés** à la main (`min`, `max`, `offset` par canal dans `servo_bound_array`) → valeurs validées, on peut faire les poses.
- 📝 Conception des poses choisie (point 9) : module `bras.c` qui envoie l'angle au PCA **et** le garde en RAM pour l'écran.
- 🔧 Hors projet : Copilot désactivé dans VS Code (`chat.disableAIFeatures` dans `~/.config/Code/User/settings.json`).
- 🧠 Leçons apprises (voir « À retenir » en bas) : ordre des arguments de `LCD_SetCursor`, `memcpy` fantôme avec `-nostdlib`, octal, `unsigned >= 0`, `=` vs `==`, flasher après chaque modif.

---

## 🟢 1. Unité des angles — FAIT (reste du ménage)

`SetAngle` et `ReadCanal` utilisent maintenant tous les deux des **degrés 0–180**.

Reste à faire :
- [ ] Doc de `PCA9685_SetAngle` : elle parle encore de `PCA9685_SERVO_MIN/MAX`, alors que le code utilise `servo_bound_array`.
- [ ] Doc de `PCA9685_ReadCanal` : elle dit « percent (0 to 100) », c'est faux, ce sont des degrés (0 à 180).
- [ ] Les anciennes poses (`repos`, `attraper`…) avaient été réglées **en pourcentage** : leurs valeurs ne sont plus valables, il faudra les re-mesurer (point 8).

---

## 🟢 2. Calibration des servos — FAIT

Les 5 servos ont été calibrés à la main : `servo_bound_array` (`src/PCA9685.c`) contient pour chaque canal `min`, `max` (en ticks) et un `offset`. Les valeurs sont validées sur le bras réel.

Reste (ménage, pas urgent) :
- [ ] `servo_bound_array` → `static const` (aujourd'hui il est visible depuis les autres `.c`).
- [ ] Supprimer `PCA9685_SERVO_MIN/MAX` dans `PCA9685.h` (plus utilisés, commentaires faux).
- [ ] Doc de `PCA9685_SetAngle` : mentionner `offset`.
- [ ] `offset` est ajouté **après** le calcul → le résultat peut dépasser `max` (canal 2 : jusqu'à 369 au lieu de 359). Vérifier que c'est voulu, sinon limiter à `max`.

---

## 🟡 3. Affichage des valeurs — FORMATAGE OK, PAS ENCORE BRANCHÉ

✅ `LCD_ValueToString(value, buf, len)` marche : les valeurs de test de `value_buff` (90, 55, 2, 125, 180, 198) s'affichent au bon endroit, avec le `°` et le `1.98g`.

Mais ce sont des **valeurs en dur** : l'écran n'affiche pas encore l'angle réel envoyé aux servos, ni un vrai poids.

**À faire :**
- [x] Écrire `LCD_ValueToString`.
- [x] Ne convertir que les valeurs numériques, pas l'état.
- [ ] Brancher les vraies valeurs : remplacer `value_buff` par les angles courants (voir ligne suivante) et, plus tard, le poids mesuré.
- [ ] `LCD_ValueToString` : si la valeur a plus de chiffres que `len` (ex. 1234 avec `len = 3`), le chiffre en trop est perdu sans rien dire → afficher `"???"` ou limiter la valeur.
- [ ] Supprimer `ADC_ValueToString` (`src/adc.c` + `include/adc.h`) : elle n'est plus utilisée, et elle est faite pour l'ancien format `"M1:000%"` (elle déborderait sur le nouveau).
- [ ] Afficher la **consigne gardée en RAM** (`static uint8_t current_angle[5]` mis à jour dans `SetAngle`) plutôt que de relire le PCA9685 : un servo n'a **aucun retour de position**, `ReadCanal` relit juste ce qu'on a écrit, et ça coûte 10 transactions I2C à chaque rafraîchissement. Garder `ReadCanal` pour le debug.
- [ ] `screen_variable_arr` → `static` (il est modifié dans la boucle, donc pas `const`). Aujourd'hui il est local, non `static`, et initialisé : il compile parce qu'il est petit, mais il peut faire réapparaître l'erreur `memcpy` dès qu'il grossit.

---

## 🟠 4. L'écran bloque le programme ~80 % du temps — NOUVEAU

Le LCD est très lent tel qu'il est codé :
- `LCD_Send4Bits` fait un `delay_ms(1)` → **2 ms par caractère**.
- `LCD_SetCursor` fait un `delay_ms(2)` en plus de la commande → **~4 ms par positionnement**.

Un rafraîchissement complet (7 positions + ~26 caractères) ≈ 7×4 + 26×2 ≈ **80 ms**, toutes les 100 ms. Pendant ce temps, rien d'autre ne tourne. Ça va **casser l'interpolation** (point 9), qui a besoin d'envoyer une consigne toutes les 20 ms.

**À faire :**
- [ ] Ajouter un `delay_us()` (boucle calibrée ou registre `VAL` du SysTick). L'impulsion EN n'a besoin que de ~1 µs, et une commande normale de ~40 µs.
- [ ] Retirer le `delay_ms(2)` de `LCD_SetCursor` (seuls clear/home ont besoin de ~2 ms).
- [ ] Ne réécrire une valeur que si elle a **changé** depuis le dernier affichage.
- [ ] Si `LCD_SetCursor` reçoit une position hors écran, ne pas l'ignorer sans rien dire : afficher un `!` ou renvoyer `false` (ce bug a déjà fait perdre du temps 3 fois).

---

## 🟠 5. Glitch possible quand on change un angle (`PCA9685_SetPWM`)

`SetPWM` fait **4 transactions I2C séparées** (ON_L, ON_H, OFF_L, OFF_H). Par défaut (MODE2.OCH = 0) le PCA9685 applique la nouvelle valeur **à chaque STOP**, donc entre l'écriture de OFF_L et de OFF_H la sortie a une valeur mélangée :
- passer de 0x0FF à 0x100 → écrit OFF_L = 0x00 → valeur transitoire **0x000** → pas d'impulsion pendant une période
- passer de 0x19A à 0x0CD → valeur transitoire 0x1CD → impulsion de 2,25 ms → petit à-coup

Avec l'interpolation on enverra des dizaines de consignes par seconde → ça deviendra visible.

**À faire :**
- [ ] Ajouter `I2C_WriteBuffer(addr, reg, const uint8_t *data, len)` dans `I2C.c`.
- [ ] Remettre le bit **AI** (auto-incrément) dans MODE1 à l'init (enlevé : `PCA9685_WAKE = 0x00`).
- [ ] `SetPWM` envoie les 4 octets en **une seule** transaction → mise à jour atomique.
- [ ] Vérifier avec `tools/i2c_live.py`.

---

## 🟠 6. Robustesse I2C / init

- [ ] `PCA9685_Init()` ignore les retours de `I2C_WriteRegister` et renvoie toujours `true` → propager les erreurs.
- [ ] Dans `main`, le test « I2C Error » est fait **après** `PCA9685_Init()` : tester d'abord, ou utiliser le retour de l'init.
- [ ] `return 1;` dans `main` sur du bare-metal : on sort dans le vide. Remplacer par `while(1){}`.
- [ ] `PCA9685_SetAngle` ne vérifie toujours pas `canal` → `canal >= 5` lit **hors du tableau** `servo_bound_array`. Ajouter le même test que dans `ReadCanal`.
- [ ] Pas de récupération si le bus reste bloqué (flag BUSY, SDA tenu bas après un reset en pleine trame) : si BUSY à l'init → 9 coups d'horloge sur SCL en GPIO, puis SWRST.
- [ ] `I2C_Stop()` ne remonte pas son timeout.

---

## 🟠 7. Alimentation des servos (à vérifier physiquement)

Pas du code, mais c'est souvent LA cause des comportements bizarres :
- [ ] Servos alimentés par le bornier **V+** du PCA9685, avec une alim séparée 5–6 V qui tient le courant (MG996R : jusqu'à ~1–2 A chacun au démarrage ou bloqué).
- [ ] **Masse commune** entre l'alim servos, le PCA9685 et la STM32.
- [ ] Gros condo (470–1000 µF) sur V+.
- Symptômes d'une alim trop faible : servo qui tremble, STM32 qui reset, LCD qui affiche n'importe quoi quand plusieurs moteurs bougent.

---

## 🟡 8. Ménage / petits bugs

Warnings du compilateur : ✅ plus aucun. Garder ça comme règle : **un warning = un bug probable** (la boucle infinie `uint8_t i >= 0` et le `if (a = b)` ont tous les deux été signalés par GCC avant de poser problème).

Autres :
- [ ] `main.c` : `ABS` et `ANGLE_THRESHOLD` ne servent plus.
- [ ] `main.c` : `value_buff` et `len` sont des `uint8_t` → un poids au-dessus de 255 (ex. 2.56 g = 256) ne tiendra pas. Passer en `uint16_t` quand on branchera le vrai capteur.
- [ ] `main.c` : `PCA9685_SetAngle(0, 0)` avant la boucle est un test → à retirer quand les poses seront en place.
- [ ] `ADC1_Init()` : pas d'attente après `ADON`, ni attente de fin de `RSTCAL` / `CAL` (attendre que les bits repassent à 0). Le temps d'échantillonnage par défaut (1,5 cycles) est court pour un potentiomètre → l'augmenter dans `SMPR2`. (Utile pour le capteur de poids.)
- [ ] `timer.c` : `PSC = 7999`, `ARR = 999` à 8 MHz → interruption **1 fois par seconde**. Pour l'interpolation il faut `ARR = 19` (20 ms), ou utiliser simplement `delay_millis()`.
- [ ] Ajouter `-ffreestanding` dans `CMakeLists.txt` : avec `-nostdlib`, ça évite que GCC remplace une boucle de copie par un `memcpy` si on passe un jour en `-O2`.

---

## 🔵 9. Poses + interpolation — EN COURS

Calibration OK (point 2) → on peut commencer les poses.

### Principe : UNE seule source de vérité pour les angles

Problème : un angle doit à la fois partir au PCA9685 **et** être gardé pour l'écran. Si on fait les deux à la main à chaque endroit, on finit forcément par en oublier un, et l'écran ment.

Solution : un petit module **`bras.c` / `bras.h`** qui est le **seul** à appeler `PCA9685_SetAngle`. Il garde l'angle actuel de chaque servo dans un tableau `static`. Tout le reste du code (poses, écran, plus tard l'interpolation) passe par lui.

```
main.c (poses, écran)  ──►  bras.c (angle_actuel[5], état)  ──►  PCA9685.c (I2C)
         ▲                                │
         └──────── bras_get_angle() ──────┘
```

- `PCA9685.c` reste un driver « bête » : il convertit un angle en ticks, c'est tout.
- L'écran **lit** `bras_get_angle(i)` → il affiche forcément ce qui a été envoyé. Plus besoin de `value_buff` pour les angles, ni de `ReadCanal` (10 transactions I2C en moins à chaque rafraîchissement).
- L'interpolation aura besoin de connaître l'angle de départ → c'est le même tableau.

### `bras.h`
```c
#define NB_SERVOS 5

typedef struct {
    const char *nom;              // affiché sur la ligne "Etat:"
    uint8_t     angle[NB_SERVOS]; // en degrés, 0 à 180
} pose_t;

void        bras_set_angle(uint8_t servo, uint8_t angle);
uint8_t     bras_get_angle(uint8_t servo);
void        bras_appliquer_pose(const pose_t *pose);
const char *bras_get_etat(void);
```

### `bras.c`
```c
static uint8_t     angle_actuel[NB_SERVOS];
static const char *etat = "Init";

void bras_set_angle(uint8_t servo, uint8_t angle)
{
    if (servo >= NB_SERVOS) return;
    if (angle > 180) angle = 180;
    PCA9685_SetAngle(servo, angle);
    angle_actuel[servo] = angle;          // envoi + sauvegarde au même endroit
}

uint8_t bras_get_angle(uint8_t servo)
{
    return (servo < NB_SERVOS) ? angle_actuel[servo] : 0;
}

void bras_appliquer_pose(const pose_t *pose)
{
    for (uint8_t i = 0; i < NB_SERVOS; i++)
        bras_set_angle(i, pose->angle[i]);
    etat = pose->nom;
}

const char *bras_get_etat(void) { return etat; }
```

### Les poses (en haut de `main.c`, ou dans un `poses.c`)
```c
static const pose_t POSE_REPOS    = { "Repos",    { 90, 40, 95, 90,  0 } };
static const pose_t POSE_ATTRAPER = { "Attraper", { ... } };
```
- `static const` → en flash, pas de `memcpy`. Le texte `"Repos"` n'est qu'un pointeur vers la flash.
- Une pose = une ligne → facile à régler et à comparer.

### Affichage
```c
for (uint8_t i = 0; i < NB_SERVOS; i++)
    LCD_ValueToString(bras_get_angle(i), screen_variable_arr[i], 3);
// poids : screen_variable_arr[5]
// état  : LCD_SendString(bras_get_etat());
```

### Points d'attention
- [ ] **Au démarrage**, `angle_actuel` vaut 0 mais les servos sont n'importe où → appliquer `POSE_REPOS` juste après `PCA9685_Init()` pour que l'écran dise vrai dès le départ.
- [ ] **Nom de l'état** : écrire `"Repos"` par-dessus `"Attraper"` laisse `"Reposper"`. Compléter avec des espaces jusqu'à la largeur du champ (colonne 8 → 19 = 12 caractères max), ou effacer le champ avant.
- [ ] `repos()` actuel bouge les servos **un par un** avec `delay_ms(1000)` entre chaque (5 s bloquées). Si l'ordre compte (ex. lever le bras avant de tourner la base), ce sera géré par les étapes de séquence ci-dessous, puis par l'interpolation, pas par des `delay_ms`.
- [ ] Plus tard, `bras_set_angle` pourra aussi refuser les angles hors des limites mécaniques de chaque articulation.

### Une séquence = une liste d'étapes
```c
typedef struct {
    const pose_t *pose;
    uint16_t duree_ms;   // temps pour atteindre cette pose
} etape_t;

static const etape_t SEQ_PRENDRE_POSER[] = {
    { &POSE_REPOS,      1000 },
    { &POSE_DEPL_BLOC,   800 },
    { &POSE_ATTRAPER,    400 },
    { &POSE_VERS_BAL,   1000 },
    { &POSE_DESCENDRE,   500 },
    { &POSE_LACHER,      300 },
    { &POSE_REPOS,      1000 },
};
```

### Interpolation (non bloquante)
Toutes les ~20 ms (une période servo, inutile d'aller plus vite), dans la boucle principale :
```
t = (now - debut_etape) / duree      // entre 0 et 1
t = t*t*(3 - 2*t)                    // "smoothstep" : démarre et s'arrête en douceur
pour chaque servo i :
    angle_i = depart_i + (cible_i - depart_i) * t
    SetAngle(i, angle_i)
si t >= 1 → étape suivante (depart = cible actuelle)
```
- Tous les servos partent et arrivent **en même temps** → mouvement propre, moins de pic de courant.
- Calculer en entiers (×1000 ou en µs) pour éviter les floats sur le Cortex-M3.
- Si on utilise TIM2 : l'interruption ne fait que lever un flag, l'I2C se fait dans `main` (pas d'I2C dans une interruption alors que `main` en fait aussi).
- L'affichage LCD doit être rapide (point 4), sinon il retarde les pas d'interpolation.
- Bonus : interpoler en **µs** plutôt qu'en degrés → plus de résolution.
- L'état affiché à l'écran (`"Repos"`, `"Attrape"`…) peut venir de l'étape en cours.

---

## Ordre conseillé

1. Point 7 (alim) — 10 min de vérif.
2. Point 3 (brancher les vrais angles sur l'affichage, depuis la RAM) — rapide, et ça permet de voir ce qu'on fait.
3. Point 9, partie 1 : module `bras.c` + poses en `pose_t` + affichage branché dessus (ça règle aussi le point 3).
4. Point 4 (LCD rapide) — indispensable avant l'interpolation.
5. Point 5 (écriture PCA atomique).
6. Point 9, partie 2 : séquences + interpolation.
7. Points 1, 2 (ménage), 6 et 8.

---

## À retenir (pièges déjà rencontrés)

- **`LCD_SetCursor(ligne, colonne)`** : la ligne est en **premier** (0–3), la colonne en second (0–19). `screen_loc` est en `{x, y}` = `{colonne, ligne}`, donc on appelle `LCD_SetCursor(loc.y, loc.x)`. Une position hors écran est **ignorée sans rien dire** et le texte s'écrit à la suite du précédent.
- **Erreur `undefined reference to memcpy`** : avec `-nostdlib`, un tableau ou une struct **initialisé dans une fonction** sans `static` est recopié par GCC avec `memcpy`, qui n'existe pas.
  - Ne change jamais → `static const` (reste en flash).
  - Modifié ensuite → `static`.
  - Tampon sans valeur de départ (`char buf[12];`) → peut rester local.
  - `strcpy`, `strlen`, `sprintf`… ne sont pas disponibles non plus.
- **Un nombre qui commence par `0` est en octal** : `090` ne compile pas (9 n'existe pas en base 8), et `055` compile mais vaut **45**. Les zéros à gauche, c'est pour l'affichage, pas pour le code.
- **Un `unsigned` (`uint8_t`, `uint16_t`…) n'est jamais négatif** : `for (uint8_t i = n; i >= 0; i--)` ne s'arrête jamais (0 - 1 = 255). Pour une boucle qui descend, utiliser un type signé (`int`).
- **`if (a = b)` au lieu de `if (a == b)`** : ça affecte au lieu de comparer, et la condition est presque toujours vraie.
- **Taille des types** : `uint8_t` = 0 à 255. Mettre une valeur plus grande dedans la tronque sans rien dire (300 → 44).
- **Tableaux parallèles** (`value_buff`, `len`, `screen_loc_arr`…) : vérifier qu'ils ont tous le même nombre de cases que la boucle qui les parcourt. Sinon on lit n'importe quoi en dehors du tableau.
- **`"\xDF"`** avale tous les caractères hexadécimaux qui suivent : `"\xDFC"` ne compile pas. Écrire `"\xDF" "C"`.
- **Recompiler ET reflasher** après chaque modif : `cmake --build build && cmake --build build --target flash`.
