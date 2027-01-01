# Pulse v0.1 — Spécification initiale

**Statut :** proposition de conception à valider  
**Langage :** C++20  
**Systèmes visés :** Unix/POSIX (Linux, FreeBSD et systèmes compatibles)  
**Build :** CMake  
**Principe :** Pulse est un orchestrateur de commandes autonome. Il peut exécuter localement via POSIX ou à distance via SSH. NOX pourra devenir un backend optionnel ultérieurement, mais Pulse ne dépend pas de NOX.

## 1. Objectifs

Pulse doit permettre de :

- lancer une ou plusieurs commandes Unix dans une session ;
- organiser les commandes en vagues ;
- exécuter des commandes séquentiellement ou en parallèle ;
- exécuter localement par défaut ;
- exécuter à distance via SSH lorsqu'une cible `user@host` est indiquée ;
- capturer séparément stdout et stderr dans des fichiers ;
- afficher un suivi pendant l'exécution, puis un rapport final ;
- supprimer les données de session par défaut et les conserver avec `--keep` ;
- arrêter l'orchestration sur échec lorsque `--stop-on-failure` est demandé.

Pulse ne doit pas s'appeler lui-même comme commande enfant. Cette protection doit être appliquée à la résolution de la commande, sans prétendre empêcher toutes les récursions indirectes via des scripts.

## 2. Syntaxe de commande proposée

Formes de base :

```sh
pulse run -- ls -l Downloads
pulse run ki@prod -- apt-get update
pulse run --keep --stop-on-failure ki@prod -- "apt-get update ++ apt-get upgrade"
```

- Sans cible explicite : exécution locale.
- Avec une cible `user@host` avant le séparateur : exécution distante via SSH.
- Le premier `--` après les options et l'éventuelle cible sépare les paramètres de Pulse du plan de commandes.
- Les options Pulse ne doivent pas être confondues avec les arguments du programme enfant.

### Opérateurs de plan

| Opérateur | Sens proposé |
|---|---|
| `++` | Commandes séquentielles, dans l'ordre |
| `//` | Commandes lancées en parallèle |
| `\\` | Fin de vague et début de la suivante |

Exemple conceptuel :

```text
vague 1 : commande A ++ commande B
vague 2 : commande C // commande D
vague 3 : commande E
```

**Réserve lexicale importante :** le caractère barre oblique inverse est spécial dans les shells. Une barre oblique inverse finale sert généralement à continuer une ligne. Pour représenter un opérateur littéral transmis à Pulse, l'utilisateur devra probablement saisir `\\\\` comme token, ou Pulse devra proposer une notation alternative. Le comportement exact doit être validé avant de figer la grammaire.

La grammaire doit être analysée par Pulse ; elle ne doit pas être exécutée comme une chaîne shell locale. Pour les commandes distantes composées, le backend SSH devra transmettre la commande au shell distant avec un encodage/quoting maîtrisé. Les arguments de commande simples doivent rester des arguments distincts autant que possible.

## 3. Sémantique d'exécution

### Séquentiel

Les commandes liées par `++` sont lancées l'une après l'autre. Par défaut, une erreur ne bloque pas automatiquement les commandes suivantes ; le résultat de chaque commande est conservé.

### Parallèle

Les commandes liées par `//` sont lancées sans attendre la fin des autres commandes du groupe. Pulse attend la fin de toutes les commandes du groupe avant de poursuivre.

### Vagues

Une nouvelle vague ne commence qu'après la fin de toutes les commandes de la vague précédente. Chaque commande possède un état, un code de sortie, une durée et ses propres journaux.

### Arrêt sur échec

Sans `--stop-on-failure`, Pulse continue l'orchestration après un échec et collecte tous les résultats.

Avec `--stop-on-failure` :
- en séquentiel, les commandes suivantes non démarrées sont ignorées après un échec ;
- en parallèle, Pulse demande l'arrêt des autres commandes encore actives de la vague, puis attend leur terminaison ;
- les vagues suivantes ne sont pas démarrées ;
- les commandes échouées, annulées et ignorées ont des états distincts dans le rapport.

La méthode d'arrêt (signal initial, délai de grâce, puis arrêt forcé) doit être définie par le superviseur de processus.

## 4. Capture et cycle de vie des sessions

Chaque commande dispose d'un fichier stdout et d'un fichier stderr. Chaque flux est écrit sur disque et peut être lu simultanément par l'interface de Pulse avec un curseur de lecture indépendant. À la fin, les fichiers peuvent être relus intégralement.

Organisation logique :

```text
<pulse-session-root>/
├── stdout/
│   └── <session-id>/<command-id>.log
├── stderr/
│   └── <session-id>/<command-id>.log
└── reports/
    └── <session-id>/report.json
```

- Les sessions temporaires sont stockées dans un répertoire privé et nettoyées après fermeture de l'interface de résultat.
- `--keep` conserve les journaux et le rapport dans un emplacement persistant de Pulse.
- Les identifiants de session et de commande doivent être uniques ; les noms lisibles ne sont que des étiquettes.
- Les répertoires et fichiers doivent avoir des permissions restrictives.
- Le rapport JSON référence les journaux au lieu de recopier de grandes sorties dans le JSON.
- Une progression réelle n'est affichée que si elle est fournie par le programme ou calculable de manière fiable. Sinon, Pulse affiche une animation indéterminée et le temps écoulé.

## 5. Cibles et backends

### Backend local

- Lance directement les programmes via les primitives POSIX.
- Ne requiert pas de shell pour une commande simple.
- Gère stdout, stderr, statut, signaux et durée.
- Supervise les processus enfants et doit définir le traitement des descendants.

### Backend SSH

- Utilise le client SSH du système ; aucun agent Pulse n'est requis sur l'hôte distant.
- Réutilise la configuration SSH de l'utilisateur lorsque possible.
- Distingue erreur de connexion, erreur de lancement distant et code de sortie distant.
- Documente les limites en cas de perte réseau : sans agent distant, Pulse ne peut pas garantir la supervision continue d'un processus distant après perte de la connexion.
- Les commandes distantes composées sont transmises comme commande au shell distant, avec quoting explicite.

## 6. Rapport

Le rapport de session doit contenir au minimum :
- version du schéma ;
- identifiant de session, cible et horodatages ;
- plan de vagues et commandes ;
- commande/arguments ou chaîne distante transmise ;
- état final, code de sortie ou signal, durée ;
- chemins et tailles des journaux stdout/stderr ;
- erreurs de transport ou de lancement ;
- commandes ignorées ou annulées et raison.

Les états doivent distinguer au minimum : en attente, en cours, terminé avec succès, échec, annulé, ignoré et erreur de connexion.

## 7. Architecture logicielle proposée

```text
src/
  main.cpp
  cli/
    argument_parser.cpp
    plan_parser.cpp
  plan/
    command.cpp
    wave.cpp
    execution_plan.cpp
  runtime/
    orchestrator.cpp
    session.cpp
    process.cpp
    output_capture.cpp
  backends/
    local_backend.cpp
    ssh_backend.cpp
  report/
    report_writer.cpp
    report_reader.cpp
  ui/
    progress_view.cpp
    result_view.cpp

include/pulse/...
tests/
  cli/
  plan/
  runtime/
  backends/
  report/
```

Responsabilités :
- **CLI/Plan parser** : transforme l'entrée utilisateur en plan structuré.
- **ExecutionPlan** : représente les vagues et commandes sans connaître les détails POSIX ou SSH.
- **Orchestrator** : applique l'ordre, le parallélisme et la politique d'échec.
- **Backend** : exécute une commande locale ou distante.
- **Session/OutputCapture** : gère les journaux et les états.
- **Report** : sérialise le résultat.
- **UI** : affiche le suivi et le rapport sans posséder la logique d'exécution.

## 8. Hors périmètre initial

- Agent Pulse distant.
- Démon permanent et planification récurrente.
- Langage de script complet.
- Dépendance obligatoire à NOX.
- Garantie de supervision distante après rupture SSH.
- Progression artificielle estimée à partir du volume de sortie.

## 9. Points à valider avant de figer la grammaire

1. La notation exacte de la nouvelle vague, car `\\` est spécial dans les shells.
2. La manière de représenter les commandes : arguments natifs pour les commandes simples et chaîne explicitement shell pour les compositions.
3. Le comportement exact des groupes mixtes `++` et `//`.
4. Le traitement de stdin pour les modes non interactif et interactif.
5. Le format et le chemin final des fichiers persistants.

Cette spécification est une base de discussion ; elle ne constitue pas encore un contrat CLI stable.
