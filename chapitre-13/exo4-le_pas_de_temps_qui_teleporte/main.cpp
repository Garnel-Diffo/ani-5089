// Exo 4 : le pas de temps qui teleporte.
// Une pause du debogueur, un chargement ou un decrochage donneraient un pas de plusieurs
// secondes : multiplie par la vitesse, il teleporterait l'utilisateur a l'autre bout du monde.
// On borne donc le pas avant de le multiplier. Un pas strictement negatif (horloge remise en
// arriere) ou strictement superieur a un quart de seconde est refuse et remplace.
#include <iostream>

int main() {
    long long vitesse = 0;     // milliemes de metre par seconde
    long long remplacement = 0;  // microsecondes
    int n = 0;
    std::cin >> vitesse >> remplacement >> n;

    const long long borne = 250000;  // un quart de seconde, en microsecondes
    int bornes = 0;
    long long total = 0;

    for (int i = 0; i < n; ++i) {
        long long pas = 0;
        if (!(std::cin >> pas)) {
            break;
        }

        const bool refuse = pas < 0 || pas > borne;  // un pas de zero ou pile a la borne passe
        long long retenu = pas;
        if (refuse) {
            retenu = remplacement;  // le pas de remplacement n'est pas verifie : employe tel quel
            ++bornes;
        }

        // On multiplie avant de diviser : diviser d'abord donnerait zero.
        const long long distance = vitesse * retenu / 1000000;
        total += distance;
        std::cout << retenu << " " << distance << " " << (refuse ? "BORNE" : "OK") << "\n";
    }

    std::cout << "BORNES " << bornes << "\n";
    std::cout << "TOTAL " << total << "\n";
    return 0;
}
