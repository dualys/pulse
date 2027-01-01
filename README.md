# Pulse

Pulse est un orchestrateur de commandes Unix écrit en C++20. Il organise des commandes locales et distantes en vagues, avec exécution séquentielle ou parallèle et collecte séparée des sorties.

> Le projet est en développement. La grammaire et les interfaces de la v0.1 restent susceptibles d'évoluer.

## Plans d'exécution

Les orchestrations complexes sont décrites dans un fichier `.pulse` :

```text
# deploy.pulse

apt update ++ apt upgrade -y <<< web1, web2
systemctl restart nginx <<< web1, web2
uptime
```

Chaque ligne non vide et non commentée représente une nouvelle vague. Les lignes vides et les commentaires ne créent pas de vague. Le séparateur explicite `~`, seul sur une ligne, marque également une frontière de vague.

| Opérateur | Signification |
| --- | --- |
| `++` | Commandes successives dans la même séquence et le même contexte shell |
| `//` | Démarre une autre séquence, exécutée en parallèle dans la même vague |
| `<<<` | Affecte toute la vague aux machines indiquées |
| `~` | Marque explicitement une nouvelle vague |
| Aucun `<<<` | Exécution locale |

Exemple :

```text
apt update ++ apt upgrade -y <<< web1, web2
uptime // free -h <<< web1, web2, db1
git pull ++ make -j 8
```

Une vague contenant `A ++ B // C ++ D` comporte deux séquences parallèles : `A` puis `B`, en parallèle avec `C` puis `D`. Les cibles s'appliquent à toute la vague. Chaque séquence est exécutée dans son propre contexte shell persistant sur chaque machine ciblée.

Une cible peut être un alias SSH ou un groupe Pulse préfixé par `@`, par exemple `<<< web1, web2` ou `<<< @production`. La résolution effective des machines et des groupes appartient au validateur de configuration ; elle n'est pas encore implémentée dans le parser.

## Validation avant exécution

Le document complet doit être analysé et validé avant toute exécution ou connexion. Une erreur de syntaxe invalide le plan entier : aucune exécution partielle n'est autorisée.

Commande CLI disponible :

```sh
pulse check deploy.pulse
```

Cette commande analyse le fichier, affiche les diagnostics avec leurs positions
et résume le nombre de vagues, séquences et commandes. Elle ne lance jamais
les commandes du plan. La commande `pulse exec -f` reste prévue, mais n'est
pas encore implémentée.

Le parser de la première étape est une bibliothèque C++ indépendante. Il ne lance aucune commande et ne résout pas les alias de machines.

## Architecture visée

- Un moteur de planification commun pour les cibles locales et distantes.
- Une session shell persistante par séquence et par machine pendant l'orchestration.
- Un transport local par socket Unix.
- Un transport distant s'appuyant sur le client OpenSSH du système et sa configuration utilisateur.
- Des journaux stdout/stderr séparés et un rapport JSON.
- Fermeture des sessions et nettoyage des ressources temporaires à la fin de l'orchestration.

## Construction

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

## Documentation

Pulse uses Doxygen to generate HTML documentation and section 1 man pages.
Doxygen is an optional development dependency; it is not required to build Pulse.

On Arch Linux:

```sh
sudo pacman -S doxygen
cmake -S . -B build
cmake --build build --target pulse-docs
```

Generated files are written to `docs/generated/html` and `docs/generated/man`.
Open `docs/generated/html/index.html` in a browser. The generated manual page
can be read with:

```sh
man -l docs/generated/man/man1/pulse.1
```

## État du développement

La première étape implémente le modèle de plan et le parser de fichiers. Les transports, sessions shell, orchestrateur et interface viendront ensuite.
