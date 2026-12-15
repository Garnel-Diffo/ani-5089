// Exo 7 : le vignettage que personne ne remarque.
// Un vignettage qui apparait brutalement se remarque et gene. On l'ouvre et on le referme donc
// progressivement, image par image : le pas d'intensite vaut maxi * pas / duree, au moins 1
// des que maxi est non nul (sinon un pas d'image tres court l'empecherait de bouger).
#include <iostream>

int main() {
    long long maxi = 0;   // intensite maximale, en milliemes
    long long duree = 0;  // duree d'une fermeture complete, en microsecondes
    long long pas = 0;    // duree d'une image, en microsecondes
    int n = 0;
    std::cin >> maxi >> duree >> pas >> n;

    long long increment = duree > 0 ? maxi * pas / duree : maxi;
    if (maxi > 0 && increment < 1) {
        increment = 1;
    }

    long long intensite = 0;  // l'intensite part de zero
    int plein = 0;            // numero de la premiere image au maximum, 0 si aucune
    int pleines = 0;          // nombre d'images au maximum

    for (int image = 1; image <= n; ++image) {
        int bouge = 0;
        if (!(std::cin >> bouge)) {
            break;
        }

        if (bouge != 0) {
            intensite += increment;
            if (intensite > maxi) {
                intensite = maxi;
            }
        } else {
            intensite -= increment;
            if (intensite < 0) {
                intensite = 0;
            }
        }

        // On affiche l'intensite apres la mise a jour de cette image.
        std::cout << image << " " << intensite << "\n";
        if (intensite == maxi) {
            ++pleines;
            if (plein == 0) {
                plein = image;
            }
        }
    }

    // PLEIN est un numero d'image, PLEINES un compte : ils peuvent valoir la meme chose.
    std::cout << "PLEIN " << plein << "\n";
    std::cout << "PLEINES " << pleines << "\n";
    return 0;
}
