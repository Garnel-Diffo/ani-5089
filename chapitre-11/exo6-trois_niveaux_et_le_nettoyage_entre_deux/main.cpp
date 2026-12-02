// Exercice 6 : trois niveaux, et le nettoyage entre deux.
//
// Un repli qui laisse des restes est pire que pas de repli : il donne un programme qui tourne dans
// un etat hybride que personne n'a prevu.
//
// La regle :
//   1. On essaie les trois niveaux dans cet ordre : CASQUE, puis CARTE, puis LOGICIEL. Le premier
//      qui aboutit est retenu.
//   2. Le nombre de descentes est le nombre de niveaux essayes en vain avant celui qu'on retient :
//      0, 1 ou 2.
//   3. Si aucun niveau n'aboutit, le niveau retenu est AUCUN et le nombre de descentes vaut 3.
//   4. Une machine est HYBRIDE quand elle a descendu au moins une fois et que le nettoyage n'a pas
//      ete fait. Sinon elle est PROPRE.
//   5. Une machine qui n'a jamais descendu est toujours PROPRE, meme si le champ de nettoyage vaut
//      0 : il n'y avait rien a nettoyer.
//   6. CASQUES compte les machines qui retiennent le niveau CASQUE. HYBRIDES compte les machines
//      hybrides.
//
// Entree : un entier N, puis N lignes `nom casque carte logiciel nettoie`. Les quatre derniers
// champs valent 0 ou 1.
// Sortie : une ligne par machine (nom, niveau retenu, descentes, PROPRE ou HYBRIDE), puis
// `CASQUES n` et `HYBRIDES n`.

#include <iostream>
#include <string>

int main() {
    int nombre = 0;
    std::cin >> nombre;

    int casques = 0;
    int hybrides = 0;
    for (int i = 0; i < nombre; ++i) {
        std::string nom;
        int casque = 0;
        int carte = 0;
        int logiciel = 0;
        int nettoie = 0;
        if (!(std::cin >> nom >> casque >> carte >> logiciel >> nettoie)) {
            break;
        }

        const char *niveau = "AUCUN";
        int descentes = 3;   // les trois niveaux essayes en vain
        if (casque != 0) {
            niveau = "CASQUE";
            descentes = 0;
            ++casques;
        } else if (carte != 0) {
            niveau = "CARTE";
            descentes = 1;
        } else if (logiciel != 0) {
            niveau = "LOGICIEL";
            descentes = 2;
        }

        const bool hybride = descentes >= 1 && nettoie == 0;
        if (hybride) {
            ++hybrides;
        }
        std::cout << nom << ' ' << niveau << ' ' << descentes << ' '
                  << (hybride ? "HYBRIDE" : "PROPRE") << '\n';
    }

    std::cout << "CASQUES " << casques << '\n';
    std::cout << "HYBRIDES " << hybrides << '\n';
    return 0;
}
