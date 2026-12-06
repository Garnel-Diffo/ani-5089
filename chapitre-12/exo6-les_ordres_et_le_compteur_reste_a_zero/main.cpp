// Exo 6 : les ordres, et le compteur reste a zero.
// Compte les ordres de dessin d'une trame stereo avec et sans instanciation.
// Une salle ou rien n'a ete elimine a probablement des boites englobantes absentes.
#include <algorithm>
#include <iostream>
#include <string>

int main() {
    int n = 0;
    std::cin >> n;

    long long economises = 0;
    int suspectes = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long objets = 0;
        long long groupes = 0;
        long long elimines = 0;
        if (!(std::cin >> nom >> objets >> groupes >> elimines)) {
            break;
        }

        // Objets restants : jamais moins de zero.
        long long restants = std::max(0LL, objets - elimines);
        // Sans instanciation : un ordre par objet restant, et par oeil.
        long long sans = restants * 2;
        // Avec instanciation : un ordre par groupe employe, et par oeil.
        long long avec = std::min(groupes, restants) * 2;
        // Aucun objet elimine : boites englobantes fausses ou absentes (une salle vide aussi).
        bool absentes = (elimines == 0);

        economises += sans - avec;
        if (absentes) {
            ++suspectes;
        }
        std::cout << nom << " " << restants << " " << sans << " " << avec << " "
                  << (absentes ? "AABB ABSENTES" : "OK") << "\n";
    }

    std::cout << "ECONOMISES " << economises << "\n";
    std::cout << "SUSPECTES " << suspectes << "\n";
    return 0;
}
