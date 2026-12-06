// Exo 4 : ce qu'une moyenne cache.
// Cinq nombres au lieu d'un : moyenne, mediane, maximum, depassements, pire suite.
#include <algorithm>
#include <iostream>
#include <vector>

int main() {
    long long budget = 0;
    int n = 0;
    std::cin >> budget >> n;

    std::vector<long long> durees;
    for (int i = 0; i < n; ++i) {
        long long d = 0;
        if (!(std::cin >> d)) {
            break;
        }
        durees.push_back(d);
    }

    long long moyenne = 0;
    long long mediane = 0;
    long long maximum = 0;
    long long depassements = 0;
    long long pire_suite = 0;

    if (!durees.empty()) {
        long long somme = 0;
        long long suite = 0;
        maximum = durees[0];
        for (long long d : durees) {
            somme += d;
            maximum = std::max(maximum, d);
            if (d > budget) {  // comparaison stricte : une duree egale au budget ne depasse pas
                ++depassements;
                ++suite;
                pire_suite = std::max(pire_suite, suite);
            } else {
                suite = 0;  // la suite se lit dans l'ordre de lecture, pas dans l'ordre trie
            }
        }
        long long total = static_cast<long long>(durees.size());
        moyenne = somme / total;

        std::vector<long long> triees = durees;  // on trie une copie
        std::sort(triees.begin(), triees.end());
        std::size_t milieu = triees.size() / 2;
        if (triees.size() % 2 == 1) {
            mediane = triees[milieu];
        } else {
            mediane = (triees[milieu - 1] + triees[milieu]) / 2;
        }
    }

    std::cout << "MOYENNE " << moyenne << "\n";
    std::cout << "MEDIANE " << mediane << "\n";
    std::cout << "MAXIMUM " << maximum << "\n";
    std::cout << "DEPASSEMENTS " << depassements << "\n";
    std::cout << "PIRE SUITE " << pire_suite << "\n";
    return 0;
}
