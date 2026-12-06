// Exo 3 : lequel des deux vous limite.
// Deux compteurs (carte et processeur) et une cadence disent ou chercher.
#include <iostream>
#include <string>

int main() {
    long long seuil = 0;        // microsecondes : au-dela (egal compris), un temps est grand
    long long cadence_min = 0;  // centiemes d'images par seconde : en dessous, la cadence est basse
    int n = 0;
    std::cin >> seuil >> cadence_min >> n;

    int attentes = 0;
    int saines = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long gpu = 0;
        long long cpu = 0;
        long long cadence = 0;
        if (!(std::cin >> nom >> gpu >> cpu >> cadence)) {
            break;
        }

        bool gpu_grand = gpu >= seuil;  // comparaison large pour le seuil
        bool cpu_grand = cpu >= seuil;
        const char* verdict = "";

        if (gpu_grand && cpu_grand) {
            // Les deux sont grands : on commence par le plus grand, la carte a egalite.
            verdict = (gpu >= cpu) ? "LES DEUX GPU" : "LES DEUX CPU";
        } else if (gpu_grand) {
            verdict = "CARTE";
        } else if (cpu_grand) {
            verdict = "PROCESSEUR";
        } else if (cadence < cadence_min) {  // comparaison stricte pour la cadence
            verdict = "ATTENTE";
            ++attentes;
        } else {
            verdict = "RIEN A FAIRE";
            ++saines;
        }
        std::cout << nom << " " << verdict << "\n";
    }

    std::cout << "ATTENTES " << attentes << "\n";
    std::cout << "SAINES " << saines << "\n";
    return 0;
}
