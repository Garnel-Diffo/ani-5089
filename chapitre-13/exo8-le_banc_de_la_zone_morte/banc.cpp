// banc.cpp : le banc de la zone morte.
// Zone morte de 0,15 (150 milliemes), vitesse maximale de 2,5 metres par seconde (2500) et six
// valeurs de manche : 0, 0,08, 0,15, 0,30, 0,60 et 1,00.
// Colonnes de la sortie : la valeur du manche, la vitesse seuillee, la vitesse retiree
// (le manche en milliemes, les vitesses en milliemes de metre par seconde).
// Compilation : clang++ -std=c++17 -Wall banc.cpp -o banc ; ./banc > sortie.txt
#include <iostream>

#include "manche.h"

int main() {
    const long long zone = 150;
    const long long maximum = 2500;
    const long long valeurs[] = {0, 80, 150, 300, 600, 1000};

    for (const long long manche : valeurs) {
        std::cout << manche << " " << vitesseSeuillee(manche, zone, maximum) << " "
                  << vitesseRetiree(manche, zone, maximum) << "\n";
    }
    return 0;
}
