// Exo 1 : ce qui declenche, et ce qui ne declenche pas.
// Chaque mouvement a un niveau de risque et un poids. Tourner la tete soi-meme et marcher sont
// surs : les deux sens s'accordent. Tourner a la manette est le pire cas. Tout mouvement hors
// de la liste est INCONNU, de poids 0. Le score d'une ligne vaut secondes * poids.
#include <iostream>
#include <string>

struct Risque {
    const char* niveau;
    long long poids;
};

static Risque risqueDe(const std::string& mouvement) {
    if (mouvement == "TOURNER_LA_TETE" || mouvement == "MARCHER") {
        return {"NUL", 0};
    }
    if (mouvement == "VITESSE_CONSTANTE") {
        return {"FAIBLE", 1};
    }
    if (mouvement == "ACCELERER" || mouvement == "MONTER_DESCENDRE") {
        return {"FORT", 3};
    }
    if (mouvement == "TOURNER_A_LA_MANETTE" || mouvement == "DEPLACE_SANS_LE_VOULOIR") {
        return {"TRES_FORT", 8};
    }
    return {"INCONNU", 0};
}

int main() {
    int n = 0;
    std::cin >> n;

    long long total = 0;
    int tresForts = 0;

    for (int i = 0; i < n; ++i) {
        std::string mouvement;
        long long secondes = 0;
        if (!(std::cin >> mouvement >> secondes)) {
            break;
        }

        const Risque risque = risqueDe(mouvement);
        const long long score = secondes * risque.poids;
        total += score;
        if (std::string(risque.niveau) == "TRES_FORT") {
            ++tresForts;
        }
        std::cout << mouvement << " " << risque.niveau << " " << score << "\n";
    }

    // Le niveau s'ecrit TRES_FORT sur une ligne de mouvement, mais le bilan s'ecrit TRES FORTS.
    std::cout << "TOTAL " << total << "\n";
    std::cout << "TRES FORTS " << tresForts << "\n";
    return 0;
}
