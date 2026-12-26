// Exo 3 : fiable ou non fiable.
// Ce qui decrit un ETAT continu (pose de la tete, des mains) est remplace vingt fois par seconde :
// il part en NON_FIABLE. Ce qui decrit un EVENEMENT (objet pris, mur pose, arrivee) ne se repete
// pas : il part en FIABLE. Une donnee inconnue est declaree a part et ne compte nulle part.
#include <iostream>
#include <string>

int main() {
    int n = 0;
    std::cin >> n;

    int fautes = 0;
    int correctes = 0;

    for (int i = 0; i < n; ++i) {
        std::string donnee;
        std::string canal;
        if (!(std::cin >> donnee >> canal)) {
            break;
        }

        // La nature s'ecrit INCONNUE (feminin), le verdict INCONNU (masculin) : deux colonnes.
        std::string nature = "INCONNUE";
        if (donnee == "POSE_TETE" || donnee == "POSE_MAINS") {
            nature = "ETAT";
        } else if (donnee == "OBJET_PRIS" || donnee == "MUR_POSE" || donnee == "ARRIVEE") {
            nature = "EVENEMENT";
        }

        const bool fiable = canal == "FIABLE";
        std::string verdict = "OK";
        if (nature == "INCONNUE") {
            verdict = "INCONNU";
        } else if (nature == "ETAT" && fiable) {
            verdict = "TROP CHER";   // un paquet perdu ferait attendre toutes les poses suivantes
            ++fautes;
        } else if (nature == "EVENEMENT" && !fiable) {
            verdict = "PERDU UN JOUR";   // le jour ou il se perd, personne ne vous verra arriver
            ++fautes;
        } else {
            ++correctes;
        }
        std::cout << donnee << " " << nature << " " << verdict << "\n";
    }

    std::cout << "FAUTES " << fautes << "\n";
    std::cout << "CORRECTES " << correctes << "\n";
    return 0;
}
