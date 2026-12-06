// Exo 1 : ce qui double, et ce qui ne devrait pas.
// Dans une trame stereo bien ecrite, seul ce qui depend du point de vue double.
// La boucle ecrite autour de tout double la scene entiere : c'est le cas FAUTIF.
#include <iostream>
#include <string>

int main() {
    int n = 0;
    std::cin >> n;

    long long mono = 0;    // somme des couts sans aucun doublement
    long long stereo = 0;  // somme des couts bien ecrits (seul ce qui depend de l'oeil double)

    for (int i = 0; i < n; ++i) {
        std::string poste;
        long long cout_us = 0;
        int depend = 0;
        if (!(std::cin >> poste >> cout_us >> depend)) {
            break;
        }
        long long bien_ecrit = (depend == 1) ? 2 * cout_us : cout_us;
        mono += cout_us;
        stereo += bien_ecrit;
        std::cout << poste << " " << bien_ecrit << "\n";
    }

    long long fautif = 2 * mono;          // la boucle autour de tout double tout
    long long gaspille = fautif - stereo;  // ce que coute une boucle mal placee

    std::cout << "MONO " << mono << "\n";
    std::cout << "STEREO " << stereo << "\n";
    std::cout << "FAUTIF " << fautif << "\n";
    std::cout << "GASPILLE " << gaspille << "\n";
    return 0;
}
