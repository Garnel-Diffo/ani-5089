// Exercice 4 : ce qu'un vrai casque demande.
//
// Le runtime recommande, l'application decide. L'echelle de rendu est en milliemes entiers : une
// echelle de 1000 garde la taille recommandee.
//
// La regle :
//   1. La largeur rendue vaut largeur * echelle / 1000, en division entiere. La hauteur rendue se
//      calcule de la meme facon : chaque dimension est tronquee separement.
//   2. Le total de pixels vaut largeur rendue * hauteur rendue * 2, parce qu'il y a deux yeux.
//   3. Un casque TIENT quand son total est inferieur ou egal au budget, et DEPASSE sinon.
//   4. Les pixels epargnes valent le total a l'echelle 1000 moins le total obtenu. ECONOMISES en
//      fait la somme sur tous les casques, y compris ceux qui depassent.
//   5. Une echelle de 1000 epargne zero pixel.
//
// Les nombres depassent vite le milliard : tout est calcule en entiers de 64 bits.
//
// Entree : une ligne `echelle budget`, un entier N, puis N lignes `nom largeur hauteur`.
// Sortie : une ligne par casque (nom, largeur rendue, hauteur rendue, total, TIENT ou DEPASSE),
// puis `TIENNENT n` et `ECONOMISES n`.

#include <iostream>
#include <string>

int main() {
    long long echelle = 0;
    long long budget = 0;
    int nombre = 0;
    std::cin >> echelle >> budget >> nombre;

    int tiennent = 0;
    long long economises = 0;
    for (int i = 0; i < nombre; ++i) {
        std::string nom;
        long long largeur = 0;
        long long hauteur = 0;
        if (!(std::cin >> nom >> largeur >> hauteur)) {
            break;
        }

        const long long largeurRendue = largeur * echelle / 1000;
        const long long hauteurRendue = hauteur * echelle / 1000;
        const long long total = largeurRendue * hauteurRendue * 2;
        const long long plein = largeur * hauteur * 2;   // le total a l'echelle 1000
        const bool tient = total <= budget;
        if (tient) {
            ++tiennent;
        }
        economises += plein - total;   // meme quand le casque depasse

        std::cout << nom << ' ' << largeurRendue << ' ' << hauteurRendue << ' ' << total << ' '
                  << (tient ? "TIENT" : "DEPASSE") << '\n';
    }

    std::cout << "TIENNENT " << tiennent << '\n';
    std::cout << "ECONOMISES " << economises << '\n';
    return 0;
}
