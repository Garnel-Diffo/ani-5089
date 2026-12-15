// Exo 5 : la rotation par crans, et l'armement.
// Le manche tenu plusieurs images d'affilee ne doit donner qu'un seul cran. Le mecanisme est
// arme au depart ; un cran le desarme ; il se rearme quand l'axe repasse sous le seuil.
// SANS ARMEMENT compte ce qu'aurait fait un programme qui teste le niveau au lieu du front.
#include <iostream>

int main() {
    long long cran = 0;   // degres entiers
    long long seuil = 0;  // milliemes
    int n = 0;
    std::cin >> cran >> seuil >> n;

    bool arme = true;
    long long cumul = 0;
    int crans = 0;
    int sansArmement = 0;

    for (int image = 1; image <= n; ++image) {
        long long axe = 0;  // milliemes, peut etre negatif
        if (!(std::cin >> axe)) {
            break;
        }
        const long long absolu = axe < 0 ? -axe : axe;

        long long pivot = 0;
        if (absolu < seuil) {
            arme = true;  // sous le seuil : le mecanisme se rearme, le pivot vaut 0
        } else {
            ++sansArmement;  // un axe pile au seuil l'atteint : la comparaison est large
            if (arme) {
                pivot = axe < 0 ? -cran : cran;  // le pivot prend le signe de l'axe
                arme = false;                    // tenu, le manche ne redonnera rien
            }
        }

        cumul += pivot;
        if (pivot != 0) {
            ++crans;
        }
        std::cout << image << " " << axe << " " << pivot << " " << cumul << "\n";
    }

    std::cout << "CRANS " << crans << "\n";
    std::cout << "SANS ARMEMENT " << sansArmement << "\n";
    return 0;
}
