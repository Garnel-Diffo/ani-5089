// Exo 4 : ne pas se dessiner soi-meme.
// Si l'envoi est diffuse a tout le monde, on recoit ses propres paquets : dessiner une tete a
// l'endroit exact de ses yeux, c'est voir l'interieur d'un cube (ecran d'une couleur unie).
// La regle est une ligne : ignorer les paquets dont l'identifiant est le notre, AVANT tout
// autre test.
#include <iostream>
#include <set>
#include <string>

int main() {
    std::string moi;
    int n = 0;
    std::cin >> moi >> n;

    std::set<std::string> vus;   // les expediteurs deja comptes, autres que moi
    int mesPaquets = 0;

    for (int i = 0; i < n; ++i) {
        std::string expediteur;
        if (!(std::cin >> expediteur)) {
            break;
        }

        if (expediteur == moi) {
            ++mesPaquets;   // mon propre paquet : ni participant, ni cube
            std::cout << expediteur << " MOI\n";
        } else if (vus.insert(expediteur).second) {
            std::cout << expediteur << " DESSINE\n";   // premier paquet de cet expediteur
        } else {
            std::cout << expediteur << " DEJA VU\n";   // il met a jour la meme personne
        }
    }

    const int participants = static_cast<int>(vus.size());
    std::cout << "PARTICIPANTS " << participants << "\n";
    std::cout << "CUBES " << 3 * participants << "\n";   // une tete et deux mains par personne
    std::cout << "MES PAQUETS " << mesPaquets << "\n";
    return 0;
}
