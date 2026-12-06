// Exo 5 : la formule a deux nombres.
// temps GPU = fixe + pente * pixels / 1000000, puis on cherche la plus grande echelle qui tient.
#include <iostream>
#include <string>

// Temps GPU predit (microsecondes) pour une taille recommandee et une echelle (milliemes).
// Chaque dimension est tronquee separement, puis on multiplie avant de diviser par un million.
static long long pixels_pour(long long largeur, long long hauteur, long long echelle) {
    long long w = largeur * echelle / 1000;
    long long h = hauteur * echelle / 1000;
    return w * h;
}

static long long temps_pour(long long fixe, long long pente, long long pixels) {
    return fixe + pente * pixels / 1000000;
}

int main() {
    long long fixe = 0;    // cout fixe, microsecondes
    long long pente = 0;   // microsecondes par million de pixels et par oeil
    long long budget = 0;  // microsecondes
    int n = 0;
    std::cin >> fixe >> pente >> budget >> n;

    int tiennent = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long largeur = 0;
        long long hauteur = 0;
        long long echelle = 0;
        if (!(std::cin >> nom >> largeur >> hauteur >> echelle)) {
            break;
        }

        long long pixels = pixels_pour(largeur, hauteur, echelle);
        long long temps = temps_pour(fixe, pente, pixels);
        bool tient = temps <= budget;
        if (tient) {
            ++tiennent;
        }

        // Plus grande echelle qui tiendrait : multiples de 5 milliemes, de 200 a 2000 inclus,
        // avec les memes dimensions recommandees (elle ne depend pas de l'echelle employee).
        long long meilleure = 0;
        for (long long e = 200; e <= 2000; e += 5) {
            if (temps_pour(fixe, pente, pixels_pour(largeur, hauteur, e)) <= budget) {
                meilleure = e;
            }
        }

        std::cout << nom << " " << pixels << " " << temps << " " << (tient ? "TIENT" : "DEPASSE")
                  << " ";
        if (meilleure == 0) {
            std::cout << "AUCUNE";
        } else {
            std::cout << meilleure;
        }
        std::cout << "\n";
    }

    std::cout << "TIENNENT " << tiennent << "\n";
    return 0;
}
