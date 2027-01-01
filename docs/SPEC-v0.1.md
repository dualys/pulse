# Pulse v0.1 — Spécification de travail

**Statut :** conception en cours, interfaces non stabilisées  
**Langage :** C++20  
**Build :** CMake  
**Systèmes visés :** Unix/POSIX (Linux, FreeBSD et systèmes compatibles)

## 1. Objectif

Pulse est un orchestrateur de commandes Unix. Il construit un plan composé de vagues, exécute des séquences localement ou sur plusieurs machines, collecte les flux et produit un rapport. Pulse est autonome ; NOX pourra éventuellement devenir un backend optionnel, sans dépendance obligatoire.

## 2. Format des plans

Les orchestrations sont décrites dans des fichiers texte `.pulse`. Exemple :

```text
# deploy.pulse

apt update ++ apt upgrade -y <<< web1, web2
systemctl restart nginx <<< web1, web2
uptime // free -h <<< web1, web2, db1
git pull ++ make -j 8
~
systemctl status nginx <<< @production
```

### 2.1 Opérateurs

| Opérateur | Sémantique |
|---|---|
| `++` | Ajoute une commande à la séquence courante. Les commandes de cette séquence s'exécutent successivement dans le même contexte shell. |
| `//` | Termine la séquence courante et en commence une autre dans la même vague. Les séquences d'une vague sont exécutables en parallèle. |
| `<<<` | Affecte toute la vague à la liste de machines qui suit. |
| `~` | Marque explicitement une frontière de vague lorsqu'il apparaît seul sur une ligne. |

Chaque ligne physique non vide et non commentée représente une vague. Les lignes vides et les commentaires pleine ligne (premier caractère non blanc `#`) sont ignorés et ne créent pas de vague. Une ligne contenant uniquement `~` est une frontière explicite ; elle ne crée pas une vague vide. Les lignes ne sont pas concaténées implicitement.

Un `~` intégré à une commande est du texte shell ordinaire, par exemple `echo ~/src`.

### 2.2 Cibles

La clause `<<<` est facultative. En son absence, la vague cible la machine locale. Lorsqu'elle est présente, elle s'applique à toutes les séquences de la vague.

Les cibles sont séparées par des virgules et peuvent être :
- un alias SSH, par exemple `web1` ou `admin@192.0.2.10` ;
- un groupe Pulse, préfixé par `@`, par exemple `@production`.

La résolution des groupes et alias est une étape de validation distincte du parsing. Pulse doit pouvoir réutiliser la configuration OpenSSH de l'utilisateur (`~/.ssh/config`) pour les connexions distantes.

Règles lexicales appliquées par le parser v0.1 :
- Les opérateurs Pulse sont reconnus uniquement hors des chaînes entre apostrophes ou guillemets doubles, et lorsqu'ils ne sont pas échappés.
- Le texte des commandes est conservé pour le shell ; le parser ne cherche pas à valider la syntaxe shell.
- Les noms de groupes commencent par `@` et contiennent uniquement des lettres, chiffres, `_`, `-` ou `.`.
- Une destination SSH accepte un alias/nom d'hôte ou la forme `utilisateur@hôte`. Les IPv6 littérales entre crochets sont acceptées sous la forme `utilisateur@[2001:db8::1]`.
- Les entrées vides, les cibles commençant par `-`, les crochets incomplets et les doublons sont rejetés.
- La résolution DNS, la validité réelle des hôtes, les ports, les alias SSH et l'existence des groupes restent hors du parser.

Les erreurs de parsing invalident le document complet. Le résultat ne contient alors aucune vague exploitable.

### 2.3 Sémantique combinée

`A ++ B // C ++ D` représente deux séquences parallèles :
- séquence 1 : A puis B ;
- séquence 2 : C puis D.

Toutes les séquences sont exécutées pour chaque machine ciblée par la vague. La vague suivante attend la fin de toutes les exécutions de la vague courante.

Les commandes sont transmises à un contexte shell persistant ; Pulse ne doit pas imposer arbitrairement `/bin/sh`. Le shell et les particularités de démarrage de session doivent être déterminés par le transport et l'environnement de l'utilisateur. La gestion des sessions interactives/PTy reste à spécifier.

## 3. Validation préalable

Le fichier complet doit être analysé et validé avant toute exécution ou connexion. Une erreur invalide le plan entier : aucune commande ne doit être exécutée partiellement.

Commandes CLI prévues :
- `pulse check <file.pulse>` : analyser et valider sans exécuter ;
- `pulse exec -f <file.pulse>` : valider intégralement, puis exécuter.

La validation comporte plusieurs niveaux :
1. analyse lexicale et syntaxique ;
2. validation structurelle du plan ;
3. résolution des alias et groupes dans la configuration ;
4. contrôles de cohérence des options et des cibles.

Le validateur structurel vérifie notamment qu'un plan contient au moins une vague,
que chaque vague contient des séquences et que chaque séquence contient des
commandes non vides. Il vérifie également la cohérence entre la présence de la
clause de cibles et la liste de cibles, ainsi que l'absence de doublons.
Il ne résout pas les alias SSH, ne vérifie pas le réseau et ne charge pas encore
les groupes depuis un fichier de configuration.

Le parser et le validateur ne doivent ouvrir aucune connexion ni lancer de processus.
La commande `pulse check` exécute ces deux étapes et reste strictement non-exécutante.

## 4. Sessions et transports

Pulse utilise un modèle de session commun et deux transports :
- local : socket Unix ;
- distant : client OpenSSH du système.

Les sessions shell sont persistantes pendant l'orchestration et sont fermées à la fin. Les séquences parallèles doivent disposer de contextes d'exécution indépendants pour ne pas se concurrencer sur le même shell. La stratégie exacte de réutilisation des contextes entre les vagues devra être spécifiée avant l'implémentation du runtime.

Aucun agent Pulse distant n'est requis en v0.1. En cas de perte de connexion SSH, Pulse ne peut pas garantir la supervision continue ni la destruction immédiate d'un processus distant ; ce comportement doit être documenté.

## 5. Capture et rapports

Chaque exécution possède des flux stdout et stderr séparés, écrits dans des fichiers et lisibles simultanément par l'interface. Le rapport JSON référence les journaux au lieu d'intégrer des sorties potentiellement volumineuses.

Structure logique :

```text
<pulse-session-root>/
├── stdout/<session-id>/<execution-id>.log
├── stderr/<session-id>/<execution-id>.log
└── reports/<session-id>/report.json
```

Sans `--keep`, les données temporaires sont nettoyées après fermeture de la vue de résultat. Avec `--keep`, journaux et rapport sont conservés. Les permissions des répertoires et fichiers doivent être restrictives.

Le rapport contient au minimum l'identifiant de session, les vagues, les commandes, les cibles, les horodatages, les durées, les statuts, les codes de retour et les erreurs de transport.

## 6. Options d'exécution

Options envisagées :
- `--parallel N` : limite globale du nombre d'exécutions simultanées ;
- `--connect-limit N` : limite des connexions simultanées ;
- `--timeout SEC` : délai maximal d'exécution ;
- `--keep` : conserver les journaux et le rapport ;
- `--stop-on-failure` : arrêter le lancement des travaux suivants après un échec et demander l'arrêt des travaux actifs selon une politique de grâce.

Le nombre de commandes et de machines peut dépasser la limite de concurrence ; le scheduler doit appliquer les limites aux exécutions effectives, pas seulement au nombre de lignes.

## 7. Configuration

Le format retenu est un fichier `pulse.conf` simple, de type INI étendu, facile à lire et à parser. Les groupes Pulse peuvent référencer des alias OpenSSH. La structure détaillée de configuration reste à définir.

Exemple indicatif :

```ini
[global]
parallel = 10
connect_limit = 5
timeout = 120

[group.production]
machines = web1, web2, db1
```

## 8. Architecture logicielle

Composants envisagés :
- `cli` : options et commandes ;
- `plan` : modèle, lexer et parser ;
- `validation` : validation structurelle et résolution des cibles ;
- `runtime` : orchestrateur, scheduler et cycle de vie des sessions ;
- `transport` : socket Unix et OpenSSH ;
- `capture` : stdout/stderr ;
- `report` : rapport JSON ;
- `ui` : suivi des exécutions et vue multi-terminaux.

Le parser doit rester indépendant des transports, de la configuration et de l'exécution.

## 9. État de l'implémentation

La première tranche de code fournit :
- les structures `ExecutionPlan`, `Wave`, `Sequence` et `Command` ;
- un parser C++20 pour les fichiers de plan ;
- les premiers tests unitaires ;
- une cible CMake pour construire la bibliothèque et exécuter les tests.

La résolution des machines, la validation de configuration, le runtime, les transports et la CLI complète ne sont pas encore implémentés.
