// Exo 1 : combien de pixels pour une lettre.
// La lisibilite est une affaire d'angle, pas de distance : une lettre de 26 mm vue a 1,5 m
// occupe un degre. On convertit la hauteur en angle (centiemes de degre), l'angle en pixels
// avec la densite du casque, puis on juge. Tout se fait en entiers, comme l'enonce.
#include <iostream>
#include <string>

// 5700 = 57 * 100 : un degre vaut environ 57 mm a un metre, soit 1/57 de la distance.
static const long long kCentiemesParRadian = 5700;

static std::string verdict(long long pixels) {
    if (pixels < 10) {
        return "ILLISIBLE";
    }
    if (pixels < 20) {
        return "PENIBLE";
    }
    return "LISIBLE";
}

int main() {
    long long densite = 0;
    int n = 0;
    std::cin >> densite >> n;

    int lisibles = 0;
    int illisibles = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long hauteur = 0;
        long long distance = 0;
        if (!(std::cin >> nom >> hauteur >> distance)) {
            break;
        }

        // Une distance nulle ne se divise pas : on ecrit des zeros et le verdict est ILLISIBLE.
        long long angle = 0;
        long long pixels = 0;
        long long hauteurMin = 0;
        if (distance != 0) {
            angle = hauteur * kCentiemesParRadian / distance;
            pixels = densite * angle / 100;
            hauteurMin = distance / 57;
        }

        const std::string v = verdict(pixels);
        if (v == "LISIBLE") {
            ++lisibles;
        } else if (v == "ILLISIBLE") {
            ++illisibles;
        }
        std::cout << nom << " " << angle << " " << pixels << " " << hauteurMin << " " << v << "\n";
    }

    std::cout << "LISIBLES " << lisibles << "\n";
    std::cout << "ILLISIBLES " << illisibles << "\n";
    return 0;
}
