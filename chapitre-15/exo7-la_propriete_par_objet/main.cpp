// Exo 7 : la propriete par objet.
// Des que deux personnes peuvent saisir le meme objet, il faut trancher : chaque objet a un
// proprietaire, seul le proprietaire envoie sa position, saisir demande la propriete et lacher la
// rend. Un objet libre appartient a l'hote. Aucune des deux personnes ne tire dans deux directions.
#include <iostream>
#include <map>
#include <set>
#include <string>

int main() {
    std::string hote;
    int n = 0;
    std::cin >> hote >> n;

    std::map<std::string, std::string> proprietaire;   // objet -> proprietaire actuel
    std::set<std::string> rencontres;                  // les objets vus au moins une fois
    int refus = 0;

    for (int i = 1; i <= n; ++i) {
        std::string acteur;
        std::string action;
        std::string objet;
        if (!(std::cin >> acteur >> action >> objet)) {
            break;
        }

        // Un objet jamais vu appartient a l'hote : il est libre.
        rencontres.insert(objet);
        if (proprietaire.find(objet) == proprietaire.end()) {
            proprietaire[objet] = hote;
        }
        std::string &actuel = proprietaire[objet];

        std::string verdict;
        if (action == "SAISIR") {
            // On regarde d'abord si l'acteur possede deja l'objet : l'hote, qui possede d'office
            // tout objet libre, qui le saisit recoit donc DEJA A VOUS et l'objet reste libre.
            if (actuel == acteur) {
                verdict = "DEJA A VOUS";   // un refus, meme si rien de mal ne se produit
                ++refus;
            } else if (actuel == hote) {
                verdict = "ACCORDE";   // libre : l'acteur en devient le proprietaire
                actuel = acteur;
            } else {
                verdict = "TENU PAR " + actuel;   // tenu par un autre : rien ne change
                ++refus;
            }
        } else {
            if (actuel == acteur) {
                verdict = "RENDU";   // l'objet revient a l'hote
                actuel = hote;
            } else {
                verdict = "PAS A VOUS";   // on ne lache pas ce qu'on ne possede pas
                ++refus;
            }
        }
        std::cout << i << " " << acteur << " " << action << " " << objet << " " << verdict << "\n";
    }

    // Un objet n'apparait dans LIBRES que s'il a ete rencontre au moins une fois.
    int libres = 0;
    for (const std::string &objet : rencontres) {
        if (proprietaire[objet] == hote) {
            ++libres;
        }
    }

    std::cout << "REFUS " << refus << "\n";
    std::cout << "LIBRES " << libres << "\n";
    return 0;
}
