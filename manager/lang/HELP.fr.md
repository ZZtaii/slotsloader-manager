<!--
In-app Help (gear → Help, F1). Parsed by src/HelpDocument.cs and shown by the Help page. Format:
  # Group            a group in the topic list
  ## Topic           an article
  > Lead.            one line right after the topic title, shown muted under it
  ### Heading        a heading inside the article
  - Item             a list item
  !! TITLE: text     an accent note card
  plain lines        paragraphs (a blank line ends one)
Inline: `code` for files, folders, commands and setting names; **bold** for UI labels and menu paths;
[[Topic]] links to another topic, [[Topic#Heading]] to a heading in it, [[Topic|shown text]] with other text.
-->


# Démarrer

## Premiers pas
> Ce que fait le Manager, et votre première installation en quelques clics.

Le Manager installe des mods Street Fighter 6 depuis vos propres dossiers de mods : archives ZIP, RAR et 7Z ou simples dossiers. Pour chaque mod, vous choisissez le mode d'installation sous **MODE**, à côté de l'aperçu du mod :

- **Tenue ajoutée** ajoute le mod comme nouvel emplacement de tenue grâce à Slotsloader. La tenue d'origine reste dans le jeu.
- **Remplacer l'original** écrase les fichiers du jeu, comme le font les gestionnaires de mods externes. Les mods utilitaires (scripts REFramework, plugins, Slotsloader lui-même) s'installent toujours ainsi.

### Premier démarrage
- Au premier démarrage, le Manager cherche SF6 via Steam et ajoute comme bibliothèque le dossier de mods de votre gestionnaire de mods externe s'il en trouve un. Ce qu'il ne trouve pas, la page Bibliothèque le demande : **Choisir le dossier** pour le jeu, **Ajouter un dossier** pour vos mods. Les deux se trouvent aussi dans **Réglages → Général**, où vous pouvez également coller un chemin ou déposer des dossiers.
- Ajoutez comme bibliothèque de mods chaque dossier où vous rangez vos mods téléchargés.
- Beaucoup de commandes expliquent ce qu'elles font quand vous laissez la souris dessus, comme les deux côtés de **MODE**. Cette aide s'ouvre à tout moment avec F1 ou **Engrenage → Aide**.

### Votre première tenue ajoutée
- Ouvrez la **Bibliothèque** et choisissez un mod. Ctrl+F lance la recherche, et Entrée ouvre le premier résultat. Vous pouvez aussi déposer une archive ou un dossier sur la fenêtre. Ctrl+Maj+C copie le chemin du mod sélectionné.
- Faites glisser l'espace à côté de la liste des mods ou des détails pour changer leur largeur ; double-cliquez dessus pour revenir à la largeur automatique. Les fenêtres comme **Ordre de chargement** gardent la taille que vous leur donnez.
- **Filtres** affiche une vignette pour chaque combattant. Le curseur règle la taille des vignettes (ou maintenez Ctrl et tournez la molette de la souris). Pour y voir les images d'un mod de portraits sans l'installer, faites un clic droit sur le mod et choisissez **Utiliser ses portraits ici** ; un clic droit sur une vignette permet de revenir en arrière.
- La recherche trouve aussi les mods selon leur contenu : `color pack` liste les packs de couleurs (les mods faits surtout de fichiers de couleurs, quel que soit leur nom), et `cmd` liste tous les mods qui ont des fichiers de couleurs, les packs de couleurs en premier.
- Cochez les options voulues. Dans les groupes marqués **Obligatoire**, un choix est coché pour vous.
- **Fichiers principaux** signale une option reconnue à son nom : elle est cochée pour vous, mais pas obligatoire.
- Pour composer à votre goût, décochez ce que vous voulez, même ce que le mod indique comme obligatoire. Une ligne sous l'image d'aperçu affiche « Peut ne pas fonctionner sans » suivi de son nom, et **Installer** fonctionne quand même.
- Sous **MODE**, choisissez **Tenue ajoutée**. Si REFramework ou Slotsloader manque, un bouton en dessous les installe ; **Installer** attend qu'ils soient là. Si votre gestionnaire de mods externe a installé REFramework, installez-le ou mettez-le à jour depuis celui-ci.
- Vérifiez **PERSONNAGE** et **NOM DE LA TENUE**, puis cliquez sur **Installer** (ou appuyez sur Espace).
- Un mod pour plusieurs combattants s'installe en une tenue pour chacun : **PERSONNAGE** affiche alors « Les 9 combattants ». Choisissez-y un combattant pour n'installer que sa tenue.
- Cliquez sur **Lancer SF6**. Les nouvelles tenues apparaissent sur l'écran de sélection des personnages une fois SF6 démarré.

Vous utilisez aussi un gestionnaire de mods externe ? Lisez ensuite [[Using it with your mod manager|Avec votre gestionnaire de mods]].

## Avec votre gestionnaire de mods
> Gardez votre gestionnaire de mods externe si vous le souhaitez : le Manager fonctionne à côté.

Le Manager ne touche pas aux mods de ce gestionnaire. Rien à basculer : Tenue ajoutée et Remplacer l'original se choisissent pour chaque mod.

### Tant que votre gestionnaire de mods a des mods installés
- Les installations en **Tenue ajoutée** fonctionnent normalement.
- Slotsloader, Native Core et REFramework s'installent aussi ici. Si votre gestionnaire de mods a installé REFramework ou Native Core, mettez-les plutôt à jour depuis celui-ci.
- **Remplacer l'original** est désactivé. Les mods PAK et les autres mods utilitaires attendent aussi, pour que deux gestionnaires ne modifient jamais les mêmes fichiers du jeu.
- La page Installés liste ses mods en lignes **Gestionnaire de mods externe**, marquées « à désinstaller là-bas ». Le Manager ne les désinstalle pas un par un : utilisez votre gestionnaire de mods pour cela. Seul **Restaurer le jeu d'origine** les retire tous.

### Tant que votre gestionnaire de mods est ouvert
L'en-tête affiche « ● Gestionnaire ouvert ». Si vos remplacements utilisent la méthode PAK, les installations PAK et toute modification sur la page Installés attendent que vous le fermiez ; un bandeau en haut de la page le signale. Les tenues ajoutées, les remplacements en fichiers libres et les nouvelles installations de mods utilitaires se font quand même. Le retrait d'un PAK orphelin et Restaurer le jeu d'origine attendent toujours.

### Conseils
- N'installez pas le même mod dans les deux gestionnaires.
- Le dossier de mods de votre gestionnaire peut faire partie de vos **Bibliothèques de mods**, pour que les mêmes téléchargements apparaissent ici.
- **Réglages → Fichiers du jeu et remplacements → Importer un préréglage .prt** reprend un préréglage de votre gestionnaire de mods. Chaque ligne est une entrée du préréglage, numérotée dans l'ordre du préréglage ; décochez une ligne pour laisser cette entrée de côté. Les entrées suivantes l'emportent sur les fichiers de remplacement partagés. L'import active les remplacements sélectionnés en haut de la liste Installés. Quand plusieurs archives correspondent à une entrée, double-cliquez sur la ligne pour en choisir une ; d'ici là, elle est ignorée. Un même téléchargement présent dans deux bibliothèques compte comme une seule correspondance.

### Tout transférer vers le Manager
**Réglages → Fichiers du jeu et remplacements → Migrer les mods installés** transfère ici les mods actifs de votre gestionnaire de mods, en remplacements, dans le même ordre. Son dossier de mods doit faire partie de vos **Bibliothèques de mods**.

**1. Vérifier.** Les mods sont listés dans l'ordre d'installation : un mod installé plus tard l'emporte sur les fichiers partagés. Pour **À vérifier**, utilisez **Trouver l'archive** ou **Trouver le dossier** pour désigner son téléchargement. Choisissez ensuite **Lancer la migration** : le Manager vérifie chaque fichier par rapport au jeu et enregistre le plan. Rien n'est encore désinstallé.

**2. Désinstaller là-bas.** Quand il affiche **Votre configuration est enregistrée**, choisissez **Uninstall all mods** (Désinstaller tous les mods) dans votre gestionnaire de mods et fermez-le. Fermez aussi SF6.

**3. Installer ici.** Le Manager continue seul : il vérifie que les fichiers d'origine du jeu sont revenus, puis installe les mods. Le dernier de la liste arrive en haut de la liste Installés.

- Vous avez fermé la fenêtre ? Utilisez **Reprendre la migration** au même endroit. Gardez les téléchargements jusqu'à la fin.
- **Oublier le plan** supprime le plan enregistré. Les mods déjà désinstallés là-bas ne sont pas réinstallés.
- **Migration impossible** : un mod installé en PAK de patch numéroté, ou avec une autre méthode d'installation. Désinstallez-le d'abord là-bas, puis installez-le ici vous-même.

# En détail

## Remplacer l'original
> Écraser les fichiers du jeu, avec une vérification préalable et une restauration exacte à la désinstallation.

Choisissez un mod puis **Remplacer l'original** sous **MODE** (Tab change de mode dans la Bibliothèque). Les mods PAK et les mods utilitaires y passent d'eux-mêmes. Un mod sans tenue (sons, parties partagées ou données du jeu) s'y ouvre aussi ; vous pouvez toujours changer.

### Méthode PAK ou chargeur de fichiers libres
Le choix se fait dans **Réglages → Fichiers du jeu et remplacements → Méthode de remplacement** :

- **Automatique** (par défaut) utilise le chargeur de fichiers libres s'il est activé quand votre premier remplacement s'installe, sinon la méthode PAK. Tous les remplacements partagent la même méthode.
- **Chargeur de fichiers libres REFramework** place les fichiers dans le dossier `natives` du jeu et ne modifie aucun PAK. SF6 ne les lit que tant que le chargeur est activé. Si le chargeur est désactivé au moment de l'installation, le Manager utilise la méthode PAK à la place et le signale.
- **Méthode PAK** fonctionne sans REFramework. Elle invalide les entrées des PAK du jeu pour les fichiers remplacés et les rétablit exactement à la désinstallation.
- Un mod qui n'est qu'un fichier `.pak` est ajouté comme PAK de patch suivant.

Changer de méthode convertit les remplacements installés ; **Annuler** les reconvertit.

### Remplacer l'original et tenues ajoutées
Une tenue ajoutée est créée à partir d'une des tenues du combattant et utilise les fichiers de cette tenue partout où elle n'apporte pas les siens. Un remplacement de cette tenue apparaît donc aussi sur ces tenues ajoutées. Le Rapport le signale et les nomme ; pour les laisser telles quelles, installez plutôt le mod en Tenue ajoutée.

### Priorité et conflits
- Sur la page Installés, **Filtres → Remplacements** liste les remplacements et les mods utilitaires par ordre de priorité : le **n°1** est en haut et l'emporte sur les fichiers que plusieurs mods partagent, comme le mod chargé en dernier dans d'autres gestionnaires de mods. Ce que vous installez en dernier passe en n°1 ; faites glisser une ligne, ou utilisez **Monter** et **Descendre** (la ligne bouge tout de suite et l'ordre est enregistré un instant après votre dernier clic).
- Avant l'installation, **REMPLACE** dans l'inspecteur et le pied de page nomment tout mod déjà installé pour la même tenue. Le lien **Désinstaller « nom »** retire cet autre mod.
- La pastille **N fichiers partagés** de la page Installés montre quels mods partagent des fichiers et lequel l'emporte.
- Installer une autre combinaison d'options d'un mod déjà installé le remplace et le place en haut. **Réinstaller** après une modification de la source garde sa place.

### Le Rapport

Pour une **tenue ajoutée**, le Rapport inspecte les fichiers sélectionnés à l'ouverture de l'aperçu. **Corrigés automatiquement** regroupe les réparations automatiques par type. La ligne des fichiers de couleurs compte les fichiers concernés et les signatures obsolètes. Dépliez une ligne pour voir les chemins exacts et chaque constat. Dépliez les nombres de fichiers pour voir lesquels n'ont aucune correction connue et lesquels sortent de ces vérifications. Dans **Installés**, le Rapport lit les fichiers actuels de la tenue, montre les reconstructions de pastilles de couleur vérifiées issues d'installations plus récentes, et signale les fichiers manquants ou modifiés. Slotsloader applique ses propres réparations quand il crée l'emplacement.
La vérification se lance d'elle-même, et le pied de page affiche « Prêt à installer » ou « Installation impossible » avec le premier problème. Cliquez sur **Rapport** pour le rapport complet : problèmes, autres mods pour la même tenue, avertissements, corrections et remarques. **Revérifier** la relance.

### Réappliquer et désinstaller
Les installations depuis une archive gardent une seule copie extraite active dans le jeu. Le Manager conserve les fichiers désactivés, écrasés et réparés dans son stockage des remplacements. Pour convertir d'anciennes installations, ouvrez **Réglages → Fichiers du jeu et remplacements → Libérer de l'espace**. Il indique combien d'espace il peut libérer et demande d'abord. Le Manager vérifie l'archive, le fichier installé et la copie stockée avant de libérer de l'espace. Cette option ponctuelle disparaît une fois le nettoyage réussi.

Vous pouvez renommer une archive dans la Bibliothèque. Si vous la déplacez ou la renommez hors du Manager, ajoutez sa bibliothèque de destination dans les Réglages et actualisez. Le Manager rattache une archive unique au même contenu. Une réparation peut utiliser n'importe quelle copie identique, mais pour rattacher le mod à l'une de deux copies identiques, n'en gardez qu'une dans les bibliothèques configurées et actualisez à nouveau. Supprimer une archive laisse le mod installé jouable. Réparer un fichier de jeu perdu peut alors demander le téléchargement d'origine.

Dans l'onglet Installés, **Rapport** vérifie les fichiers déployés du remplacement sélectionné, nomme les mods plus haut dans la liste qui fournissent certains de ses fichiers, et montre les corrections enregistrées à l'installation. Il ne modifie rien. **Désactiver** retire un mod du jeu tout en le gardant ; un mod désactivé affiche **Activer**.

Après une mise à jour de SF6 ou une vérification des fichiers dans Steam, l'avertissement sur les fichiers du jeu propose **Réappliquer**. Vous pouvez aussi utiliser **Réglages → Fichiers du jeu et remplacements → Tout réappliquer**. La désinstallation restaure exactement les fichiers d'origine et ne garde aucune copie : réinstallez depuis la Bibliothèque pour retrouver le mod.

### SF6 Mod Suite

Le ZIP tout-en-un de Wael a une case pour chaque fonction : Recording Manager, Color Mod, Custom Combos, Training Lab et Zen Mode, avec leurs éléments plus petits un peu en retrait. Cochez ce que vous voulez et appuyez sur **Installer**. Pour changer plus tard, modifiez les cases et installez à nouveau.

- Votre REFramework reste tel quel. La copie de la suite n'est jamais installée.
- Slotsloader et Native Core n'ont une case que si la copie de la suite est plus récente que la vôtre, ou si vous n'en avez pas. Chacun est installé à part, et Slotsloader reste en mode Manager.
- **Hors ligne uniquement** arrête tout ce que la suite fait en ligne. Le jeu en ligne de SF6 reste tel quel. Dans le jeu, c'est **Désactiver les fonctions en ligne**, dans Options > Interface > Autres réglages. Il reste tel que vous l'avez réglé quand vous désinstallez la suite.
- Un ZIP plus récent de la suite met à jour celle qui est installée et garde vos cases.

## Corrections automatiques
> Ce que le Manager répare dans les anciens mods pendant leur installation.

Les mods sont faits pour le jeu tel qu'il était le jour de leur publication. Chaque installation en **Remplacer l'original** reçoit ces corrections dans la copie qu'elle installe. Le mod de votre bibliothèque n'est jamais modifié.

- Les fichiers de couleurs dont la signature de type date d'avant une mise à jour du jeu reçoivent la signature actuelle.
- Les fichiers de couleurs à la structure de 2023 sont convertis à la structure actuelle.
- Les textures à l'ancien suffixe `.tex.143230113`, et les meshes à un suffixe plus ancien, sont renommés à la version actuelle.
- Les tables de mips de texture au pas de ligne erroné, ou dont des niveaux sont dimensionnés d'après une hauteur arrondie au-dessus, sont réparées. Les installations en stage ajouté reçoivent la même correction.
- Une texture qui est l'image d'origine de SF6 en plus basse résolution est remplacée par la version plus nette de SF6. Les images propres au mod restent telles quelles.
- Les fichiers de pastilles de couleur obsolètes de l'écran de sélection sont reconstruits à partir du fichier actuel du jeu, en gardant les couleurs du mod.
- Les fichiers de stage et de scène dont la signature de type date d'avant une mise à jour du jeu reçoivent la signature actuelle, y compris dans le `.pak` du mod, quand les fichiers du jeu montrent que la structure n'a pas changé. Les installations en stage ajouté reçoivent la même correction.

### Où les voir
Le pied de page les compte (« 3 corrigés auto. »). Le Rapport les liste sous **Corrigés automatiquement** et fichier par fichier. Sur la page Installés, les détails d'un remplacement listent chaque fichier avec sa correction.

### Quand un fichier ne peut pas être corrigé
Le Rapport affiche alors un avertissement, par exemple « Table de mips de texture défectueuse… ; réparation impossible, risque de ne pas se charger » ou « Ancienne structure de … laissée telle quelle ; ses couleurs risquent de ne pas se charger ». Les avertissements ne bloquent pas l'installation. Ils indiquent quelle partie risque de ne pas apparaître en jeu.

### Tenues ajoutées
Slotsloader répare lui-même les tenues ajoutées, à chaque démarrage de SF6 où quelque chose a changé, dans les fichiers qu'il écrit dans son propre PAK. Le Manager reconstruit aussi les pastilles de couleur obsolètes de l'écran de sélection dans la copie qu'il installe. Le mod de votre bibliothèque n'est jamais modifié.

Le Manager ne modifie pas les mods qu'installe votre gestionnaire de mods externe ; les corrections qu'ils reçoivent viennent de ce gestionnaire. La reconstruction des pastilles de couleur et la réparation des échanges de personnage ci-dessous n'existent que dans SLM.

### Réparation des échanges de personnage
Le Manager vérifie automatiquement les échanges de personnage à l'installation et à la réinstallation. Il répare la signature de scène modifiée par la mise à jour d'Alex et certains fichiers de physique de Mai et d'Elena quand leurs anciennes versions peuvent être vérifiées par rapport au jeu actuel. Slotsloader applique ces réparations aux tenues ajoutées quand il les reconstruit.

## Tenues ajoutées
> De nouveaux emplacements de tenue grâce à Slotsloader, sans toucher aux tenues d'origine.

### Avant de commencer
Les tenues ajoutées nécessitent REFramework et Slotsloader dans le dossier du jeu. En mode Tenue ajoutée, un bouton sous **MODE** s'affiche tant que l'un d'eux manque ou n'est pas à jour, et **Installer** est désactivé tant qu'il en manque un. Un clic sur le bouton installe ce qui manque parmi REFramework, Slotsloader, Native Core et 7-Zip (pour les mods RAR et 7Z) ; si votre gestionnaire de mods externe a installé REFramework, une ligne y indique de le mettre à jour depuis celui-ci. **Réglages → Fichiers du jeu et remplacements → REFramework et Slotsloader** propose le même bouton. **Désinstaller les dépendances** y retire le Slotsloader et le Native Core installés par ce Manager, si vous ne faites que remplacer des tenues. REFramework, vos mods et les fichiers de vos tenues ajoutées restent ; **Installer les dépendances** les remet.

### Emplacements et nom de la tenue
- **PERSONNAGE** est le combattant auquel le mod est destiné. Le Manager ne transfère pas un mod vers un autre combattant.
- **NOM DE LA TENUE** est l'emplacement. Chaque nom correspond à un dossier `reframework\costume_mods\<Character>\<Outfit name>`.
- Installer sous un nom que ce combattant a déjà met à jour cet emplacement. Un nouveau nom ajoute un emplacement : plusieurs variantes d'un même mod peuvent ainsi coexister. Survolez le nom ou **Installer** pour savoir lequel (« Met à jour cet emplacement. » ou « Ajoute un nouvel emplacement. »). Un autre mod dont le nom est déjà pris (une copie modifiée d'un ZIP) reçoit ce nom suivi de « 2 », pour se placer à côté du premier ; tapez le nom du premier pour le remplacer à la place (« Remplace cet emplacement, installé depuis … »).
- Le Manager propose un nom tiré du mod et des options cochées. Tapez le vôtre pour le garder.
- **Réinitialiser** remet les coches par défaut du mod.
- Slotsloader numérote les nouveaux emplacements au prochain démarrage de SF6. D'ici là, la ligne dans Installés affiche « Redémarrez SF6 pour charger ».
- Slotsloader affiche jusqu'à 100 tenues ajoutées par combattant.

### Installer toutes les variantes
Pour une archive à plusieurs options, **Installer toutes les variantes** copie toute l'archive dans `reframework\costume_mods\<Character>\`, comme si vous l'y aviez déposée vous-même. Slotsloader crée alors en général une tenue par combinaison (jusqu'à 50 par mod). Les mods faits pour un gestionnaire de mods externe en reçoivent une par option de forme.
Quand un mod ZIP affiche des options venant d'une archive add-on (marquées **Add-on** dans la liste), la copie les inclut, et leurs combinaisons sont créées aussi. Faites un clic droit sur une option pour ouvrir son archive dans l'Explorateur.

### Options à changer en jeu
Les options cochées qui remplacent le même fichier (plusieurs couteaux, par exemple) vont ensemble dans une seule tenue ajoutée, et se changent dans le menu « Costume options » du jeu (accessibles aussi depuis le matchmaking) ; la dernière cochée est portée en premier, « None » donne celle de la tenue elle-même. Le pied de page compte les choix. **Options de tenue en jeu** (Réglages > Slotsloader) est toujours activé : ces tenues en dépendent.
- **Mode add-on** (à côté de **Réinitialiser**) : cochez plusieurs options d'un groupe à choix unique ; les fichiers principaux peuvent aussi être décochés.
- La flèche d'**Installer toutes les variantes** : **Installer en une seule tenue**, chaque option se changeant en jeu, avec un aperçu. Le bouton reprend ensuite le dernier mode choisi.
- **Ajouter à la tenue** fait des options qui partagent un fichier un choix de cette tenue.

### Nom en jeu
Sélectionnez une tenue ajoutée dans **Installés** (ou une ligne de l'**Ordre de chargement**) et cliquez sur **Nom en jeu** (ou appuyez sur **F2**). Cela définit des noms courts pour la tenue, ses copies **Installer toutes les variantes**, ainsi que les lignes et options de ses options de tenue (avec **Noms des mods dans les listes de tenues** activé), dès le prochain démarrage de SF6. Les copies, lignes et options reçoivent des noms courts par défaut ; une case vide garde le nom affiché en gris.

### Stage ajouté
Un mod de stage s'ouvre avec **MODE** proposant **Stage ajouté** (nécessite le Slots Loader de Wael) et **Remplacer l'original**.
- Les images des stages nécessitent SF6 Native Core ; sans lui, les stages se chargent avec les images du jeu. Un bouton sous **MODE** l'installe.
- Chaque option cochée devient une variante de son stage : HAUT / BAS à la sélection du stage la choisit, et l'original reste disponible. Un stage entièrement nouveau reçoit sa propre case dans les Paramètres de combat, l'Entraînement et les Replays.
- Une option est cochée au départ ; s'il y en a plusieurs, cochez les variantes voulues (toutes si vous le souhaitez).
- **Lire**, à côté du nom d'une option, joue la musique que cette option apporte.
- Il va dans `reframework\stage_mods\<Mod name>\` ; une nouvelle installation le met à jour. La page Installés affiche une ligne **Stage ajouté** dont le bouton **Désinstaller** le supprime. Un script REFramework fourni avec le stage va dans `reframework\autorun` et part avec lui, sauf si vous l'avez modifié ; un script du même nom venant d'un autre mod est laissé tel quel. Une option musicale qui choisit seulement un morceau du jeu rejoint l'option de stage cochée avec elle, pour que ce stage la joue.
- Si un autre mod remplace le même stage, le stage ajouté garde son apparence, avec le décor, les accessoires et la musique du jeu là où il n'en a pas. Nécessite un Slotsloader plus récent que 1.47.1.4.
- Les mods de stage fournis en `.pak` sont aussi trouvés par la recherche « stage » de la bibliothèque.

### Ajouter à la tenue
**Ajouter à la tenue** copie uniquement les options cochées (une coiffure d'un pack, par exemple) dans une tenue ajoutée déjà installée par le Manager. Les fichiers de même nom sont remplacés et rien d'autre ne change. Les fichiers faits pour un autre emplacement de tenue ne peuvent pas y aller : ces tenues ne peuvent donc pas être choisies. La page Installés montre ce qui a été ajouté ; **Pièces ajoutées** les réordonne ou les retire (celle du haut l'emporte).

Un mod de VFX d'un personnage, par exemple de nouveaux projectiles, peut ainsi aller sur une seule tenue ajoutée : ouvrez-le, choisissez **Tenue ajoutée**, puis **Ajouter à la tenue**. Seule cette tenue les montre. Les mods de tenue qui ont leurs propres VFX les apportent aussi. Les VFX communs à tous les personnages, comme les étincelles des coups, restent ceux du jeu : utilisez **Remplacer l'original** pour ceux-là.

### Modifier les options
Sur la page Installés, sélectionnez une tenue ou un remplacement et cliquez sur **Options**. Toutes les options de son mod sont listées, celles installées marquées « installée » ; cochez-en d'autres et cliquez sur **Utiliser**. Annuler remet les précédentes. Shift+clic ouvre plutôt la Bibliothèque. Deux emplacements ou plus issus d'un même mod apparaissent sur une seule ligne « N emplacements » ; cliquez sur sa flèche pour voir chaque emplacement.

### Ordre de chargement
Sélectionnez une tenue ajoutée et cliquez sur **Ordre de chargement**. Faites glisser les tenues du combattant à leur place et cliquez sur **Enregistrer l'ordre**. Cela s'applique au prochain démarrage de SF6 ; fermez d'abord SF6. Les tenues que SF6 n'a pas encore chargées reçoivent un emplacement après un démarrage.

### Liste aléatoire
**Aléatoire**, sur la page Installés, définit ce que choisit Aléatoire : **Dans l'ordre** ou **Mélangé**, avec les répétitions et les couleurs que chaque tenue peut porter (aucune cochée : n'importe laquelle). Faites glisser les lignes pour les ordonner. **Aléatoire** garde le tirage habituel. Les nouvelles tenues d'une mise à jour du jeu apparaissent ici d'elles-mêmes.

### Maîtres du World Tour
**World Tour**, sur la page Installés, définit ce que porte le maître de chaque combattant dans World Tour : une tenue du jeu, que vous la possédiez ou non, ou l'une de vos tenues ajoutées. La Tenue 1 reste la même partout ailleurs. Cela s'applique au prochain lancement de SF6. Les tenues faites à partir de la Tenue 1 conviennent le mieux ; sur les autres, de petits détails des vêtements peuvent bouger moins. Les nouvelles tenues ajoutées apparaissent ici après un lancement de SF6.

### Ce que voient les autres joueurs
Les autres joueurs n'ont pas vos mods : en ligne, ils voient votre tenue ajoutée comme une des tenues du jeu. Choisissez laquelle dans **Réglages → Slotsloader**, sous **Les autres joueurs voient vos tenues ajoutées comme**. Vous devez la posséder ; pour un combattant sans elle, ils voient la Tenue 1. **Aléatoire** en tire une parmi celles que vous possédez, et le nombre à côté de chaque tenue indique sa fréquence (0× = jamais).

### Recettes de tenue
Une recette décrit une tenue : son mod, ses options et les pièces ajoutées par-dessus, dans l'ordre. Sur la page Installés, l'icône **Recettes** (ou **Recettes** sur une tenue) les liste : **Installer en tenue ajoutée** crée une nouvelle tenue à partir de l'une d'elles, et **Nouvelle recette** ouvre l'éditeur, rempli avec la tenue sélectionnée et ses pièces ajoutées. Une recherche « recettes » ou « rc » trouve les tenues qui correspondent à une recette.

### Gagner de la place sur le disque

Slotsloader copie vos tenues ajoutées dans son propre PAK de tenues : leurs fichiers prennent donc deux fois la place. **Réglages → Slotsloader → Gagner de la place : ne pas garder les grandes textures en double** vide les grandes textures de `reframework\costume_mods` une fois qu'elles sont dans ce PAK. Les tenues ont le même aspect en jeu, et le PAK reste le même.

- Gardez vos mods dans la Bibliothèque de mods. Le Manager remet une texture depuis le PAK ou depuis son mod dès qu'elle est nécessaire : quand vous désactivez une tenue, enregistrez un préréglage, ajoutez des pièces ou supprimez son mod.
- Une tenue avec des pièces ajoutées, ou dont le mod n'est pas dans la bibliothèque, garde tous ses fichiers.
- La place est libérée au prochain démarrage du jeu qui crée le PAK. Décochez la case pour tout remettre. Il faut un Slotsloader récent ; une ligne sous la case l'indique si le vôtre est plus ancien. Dans un nouveau Slotsloader Manager, elle est cochée dès le début ; après la mise à jour d'un ancien, un avis le propose une fois.
- **Désactiver les mods** supprime ce PAK : le Manager remet donc d'abord toutes les textures. Cela prend un moment et demande tout l'espace sur le disque du jeu.
- Un Slotsloader Manager plus ancien ne connaît pas les textures vidées. `update-rollback` les remet d'abord et désactive cette option. Décochez vous-même la case avant d'y revenir autrement.

### Jouer sans mods un moment
Réglages → Fichiers du jeu et remplacements → **Désactiver les mods** désactive les remplacements et les tenues ajoutées. Les mods utilitaires restent actifs. Le même bouton, ou le bandeau, les réactive.

### Organiser un pack
Dans la bibliothèque, faites un clic droit sur un ZIP, RAR ou 7Z à plusieurs options et choisissez **Réorganiser le pack**. Sélectionnez une option pour la renommer ou changer sa règle. Utilisez **Nouveau groupe** sous l'élément sélectionné, puis faites glisser des options dessus ou utilisez **Déplacer sous**. Déposez une option près du bord haut ou bas d'une ligne pour la placer au-dessus ou en dessous. Choisissez **Un seul choix** pour des alternatives obligatoires ou **Un au plus** quand la tenue de base fonctionne seule. La ligne sous la liste signale quand une règle empêcherait d'enregistrer la disposition.

**Suggérer une disposition** fonctionne en local. Il regroupe les alternatives reconnaissables et explique quelles règles viennent de l'auteur. Vérifiez les groupes incertains avant d'enregistrer. Utilisez **Annuler la suggestion** pour revenir au brouillon précédent.

**Enregistrer le ZIP** place la disposition dans le commentaire du ZIP ; ses fichiers restent tels quels, si bien que les copies installées n'affichent pas « Source modifiée ». **Enregistrer la disposition** (RAR, 7Z) la conserve dans le dossier `Data` et ne modifie jamais l'archive ; une copie renommée ou déplacée la garde. **Rétablir la disposition de l'auteur** permet de prévisualiser le menu d'origine et de l'enregistrer à nouveau. Une tenue installée utilise ses fichiers existants jusqu'à sa réinstallation. Si une disposition enregistrée ne correspond plus (fichiers ajoutés avec un autre programme), la disposition de l'auteur s'affiche avec une remarque ; ouvrez **Réorganiser le pack** et enregistrez pour la remplacer.

## Préréglages
> Enregistrez votre configuration sous forme de liste, puis basculez vers elle ou ajoutez-la plus tard.

Sur la page Installés, cliquez sur l'icône **Préréglages**. Tapez un nom, choisissez **Tenues ajoutées**, **Remplacements** ou **Les deux**, et cliquez sur **Enregistrer**. Un préréglage enregistre tout ce qui est actif de ce type.

### Ce que contient un préréglage
- Une liste, pas des copies : la place de chaque mod dans vos bibliothèques, ses options, son nom de tenue et son ordre. La plupart des préréglages pèsent quelques Ko.
- Seuls les mods absents de vos bibliothèques y sont copiés : un dépôt manuel, ou un mod que vous avez supprimé ou déplacé hors du Manager. Le préréglage signale chaque copie avec sa taille.

### Basculer ou ajouter
- **Basculer** rend le préréglage actif : ses mods sont activés ou installés, les autres sont désactivés. Une liste montre d'abord ce qui change. Rien n'est désinstallé, et **Annuler** rétablit ce qui était actif, dans le même ordre.
- **Ajouter aux actifs** active ou installe seulement ce qui manque.

Basculer ne touche que les types que contient le préréglage. Les autres mods utilitaires restent actifs, sauf si vous cochez la case dans la question ; REFramework, Slotsloader et Native Core restent toujours, tout comme les tenues que vous avez déposées dans le dossier du jeu ou installées avec **Installer toutes les variantes**. **Actif** signale le préréglage en cours d'utilisation. Les mods qui ne peuvent pas revenir sont nommés, et le reste se fait. Fermez SF6 avant de changer des remplacements.

### Modifier un préréglage
Cliquez sur le **×** à côté d'un mod pour le retirer, ou utilisez **Ajouter…**, **Reprendre l'état actuel** ou **Renommer**. Les modifications sont enregistrées aussitôt, avec **Annuler**, et ne changent jamais le jeu. Sur la page Installés, faites un clic droit sur les mods sélectionnés et choisissez **Ajouter au préréglage**.

**Supprimer** retire un préréglage après une confirmation. C'est irréversible.

Les préréglages se trouvent dans `reframework\.slotsloader-installer-presets` dans le dossier du jeu. Gardez ce dossier si vous déplacez le jeu.

!! ANCIENS PRÉRÉGLAGES: Les préréglages enregistrés avant la 1.0.8 sont des copies complètes et affichent « copie complète » avec leur taille. Enregistrez un nouveau préréglage et supprimez l'ancien pour libérer l'espace.

## Convertir les RAR et 7Z en ZIP
> Faire s'ouvrir et s'afficher les mods RAR et 7Z aussi vite que les mods ZIP.

Les mods RAR et 7Z sont lus via 7-Zip : un mod volumineux met donc du temps à afficher son aperçu et ses options. **Réglages → Général → Convertir les RAR en ZIP** les transforme en ZIP une fois pour toutes.

### Avant le début
La première question indique combien de mods seront convertis, l'espace qu'ils occupent et ce qui est laissé de côté. Les ZIP demandent à peu près autant d'espace en plus jusqu'à ce que vous retiriez les originaux. Rien ne se passe avant que vous cliquiez sur **Convertir**. Sont laissés de côté :
- Les mods installés par votre gestionnaire de mods externe (il reconnaît ses mods à leur nom de fichier). Désinstallez-le d'abord là-bas pour le convertir.
- Un mod à côté duquel se trouve un ZIP du même nom. Ce ZIP n'est jamais remplacé.
- Un mod dont le chemin du ZIP serait trop long (voir [[A path is too long|Chemin trop long]]).

### Pendant la conversion
La fenêtre affiche le mod, son numéro, une barre de progression et le temps restant. Chaque mod reçoit un ZIP du même nom à côté de lui, avec les mêmes fichiers et dossiers, chacun vérifié par rapport à l'original (taille et CRC). Le ZIP garde les dates de l'original (le tri **Ajout** reste valable) et sa disposition de pack enregistrée. **Annuler** s'arrête après le mod en cours de conversion. Un mod protégé par mot de passe, endommagé, ou trop gros pour le disque est ignoré et listé avec la raison.

Les tenues ajoutées installées et leurs pièces ajoutées, les remplacements, les copies Installer toutes les variantes, les recettes, les préréglages, un nom tapé et l'historique passent tous au ZIP. Rien n'est à réinstaller.

### Les originaux
**Mettre les originaux à la Corbeille** demande une dernière fois, puis place les fichiers RAR et 7Z des mods convertis dans la Corbeille, sans jamais les supprimer définitivement. Si vous les gardez, chaque mod apparaît deux fois dans la Bibliothèque.

## Mises à jour
> Comment le Manager et Slotsloader restent à jour.

Au démarrage et une fois par jour, le Manager vérifie sur GitHub s'il existe un nouveau Manager ou un Slotsloader approuvé. Si c'est le cas, un avis en bas à droite indique ce qu'elle apporte, avec **Mettre à jour**, **Nouveautés**, **Ignorer cette version** et ✕. Rien ne s'installe avant que vous cliquiez sur **Mettre à jour**.

- **Mise à jour du Manager :** télécharge la version, vérifie son SHA-256, remplace les fichiers du programme et redémarre. Vos réglages et données dans `Data` sont conservés. La version précédente est gardée : Manager fermé, lancez `& '.\Slotsloader Manager.exe' update-rollback` dans PowerShell depuis son dossier pour la rétablir.
- **Mise à jour de Slotsloader :** proposée pour un Slotsloader installé par le Manager. Elle passe par la vérification et s'installe par-dessus l'ancienne version, à la même priorité. Fermez d'abord SF6. Si une approbation est retirée, **Revenir** est proposé ; ✕ ou **Ignorer cette version** ferme cette proposition jusqu'à ce qu'une autre version soit approuvée.
- **Mise à jour de Native Core :** proposée pour un Native Core installé par le Manager, quand une version plus récente est approuvée.
- **Slotsloader installé hors du Manager :** **Installer** dans l'avis permet d'appliquer les réglages du Manager. Avec un autre gestionnaire de mods, désactivez d'abord son entrée Slotsloader.

**Réglages → Slotsloader** propose **Vérifier chaque jour**, **Inclure les versions de test** (préversions du Manager) et **Vérifier**, qui affiche aussi une version que vous avez ignorée ou une proposition **Revenir** que vous avez fermée.

# En cas de problème

## Les tenues ajoutées n'apparaissent pas
> Suivez cette liste dans l'ordre. Le plus souvent, il manque un outil ou le jeu n'a pas redémarré.

### Commencez par la page Installés
Sélectionnez la tenue. Sa ligne indique ce que Slotsloader en a fait :

- « Redémarrez SF6 pour charger » ou « Lancez SF6 pour charger » : Slotsloader crée les tenues au démarrage de SF6. Fermez complètement SF6 et relancez-le.
- « Chargée » avec un numéro de tenue : elle est dans le jeu. Cherchez ce numéro sur l'écran de sélection des personnages.
- « Non chargée par Slotsloader » : Slotsloader l'a ignorée. Ouvrez `SF6_CostumeLoader.log` dans le dossier du jeu. Les lignes qui commencent par `WARN` ou `ERROR` nomment le mod et la raison.
- « Désactivée » : sélectionnez-la et cliquez sur **Activer la tenue**.
- « Résultat de Slotsloader illisible » : lancez SF6 encore une fois. Si cela persiste, demandez de l'aide en partageant le journal.

### Causes fréquentes
- REFramework manque, n'est pas à jour, ou SF6 n'a pas encore démarré avec lui. Sous **MODE** (mode Tenue ajoutée), un bouton l'installe ou le met à jour, ou une ligne indique quoi faire : lancer SF6 une fois, ou installer ou mettre à jour REFramework dans le gestionnaire de mods externe qui l'a installé.
- Slotsloader n'est pas installé : un bouton sous **MODE** l'installe.
- Vous avez utilisé **Engrenage → Restaurer → Retirer les mods du Manager**. Cela retire aussi le REFramework et le Slotsloader installés par le Manager. **Annuler** les rétablit, mais seulement tant que votre gestionnaire de mods externe n'a aucun mod installé. Sinon, le bouton sous **MODE** les réinstalle. Voir [[Restore and undo#Undo|Restaurer et annuler : Annuler]].
- Les emplacements créés sur la Tenue 2, 3 ou 4 n'apparaissent que si vous possédez cette tenue. Les emplacements de la Tenue 1 et de Drive Tech (C5) apparaissent toujours.
- Le mauvais **PERSONNAGE** a été choisi. Le Manager ne transfère pas un mod vers un autre combattant.
- Une variante est désactivée. Une archive à plusieurs variantes déposée dans `costume_mods` a une liste **VARIANTES** dans ses détails sur la page Installés.
- Un combattant a plus de 100 tenues. Celles au-delà de la 100e sont laissées de côté et nommées dans le journal.
- Les mods de couleurs seules, et les mods faits uniquement de textures sans modèle, ne donnent aucune tenue. Ils modifient une tenue d'origine, ce que fait **Remplacer l'original**.
- « Textures manquantes » : suivez le Rapport : cochez une option, installez son mod principal ou réinstallez le mod.
- Le Manager indique « Les pièces ne vont pas ensemble » : le modèle et son fichier de matériau ne viennent pas de la même tenue. Le Rapport dit quelle pièce et quoi faire : cochez une option qu'il nomme, ou désinstallez d'abord l'autre mod de cette tenue.

## Le jeu ne démarre pas ou écran noir
> Commencez par la plus petite correction annulable, et n'allez plus loin que si nécessaire.

### Étape 1 : retirer les mods du Manager
**Engrenage → Restaurer → Retirer les mods du Manager** retire tous les remplacements et mods utilitaires installés par le Manager et restaure les fichiers d'origine. **Annuler** dans la barre d'état les remet tous. Si SF6 démarre maintenant, appuyez sur **Annuler**, puis sur la page Installés cliquez sur **Désactiver** pour chaque remplacement, un par un, jusqu'à trouver celui qui pose problème. Chaque désactivation a sa propre annulation.

Gardez le Manager ouvert et ne faites aucune autre modification avant d'appuyer sur Annuler : l'annulation prend fin à votre modification suivante ou à la fermeture du Manager. Tant que votre gestionnaire de mods externe a des mods installés, l'annulation attend (« Annulation impossible pour l'instant : … »).

Cela retire aussi REFramework et Slotsloader si le Manager les a installés : les tenues ajoutées ne se chargent donc plus tant que vous n'avez pas appuyé sur **Annuler**.

### Suspects habituels
- Un mod PAK fait pour une ancienne version du jeu peut empêcher SF6 de démarrer. Le désinstaller rétablit le jeu.
- Une ligne **PAK orphelin** sur la page Installés : un PAK de patch qu'aucun gestionnaire de mods ne liste, mais que SF6 charge encore. Voir [[Leftover PAKs|PAK orphelins]].
- Une ligne **Fichiers orphelins** : des fichiers libres dans `natives` qu'aucun gestionnaire de mods ne liste. Voir [[Leftover files|Fichiers orphelins]].
- Un numéro manquant parmi les PAK de patch (`re_chunk_000.pak.patch_NNN.pak`) peut bloquer le jeu sur un écran noir. Le Manager comble un tel trou avec un PAK vide au démarrage et à l'actualisation, quand SF6 et le gestionnaire de mods externe sont fermés, et le signale dans la ligne d'état.
- Si le chargement bloque sur l'écran de sélection des personnages, une tenue ajoutée peut en être la cause. Sélectionnez-la sur la page Installés et cliquez sur **Rapport** pour vérifier ses fichiers installés et le dernier résultat de Slotsloader, ou sur **Désactiver la tenue** pour tester sans elle. Consultez `SF6_CostumeLoader.log` dans le dossier du jeu pour les avertissements du chargeur.
- SF6 vient d'être mis à jour : voir d'abord [[After an SF6 update|Après une mise à jour de SF6]].

### Étape 2 : nettoyer les fichiers du jeu
**Engrenage → Restaurer → Nettoyer les fichiers du jeu** donne un dossier du jeu propre et garde vos mods. Voir [[Clean up game files|Nettoyer les fichiers du jeu]]. Si SF6 démarre ensuite, réactivez vos mods et vérifiez-les un par un.

### Étape 3 : restaurer le jeu d'origine
S'il ne démarre toujours pas, **Engrenage → Restaurer → Restaurer le jeu d'origine** retire tous les mods (y compris ceux de votre gestionnaire de mods externe), tous les PAK de patch et le dossier `natives`. Les tenues ajoutées restent, de même que REFramework et Slotsloader si le Manager les a installés. Un REFramework ou un Slotsloader installé par votre gestionnaire de mods externe part avec ses mods ; réinstallez-les avec le bouton sous **MODE**. Cette action ne s'annule pas. Voir [[Restore and undo#Restore game to vanilla|Restaurer et annuler : Restaurer le jeu d'origine]].

### Étape 4 : vérifier les fichiers du jeu
Si le Manager indique que certaines entrées du jeu « n'ont pas pu être confirmées », ou si le jeu échoue encore, vérifiez les fichiers de SF6 dans Steam. Puis **réappliquez** vos remplacements.

## Après une mise à jour de SF6
> Réappliquez vos remplacements quand les fichiers du jeu changent.

Une mise à jour de SF6 ou une vérification des fichiers dans Steam rétablit les fichiers d'origine du jeu : vos remplacements n'apparaissent plus en jeu. Les tenues ajoutées fonctionnent autrement : Slotsloader reconstruit ses données à partir des fichiers du jeu au démarrage suivant.

### Ce que vous verrez
- La page Installés affiche un bandeau : « Fichiers du jeu modifiés. Réappliquez vos remplacements », ou « SF6 a été mis à jour après l'application de vos remplacements. Lancez une vérification. »
- Toutes les autres pages affichent le même avis en bas à droite, avec **Réappliquer**, **Afficher les détails** et ✕. ✕ le masque jusqu'au prochain changement.
- **Lancer SF6** vous avertit d'abord. Cliquez à nouveau dans les 15 secondes pour lancer quand même.

### Que faire
- Fermez SF6. Tant qu'il tourne, l'avis indique « Fermez SF6 pour réappliquer vos remplacements… ». Avec la méthode PAK, fermez aussi votre gestionnaire de mods externe.
- Cliquez sur **Réappliquer**. Vos remplacements sont recopiés dans les fichiers du jeu.
- Rien n'est réappliqué tant que vous n'avez pas cliqué.
- Si un mod semble incorrect après la mise à jour, ouvrez-le dans la Bibliothèque avec **Remplacer l'original** : la [[Replace original#The Report|vérification]] se relance avec les nouveaux fichiers du jeu.

### Autres avis
- « N entrées du jeu laissées invalidées par un autre outil » avec **Réparer** : des entrées du jeu qu'aucun mod installé ne possède sont restées invalidées. **Réparer** restaure celles qu'il peut confirmer. Pour les autres, vérifiez les fichiers de SF6 dans Steam.
- Échanges de personnage cassés par la mise à jour : réinstallez le mod concerné pour appliquer la [[Automatic fixes#Character-swap repair|réparation des échanges de personnage]].
- Le jeu ne démarre plus après la mise à jour : voir [[Game won't start or a black screen|Le jeu ne démarre pas ou écran noir]].

## Remplacer l'original est désactivé
> Pourquoi le Manager ne remplace pas de fichiers pour l'instant, et comment le réactiver.

### Votre gestionnaire de mods externe a des mods installés
Un bandeau en haut indique **Remplacer l'original est désactivé** tant qu'il a des mods installés, avec **Migrer les mods ici** ; le pied de page le signale aussi. Le Rapport ajoute « …installés : seuls Tenue ajoutée, Slotsloader, Native Core et REFramework s'installent ici. »

Cela évite que deux gestionnaires modifient les mêmes fichiers du jeu. Pendant ce temps :

- Les tenues ajoutées, Slotsloader et REFramework s'installent toujours. Un REFramework installé par votre gestionnaire de mods se met à jour depuis celui-ci.
- Remplacer l'original, les mods PAK et les autres mods utilitaires attendent. De même pour l'activation, le déplacement et **Réappliquer**.
- La désactivation, la désinstallation et **Retirer les mods du Manager** fonctionnent toujours pour les mods du Manager, mais l'annulation de Retirer les mods du Manager attend que la liste de ce gestionnaire soit vide.

Pour le réactiver, désinstallez tous les mods de votre gestionnaire de mods externe. Le Manager ne les désinstalle pas un par un (seul **Restaurer le jeu d'origine** les retire tous). Dès que la liste de ce gestionnaire est vide, Remplacer l'original se réactive tout seul. Si un mod apparaît encore en jeu ensuite, voir [[Leftover PAKs|PAK orphelins]]. Ou transférez-les ici : [[Using it with your mod manager#Moving everything to the Manager|Tout transférer vers le Manager]].

### Votre gestionnaire de mods externe est ouvert
L'en-tête affiche « ● Gestionnaire ouvert ». Si vos remplacements utilisent la méthode PAK, les installations PAK et toute modification sur la page Installés attendent : « Fermez d'abord le gestionnaire de mods externe : avec la méthode PAK, les deux applications modifient le même PAK. » Les tenues ajoutées, les remplacements en fichiers libres et les nouvelles installations de mods utilitaires se font quand même. Fermez-le et réessayez.

### SF6 est lancé
L'en-tête affiche « ● Jeu lancé ». En mode Remplacer l'original, le pied de page indique « Fermez SF6 pour installer » : les remplacements et les mods utilitaires attendent la fermeture de SF6, sauf les modifications de fichiers libres dans le dossier `natives`. Les tenues ajoutées et les choix de variantes peuvent changer pendant que le jeu tourne ; ils se chargent au démarrage suivant.

## PAK orphelins
> Les PAK de patch qu'aucun gestionnaire de mods ne liste, et comment les retirer sans risque.

Un PAK de patch est un fichier nommé `re_chunk_000.pak.patch_NNN.pak` dans le dossier du jeu, et SF6 les charge tous. Il arrive qu'il en reste un après avoir tout désinstallé dans votre gestionnaire de mods externe : le mod « désinstallé » apparaît alors encore en jeu.

### Comment le repérer
La page Installés liste chacun d'eux en **PAK orphelin**, avec « absent de tout gestionnaire de mods », sa taille et son nom de fichier. Les lignes orphelines restent en haut de la liste, quels que soient le filtre et le tri.

### Le retirer
- Fermez SF6 et votre gestionnaire de mods externe.
- Sélectionnez la ligne et cliquez sur **Retirer le PAK**. Aucune confirmation n'est demandée : le clic suffit.
- L'état affiche « ✓ PAK orphelin … retiré. » avec **Annuler**.
- S'il existe un PAK de patch de numéro supérieur, un PAK vide garde le numéro du PAK retiré, pour que les PAK suivants se chargent encore. Les autres PAK ne sont jamais renumérotés.

### Annuler
**Annuler** remet le PAK tant que son numéro est encore libre ou occupé par le PAK vide. Si un autre PAK a pris le numéro entre-temps, il ne peut pas revenir. Quand l'annulation prend fin sans avoir servi (à votre modification suivante, ou à la fermeture du Manager), le PAK retiré va dans la Corbeille. Si la Corbeille ne peut pas l'accepter (un disque sans Corbeille, ou un fichier trop gros pour elle), il est supprimé.

!! VÉRIFIEZ D'ABORD: Un PAK que vous avez copié à la main dans le dossier du jeu a exactement la même apparence. Rien n'est retiré sans votre clic : ne retirez que les PAK dont vous ne voulez pas.

Les PAK orphelins ne sont recherchés que si le Manager trouve votre gestionnaire de mods externe, grâce à son dossier `Mods` dans vos **Bibliothèques de mods**. S'il n'est pas trouvé, ou si sa liste est illisible, rien n'est considéré comme orphelin.

## Fichiers orphelins
> Les fichiers libres du dossier natives du jeu qu'aucun gestionnaire de mods ne liste, et comment les retirer.

Des fichiers du dossier `natives` du jeu que ni ce Manager ni votre gestionnaire de mods externe ne listent : laissés quand une désinstallation dans ce gestionnaire en a oublié, ou ajoutés à la main. SF6 lit un tel fichier là où un autre outil a désactivé la copie du jeu, et Slotsloader hors du mode Manager les affiche comme les tenues d'un mod nommé natives.

La page Installés les regroupe tous en une seule ligne **Fichiers orphelins** en haut de la liste, avec leur nombre, leur taille et leurs dossiers.

- Fermez SF6 et votre gestionnaire de mods externe, sélectionnez la ligne et cliquez sur **Retirer les fichiers**. Le statut propose **Annuler** ; quand l'annulation prend fin, les fichiers vont à la Corbeille.
- Un fichier qui peut remplacer un fichier du jeu désactivé par un autre outil reste jusqu'à ce que **Réparer** dans la bannière restaure cette entrée du jeu. Le retirer avant laisserait SF6 sans ce fichier.
- Les fichiers ajoutés à la main ont le même aspect : ne les retirez que si vous n'en voulez pas. Comme les PAK orphelins, ils ne sont recherchés que si le Manager trouve votre gestionnaire de mods externe.

Pour retirer d'un coup tous les PAK de patch et tout le dossier `natives`, utilisez [[Clean up game files|Nettoyer les fichiers du jeu]].

## Nettoyer les fichiers du jeu
> Un dossier du jeu propre qui garde vos mods : ils reviennent en un clic.

**Engrenage → Restaurer → Nettoyer les fichiers du jeu**, avec SF6 et votre gestionnaire de mods externe fermés :
1. Vos mods de tenue sont désactivés, comme le fait **Désactiver les mods**, ainsi que les mods utilitaires qui ont des fichiers dans `natives`.
2. Les entrées du jeu laissées invalidées par un autre outil sont rétablies.
3. Tous les PAK de patch (`re_chunk_000.pak.patch_NNN.pak`) et le dossier `natives` vont à la Corbeille, y compris les PAK de Slotsloader : il les recrée quand SF6 démarre avec vos mods activés.

Le `re_chunk_000.pak` du jeu et les dossiers `dlc` et `pdlc` restent, tout comme REFramework, vos tenues ajoutées et votre bibliothèque. Un dossier lié dans `natives` reste aussi, et ce vers quoi il pointe n'est pas touché. Une seule question d'abord liste ce qui part. Si la Corbeille ne peut pas recevoir les fichiers, elle indique qu'ils seront supprimés définitivement.

Ensuite, cliquez sur **Réactiver les mods** dans la bannière : vos mods sont réinstallés et Slotsloader recrée ses PAK au démarrage suivant. Un mod PAK dont un autre PAK a pris le numéro de patch entre-temps passe au numéro libre suivant.

Le nettoyage ne démarre pas tant que votre gestionnaire de mods externe liste encore des mods (désinstallez-les d'abord dans ce gestionnaire ; leurs fichiers sont aux mêmes endroits), tant qu'une migration depuis un autre gestionnaire de mods est en cours, ni tant qu'une entrée du jeu est invalidée sans rien pour confirmer sa valeur (vérifiez d'abord les fichiers de SF6 dans Steam).

## Les mods RAR ou 7Z ne s'ouvrent pas
> Comment le Manager trouve 7-Zip, et que faire quand une archive ne se lit pas.

Les fichiers ZIP et les dossiers fonctionnent sans 7-Zip. Les archives RAR et 7Z se lisent avec 7-Zip. S'il n'est pas installé, la Bibliothèque affiche un bouton **Installer 7-Zip** : un clic télécharge la copie du Manager dans son dossier `7-Zip`. **Installer les dépendances** dans les Réglages l'installe aussi ; vous pouvez également installer 7-Zip vous-même.

### Quel 7-Zip est utilisé
**Réglages → Général → 7-Zip (RAR et 7Z)** peut rester vide (« Automatique »). Laissez la souris sur son titre pour voir quel 7-Zip est utilisé ; une ligne ne s'affiche en dessous que si aucun n'est utilisable :

- Un chemin que vous avez choisi vous-même passe toujours en premier.
- Ensuite, 7-Zip installé avec son programme d'installation, trouvé via son entrée de registre ou `Program Files\7-Zip` (« Utilise votre 7-Zip installé »). Choisissez une copie portable dans les Réglages.
- Un 7-Zip installé plus ancien que la copie du Manager lui cède la place, car 7-Zip avant la 15.06 ne sait pas ouvrir les archives RAR5.
- Sinon, la copie du Manager (« Utilise le 7-Zip du Manager »).

### Messages d'erreur
- « Les mods RAR et 7Z ont besoin de 7-Zip, qui n'est pas installé… » : cliquez sur **Installer 7-Zip** dans la Bibliothèque. Si le téléchargement échoue, le message dit pourquoi : vérifiez votre connexion et cliquez à nouveau, ou installez 7-Zip vous-même.
- « Introuvable à cet emplacement · videz le champ pour trouver 7-Zip automatiquement » : le chemin indiqué dans les Réglages est faux. Videz le champ.
- « Données ZIP compressées endommagées… » ou une taille incorrecte : le téléchargement est endommagé. Téléchargez à nouveau le mod.

### Autres cas
- Une archive protégée par mot de passe ne peut pas être ouverte. Extrayez-la vous-même et placez le dossier dans une de vos bibliothèques de mods.
- Pendant la lecture de la bibliothèque, une ligne affiche **Lecture…**. Recherchez `is:unreadable` pour lister les mods que le Manager n'a pas pu lire.
- Les mods RAR et 7Z s'ouvrent lentement : convertissez-les une fois pour toutes avec [[Convert RAR and 7Z to ZIP|Convertir les RAR et 7Z en ZIP]].

## Chemin trop long
> Windows limite les chemins de fichiers à 259 caractères tant que les chemins longs ne sont pas activés.

Un mod aux dossiers profonds, dans un dossier de jeu lui aussi profond, peut demander un chemin plus long pendant l'installation : le Manager décompresse les fichiers RAR et 7Z à côté du jeu, en gardant les noms de dossiers du mod. Windows refuse un tel chemin si les chemins longs ne sont pas activés pour tout le PC. Le Manager est déjà prêt à les utiliser ; il ne manque que le réglage de Windows.

L'installation s'arrête alors avant toute modification, avec « Ce chemin est trop long pour Windows (… caractères ; la limite est de 259 tant que les chemins longs de Windows sont désactivés) » et le chemin.

### Activer les chemins longs
- Windows 11 : **Paramètres → Système → Avancé → Activer les chemins longs**.
- Ou, dans l'invite de commandes ou PowerShell ouvert en tant qu'administrateur : `reg add HKLM\SYSTEM\CurrentControlSet\Control\FileSystem /v LongPathsEnabled /t REG_DWORD /d 1 /f`
- Fermez le Manager et rouvrez-le, puis relancez l'installation.

### Sans chemins longs
- Raccourcissez les noms de dossiers du mod : extrayez l'archive, renommez ses dossiers aux noms longs (gardez les dossiers `natives` tels quels) et placez le dossier dans une de vos bibliothèques de mods.
- Un jeu installé dans un dossier plus court aide aussi, par exemple une bibliothèque Steam à la racine d'un disque plutôt que sous `Program Files (x86)`.

## Restaurer et annuler
> Ce que fait chaque option d'annulation et de restauration, de la plus légère à la remise à zéro complète.

### Annuler
De nombreuses actions s'appliquent immédiatement et affichent **Annuler** dans la barre d'état : **Désactiver** et **Activer** un remplacement ou un mod utilitaire, **Monter** et **Descendre**, **Retirer les mods du Manager**, le changement de méthode de remplacement, l'activation ou la désactivation du chargeur de fichiers libres, **Retirer le PAK**, et l'activation ou la désactivation d'une variante. Une annulation reste possible jusqu'à votre modification suivante ou la fermeture du Manager. Si elle ne peut pas encore s'exécuter, elle dit pourquoi et reste disponible.

**La désinstallation ne s'annule pas.** Elle ne garde aucune copie : réinstallez le mod depuis la Bibliothèque. Une tenue ou un remplacement sans source dans la bibliothèque (un dépôt manuel) va plutôt à la Corbeille. Si la Corbeille ne peut pas l'accepter, une tenue reste installée et les fichiers d'un remplacement sont supprimés ; la ligne d'état précise lequel. Supprimer un mod dans la Bibliothèque le place aussi dans la Corbeille.

### Retirer les mods du Manager
**Engrenage → Restaurer → Retirer les mods du Manager** retire tous les remplacements et mods utilitaires installés par le Manager et restaure les fichiers d'origine. Cela inclut REFramework et Slotsloader si le Manager les a installés : les tenues ajoutées ne se chargent donc plus tant que vous n'avez pas appuyé sur **Annuler**, qui remet tout en place. L'annulation attend tant que votre gestionnaire de mods externe a des mods installés et prend fin à votre modification suivante ; vos remplacements activés sont donc d'abord enregistrés dans un préréglage. Vos tenues ajoutées et les mods de votre gestionnaire de mods externe ne sont pas touchés. La même action s'appelle **Restaurer les originaux** dans le bandeau de la page Installés et dans **Réglages → Fichiers du jeu et remplacements**.

### Restaurer le jeu d'origine
**Engrenage → Restaurer → Restaurer le jeu d'origine** demande d'abord confirmation et ne s'annule pas. Fermez d'abord SF6 et votre gestionnaire de mods externe. Cette action retire :

- tous les mods installés par ce Manager, sauf son REFramework, son Slotsloader et son Native Core ;
- tous les mods installés par votre gestionnaire de mods externe (sa liste est vidée) ;
- tous les PAK de patch (`re_chunk_000.pak.patch_NNN.pak`) et le dossier `natives`.

Elle rétablit ensuite les entrées du jeu que les mods avaient invalidées. Vos tenues ajoutées restent, et vos mods restent dans vos bibliothèques pour être réinstallés. Un REFramework ou un Slotsloader installé par votre gestionnaire de mods externe est retiré avec ses mods : les tenues ajoutées nécessitent alors de les réinstaller.

!! AUCUNE ANNULATION: Restaurer le jeu d'origine ne peut pas être annulé. Essayez d'abord [[Restore and undo#Remove this Manager's mods|Retirer les mods du Manager]].

### Quand un autre outil a modifié un fichier
Si un autre outil a remplacé ou supprimé un fichier installé par le Manager, la désinstallation ou la restauration affiche « Fichiers du jeu modifiés par un autre outil ». **Restaurer l'original** remet le fichier du jeu, **Garder le fichier actuel** laisse le fichier de l'autre outil, et **Annuler** ne change rien.

Les données propres d'un mod utilitaire ne sont pas concernées. Les fichiers qu'un mod fournit sous `reframework/data` sont ses réglages et ses données enregistrées, et le mod peut les réécrire pendant que SF6 tourne. Le Manager les laisse tels que le mod les a écrits : aucun avis, et **Réappliquer** les conserve. Désinstaller ou désactiver le mod les retire avec lui. Un fichier manquant est tout de même remis par **Réappliquer**.

Pour tout autre fichier modifié d'un mod utilitaire que vous voulez garder tel quel (un script que vous avez modifié, par exemple), cliquez sur **Garder tel quel** dans l'avis « Fichiers du jeu modifiés ». Le Manager laisse alors ce fichier tranquille : aucun avis, et **Réappliquer** le conserve. Il reste un fichier du mod : désinstaller ou désactiver le mod le retire, et une mise à jour qui en fournit une nouvelle version le remplace. **Annuler** le signale à nouveau. **Garder tel quel** n'est pas proposé pour les fichiers du jeu remplacés (`natives`) ni pour les fichiers de Slotsloader : là, une modification signifie qu'un autre outil a pris le fichier, et c'est **Réappliquer** ou la désinstallation qui tranche.

# Référence

## Fichiers et dossiers
> Où le Manager garde ses données, et ce qu'il place dans le dossier du jeu.

### Le dossier du Manager
- `Slotsloader Manager.exe`, avec son `.exe.config` à côté, et `README.md`.
- `7-Zip` : la copie de 7-Zip utilisée pour les archives RAR et 7Z.
- `Slotsloader` : la version de Slotsloader que le Manager installe, pour que son installation fonctionne hors ligne.
- `Data` : vos réglages et données (voir ci-dessous). Gardez-le lors d'une mise à jour.

Vous pouvez déplacer ou renommer tout le dossier, `Data` compris, quand le Manager est fermé. Ne déplacez jamais `Data` seul.

### Le dossier Data
Ouvrez-le avec **Réglages → Général → Ouvrir le dossier Data**.

- `settings.json` (dossier du jeu, 7-Zip, bibliothèques de mods), `view-settings.json` (fenêtre et filtres choisis) et `replace-settings.json` (réglages des remplacements).
- `log.txt` : le journal du Manager. Partagez-le quand vous demandez de l'aide.
- `history.jsonl` : la chronologie de la page Historique.
- `replace-state.json` et `replace-store` : vos remplacements installés et leurs copies stockées. Le stockage peut être déplacé dans **Réglages → Fichiers du jeu et remplacements**.
- `replace-backups` et `pak-backups` : les fichiers d'origine du jeu et les tables PAK que la désinstallation rétablit.
- `downloads`, `leftover-paks`, `leftover-files`, `pak-repairs`, `portraits` et `updates` : les téléchargements, les PAK et fichiers orphelins retirés gardés pour l'annulation, les traces de réparation, les portraits des combattants et la version précédente après une mise à jour.

### Dans le dossier du jeu
- `reframework\costume_mods\<Character>\<Outfit name>` : les tenues ajoutées. Celles désactivées attendent dans `reframework\.slotsloader-installer-disabled`.
- `reframework\.slotsloader-installer-presets` : vos préréglages.
- `reframework\data\SF6_Costumes_Data` : les données de Slotsloader, dont `outfits.json`, `variants.json` et `variant_choices.json`.
- `natives` : les fichiers remplacés en fichiers libres.
- `re_chunk_000.pak.patch_NNN.pak` : les PAK de patch des mods PAK, le PAK de tenues de Slotsloader et d'autres outils. SF6 les lit dans l'ordre des numéros et s'arrête au premier numéro manquant.
- `dinput8.dll` (REFramework) et `amd_ags_x64.dll` (Slotsloader). Les fichiers qu'ils remplacent sont sauvegardés et remis en place à la désinstallation.
- `SF6_CostumeLoader.log` : le journal de Slotsloader.

## Ligne de commande
> Vérifier et gérer les mods sans ouvrir la fenêtre.

`Slotsloader CLI.exe` n'est pas inclus dans le téléchargement : compilez-le à partir du code source sur GitHub (`build.ps1`) et placez-le à côté du Manager. Il utilise le même dossier `Data`, les mêmes réglages et les mêmes contrôles de sécurité. Lancez-le depuis PowerShell dans le dossier du Manager, par exemple `& '.\Slotsloader CLI.exe' replace-status`. Le guide complet est `docs/CLI.md` dans le code source.

### Commandes utiles
- `list-options <mod>` : les identifiants d'options du mod, les options par défaut et le nombre de fichiers.
- `test-mod <mod>` : vérifie la sélection d'un mod sans rien installer. Sans `--select`, il utilise les options par défaut du mod ; choisissez les options d'un pack avec `--select <ID>`.
- `replace-status` : fichiers du jeu, remplacements installés, PAK de patch (orphelins compris) et problèmes éventuels. Ne modifie rien.
- `replace-plan <mod>` : la vérification de Remplacer l'original.
- `replace-install <mod>` et `replace-uninstall <name>` : installer ou désinstaller un remplacement.
- `replace-reapply` : équivaut à **Réappliquer** après une mise à jour de SF6.
- `replace-restore-all --yes` : équivaut à **Retirer les mods du Manager**, mais sans annulation possible.
- `replace-vanilla --yes` : équivaut à [[Restore and undo#Restore game to vanilla|Restaurer le jeu d'origine]].
- `pak-repair` : liste les entrées du jeu laissées invalidées par un autre outil ; ajoutez `--yes` pour réparer celles qui sont confirmées.
- `variants` : liste les variantes des archives déposées dans `costume_mods` ; `--set` en active ou désactive une.
- `update-check` et `update-rollback` : rechercher les mises à jour, ou revenir à la version d'avant la dernière mise à jour.

`--game <folder>` choisit le dossier du jeu ; sans lui, celui des Réglages est utilisé. Le code de sortie 0 signifie succès, 1 refus ou échec (la raison est affichée), 2 arguments invalides.

## Obtenir de l'aide
> Où demander, et quoi envoyer pour qu'on puisse vous aider rapidement.

### Demander sur Discord
**Réglages → À propos → Discord** (sous **Communauté et aide**) ouvre l'invitation. L'icône Discord à l'extrémité droite de la barre d'état fait de même. La carte **Code source** mène à la page GitHub, où vous pouvez signaler des problèmes.

### Quoi partager
- Ce que vous avez fait, ce que vous attendiez, et le lien de téléchargement du mod.
- Le journal du Manager, `Data\log.txt` (**Réglages → Général → Ouvrir le dossier Data**).
- Pour les tenues ajoutées, le journal de Slotsloader : `SF6_CostumeLoader.log` dans le dossier du jeu. Les lignes qui commencent par `WARN` ou `ERROR`, et les lignes `check:`, montrent ce qu'il a trouvé et réparé.
- Pour un remplacement, le Rapport (cliquez sur **Rapport**) ou une capture d'écran de celui-ci.
- Pour un bandeau de la page Installés, cliquez sur son texte pour voir tous les détails. Ctrl+C les copie.

Avant de publier, retirez tout ce qui est personnel des chemins, comme votre nom d'utilisateur Windows.
