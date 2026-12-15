// Exo 6 : les reglages qu'il faut proposer.
// Le confort est un reglage d'accessibilite. On applique sept controles dans l'ordre et on
// s'arrete au premier qui echoue : une application peut manquer de plusieurs choses, et l'on
// ne nomme que la premiere.
#include <iostream>
#include <string>

static std::string verdict(const std::string& deplacement, const std::string& rotation,
                           int vignettage, int avant) {
    if (deplacement == "CONTINU") {
        return "PAS DE TELEPORTATION";
    }
    if (rotation == "CONTINUE") {
        return "PAS DE CRANS";
    }
    // Aucun reglage ne satisfait a la fois les personnes peu sensibles et les tres sensibles :
    // il faut proposer le choix, le bon defaut ne suffit pas.
    if (deplacement != "LES_DEUX" || rotation != "LES_DEUX") {
        return "PAS DE CHOIX";
    }
    if (vignettage == 0) {
        return "PAS DE VIGNETTAGE";
    }
    if (avant == 0) {
        return "REGLAGES CACHES";
    }
    return "ACCESSIBLE";
}

int main() {
    int n = 0;
    std::cin >> n;

    int accessibles = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        std::string deplacement;
        std::string rotation;
        int vignettage = 0;
        int avant = 0;
        if (!(std::cin >> nom >> deplacement >> rotation >> vignettage >> avant)) {
            break;
        }

        const std::string v = verdict(deplacement, rotation, vignettage, avant);
        if (v == "ACCESSIBLE") {
            ++accessibles;
        }
        std::cout << nom << " " << v << "\n";
    }

    std::cout << "ACCESSIBLES " << accessibles << "\n";
    return 0;
}
