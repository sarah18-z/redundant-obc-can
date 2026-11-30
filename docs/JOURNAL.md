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
