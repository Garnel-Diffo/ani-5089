// Exo 3 : aplatir, renormaliser, et se garder du regard vertical.
// On met la composante verticale a zero (sinon regarder ses pieds ferait plonger sous le sol),
// on rend la longueur a 1000 (sinon on avancerait plus lentement en regardant en haut), et on
// refuse un regard presque vertical (sinon on diviserait par une longueur presque nulle).
// La droite s'obtient par un quart de tour dans le plan horizontal : dx = -az, dz = ax.
#include <cmath>
#include <iostream>
#include <string>

// Racine entiere : le plus grand r tel que r * r <= s, sans virgule dans le resultat.
// L'estimation flottante est corrigee en entiers, donc un arrondi ne peut pas fausser le cas
// limite : la racine entiere de 999698 vaut 999, pas 1000.
static long long racineEntiere(long long s) {
    long long r = static_cast<long long>(std::sqrt(static_cast<double>(s)));
    while (r * r > s) {
        --r;
    }
    while ((r + 1) * (r + 1) <= s) {
        ++r;
    }
    return r;
}

int main() {
    int n = 0;
    std::cin >> n;

    int verticaux = 0;
    int utilisables = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long x = 0;
        long long y = 0;  // composante verticale : mise a zero, donc jamais utilisee
        long long z = 0;
        if (!(std::cin >> nom >> x >> y >> z)) {
            break;
        }

        const long long longueur = racineEntiere(x * x + z * z);
        if (longueur <= 100) {
            // Garde-fou : on n'affiche rien d'autre, le deplacement serait inoperant.
            ++verticaux;
            std::cout << nom << " REGARD VERTICAL\n";
            continue;
        }

        // En C++ la division entiere tronque vers zero, y compris pour les negatifs.
        const long long ax = x * 1000 / longueur;
        const long long az = z * 1000 / longueur;
        const long long dx = -az;
        const long long dz = ax;
        ++utilisables;
        std::cout << nom << " " << ax << " " << az << " " << dx << " " << dz << "\n";
    }

    std::cout << "VERTICAUX " << verticaux << "\n";
    std::cout << "UTILISABLES " << utilisables << "\n";
    return 0;
}
