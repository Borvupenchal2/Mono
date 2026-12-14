# MonoFix

Correcteur stéréo du bas du spectre, pensé pour le kick extratone dans FL Studio (Patcher, sortie d'ampli simulé, piste de mix).
VST3 + application Standalone, **latence 0**, sortie bit-identique à l'entrée quand tout est neutre.

![MonoFix](docs/screenshot.png)

> **Binaire Windows prêt à l'emploi :** `MonoFix-Windows-x64.zip`. Copie le dossier `MonoFix.vst3` dans `C:\Program Files\Common Files\VST3\`, puis lance un scan dans FL (détails dans `LISEZMOI.txt`). La compilation ci-dessous ne sert que si tu veux reconstruire le plugin toi-même.

```
entrée ─► [1] ALIGNEMENT L/R ─► [2] M/S ─► [3] MONO BASS ─► [4] LARGEUR ─► [5] ÉCOUTE ─► [6] BYPASS ─► sortie
          Ø L, Ø R, délai              passe-haut sur     gain du Side    solo Mid /
          fractionnaire (0-100 smp)    le SIDE seulement  (0-100 %)       Side / Side < Fc
```

L'ordre compte : sous la coupure, le Mono Bass produit (L+R)/2. Si L et R sont en opposition de phase dans les basses, ce mono s'annule comme n'importe quel bouton mono. L'alignement est donc fait **avant** la mise en mono.

---

## Compiler sous Windows

### Ce qu'il faut installer (une fois)
1. **Visual Studio 2022 Community** (ou plus récent), charge de travail **« Développement Desktop en C++ »**. CMake est fourni avec.
2. **Git for Windows** (CMake s'en sert pour télécharger JUCE 9.0.7 au premier build).

### Build
Ouvre **« Developer PowerShell for VS »**, puis :

```powershell
cd C:\chemin\vers\MonoFix
cmake -B build
cmake --build build --config Release
```

Le premier build dure ~5-10 min (JUCE est téléchargé et compilé), les suivants sont rapides.

Résultats :
- `build\MonoFix_artefacts\Release\VST3\MonoFix.vst3` (un **dossier** : c'est le format VST3)
- `build\MonoFix_artefacts\Release\Standalone\MonoFix.exe`

> Tu as déjà JUCE en local ? `cmake -B build -DMONOFIX_JUCE_DIR=C:\chemin\vers\JUCE`

### Sans installer Visual Studio : GitHub Actions
Pousse le dossier dans un dépôt GitHub : le workflow `.github/workflows/build-windows.yml` compile le plugin sur une machine Windows, lance les tests DSP, puis valide le VST3 avec pluginval. Récupère l'artefact **MonoFix-Windows-x64** dans l'onglet *Actions*.

### Build croisé depuis Linux (sans Windows)
JUCE 9 ne supporte plus MinGW, mais JUCE 7.0.12 oui, et le code compile avec les deux :
```bash
git clone --depth 1 --branch 7.0.12 https://github.com/juce-framework/JUCE.git JUCE7
cmake -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake \
      -DMONOFIX_JUCE_DIR=$PWD/JUCE7 -DMONOFIX_LTO=OFF
cmake --build build-win
```
Il faut `g++-mingw-w64-x86-64-posix`. Le runtime est lié statiquement : la DLL ne dépend que de DLL système Windows. C'est ainsi qu'est produit `MonoFix-Windows-x64.zip`.

### Installer dans FL Studio
1. Copie le dossier `MonoFix.vst3` dans `C:\Program Files\Common Files\VST3\` (droits administrateur).
2. FL Studio : **Options ▸ Manage plugins**, lance un scan, puis mets MonoFix en favori.
3. Dans **Patcher** : place MonoFix après ta somme low/high (ou après le simulateur d'ampli) et avant la sortie vers FL.

---

## Méthode de travail (2 minutes)

1. **Diagnostic.** Ouvre la fenêtre et joue le kick. Dans le corrélateur, le **trait blanc** donne l'entrée et la **barre** la sortie. Une bande sous 0 (zone rouge) est en opposition de phase : elle s'annulera en mono.
2. **Écoute le problème.** ÉCOUTE ▸ **SIDE LOW** + **AVANT** : tu n'entends que le Side sous la coupure, c'est-à-dire ce qui « bave ».
3. **Aligne si besoin.** Si les basses sont négatives ou très basses en entrée, joue ~1 s puis clique **AUTO** : MonoFix mesure le décalage et la polarité sur 20-250 Hz et règle Ø / délai. Si AUTO répond « trop décorrélé », ce n'est pas un défaut d'alignement : c'est de la vraie stéréo, et le Mono Bass suffit.
4. **Mono Bass.** Règle la fréquence au knob ou en glissant la ligne cyan du corrélateur. Toutes les barres à gauche de la ligne doivent monter à **+1** en sortie.
5. **Vérifie.** ÉCOUTE ▸ SIDE LOW + **APRÈS** : ça doit être (quasi) silencieux. Le meter **SIDE RETIRÉ** donne le niveau enlevé (dBFS RMS) et de combien l'énergie du Side a baissé (dB).
6. Repasse ÉCOUTE sur **OFF**. Quand un solo est actif, la section a un contour vert et affiche « SOLO ACTIF ».

---

## Contrôles

| Section | Contrôle | Rôle |
|---|---|---|
| Mono Bass | ON | Passe-haut Butterworth sur le **Side uniquement**. Le Mid n'est jamais filtré. |
| | Fréquence | 20-300 Hz (défaut 120). Liée à la ligne du corrélateur. Double-clic = 120 Hz, saisie au clavier possible. |
| | Pente | 12 / 24 / 48 dB/oct (vrais Butterworth d'ordre 2 / 4 / 8). |
| Largeur | Knob | Gain du Side restant, 0-100 %. Ne dépasse jamais 100 % : MonoFix n'élargit pas. |
| | MONO TOTAL | Side à −∞ sur tout le spectre (mono propre une fois aligné). |
| Alignement L/R | Ø L / Ø R | Inversion de polarité d'un canal, pleine bande. |
| | Délai | Retarde L (gauche du centre) ou R (droite) de 0 à 100 échantillons, par pas de 0.1. Latence du plugin : 0. |
| | AUTO | Corrélation croisée des basses d'entrée : règle délai + polarité. Refuse si le résultat n'est pas fiable. |
| Écoute | OFF / MID / SIDE / SIDE LOW | Solos joués en mono sur les deux enceintes. SIDE LOW = Side sous la coupure, même pente que le Mono Bass. |
| | AVANT / APRÈS | Écouter l'entrée (diagnostic) ou la sortie corrigée (vérification). |
| En-tête | BYPASS | Bypass de l'hôte inclus. Fondu de 10 ms, puis sortie = entrée au bit près. |
| | Presets | Voir ci-dessous. |

La fenêtre se redimensionne (coin en bas à droite) et retient sa taille. Chaque contrôle a une bulle d'aide.

### Presets
| Preset | Mono Bass | Pente | Largeur |
|---|---|---|---|
| Kick Mono Tight | 150 Hz | 48 dB | 100 % |
| Amp Sim Repair | 200 Hz | 24 dB | 70 % (puis AUTO) |
| Subtle Cleanup | 80 Hz | 12 dB | 100 % |
| Full Mono Low | 300 Hz | 48 dB | 100 % |
| Neutre (tout à zéro) | OFF | – | 100 %, alignement remis à 0 |

Les presets ne touchent pas à l'alignement L/R, qui dépend de ta source (sauf « Neutre »). Ils sont gérés dans le plugin et non comme « programmes » VST3 : FL ne peut donc pas écraser tes réglages en rechargeant un projet.

### Le corrélateur
8 bandes, dont 5 sous 250 Hz (20-40, 40-63, 63-100, 100-160, 160-250, 250-630, 630-2.5k, 2.5k-20k), plus une colonne GLOBAL. La valeur est la corrélation de Pearson L/R, pondérée par l'énergie, intégrée sur ~250 ms. Une bande trop faible (< −65 dBFS) s'affiche « — ».

---

## Notes techniques
- **Zéro latence** : uniquement des filtres IIR (SVF « TPT », stables même quand on modifie la fréquence en continu). Contrepartie inévitable sans latence : autour de la coupure, le Side garde une légère rotation de phase par rapport au Mid. C'est inaudible en pratique ; une version à phase linéaire demanderait de la latence.
- **Pas de coloration** : traitement en double précision. Quand tout est neutre (Mono Bass OFF, largeur 100 %, pas d'alignement, pas de solo), l'audio n'est pas touché du tout : la sortie est bit-identique à l'entrée, ce qui est vérifié par les tests.
- **Changements sans clic** : chaque paramètre est lissé (fréquence en log, fondus entre pentes, entre solos, pour la polarité et pour le bypass).
- **CPU** (mesuré à 48 kHz, en % d'un cœur) : neutre 0,01 %, Mono Bass actif 0,18 %, tout actif 0,27 %, fenêtre ouverte 0,86 %. Le corrélateur et les meters ne tournent que quand la fenêtre est ouverte.
- **Formats** : VST3 et Standalone, stéréo vers stéréo.

## Tests
```powershell
cmake -B build -DMONOFIX_BUILD_TESTS=ON
cmake --build build --config Release
build\MonoFixTests_artefacts\Release\MonoFixTests.exe
```
22 vérifications : passthrough et bypass bit-exacts, Mid intact, réponse des 3 pentes comparée à la théorie Butterworth, délais entier et fractionnaire, AUTO (délai, polarité, refus sur du signal décorrélé ou du silence), solos, sauvegarde et rechargement de projet, automation aléatoire intensive, benchmark CPU. `--snapshot ui.png` génère aussi une capture de l'interface.

## Licence
Le code de MonoFix est sous GPLv3. Il s'appuie sur JUCE : AGPLv3 ou licence commerciale pour JUCE 9, GPLv3 ou licence commerciale pour JUCE 7. Pour ton usage perso, rien à faire. Si tu distribues le plugin, fournis le code source (GPLv3 ou AGPLv3 selon la version de JUCE) ou prends une licence JUCE.
