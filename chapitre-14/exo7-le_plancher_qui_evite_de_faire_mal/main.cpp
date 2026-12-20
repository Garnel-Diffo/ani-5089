// Exo 7 : le plancher qui evite de faire mal.
// Une attenuation en un sur la distance donne un gain de 1000 a la distance minimale, et un gain
// qui explose en dessous : une source a un centimetre de l'oreille donne 100 fois le gain de
// reference. Le plancher ramene toute distance inferieure au minimum au minimum.
// Les distances sont en millimetres et les gains en milliemes.
#include <iostream>
#include <string>

static const long long kGainDangereux = 10000;   // dix fois le gain de reference

int main() {
    long long minimale = 0;
    int n = 0;
    std::cin >> minimale >> n;

    int planchers = 0;
    int dangereux = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long distance = 0;
        if (!(std::cin >> nom >> distance)) {
            break;
        }

        // La distance retenue est la plus grande des deux : jamais de gain au dessus de 1000.
        const long long retenue = distance > minimale ? distance : minimale;
        long long avec = 0;
        if (retenue != 0) {
            avec = minimale * 1000 / retenue;
        }

        // Une distance nulle ne se divise pas : le gain sans plancher est infini et dangereux.
        std::string sans = "INFINI";
        if (distance != 0) {
            const long long gain = minimale * 1000 / distance;
            sans = std::to_string(gain);
            if (gain >= kGainDangereux) {
                ++dangereux;
            }
        } else {
            ++dangereux;
        }

        // Une distance exactement egale au minimum n'est pas plafonnee.
        const bool plancher = distance < minimale;
        if (plancher) {
            ++planchers;
        }
        std::cout << nom << " " << avec << " " << sans << " " << (plancher ? "PLANCHER" : "OK")
                  << "\n";
    }

    std::cout << "PLANCHERS " << planchers << "\n";
    std::cout << "DANGEREUX " << dangereux << "\n";
    return 0;
}
