// Exo 6 : trois rayons, et la porte ouverte.
// Avec un seul rayon, une source est soit totalement occluse soit totalement libre : une porte
// entrouverte fait sauter le volume de 1000 a 0. Avec trois rayons (centre, haut, cote), les
// valeurs possibles sont 0, 333, 666 et 1000 : le volume descend par marches, pas d'un coup.
// Les volumes et les occlusions sont en milliemes.
#include <iostream>
#include <string>

static const int kSautMax = 333;

int main() {
    int n = 0;
    std::cin >> n;

    int partiels = 0;
    int sauts = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        int centre = 0;
        int haut = 0;
        int cote = 0;
        long long volume = 0;
        if (!(std::cin >> nom >> centre >> haut >> cote >> volume)) {
            break;
        }

        const int bloques = centre + haut + cote;
        // L'occlusion se calcule avant le volume, qui en depend.
        const int occlusion3 = bloques * 1000 / 3;
        const long long resultat = volume * (1000 - occlusion3) / 1000;
        // Le rayon du centre est celui qu'emploierait un programme a un seul rayon.
        const int occlusion1 = centre != 0 ? 1000 : 0;

        std::string v = "PARTIEL";
        if (bloques == 0) {
            v = "LIBRE";
        } else if (bloques == 3) {
            v = "OCCLUS";
        }
        if (v == "PARTIEL") {
            ++partiels;
        }

        // Un ecart exactement egal a 333 n'est pas un saut : la comparaison est stricte.
        const int ecart =
            occlusion3 > occlusion1 ? occlusion3 - occlusion1 : occlusion1 - occlusion3;
        if (ecart > kSautMax) {
            ++sauts;
        }

        std::cout << nom << " " << occlusion3 << " " << resultat << " " << occlusion1 << " " << v
                  << "\n";
    }

    std::cout << "PARTIELS " << partiels << "\n";
    std::cout << "SAUTS " << sauts << "\n";
    return 0;
}
