// Exo 4 : des cibles qu'on ne rate pas.
// Pointer dans l'espace est moins precis que viser avec une souris : une cible doit etre de
// trois a quatre fois plus grande, en angle, que sur un ecran. On calcule l'angle de chaque
// bouton (centiemes de degre), l'angle minimal, la largeur minimale a cette distance, et on juge.
#include <iostream>
#include <string>

static const long long kCentiemesParRadian = 5700;

int main() {
    long long facteur = 0;
    long long reference = 0;
    int n = 0;
    std::cin >> facteur >> reference >> n;

    // L'angle minimal ne depend pas du bouton : il est affiche une fois, a la fin.
    const long long angleMinimal = facteur * reference;

    int tropPetites = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long largeur = 0;
        long long distance = 0;
        if (!(std::cin >> nom >> largeur >> distance)) {
            break;
        }

        // Une distance nulle ne se divise pas : l'angle est ecrit 0, et la largeur minimale aussi.
        long long angle = 0;
        long long largeurMin = 0;
        if (distance != 0) {
            angle = largeur * kCentiemesParRadian / distance;
            largeurMin = angleMinimal * distance / kCentiemesParRadian;
        }

        // Un bouton exactement a l'angle minimal est assez grand.
        const bool assez = angle >= angleMinimal;
        if (!assez) {
            ++tropPetites;
        }
        std::cout << nom << " " << angle << " " << largeurMin << " "
                  << (assez ? "ASSEZ GRANDE" : "TROP PETITE") << "\n";
    }

    std::cout << "TROP PETITES " << tropPetites << "\n";
    std::cout << "MINIMUM ANGLE " << angleMinimal << "\n";
    return 0;
}
