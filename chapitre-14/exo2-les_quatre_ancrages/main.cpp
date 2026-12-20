// Exo 2 : les quatre ancrages.
// Une information a quatre places possibles : le monde, le corps, la main ou la tete. La nature
// de l'information decide de l'ancrage. La tete est la plus tentante et la pire : ce qui est
// attache a la tete fuit sous le regard, on ne peut plus le lire. Seule une alerte breve y a sa
// place, parce qu'elle doit justement s'imposer et disparaitre.
#include <iostream>
#include <string>

// L'ancrage recommande pour une nature, ou "INCONNU" quand la nature n'est pas l'une des quatre.
static std::string recommande(const std::string& nature) {
    if (nature == "LIEU") {
        return "MONDE";
    }
    if (nature == "EMPORTE") {
        return "CORPS";
    }
    if (nature == "CONSULTE") {
        return "MAIN";
    }
    if (nature == "ALERTE_BREVE") {
        return "TETE";
    }
    return "INCONNU";
}

static std::string verdict(const std::string& reco, const std::string& employe) {
    if (reco == "INCONNU") {
        return "INCONNU";
    }
    if (employe == reco) {
        return "OK";
    }
    // Un ancrage a la tete quand ce n'etait pas la bonne place : c'est LA faute a nommer.
    if (employe == "TETE") {
        return "SE DEROBE";
    }
    return "MAUVAIS ANCRAGE";
}

int main() {
    int n = 0;
    std::cin >> n;

    int seDerobent = 0;
    int bienPlacees = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        std::string nature;
        std::string ancrage;
        if (!(std::cin >> nom >> nature >> ancrage)) {
            break;
        }

        const std::string reco = recommande(nature);
        const std::string v = verdict(reco, ancrage);
        if (v == "SE DEROBE") {
            ++seDerobent;
        } else if (v == "OK") {
            ++bienPlacees;
        }
        std::cout << nom << " " << reco << " " << v << "\n";
    }

    std::cout << "SE DEROBENT " << seDerobent << "\n";
    std::cout << "BIEN PLACEES " << bienPlacees << "\n";
    return 0;
}
