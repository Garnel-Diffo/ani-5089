// Exercice 5 : les conditions qui ont fui.
//
// Si un seul `if` apparait dans la boucle pour distinguer les deux backends, l'abstraction a
// echoue : ce `if` en appellera un deuxieme, puis un troisieme.
//
// La regle :
//   1. La zone FABRIQUE admet au plus 1 condition (celle qui choisit le backend). Au-dela : TROP.
//   2. La zone INIT admet au plus 3 conditions (le champ du descripteur, l'ordre de creation, la
//      provenance des images). Au-dela : TROP.
//   3. Les zones BOUCLE et SCENE n'en admettent aucune. Des qu'il y en a une : A FUI.
//   4. Un fichier sans aucune condition est toujours OK, quelle que soit sa zone.
//   5. FUITES compte les verdicts A FUI. BRANCHES additionne les conditions de tous les fichiers,
//      quel que soit leur verdict.
//
// Entree : un entier N, puis N lignes `fichier zone branches`.
// Sortie : une ligne par fichier (le nom, puis le verdict), puis `FUITES n` et `BRANCHES n`.

#include <iostream>
#include <string>

int main() {
    int nombre = 0;
    std::cin >> nombre;

    int fuites = 0;
    long long branches = 0;
    for (int i = 0; i < nombre; ++i) {
        std::string fichier;
        std::string zone;
        long long conditions = 0;
        if (!(std::cin >> fichier >> zone >> conditions)) {
            break;
        }

        branches += conditions;
        const char *verdict = "OK";
        if (conditions > 0) {
            if (zone == "FABRIQUE") {
                if (conditions > 1) {
                    verdict = "TROP";
                }
            } else if (zone == "INIT") {
                if (conditions > 3) {
                    verdict = "TROP";
                }
            } else {   // BOUCLE ou SCENE : aucune condition admise
                verdict = "A FUI";
                ++fuites;
            }
        }
        std::cout << fichier << ' ' << verdict << '\n';
    }

    std::cout << "FUITES " << fuites << '\n';
    std::cout << "BRANCHES " << branches << '\n';
    return 0;
}
