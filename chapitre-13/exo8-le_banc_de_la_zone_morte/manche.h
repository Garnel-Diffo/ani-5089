// manche.h : les deux traitements de la zone morte d'un manche, en entiers.
// Le manche, la zone morte et les vitesses sont en milliemes : un manche pousse a fond vaut
// 1000, et la vitesse maximale de 2,5 metres par seconde s'ecrit 2500.
// On multiplie toujours AVANT de diviser : la division entiere tronque, et diviser d'abord
// donnerait zero. Les deux fonctions gardent le signe du manche (tirer en arriere recule).
#ifndef MANCHE_H
#define MANCHE_H

// Traitement 1 : le SEUIL. Sous la zone morte on ignore le manche, au-dessus on le lit tel
// quel. On ne retire rien : a la zone, la vitesse saute de zero a maximum * zone / 1000.
inline long long vitesseSeuillee(long long manche, long long zone, long long maximum) {
    const long long absolu = manche < 0 ? -manche : manche;
    if (absolu < zone) {
        return 0;
    }
    const long long vitesse = maximum * absolu / 1000;
    return manche < 0 ? -vitesse : vitesse;
}

// Traitement 2 : on RETIRE la zone morte, puis on remet le reste a l'echelle. A la zone, la
// vitesse repart de zero et monte jusqu'au maximum quand le manche atteint 1000.
inline long long vitesseRetiree(long long manche, long long zone, long long maximum) {
    const long long absolu = manche < 0 ? -manche : manche;
    if (absolu < zone) {
        return 0;
    }
    long long vitesse = maximum;  // zone de 1000 : le maximum des que le manche atteint 1000
    if (zone < 1000) {
        vitesse = maximum * (absolu - zone) / (1000 - zone);
    }
    return manche < 0 ? -vitesse : vitesse;
}

#endif
