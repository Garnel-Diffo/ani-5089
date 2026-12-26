// Exo 5 : ce que pese une personne.
// On envoie des poses, pas des images : huit personnes a vingt hertz tiennent dans quinze
// kilo-octets par seconde. Les tailles sont en octets, les debits en octets par seconde, et un
// kilo-octet fait 1024 octets. Tout est en entiers : on multiplie AVANT de diviser.
#include <iostream>
#include <string>

int main() {
    long long octetsPose = 0;
    long long posesParPersonne = 0;
    long long entete = 0;
    int n = 0;
    std::cin >> octetsPose >> posesParPersonne >> entete >> n;

    // Le poids d'une personne par envoi : ses poses plus l'en-tete du paquet. Calcule une seule
    // fois.
    const long long poids = octetsPose * posesParPersonne + entete;

    long long maximum = 0;
    long long minimum = 0;
    int cas = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long personnes = 0;
        long long cadence = 0;
        if (!(std::cin >> nom >> personnes >> cadence)) {
            break;
        }

        const long long debit = poids * personnes * cadence;   // octets par seconde
        const long long centiemes = debit * 100 / 1024;        // centiemes de kilo-octet
        std::cout << nom << " " << poids << " " << debit << " " << centiemes << "\n";

        if (cas == 0 || debit > maximum) {
            maximum = debit;
        }
        if (cas == 0 || debit < minimum) {
            minimum = debit;
        }
        ++cas;
    }

    // Le rapport se calcule sur les debits, pas sur les nombres de personnes. Zero sans cas, et
    // zero si le plus petit debit est nul (on ne divise pas par zero).
    long long rapport = 0;
    if (cas > 0 && minimum != 0) {
        rapport = maximum * 100 / minimum;
    }

    std::cout << "MAXIMUM " << (cas > 0 ? maximum : 0) << "\n";
    std::cout << "RAPPORT " << rapport << "\n";
    return 0;
}
