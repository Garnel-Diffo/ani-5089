// accumulateur.cpp - le defaut de la souris dans le moteur, reproduit puis corrige, dans UNE SEULE
// execution : les deux series de dix images viennent donc du meme mouvement et sont comparables.
//
// LE DEFAUT (NkEventState.h, NkMouseInputState) : a chaque evenement de mouvement brut,
// `OnRaw(rdx, rdy)` ECRASE rawDeltaX et rawDeltaY avec le delta de CET evenement ; rien ne les
// remet a zero. Lus directement a chaque image, ils donnent donc (1) le delta du DERNIER
// evenement de l'image seulement : les autres sont perdus, et (2) la meme valeur image apres
// image quand la souris s'est arretee : la tete continuerait de tourner main immobile.
//
// LA CORRECTION : un accumulateur. Un rappel sur l'evenement brut AJOUTE chaque delta au total ;
// une fois par image, on prend le total et on le REMET A ZERO, meme quand rien n'a bouge. C'est
// SurMouvementBrut (l'addition) et ConsommeLAccumulateur (la remise a zero) ci-dessous.
//
// LA MESURE : le programme ouvre une fenetre, s'envoie un mouvement de souris CONNU avec SendInput
// (le pilote de souris le voit comme un vrai mouvement : le moteur recoit de vrais evenements
// bruts), seulement tant que sa propre fenetre est au premier plan. Le mouvement dure six images,
// avec plusieurs evenements par image, puis la souris s'arrete pendant quatre images. A chaque
// image, il note les deux lectures :
//   - avant : rawDeltaX et rawDeltaY lus DIRECTEMENT, sans rien accumuler ;
//   - apres : le total de l'accumulateur, consomme une fois par image.
// Il ecrit avant.txt et apres.txt (une ligne par image : dx dy) dans le dossier donne.
//
// USAGE : accumulateur <dossier de sortie>

#define NOMINMAX
#include "NKWindow/NKMain.h"
#include "NKWindow/Core/NkWindow.h"
#include "NKWindow/Core/NkWindowConfig.h"
#include "NKWindow/Core/NkWESystem.h"
#include "NKEvent/NkEventSystem.h"
#include "NKEvent/NkMouseEvent.h"
#include "NKEvent/NkWindowEvent.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

using namespace nkentseu;

static void ConfigureAppData(NkAppData &d) { d.appName = "Accumulateur de souris"; }
NK_REGISTER_ENTRY_APPDATA_UPDATER(ConfigureAppData)

namespace {

const int kImages = 10;   // dix images de suite, comme le demande l'enonce

// ------------------------------------------------------------------------------------------------
// L'ACCUMULATEUR : une addition par evenement, une remise a zero par image
// ------------------------------------------------------------------------------------------------

// DEBUT ACCUMULATEUR
static int32 g_accumulateurX = 0;
static int32 g_accumulateurY = 0;
static int g_evenements = 0;   // combien d'evenements bruts sont arrives depuis la derniere image

// Le rappel sur l'evenement brut : on AJOUTE, on n'ecrase pas.
void SurMouvementBrut(NkMouseRawEvent *e) {
    g_accumulateurX += e->GetDeltaX();
    g_accumulateurY += e->GetDeltaY();
    ++g_evenements;
}

// La consommation, UNE FOIS PAR IMAGE : on prend le total, puis on le remet a zero, meme si rien
// n'a bouge depuis la derniere image.
void ConsommeLAccumulateur(int32 &dx, int32 &dy, int &evenements) {
    dx = g_accumulateurX;
    dy = g_accumulateurY;
    evenements = g_evenements;
    g_accumulateurX = 0;
    g_accumulateurY = 0;
    g_evenements = 0;
}
// FIN ACCUMULATEUR

// ------------------------------------------------------------------------------------------------
// LE MOUVEMENT ENVOYE, IMAGE PAR IMAGE : un mouvement ferme (plusieurs evenements par image, un
// retour en arriere rapide a l'image 3), puis l'arret a partir de l'image 6.
// ------------------------------------------------------------------------------------------------

struct Pas {
    LONG dx, dy;
};

const std::vector<Pas> kMouvement[kImages] = {
    {{18, 3}, {24, 4}, {31, 2}},
    {{45, -2}, {52, -4}, {38, -3}, {21, -1}},
    {{30, 0}, {12, 1}},
    {{-40, 3}, {-65, 5}, {-58, 4}},
    {{-20, 2}, {-8, 0}},
    {{-3, 0}},
    {}, {}, {}, {},   // la souris est arretee : plus aucun evenement
};

bool NotreFenetreEstDevant() {
    const HWND devant = GetForegroundWindow();
    DWORD processus = 0;
    if (devant != nullptr) GetWindowThreadProcessId(devant, &processus);
    return devant != nullptr && processus == GetCurrentProcessId();
}

void EnvoieUnDeplacement(LONG dx, LONG dy) {
    INPUT entree{};
    entree.type = INPUT_MOUSE;
    entree.mi.dx = dx;
    entree.mi.dy = dy;
    entree.mi.dwFlags = MOUSEEVENTF_MOVE;   // relatif
    SendInput(1, &entree, sizeof(INPUT));
}

// Vide la file d'evenements : le moteur les distribue, ce qui appelle SurMouvementBrut et met a
// jour l'etat d'entree (rawDeltaX, rawDeltaY). Rend faux si la fenetre a ete fermee.
bool VideLesEvenements() {
    NkEvent *ev = nullptr;
    while (NkEvents().PollEvent(ev)) {
        if (ev->As<NkWindowCloseEvent>() != nullptr) return false;
    }
    return true;
}

bool Ecrit(const std::string &chemin, const int32 (&v)[kImages][2]) {
    FILE *f = std::fopen(chemin.c_str(), "wb");
    if (f == nullptr) return false;
    for (int i = 0; i < kImages; ++i) std::fprintf(f, "%d %d\n", v[i][0], v[i][1]);
    std::fclose(f);
    return true;
}

} // namespace

int nkmain(const NkEntryState &state) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::string dossier = ".";
    if (state.args.Size() > 1) dossier = state.args[1].CStr();

    NkWindowConfig cfg;
    cfg.title = "Accumulateur de souris : ne pas toucher la souris";
    cfg.width = 640;
    cfg.height = 360;
    cfg.centered = true;
    cfg.resizable = false;
    NkWindow fenetre(cfg);
    if (!fenetre.IsValid()) {
        std::fprintf(stderr, "la fenetre n'a pas pu s'ouvrir\n");
        return 1;
    }
    auto garde = NkEvents().AddEventCallbackGuard<NkMouseRawEvent>(SurMouvementBrut);

    POINT curseur{};
    const bool curseurLu = GetCursorPos(&curseur) != 0;

    // Attendre que la fenetre soit au premier plan, quelques images de suite (30 s au plus).
    int devant = 0;
    const DWORD debut = GetTickCount();
    while (devant < 5 && GetTickCount() - debut < 30000) {
        if (!VideLesEvenements()) return 1;
        devant = NotreFenetreEstDevant() ? devant + 1 : 0;
        Sleep(30);
    }
    if (devant < 5) {
        std::fprintf(stderr, "NON VERIFIE : la fenetre n'est pas passee au premier plan\n");
        return 2;
    }
    VideLesEvenements();
    int32 vide1, vide2;
    int vide3;
    ConsommeLAccumulateur(vide1, vide2, vide3);   // on part d'un accumulateur propre

    int32 avant[kImages][2] = {}, apres[kImages][2] = {};
    int recus[kImages] = {}, envoyes[kImages] = {};
    bool perdu = false;
    for (int i = 0; i < kImages && !perdu; ++i) {
        // 1. envoyer le mouvement de cette image
        for (const Pas &p : kMouvement[i]) {
            if (!NotreFenetreEstDevant()) {   // jamais de mouvement envoye a une autre appli
                perdu = true;
                break;
            }
            EnvoieUnDeplacement(p.dx, p.dy);
            ++envoyes[i];
        }
        if (perdu) break;
        Sleep(40);   // laisser le systeme livrer les evenements avant la fin de l'image
        // 2. la fin de l'image : le moteur distribue les evenements
        if (!VideLesEvenements()) perdu = true;
        // 3. lecture AVANT : directement les champs du moteur, sans accumuler
        const auto &souris = NkEvents().GetInputState().mouse;
        avant[i][0] = souris.rawDeltaX;
        avant[i][1] = souris.rawDeltaY;
        // 4. lecture APRES : le total de l'accumulateur, remis a zero
        ConsommeLAccumulateur(apres[i][0], apres[i][1], recus[i]);
        Sleep(10);
    }
    if (curseurLu) SetCursorPos(curseur.x, curseur.y);   // le curseur revient ou il etait
    if (perdu) {
        std::fprintf(stderr, "NON VERIFIE : la fenetre a perdu le premier plan ou a ete fermee\n");
        return 2;
    }

    std::printf("image : envoyes recus | avant (rawDelta lu direct) | apres (accumulateur)\n");
    for (int i = 0; i < kImages; ++i)
        std::printf("%5d : %7d %5d | %6d %6d | %6d %6d\n", i + 1, envoyes[i], recus[i], avant[i][0],
                    avant[i][1], apres[i][0], apres[i][1]);
    const bool ok = Ecrit(dossier + "/avant.txt", avant) && Ecrit(dossier + "/apres.txt", apres);
    std::printf("avant.txt et apres.txt : %s\n", ok ? "ecrits" : "ECHEC");
    return ok ? 0 : 1;
}
