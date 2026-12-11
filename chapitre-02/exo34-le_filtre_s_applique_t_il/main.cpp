// Chapitre 2, exercice 34 : le filtre s'applique-t-il ?
//
// Entree :
//   V
//   V lignes "cle=valeur"      (l'etat de la machine)
//   F
//   F lignes, une condition de filtre chacune : des termes "cle=valeur",
//     eventuellement precedes de "!", joints par "&&"
//
// Sortie : une ligne par filtre, OUI s'il s'applique, NON sinon.
//
// Regles : un terme est vrai si la machine a cette valeur pour cette cle
// (une cle absente rend le terme faux) ; le "!" renverse le terme qui le
// suit, lui seul ; le filtre s'applique si tous ses termes sont vrais.
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <string>
#include <unordered_map>

namespace {

using Machine = std::unordered_map<std::string, std::string>;

// Retire les espaces, les tabulations et les retours chariot aux deux bouts.
std::string Rogner(const std::string &texte)
{
    const std::string vides = " \t\r\n";
    const std::size_t debut = texte.find_first_not_of(vides);
    if (debut == std::string::npos) {
        return "";
    }
    const std::size_t fin = texte.find_last_not_of(vides);
    return texte.substr(debut, fin - debut + 1);
}

// Lit une ligne, rognee. Rend faux a la fin de l'entree.
bool LireLigne(std::string &ligne)
{
    if (!std::getline(std::cin, ligne)) {
        return false;
    }
    ligne = Rogner(ligne);
    return true;
}

// Lit la prochaine ligne non vide, lue comme un entier (0 si l'entree finit).
int LireEntier()
{
    std::string ligne;
    while (LireLigne(ligne)) {
        if (!ligne.empty()) {
            return std::atoi(ligne.c_str());
        }
    }
    return 0;
}

// Range l'etat de la machine : chaque cle a une valeur.
Machine LireMachine(int nombre)
{
    Machine machine;
    for (int i = 0; i < nombre; ++i) {
        std::string ligne;
        LireLigne(ligne);
        const std::size_t egal = ligne.find('=');
        if (egal == std::string::npos) {
            continue;
        }
        machine[Rogner(ligne.substr(0, egal))] = Rogner(ligne.substr(egal + 1));
    }
    return machine;
}

// Un terme "cle=valeur", eventuellement precede de "!".
bool TermeVrai(const std::string &brut, const Machine &machine)
{
    std::string terme = Rogner(brut);
    bool inverse = false;
    while (!terme.empty() && terme[0] == '!') {
        inverse = !inverse;
        terme = Rogner(terme.substr(1));
    }
    bool vrai = false;
    const std::size_t egal = terme.find('=');
    if (egal != std::string::npos) {
        const std::string cle = Rogner(terme.substr(0, egal));
        const std::string valeur = Rogner(terme.substr(egal + 1));
        const auto trouve = machine.find(cle);
        vrai = trouve != machine.end() && trouve->second == valeur;
    }
    return inverse ? !vrai : vrai;
}

// La condition est decoupee sur "&&" ; tous les termes doivent etre vrais.
bool FiltreSApplique(const std::string &condition, const Machine &machine)
{
    std::size_t debut = 0;
    while (true) {
        const std::size_t coupe = condition.find("&&", debut);
        const bool dernier = coupe == std::string::npos;
        const std::size_t longueur =
            dernier ? std::string::npos : coupe - debut;
        const std::string terme = condition.substr(debut, longueur);
        if (!Rogner(terme).empty() && !TermeVrai(terme, machine)) {
            return false;
        }
        if (dernier) {
            return true;
        }
        debut = coupe + 2;
    }
}

} // namespace

int main()
{
    const int nombreCles = LireEntier();
    const Machine machine = LireMachine(nombreCles);
    const int nombreFiltres = LireEntier();
    for (int i = 0; i < nombreFiltres; ++i) {
        std::string condition;
        LireLigne(condition);
        std::cout << (FiltreSApplique(condition, machine) ? "OUI" : "NON")
                  << '\n';
    }
    return 0;
}
