// Exo 1 : le paquet qui arrive en retard.
// Les paquets UDP arrivent dans le desordre. Chaque expediteur numerote ses paquets, et on ne garde
// qu'une pose plus recente que la derniere appliquee : sinon la tete du partenaire reculerait.
// Chaque expediteur a SON dernier numero (il part de 0) : le retard de l'un ne change rien
// a l'autre.
#include <iostream>
#include <map>
#include <string>

int main() {
    int n = 0;
    std::cin >> n;

    std::map<std::string, long long> dernier;   // un dernier numero applique par expediteur
    int appliques = 0;
    int jetes = 0;

    for (int i = 1; i <= n; ++i) {
        std::string expediteur;
        long long numero = 0;
        if (!(std::cin >> expediteur >> numero)) {
            break;
        }

        // operator[] cree l'expediteur avec 0 : le premier paquet numero 1 est donc applique.
        long long &dernierApplique = dernier[expediteur];
        const bool plusRecent = numero > dernierApplique;   // strict : un doublon est jete
        if (plusRecent) {
            dernierApplique = numero;
            ++appliques;
        } else {
            ++jetes;   // le dernier numero ne change pas sur un paquet jete
        }
        std::cout << i << " " << expediteur << " " << numero << " "
                  << (plusRecent ? "APPLIQUE" : "JETE") << "\n";
    }

    std::cout << "APPLIQUES " << appliques << "\n";
    std::cout << "JETES " << jetes << "\n";
    return 0;
}
