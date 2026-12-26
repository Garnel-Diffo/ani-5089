// Exo 2 : personne ne vous dit qu'il est parti.
// En reseau, aucun message d'au revoir n'arrive : on sait qu'un hote est la tant qu'il continue de
// parler. Chaque hote retient l'instant de sa DERNIERE balise ; son age vaut maintenant - dernier ;
// il est visible tant que son age ne depasse pas la peremption (comparaison large), perdu sinon.
// Les instants sont en millisecondes.
#include <iostream>
#include <map>
#include <string>
#include <vector>

struct Hote {
    bool vu = false;          // a-t-il emis au moins une balise ?
    long long dernier = 0;    // instant de sa derniere balise
};

int main() {
    long long peremption = 0;
    int h = 0;
    std::cin >> peremption >> h;

    std::vector<std::string> ordre;       // l'ordre de declaration, pour l'affichage
    std::map<std::string, Hote> hotes;
    for (int i = 0; i < h; ++i) {
        std::string nom;
        if (!(std::cin >> nom)) {
            break;
        }
        ordre.push_back(nom);
        hotes.emplace(nom, Hote());   // declare l'hote : pas encore vu
    }

    int b = 0;
    std::cin >> b;
    for (int i = 0; i < b; ++i) {
        long long instant = 0;
        std::string nom;
        if (!(std::cin >> instant >> nom)) {
            break;
        }
        const auto trouve = hotes.find(nom);
        if (trouve == hotes.end()) {
            continue;   // une balise d'un hote non declare est ignoree
        }
        trouve->second.vu = true;
        trouve->second.dernier = instant;   // on garde la derniere, pas la premiere
    }

    long long maintenant = 0;
    std::cin >> maintenant;

    int visibles = 0;
    int perdus = 0;
    for (const std::string &nom : ordre) {
        const Hote &hote = hotes[nom];
        if (!hote.vu) {
            // Jamais venu n'est pas parti : ni visible ni perdu, et dans aucun bilan.
            std::cout << nom << " JAMAIS VU\n";
            continue;
        }
        const long long age = maintenant - hote.dernier;
        const bool visible = age <= peremption;   // un age pile a la peremption reste visible
        if (visible) {
            ++visibles;
        } else {
            ++perdus;
        }
        std::cout << nom << " " << hote.dernier << " " << age << " "
                  << (visible ? "VISIBLE" : "PERDU") << "\n";
    }

    std::cout << "VISIBLES " << visibles << "\n";
    std::cout << "PERDUS " << perdus << "\n";
    return 0;
}
