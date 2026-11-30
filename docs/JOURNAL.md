# Journal du projet

## 2026-11-30 - Etape 2 : module de communication CAN

- **Fait :** ajout du script de configuration SocketCAN, de la bibliotheque CAN
  (ouverture, emission, reception avec delai et fermeture) et d'un test de
  transmission entre deux sockets.
- **Fichiers crees :** `tools/setup_vcan.sh`, `src/can_bus.h`,
  `src/can_bus.c`, `tests/test_can_bus.c`, `.gitignore` et `docs/JOURNAL.md`.
- **Commandes :**
  - `./tools/setup_vcan.sh` (non lancee pendant cette etape)
  - `mkdir -p build`
  - `gcc -std=c99 -Wall -Wextra -I src src/can_bus.c tests/test_can_bus.c -o build/test_can_bus`
  - `./build/test_can_bus`
- **Resultat du test :** compilation reussie sans avertissement et script
  valide par `bash -n`. Le test affiche `TEST ECHEC` car `vcan0` n'existe pas
  dans l'environnement de validation ; le script de configuration n'a pas ete
  lance car il requiert `sudo`.
- **Notions apprises :** socket Linux, `ioctl()` pour trouver l'index d'une
  interface, `bind()` pour attacher le socket, trame CAN classique de 0 a 8
  octets, `poll()` pour attendre, et `read()`/`write()` pour recevoir/envoyer.

## 2026-11-30 - Etape 3 : OBC et heartbeat

- **Fait :** ajout du programme OBC-A/OBC-B, envoi periodique du heartbeat,
  surveillance de la presence de l'autre OBC et arret gere par SIGINT. Ajout
  du Makefile avec les cibles `all`, `test` et `clean`. La reception SocketCAN
  ne journalise pas `EINTR` lorsque Ctrl+C interrompt `poll()`.
- **Fichiers crees :** `src/obc.c` et `Makefile`.
- **Fichiers modifies :** `src/can_bus.c` et `docs/JOURNAL.md`.
- **Commandes :**
  - `make`
  - `make test`
  - Terminal 1 : `candump vcan0`
  - Terminal 2 : `./build/obc A`
  - Terminal 3 : `./build/obc B`
- **Resultat du test :** `make` compile les deux executables sans avertissement.
  `make test` affiche `TEST OK` et retourne 0. `./build/obc` sans argument
  affiche l'usage et retourne 1. L'essai supervise avec
  `timeout --preserve-status --signal=INT --kill-after=1s` demarre les deux
  OBC, interrompt A, observe `OBC-A silencieux depuis 501 ms` sur B, puis
  arrete B ; les deux processus retournent 0. `git diff --check` ne signale
  pas d'erreur.
- **Notions apprises :** super-boucle, horloge monotone, signal SIGINT et
  drapeau `sig_atomic_t`, ainsi que cibles, dependances et recettes Makefile.

## 2026-11-30 - Etape 4 : basculement automatique

- **Fait :** ajout des etats STARTUP, STANDBY et ACTIVE, de la priorite
  deterministe d'OBC-A en cas de split-brain et du basculement d'OBC-B apres
  le silence de son pair. La decision est isolee dans `next_state()` et
  partagee par le programme et son test unitaire.
- **Fichiers crees :** `src/failover_logic.h`,
  `tests/test_failover_logic.c` et `tests/test_failover.sh`.
- **Fichiers modifies :** `src/obc.c`, `Makefile` et `docs/JOURNAL.md`.
- **Commandes :**
  - `make`
  - `make test`
  - Terminal 1 : `candump vcan0`
  - Terminal 2 : `./build/obc A`
  - Terminal 3 : `./build/obc B`
- **Resultat du test :** `make` compile sans avertissement. `make test` affiche
  `TEST OK` pour le test de transitions, le test SocketCAN et le scenario
  d'integration ; les codes retour sont 0. `bash -n tests/test_failover.sh` et
  `git diff --check` reussissent.
- **Notions apprises :** machine a etats, election deterministe, non-preemption,
  split-brain et separation entre logique pure et effets d'entree/sortie.
