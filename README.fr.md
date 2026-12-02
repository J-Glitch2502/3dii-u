# 3Dii U

🇫🇷 [Lire en français](README.fr.md)

*Traduction française par [I-Playz-S](https://github.com/I-Playz-S)*

3Dii U transforme les jeux Nintendo 3DS que vous possédez en jeux Wii U. Il recompile le code ARM du jeu en C, compile celui-ci pour le processeur PowerPC de la Wii U, traduit les appels du GPU de la 3DS vers le GPU de la Wii U, et empaquette le résultat sous forme d'un titre installable avec WUP Installer GX2 sur une Wii U moddée.

## Construit sur

3Dii U existe grâce aux projets open-source suivants. Leurs mentions complètes et textes de licence se trouvent dans
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

- **[3dsrecomp](https://github.com/nathsou/3dsrecomp)** par **Nathan Soufflet (nathsou)**, EUPL-1.2 : le recompilateur et le runtime 3DS sur lesquels 3Dii U est basé. Il se trouve dans `third_party/3dsrecomp`, avec les modifications de ce projet pour la Wii U.
- **[devkitPro](https://devkitpro.org/)** : devkitPPC (GCC, Binutils, newlib), [wut](https://github.com/devkitPro/wut) et [wut-tools](https://github.com/devkitPro/wut-tools), la chaîne d'outils Wii U.
- **[CafeGLSL](https://github.com/Exzap/CafeGLSL)** par **Exzap**, basé sur Mesa (MIT) : le compilateur de shaders pour le GPU de la Wii U.
- **[FFmpeg](https://ffmpeg.org/)** (LGPL-2.1+) : son décodeur AAC, pour les jeux utilisant de la musique AAC.
- **[makerom](https://github.com/3DSGuy/Project_CTR)** de Project_CTR par **3DSGuy, applestash et Jakcron** (MIT), et **[pyctr](https://github.com/ihaveamac/pyctr)** par **Ian Burgwin (ihaveamac)** (MIT) : lecture et décryptage de vos dumps.
- **[Qt et PySide6](https://www.qt.io/)** (LGPL-3.0), **[Python](https://www.python.org/)**, **[PyCryptodome](https://www.pycryptodome.org/)**, **[cryptography](https://cryptography.io/)** et **[PyInstaller](https://pyinstaller.org/)** : l'application Builder.
- **[woomïnstaller](https://github.com/shinyquagsire23/woominstaller)** par **shinyquagsire23** (LGPL-2.1) : l'animation de démarrage incluse dans chaque titre.

Sa documentation s'appuie sur [3dbrew](https://www.3dbrew.org/) et [WiiUBrew](https://wiiubrew.org/). La structure WUP a été étudiée à partir de [NUSPacker](https://github.com/Maschell/NUSPacker) de Maschell, mais aucun code de NUSPacker n'est utilisé.

## Gratuit et open-source

3Dii U est **100 % gratuit et open-source**, sous licence [European Union Public Licence v1.2](LICENSE). Chaque version est gratuite : il n'y a aucune version payante, aucun accès bêta payant et aucune fonctionnalité verrouillée derrière un paiement. Vous pouvez l'utiliser, l'étudier, le partager et le modifier selon les termes de l'EUPL-1.2. Si vous distribuez une version modifiée, vous devez en fournir le code source sous la même licence.

**Statut : bêta, Windows uniquement.** Le menu **Games → Compatibility List** du Builder affiche des résultats distincts pour la console Wii U et pour Cemu. Les notes de test et problèmes connus se trouvent dans [`builder/compat.json`](builder/compat.json).

## Ce que vous devez fournir

3Dii U ne contient **aucune donnée de jeu, aucune clé et aucun fichier Nintendo**. Il n'y a aucun code de jeu, aucune ressource (asset) ni aucun code C généré dans ce dépôt ou dans l'application. Tout provient de vos propres consoles et de vos propres jeux, que vous devez dumper vous-même :

| Fichier | Ce que c'est | D'où il provient |
|---|---|---|
| Vos dumps de jeux (`.3ds`, `.cci`, `.cia`) | Les jeux 3DS que vous possédez, ainsi que leurs mises à jour et DLC si vous les avez | Dumpés depuis votre propre 3DS, par ex. avec [GodMode9](https://3ds.hacks.guide/) |
| `otp.bin` | La mémoire OTP (programmable une seule fois) de votre Wii U. Le WUP est empaqueté avec la clé qu'elle contient | La sauvegarde NAND de votre propre Wii U ([Wii U Hacks Guide](https://wiiu.hacks.guide/)) |
| `boot9.bin` | La ROM de démarrage ARM9 de votre 3DS. Nécessaire uniquement pour les dumps chiffrés | Dumpé depuis votre propre 3DS avec GodMode9 |
| `seeddb.bin` | La base de données de seeds de votre 3DS. Nécessaire uniquement pour certains jeux numériques | Dumpé depuis votre propre 3DS avec GodMode9 |
| Fichiers système 3DS (`0004009b` et `000400db`) | La police partagée, les données Mii et la liste de mots interdits de votre 3DS, que les jeux chargent depuis la console | Votre propre 3DS : GodMode9, ou « Set Up System Files » d'Azahar avec l'Artic Setup Tool |

Le Builder vérifie chaque fichier avant de l'utiliser pour une compilation. Il n'affiche, ne stocke et ne téléverse jamais leur contenu, et ne les intègre jamais : l'application refuse de créer le paquet si l'un de ces fichiers s'y trouve. Ne demandez pas ces fichiers dans le suivi des problèmes (Issues) et ne les publiez pas. Les liens vers des jeux ou clés protégés par le droit d'auteur sont interdits partout dans ce projet.

Pour jouer aux jeux que vous compilez, vous avez besoin d'une Wii U exécutant [Aroma](https://aroma.foryour.cafe/) **avec son module sigpatches** (`01_sigpatches.rpn`). Sans ce module, les jeux compilés s'arrêtent avec l'erreur 199-9999. Vous aurez également besoin de [WUP Installer GX2](https://github.com/Fangal-Airbag/wup-installer-gx2).

## Utilisation

La plupart des utilisateurs voudront utiliser **3Dii U Builder**, l'application de bureau située dans [`builder/`](builder/README.md). Vous sélectionnez un dump, et l'application compile le jeu et le place sur votre carte SD. Les versions autonomes de l'application ne nécessitent ni Python ni chaîne d'outils. Son bouton « About », ainsi que la commande `pipeline.py --credits`, listent les projets sur lesquels elle repose. Son interface et sa direction artistique sont signées syntcity, et sennecaelen ainsi que Clone-34242342 ont contribué au code.

[creeper88-boy](https://github.com/creeper88-boy) a contribué aux correctifs d'extraction de premier essai dans [#24](https://github.com/J-Glitch2502/3dii-u/pull/24), à la prise en charge du mode de compilation pour Ocarina of Time 3D dans [#42](https://github.com/J-Glitch2502/3dii-u/pull/42) et aux bases de la gestion des entrées Circle Pad Pro / New 3DS dans [#44](https://github.com/J-Glitch2502/3dii-u/pull/44). Les corrections d'intégration et la validation sont suivies séparément.

[Clone-34242342](https://github.com/Clone-34242342) a contribué à la prise en charge du démarrage des CRO compressés et des modules statiques dans [#16](https://github.com/J-Glitch2502/3dii-u/pull/16), ainsi qu'à des correctifs pour la réentrance d'écriture des sauvegardes, la libération des cibles de rendu, la gestion de la pile IF des shaders PICA, la pression sur les registres des vertex shaders, le regroupement par tuiles Y2R et les opérations sur les octets ARM utilisées par les décodeurs vidéo dans [#54](https://github.com/J-Glitch2502/3dii-u/pull/54).

[Mertoxx07](https://github.com/Mertoxx07) a signalé et testé le routage du framebuffer avec remplissage (padding) du GamePad dans [#37](https://github.com/J-Glitch2502/3dii-u/issues/37).

[matte-oss](https://github.com/matte-oss) a identifié des appels de rendu ignorés à tort et des sources de transfert d'affichage obsolètes dans [#52](https://github.com/J-Glitch2502/3dii-u/issues/52).

[Walegy](https://github.com/Walegy) a contribué au design d'icône de style Console Virtuelle dans [#45](https://github.com/J-Glitch2502/3dii-u/issues/45). Le Builder applique son cadre partagé à l'icône SMDH de chaque jeu ; une icône personnalisée pour le menu Wii U conserve toutefois la priorité.

### Contributeurs de Builder 2.0

[creeper88-boy](https://github.com/creeper88-boy) a créé la [refonte du Builder, la localisation néerlandaise et les fonctionnalités de bureau](https://github.com/J-Glitch2502/3dii-u/pull/110). [Clone-34242342 (Little_mac)](https://github.com/Clone-34242342) a contribué au [travail sur le réseau Wii U, le rendu, les mises à jour natives et Proton](https://github.com/J-Glitch2502/3dii-u/pull/54).

## Contribuer au projet

- [ARCHITECTURE.md](ARCHITECTURE.md) explique comment un dump devient un WUP et le rôle de chaque partie du code.
- [CONTRIBUTING.md](CONTRIBUTING.md) couvre la chaîne d'outils, la compilation et les auto-vérifications.

| Dossier | Contenu |
|---|---|
| `third_party/3dsrecomp/` | Le recompilateur et le runtime 3DS de nathsou (EUPL-1.2), avec les modifications de ce projet |
| `port/wiiu/` | La partie Wii U : threads, graphismes GX2, shaders, audio, sauvegardes, entrées, menu en jeu |
| `port/pc/` | Une version Windows sans interface graphique du même runtime. Elle détecte le code manqué par le recompilateur et journalise les shaders utilisés par un jeu |
| `tools/` | La compilation (`tools/win/build3ds.py`), les étapes liées au titre et au WUP, les outils de shaders et les outils de développement |
| `builder/` | 3Dii U Builder : la fenêtre, le pipeline de compilation, la lecture des dumps, le décryptage et les mods |
| `phase0/` | Le premier prototype de faisabilité. L'empaqueteur WUP et les modèles de titres s'y trouvent toujours |

## Licence

Copyright © 2026 josiahg2502-glitch et les contributeurs de 3Dii U.

Sous licence [EUPL-1.2](LICENSE). Le projet 3dsrecomp de nathsou, dans `third_party/3dsrecomp`, est sous la même licence, et sa propre copie se trouve dans [`third_party/3dsrecomp/LICENSE`](third_party/3dsrecomp/LICENSE). Tout le reste utilisé ou distribué par 3Dii U, ainsi que les obligations de chaque licence pour une version publiée, se trouve dans [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

## Mentions légales

3Dii U est un projet indépendant. Il n'est **ni affilié à, ni approuvé, ni sponsorisé par Nintendo**. Nintendo 3DS, Wii U et les noms des jeux Nintendo sont des marques déposées de Nintendo, utilisés ici uniquement pour indiquer avec quoi le logiciel est compatible.

3Dii U est destiné uniquement aux jeux et fichiers système que vous avez dumpés vous-même à partir de consoles et de jeux que vous possédez, ainsi qu'aux homebrews. Ne l'utilisez pas avec des copies que vous ne possédez pas. Les jeux compilés contiennent du code issu de vos dumps et sont donc destinés uniquement à votre propre console : ne les partagez pas. Le logiciel est fourni « tel quel », sans garantie, conformément à la licence.
