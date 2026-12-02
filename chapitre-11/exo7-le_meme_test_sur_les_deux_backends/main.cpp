// Exercice 7 : le meme test, sur les deux backends.
//
// Un test qui pose une pose fixe, avance de dix trames et verifie des valeurs : s'il donne les
// memes nombres sur les deux backends, on a une preuve, pas une impression.
//
// La regle (toutes les valeurs sont entieres) :
//   1. L'ecart est la valeur absolue de la difference entre les deux valeurs.
//   2. Un ecart nul donne IDENTIQUE.
//   3. Un ecart non nul mais inferieur ou egal a la tolerance donne TOLERE.
//   4. Un ecart superieur a la tolerance donne DIVERGE.
//   5. PROUVE vaut 1 seulement si N est superieur a zero et qu'aucune mesure ne diverge : aucune
//      mesure du tout ne prouve rien.
//   6. Une tolerance de zero n'admet que les ecarts nuls.
//
// Entree : une ligne avec la tolerance, un entier N, puis N lignes `nom valeurSim valeurCasque`.
// Sortie : une ligne par mesure (le nom, l'ecart absolu, puis IDENTIQUE, TOLERE ou DIVERGE), puis
// `DIVERGENTS n` et `PROUVE n`.

#include <iostream>
#include <string>

int main() {
    long long tolerance = 0;
    int nombre = 0;
    std::cin >> tolerance >> nombre;

    int mesures = 0;
    int divergents = 0;
    for (int i = 0; i < nombre; ++i) {
        std::string nom;
        long long sim = 0;
        long long casque = 0;
        if (!(std::cin >> nom >> sim >> casque)) {
            break;
        }
        ++mesures;

        const long long ecart = sim >= casque ? sim - casque : casque - sim;
        const char *verdict = "TOLERE";
        if (ecart == 0) {
            verdict = "IDENTIQUE";   // l'ecart nul se traite avant la tolerance
        } else if (ecart > tolerance) {
            verdict = "DIVERGE";
            ++divergents;
        }
        std::cout << nom << ' ' << ecart << ' ' << verdict << '\n';
    }

    const int prouve = (mesures > 0 && divergents == 0) ? 1 : 0;
    std::cout << "DIVERGENTS " << divergents << '\n';
    std::cout << "PROUVE " << prouve << '\n';
    return 0;
}
