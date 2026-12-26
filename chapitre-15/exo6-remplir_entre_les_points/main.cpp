// Exo 6 : remplir entre les points.
// Le reseau donne des points (une position toutes les cinquante millisecondes), la boucle remplit
// entre les points : on recoit rarement et on affiche souvent. Positions et fractions sont en
// milliemes. Pour chaque paire de positions recues, on affiche `images` lignes interpolees ; les
// numeros d'image se suivent sans interruption ; une seule ligne finale ferme le dernier segment.
#include <cstddef>
#include <iostream>
#include <vector>

int main() {
    long long images = 0;
    int n = 0;
    std::cin >> images >> n;

    std::vector<long long> recues;
    for (int i = 0; i < n; ++i) {
        long long position = 0;
        if (!(std::cin >> position)) {
            break;
        }
        recues.push_back(position);
    }

    long long numero = 0;      // numero d'image : ne repart jamais de zero d'un segment a l'autre
    long long saut = 0;        // plus grand ecart absolu entre deux positions recues consecutives

    for (std::size_t k = 0; k + 1 < recues.size(); ++k) {
        const long long depart = recues[k];
        const long long arrivee = recues[k + 1];
        for (long long i = 0; i < images; ++i) {
            // On multiplie avant de diviser : diviser d'abord rendrait tout nul.
            const long long fraction = i * 1000 / images;
            const long long position = depart + (arrivee - depart) * i / images;
            std::cout << numero << " " << fraction << " " << position << "\n";
            ++numero;
        }
        // Les positions peuvent descendre : l'ecart se prend en valeur absolue.
        const long long ecart = arrivee > depart ? arrivee - depart : depart - arrivee;
        if (ecart > saut) {
            saut = ecart;
        }
    }

    // La ligne finale n'appartient a aucun segment : une fois, a la toute fin, s'il y a au moins
    // une position recue (avec une seule position, c'est la seule ligne).
    if (!recues.empty()) {
        std::cout << numero << " 1000 " << recues.back() << "\n";
        ++numero;
    }

    std::cout << "IMAGES " << numero << "\n";
    std::cout << "SAUT " << saut << "\n";
    return 0;
}
