# Pulse

Pulse est un orchestrateur de commandes Unix en C++20. Il organise les commandes
dans des vagues, des séquences séquentielles et des branches parallèles.

## État actuel

La version de développement fournit actuellement :
- un parser de fichiers `.pulse` ;
- un validateur structurel ;
- la commande non-exécutante `pulse check`.

L'exécution locale et distante n'est pas encore implémentée.

## Vérifier un plan

```sh
pulse check deploy.pulse
```

La commande charge le fichier, analyse sa syntaxe, vérifie les invariants
structurels et affiche un résumé. Elle ne lance aucune commande.

## Syntaxe d'un plan

```text
apt update ++ apt upgrade -y <<< web1, web2
systemctl restart nginx <<< web1, web2
uptime // free -h <<< @production
git pull ++ make -j 8
```

- `++` enchaîne les commandes dans une même séquence.
- `//` démarre une séquence parallèle dans la même vague.
- `<<<` applique les cibles à toutes les séquences de la vague.
- Sans `<<<`, la cible est la machine locale.
- Une ligne physique non vide et non commentée forme une vague.

## Codes de sortie

- `0` : le plan est syntaxiquement et structurellement valide.
- `1` : le plan contient une erreur de syntaxe ou de structure.
- `2` : erreur d'utilisation ou impossibilité de lire le fichier.

## Sécurité et limites

`pulse check` n'exécute jamais le contenu du fichier. La validation structurelle
ne vérifie pas la disponibilité des machines, ne résout pas les alias SSH et
ne charge pas encore les groupes depuis une configuration.

## API C++

Les interfaces publiques du parser, du modèle de plan et du validateur sont
documentées dans les sections API.
