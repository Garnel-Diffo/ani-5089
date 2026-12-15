// Exo 2 : retirer la zone morte, et non la seuiller.
// Seuiller ignore les petites valeurs : la vitesse saute de zero a un sixieme du maximum d'un
// coup. Retirer la zone morte soustrait la zone, puis remet le reste a l'echelle : la vitesse
// repart de zero au seuil. On multiplie AVANT de diviser, et on garde le signe du manche.
#include <iostream>

static long long valeurAbsolue(long long v) {
    return v < 0 ? -v : v;
}

int main() {
    long long zone = 0;     // en milliemes
    long long maximum = 0;  // vitesse maximale en milliemes de metre par seconde
    int n = 0;
    std::cin >> zone >> maximum >> n;

    int morts = 0;
    long long ecart = 0;

    for (int i = 0; i < n; ++i) {
        long long manche = 0;
        if (!(std::cin >> manche)) {
            break;
        }
        const long long absolu = valeurAbsolue(manche);
        const long long signe = manche < 0 ? -1 : 1;

        long long seuillee = 0;
        long long retiree = 0;
        if (absolu < zone) {
            ++morts;  // strictement sous la zone : les deux vitesses valent zero
        } else {
            seuillee = maximum * absolu / 1000;
            if (zone >= 1000) {
                retiree = maximum;  // zone de 1000 : le maximum des que le manche atteint 1000
            } else {
                retiree = maximum * (absolu - zone) / (1000 - zone);
            }
        }

        ecart += valeurAbsolue(seuillee - retiree);
        std::cout << seuillee * signe << " " << retiree * signe << "\n";
    }

    std::cout << "MORTS " << morts << "\n";
    std::cout << "ECART " << ecart << "\n";
    return 0;
}
