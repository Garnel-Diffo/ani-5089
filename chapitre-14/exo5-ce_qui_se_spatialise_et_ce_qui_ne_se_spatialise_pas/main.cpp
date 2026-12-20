// Exo 5 : ce qui se spatialise et ce qui ne se spatialise pas.
// Un son se spatialise seulement s'il a une source dans le monde : une porte qui grince, des pas
// dans le couloir, la pluie. Un clic d'interface, la voix du narrateur et la musique d'ambiance
// n'ont pas de source : les spatialiser les ferait venir d'un point de la salle, sans raison.
// Et un son spatialise doit avoir une portee raisonnable, pas cent fois la taille de la salle.
#include <iostream>
#include <string>

enum class Regle { DOIT, NE_DOIT_PAS, INCONNU };

static Regle regleDe(const std::string& son) {
    if (son == "PORTE_QUI_GRINCE" || son == "PAS_DANS_LE_COULOIR" || son == "PLUIE") {
        return Regle::DOIT;
    }
    if (son == "MUSIQUE_AMBIANCE" || son == "CLIC_INTERFACE" || son == "VOIX_NARRATION") {
        return Regle::NE_DOIT_PAS;
    }
    return Regle::INCONNU;
}

static std::string verdict(const std::string& son, int spatialise, long long portee,
                           long long salle) {
    const Regle regle = regleDe(son);
    if (regle == Regle::INCONNU) {
        return "INCONNU";
    }
    if (regle == Regle::DOIT && spatialise == 0) {
        return "A SPATIALISER";
    }
    if (regle == Regle::NE_DOIT_PAS && spatialise != 0) {
        return "SPATIALISE A TORT";
    }
    // La portee d'un son non spatialise n'est jamais examinee. Une portee exactement egale a cinq
    // fois la salle est acceptee : la comparaison est stricte.
    if (regle == Regle::DOIT && portee > 5 * salle) {
        return "PORTEE TROP GRANDE";
    }
    return "OK";
}

int main() {
    long long salle = 0;
    int n = 0;
    std::cin >> salle >> n;

    int fautes = 0;
    int correctes = 0;

    for (int i = 0; i < n; ++i) {
        std::string son;
        int spatialise = 0;
        long long portee = 0;
        if (!(std::cin >> son >> spatialise >> portee)) {
            break;
        }

        const std::string v = verdict(son, spatialise, portee, salle);
        if (v == "OK") {
            ++correctes;
        } else if (v != "INCONNU") {
            ++fautes;
        }
        std::cout << son << " " << v << "\n";
    }

    std::cout << "FAUTES " << fautes << "\n";
    std::cout << "CORRECTES " << correctes << "\n";
    return 0;
}
