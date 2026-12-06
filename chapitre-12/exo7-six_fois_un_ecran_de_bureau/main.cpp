// Exo 7 : six fois un ecran de bureau.
// Debit de pixels d'un affichage (largeur * hauteur * yeux * hertz) compare a une reference.
#include <iostream>
#include <string>

int main() {
    long long ref_largeur = 0;
    long long ref_hauteur = 0;
    long long ref_yeux = 0;
    long long ref_hertz = 0;
    int n = 0;
    std::cin >> ref_largeur >> ref_hauteur >> ref_yeux >> ref_hertz >> n;

    // Le produit depasse vite le milliard : entier large (long long, 64 bits).
    long long debit_reference = ref_largeur * ref_hauteur * ref_yeux * ref_hertz;
    int plus_lourds = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long largeur = 0;
        long long hauteur = 0;
        long long yeux = 0;
        long long hertz = 0;
        if (!(std::cin >> nom >> largeur >> hauteur >> yeux >> hertz)) {
            break;
        }

        long long debit = largeur * hauteur * yeux * hertz;
        // Rapport en centiemes : on multiplie par 100 avant de diviser (578 se lit 5,78 fois).
        long long rapport = (debit_reference == 0) ? 0 : debit * 100 / debit_reference;
        if (rapport >= 200) {  // comparaison large : au moins deux fois la reference
            ++plus_lourds;
        }
        std::cout << nom << " " << debit << " " << rapport << "\n";
    }

    std::cout << "REFERENCE " << debit_reference << "\n";
    std::cout << "PLUS LOURDS " << plus_lourds << "\n";
    return 0;
}
