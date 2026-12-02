// Exercice 2 : ce que le runtime annonce.
//
// Le runtime annonce ce qu'il sait faire, et il ne sait pas tout. Un programme qui suppose le
// suivi des mains echouerait, et il n'y a qu'une facon de le savoir : demander.
//
// La regle :
//   1. Une fonctionnalite est DISPONIBLE si l'extension qu'elle exige figure parmi les extensions
//      offertes.
//   2. Sinon elle est RENONCEE : l'application continue sans elle, et ne refuse jamais de
//      demarrer pour cette raison.
//   3. La comparaison des noms d'extension est exacte, majuscules comprises.
//   4. Deux fonctionnalites peuvent exiger la meme extension.
//   5. OFFERTES compte les extensions annoncees, meme celles que personne ne demande.
//
// Entree : un entier E, puis E lignes, les extensions offertes par le runtime ; un entier F, puis
// F lignes `fonction extension`.
// Sortie : une ligne par fonctionnalite, dans l'ordre de lecture (le nom, puis DISPONIBLE ou
// RENONCEE), puis `OFFERTES n` et `RENONCEES n`.

#include <iostream>
#include <set>
#include <string>

int main() {
    int offertes = 0;
    std::cin >> offertes;

    std::set<std::string> annoncees;
    int lues = 0;
    for (int i = 0; i < offertes; ++i) {
        std::string extension;
        if (!(std::cin >> extension)) {
            break;
        }
        annoncees.insert(extension);
        ++lues;   // on compte ce que le runtime annonce, demande ou non
    }

    int fonctions = 0;
    std::cin >> fonctions;
    int renoncees = 0;
    for (int i = 0; i < fonctions; ++i) {
        std::string fonction;
        std::string extension;
        if (!(std::cin >> fonction >> extension)) {
            break;
        }
        const bool disponible = annoncees.count(extension) != 0;   // comparaison exacte
        if (!disponible) {
            ++renoncees;
        }
        std::cout << fonction << ' ' << (disponible ? "DISPONIBLE" : "RENONCEE") << '\n';
    }

    std::cout << "OFFERTES " << lues << '\n';
    std::cout << "RENONCEES " << renoncees << '\n';
    return 0;
}
