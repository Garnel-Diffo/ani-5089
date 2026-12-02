// Exercice 1 : l'ordre des repliements.
//
// Ce que l'utilisateur a demande explicitement passe toujours en premier, puis le chemin
// standard, puis le repli, puis la degradation. Et l'on ne s'arrete jamais tant qu'un chemin
// reste a essayer.
//
// La regle, dans cet ordre :
//   1. On essaie quatre chemins dans cet ordre exact : ENV (la variable d'environnement), LOADER
//      (le loader standard), DIRECT (la decouverte directe), SIM (le simulateur).
//   2. Le premier qui aboutit est retenu, et les suivants ne sont pas essayes.
//   3. Si aucun n'aboutit, le chemin retenu est AUCUN : le programme ne demarre pas.
//   4. CASQUES compte les machines ou l'on a retenu ENV, LOADER ou DIRECT. REPLIS compte celles
//      ou l'on a retenu SIM. REFUS compte les AUCUN.
//   5. Les trois lignes de bilan s'affichent toujours, meme a zero.
//
// Entree : un entier N, puis N lignes `nom env loader direct sim`. Les quatre derniers champs
// valent 0 ou 1 : ce chemin a-t-il abouti sur cette machine.
// Sortie : une ligne par machine (le nom, puis le chemin retenu), puis `CASQUES n`, `REPLIS n` et
// `REFUS n`.

#include <iostream>
#include <string>

int main() {
    int nombre = 0;
    std::cin >> nombre;

    int casques = 0;
    int replis = 0;
    int refus = 0;
    for (int i = 0; i < nombre; ++i) {
        std::string nom;
        int env = 0;
        int loader = 0;
        int direct = 0;
        int sim = 0;
        if (!(std::cin >> nom >> env >> loader >> direct >> sim)) {
            break;
        }

        const char *chemin = "AUCUN";
        if (env != 0) {
            chemin = "ENV";
            ++casques;
        } else if (loader != 0) {
            chemin = "LOADER";
            ++casques;
        } else if (direct != 0) {
            chemin = "DIRECT";
            ++casques;
        } else if (sim != 0) {
            chemin = "SIM";   // le simulateur est un chemin qui aboutit : c'est un repli
            ++replis;
        } else {
            ++refus;
        }
        std::cout << nom << ' ' << chemin << '\n';
    }

    std::cout << "CASQUES " << casques << '\n';
    std::cout << "REPLIS " << replis << '\n';
    std::cout << "REFUS " << refus << '\n';
    return 0;
}
