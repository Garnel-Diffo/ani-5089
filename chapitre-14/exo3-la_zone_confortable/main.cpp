// Exo 3 : la zone confortable.
// Un panneau se lit bien entre 750 mm et 3000 mm. Plus pres, les yeux doivent converger trop
// fort ; plus loin, les lettres deviennent trop petites. Au dela d'une centaine de caracteres,
// un panneau n'est plus lu du tout. On applique les controles dans l'ordre et on s'arrete au
// premier qui echoue : le panneau ne recoit qu'un seul reproche.
#include <iostream>
#include <string>

static const long long kDistanceMin = 750;
static const long long kDistanceMax = 3000;
static const long long kCaracteresMax = 100;

static std::string verdict(long long distance, long long caracteres) {
    if (distance < kDistanceMin) {
        return "TROP PRES";
    }
    if (distance > kDistanceMax) {
        return "TROP LOIN";
    }
    if (caracteres > kCaracteresMax) {
        return "TROP DENSE";
    }
    // Les bornes sont acceptees : 750 mm, 3000 mm et 100 caracteres exactement.
    return "OK";
}

int main() {
    int n = 0;
    std::cin >> n;

    int confortables = 0;
    int tropPres = 0;

    for (int i = 0; i < n; ++i) {
        std::string nom;
        long long distance = 0;
        long long caracteres = 0;
        if (!(std::cin >> nom >> distance >> caracteres)) {
            break;
        }

        const std::string v = verdict(distance, caracteres);
        if (v == "OK") {
            ++confortables;
        } else if (v == "TROP PRES") {
            ++tropPres;
        }
        std::cout << nom << " " << v << "\n";
    }

    std::cout << "CONFORTABLES " << confortables << "\n";
    std::cout << "TROP PRES " << tropPres << "\n";
    return 0;
}
