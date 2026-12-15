// reglages.cpp : l'ecran des reglages de confort, propose AVANT la premiere experience.
//
// Les quatre reglages du chapitre : le deplacement, la rotation, l'angle des crans et le
// vignettage. Ils sont montres et choisis avant que la personne ait mis le casque ou lance
// l'application : celui qui a besoin du reglage est deja malade quand il le cherche dans un menu.
//
// Les valeurs par defaut sont celles du chapitre, les plus prudentes :
//   deplacement : TELEPORTATION (le deplacement CONTINU reste proposable, a 2,5 m/s, sans
//                 acceleration et sans mouvement vertical impose)
//   rotation    : CRANS, de 30 degres (la rotation CONTINUE reste proposable)
//   vignettage  : ACTIF, MODERE (FORT ou COUPE sont proposables)
// Le programme montre l'ecran, applique les choix donnes sur la ligne de commande, et ecrit la
// ligne a recopier dans la fiche d'essai, apres l'etiquette "Reglages choisis :".
//
// Usage :
//   reglages [--deplacement TELEPORTATION|CONTINU] [--rotation CRANS|CONTINUE]
//            [--cran DEGRES] [--vignettage MODERE|FORT|COUPE]
#include <cstdlib>
#include <iostream>
#include <string>

enum class Deplacement { TELEPORTATION, CONTINU };
enum class Rotation { CRANS, CONTINUE };
enum class Vignettage { MODERE, FORT, COUPE };

struct Reglages {
    Deplacement deplacement = Deplacement::TELEPORTATION;
    Rotation rotation = Rotation::CRANS;
    int angleDesCrans = 30;  // degres entiers, utilise seulement si la rotation est par crans
    Vignettage vignettage = Vignettage::MODERE;
};

static const char* nomDuDeplacement(Deplacement d) {
    return d == Deplacement::TELEPORTATION ? "TELEPORTATION" : "CONTINU";
}

static const char* nomDeLaRotation(Rotation r) {
    return r == Rotation::CRANS ? "CRANS" : "CONTINUE";
}

static const char* nomDuVignettage(Vignettage v) {
    switch (v) {
        case Vignettage::MODERE: return "ACTIF MODERE";
        case Vignettage::FORT: return "ACTIF FORT";
        default: return "COUPE";
    }
}

// L'ecran : toujours montre en premier, avant toute experience.
static void proposeLesReglages(const Reglages& defaut) {
    std::cout << "Reglages proposes avant la premiere experience :\n";
    std::cout << "  deplacement : TELEPORTATION ou CONTINU (defaut : "
              << nomDuDeplacement(defaut.deplacement) << ")\n";
    std::cout << "  rotation : CRANS ou CONTINUE (defaut : " << nomDeLaRotation(defaut.rotation)
              << ")\n";
    std::cout << "  angle des crans : " << defaut.angleDesCrans
              << " degres par defaut, entre 10 et 90\n";
    std::cout << "  vignettage : MODERE, FORT ou COUPE (defaut : "
              << nomDuVignettage(defaut.vignettage) << ")\n";
}

static bool lisLesChoix(int argc, char** argv, Reglages& r) {
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        if (i + 1 >= argc) {
            std::cerr << "il manque la valeur de " << option << "\n";
            return false;
        }
        const std::string valeur = argv[++i];
        if (option == "--deplacement" && valeur == "TELEPORTATION") {
            r.deplacement = Deplacement::TELEPORTATION;
        } else if (option == "--deplacement" && valeur == "CONTINU") {
            r.deplacement = Deplacement::CONTINU;
        } else if (option == "--rotation" && valeur == "CRANS") {
            r.rotation = Rotation::CRANS;
        } else if (option == "--rotation" && valeur == "CONTINUE") {
            r.rotation = Rotation::CONTINUE;
        } else if (option == "--cran") {
            r.angleDesCrans = std::atoi(valeur.c_str());
            if (r.angleDesCrans < 10 || r.angleDesCrans > 90) {
                std::cerr << "angle des crans : entre 10 et 90 degres\n";
                return false;
            }
        } else if (option == "--vignettage" && valeur == "MODERE") {
            r.vignettage = Vignettage::MODERE;
        } else if (option == "--vignettage" && valeur == "FORT") {
            r.vignettage = Vignettage::FORT;
        } else if (option == "--vignettage" && valeur == "COUPE") {
            r.vignettage = Vignettage::COUPE;
        } else {
            std::cerr << "choix inconnu : " << option << " " << valeur << "\n";
            return false;
        }
    }
    return true;
}

int main(int argc, char** argv) {
    Reglages reglages;
    proposeLesReglages(reglages);
    if (!lisLesChoix(argc, argv, reglages)) {
        return 2;
    }

    // La ligne de la fiche : les quatre reglages, avec l'angle seulement si la rotation est
    // par crans (un angle de cran n'a pas de sens pour une rotation continue).
    std::cout << "Reglages choisis : deplacement " << nomDuDeplacement(reglages.deplacement)
              << ", rotation " << nomDeLaRotation(reglages.rotation);
    if (reglages.rotation == Rotation::CRANS) {
        std::cout << " de " << reglages.angleDesCrans << " degres";
    }
    std::cout << ", vignettage " << nomDuVignettage(reglages.vignettage) << "\n";
    return 0;
}
