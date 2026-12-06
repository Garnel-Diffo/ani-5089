// Exo 2 : la salle qui va deux fois trop vite.
// Le pas de temps applique une fois par oeil fait avancer la salle deux fois trop vite.
// On multiplie toujours AVANT de diviser : diviser par 1000000 d'abord donnerait zero.
#include <iostream>
#include <string>

int main() {
    int n = 0;
    std::cin >> n;

    int derives = 0;
    int lents = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long pas = 0;      // microsecondes
        long long vitesse = 0;  // milliemes d'unite par seconde
        long long trames = 0;
        long long yeux = 0;
        if (!(std::cin >> nom >> pas >> vitesse >> trames >> yeux)) {
            break;
        }

        long long juste = vitesse * pas * trames / 1000000;
        long long fautive = vitesse * pas * trames * yeux / 1000000;
        // Le remede naif divise toujours le pas par deux, meme en mono, et en entier.
        long long remede = vitesse * (pas / 2) * trames / 1000000;

        if (fautive != juste) {
            ++derives;
        }
        if (remede < juste) {
            ++lents;
        }
        std::cout << nom << " " << juste << " " << fautive << " " << remede << "\n";
    }

    std::cout << "DERIVES " << derives << "\n";
    std::cout << "LENTS " << lents << "\n";
    return 0;
}
