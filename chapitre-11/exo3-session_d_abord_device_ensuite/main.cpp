// Exercice 3 : session d'abord, device ensuite.
//
// C'est le seul endroit du cours ou l'ordre d'initialisation n'est pas negociable. Inverser ne
// produit pas une erreur : cela produit un echec de liaison plus loin, sans rapport apparent.
//
// On suit quatre drapeaux, tous faux au depart : la session existe, les exigences ont ete
// demandees, le peripherique existe, le peripherique est complet.
//   1. SESSION : si la session existe deja, faute DEJA CREEE et rien ne change. Sinon la session
//      existe, verdict OK.
//   2. EXIGENCES : s'il n'y a pas de session, faute PAS DE SESSION et rien ne change. Sinon les
//      exigences sont demandees, verdict OK.
//   3. DEVICE : s'il existe deja, faute DEJA CREE. S'il n'y a pas de session, faute SANS SESSION
//      et aucun peripherique n'est cree. Si les exigences n'ont pas ete demandees, le
//      peripherique est cree incomplet et la faute est EXIGENCES IGNOREES. Sinon il est cree
//      complet, verdict OK.
//   4. LIER : s'il n'y a pas de peripherique, faute PAS DE DEVICE. S'il est incomplet, faute
//      LIAISON ECHOUE. Sinon verdict OK.
//   5. FAUTES compte toutes les fautes. REPLI vaut 1 des qu'une LIAISON ECHOUE est apparue, et il
//      reste a 1.
//
// Entree : un entier N, puis N lignes, un geste par ligne : SESSION, EXIGENCES, DEVICE ou LIER.
// Sortie : une ligne par geste (le numero a partir de 1, le geste, puis OK ou la faute), puis
// `FAUTES n` et `REPLI n`.

#include <iostream>
#include <string>

namespace {

struct Etat {
    bool session = false;
    bool exigences = false;
    bool device = false;
    bool complet = false;
};

// Rend le verdict du geste et applique ses effets.
const char *Jouer(Etat &etat, const std::string &geste, int &repli) {
    if (geste == "SESSION") {
        if (etat.session) {
            return "DEJA CREEE";
        }
        etat.session = true;
        return "OK";
    }
    if (geste == "EXIGENCES") {
        if (!etat.session) {
            return "PAS DE SESSION";
        }
        etat.exigences = true;
        return "OK";
    }
    if (geste == "DEVICE") {
        if (etat.device) {
            return "DEJA CREE";
        }
        if (!etat.session) {
            return "SANS SESSION";   // aucun peripherique n'est cree
        }
        etat.device = true;
        if (!etat.exigences) {
            etat.complet = false;    // il existe, et il est mauvais : tout le probleme
            return "EXIGENCES IGNOREES";
        }
        etat.complet = true;
        return "OK";
    }
    // LIER
    if (!etat.device) {
        return "PAS DE DEVICE";
    }
    if (!etat.complet) {
        repli = 1;
        return "LIAISON ECHOUE";
    }
    return "OK";
}

} // namespace

int main() {
    int nombre = 0;
    std::cin >> nombre;

    Etat etat;
    int fautes = 0;
    int repli = 0;
    for (int i = 1; i <= nombre; ++i) {
        std::string geste;
        if (!(std::cin >> geste)) {
            break;
        }
        const std::string verdict = Jouer(etat, geste, repli);
        if (verdict != "OK") {
            ++fautes;
        }
        std::cout << i << ' ' << geste << ' ' << verdict << '\n';
    }

    std::cout << "FAUTES " << fautes << '\n';
    std::cout << "REPLI " << repli << '\n';
    return 0;
}
