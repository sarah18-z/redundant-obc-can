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

## 2026-12-01 - Etape 5 : EPS simule, telemetrie et commandes

- **Fait :** ajout du codec little-endian pour les champs 16 bits et la
  telemetrie EPS de 6 octets, du simulateur `eps_sim` et de la reception de
  telemetrie/commande par les OBC. Seul l'OBC ACTIVE demande la telemetrie
  toutes les `TM_REQUEST_PERIOD_MS` et peut envoyer `on` ou `off`; l'entree
  clavier et le socket CAN sont surveilles ensemble par `poll()`.
- **Modele EPS :** la tension part de 8400 mV et baisse de 1 mV a chaque
  demande; le courant vaut 300 mA charge coupee et 900 mA charge allumee. La
  temperature evolue progressivement vers 25,40 C charge coupee ou 30 C charge
  allumee.
- **Fichiers crees :** `src/codec.h`, `src/codec.c`, `src/eps_sim.c` et
  `tests/test_codec.c`.
- **Fichiers modifies :** `src/obc.c`, `Makefile` et `docs/JOURNAL.md`.
- **Commandes :**
  - `make all`
  - `./build/test_codec`
  - `make test`
  - Terminal 1 : `candump vcan0`
  - Terminal 2 : `./build/eps_sim`
  - Terminal 3 : `./build/obc A`
  - Terminal 4 : `./build/obc B`
  - Dans le terminal de l'OBC actif, saisir `on` puis Entree; la telemetrie
    doit indiquer 0,90 A. Apres Ctrl+C sur A, B devient ACTIVE et poursuit les
    demandes et l'affichage.
- **Resultat des validations :** `make all` compile sans avertissement et
  `./build/test_codec` affiche `TEST OK : codec EPS`. `make test` valide le
  test de basculement et le codec, puis s'arrete au test SocketCAN car
  `vcan0` n'existe pas dans l'environnement; le scenario d'integration n'a
  donc pas pu etre execute ici.
- **Notions apprises :** reconstruire une valeur little-endian avec masques,
  decalages et OR, representer les valeurs signees, faire un protocole
  demande/reponse sur CAN et partager `poll()` entre plusieurs descripteurs.

## 2026-12-01 - Etape 6 : moniteur de bus en Python

- **Fait :** ajout de `tools/bus_monitor.py`, un moniteur SocketCAN en
  reception seule avec tableau de bord curses rafraichi toutes les 200 ms.
  Il affiche les roles, compteurs et ages des heartbeats, la telemetrie EPS,
  l'etat de la charge, les evenements recents et les compteurs par ID. Les
  OBC silencieux sont signales apres 500 ms; `--log fichier.csv` enregistre
  les trames recues.
- **Commandes et scenario :**
  - Terminal 1 : `./tools/setup_vcan.sh`
  - Terminal 2 : `./build/eps_sim`
  - Terminal 3 : `./build/obc A`
  - Terminal 4 : `./build/obc B`
  - Terminal 5 : `python3 tools/bus_monitor.py` (ou ajouter `--log bus.csv`)
  - Saisir `on` dans le terminal de l'OBC actif (OBC-A au demarrage) et
    verifier la commande et la telemetrie dans le moniteur.
  - Arreter OBC-A avec Ctrl+C; apres le timeout, observer OBC-A silencieux,
    puis le basculement d'OBC-B en ACTIVE dans le moniteur.
  - Appuyer sur `q` pour quitter proprement le moniteur.
- **Notions apprises :** SocketCAN utilise un socket `AF_CAN` brut lie a
  l'interface; `struct` decode les champs binaires avec leurs tailles,
  signes et ordre des octets; `curses` gere le tableau de bord en terminal.

## 2026-12-07 - Etape 7 : presentation GitHub et integration continue

- **Fait :** creation du README en anglais pour presenter l'architecture,
  le protocole CAN, le failover, les instructions de demarrage, les tests et
  les evolutions possibles. Ajout du schema et de la capture du moniteur.
  Ajout de la cible `make unit` pour les tests sans interface CAN et d'un
  workflow GitHub Actions qui compile et teste les unites a chaque push,
  puis tente les tests SocketCAN si `vcan0` peut etre configure.
- **Moniteur :** le role affiche pour un OBC silencieux est maintenant son
  dernier role connu, en texte attenue, avec l'indication rouge `SILENCIEUX`.
- **Fichiers crees :** `README.md` et `.github/workflows/ci.yml`.
- **Fichiers modifies :** `Makefile`, `tools/bus_monitor.py` et
  `docs/JOURNAL.md`.
- **Notions apprises :** un README rend un depot comprehensible, Mermaid
  permet d'integrer des diagrammes au Markdown, GitHub Actions execute des
  workflows automatisees et la CI valide les changements a chaque push.
