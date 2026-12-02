// test.cpp - le test numerique qui prouve : session XR sans fenetre, pose scriptee, dix trames.
//
// Le runtime est le module NKXR du moteur (Kernel/Runtime/NKXR), backend simulateur.
// Une configuration par execution du meme binaire :
//     test materiel valeurs-sim.txt      les yeux sont rendus par DirectX 11, sans fenetre
//     test logiciel valeurs-autre.txt    les yeux sont rendus par le peripherique logiciel NKRHI
// puis la comparaison, trame par trame et valeur par valeur :
//     test comparer valeurs-sim.txt valeurs-autre.txt comparaison.txt
//
// Les quatre valeurs relevees a chaque trame (trames 0 a 9) :
//     instant  l'instant d'affichage predit par WaitFrame, compte depuis celui de la trame 0 et
//              ramene au rang de la grille d'affichage (rang x periode predite), en
//              microsecondes. Le simulateur n'attend aucun ecran : le test cadence lui-meme la
//              boucle sur la periode. L'ecart brut a la grille est affiche, pas releve.
//     image    l'index de l'image relachee dans la swapchain de l'oeil gauche (trois images).
//     x, y     la position de l'oeil gauche dans l'espace STAGE, en milliemes de metre,
//              arrondis a l'entier le plus proche.

#include "NKXR/NKXR.h"

#include "NKRHI/Core/NkDeviceFactory.h"
#include "NKRHI/Core/NkGraphicsApi.h"
#include "NKRenderer/NkRenderer.h"
#include "NKRenderer/Core/NkTextureLibrary.h"
#include "NKRenderer/Tools/Offscreen/NkOffscreenTarget.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace nkentseu;
using namespace nkentseu::renderer;
using namespace nkentseu::xr;

namespace {

const int kTrames = 10;
const uint32 kImages = 3;      // trois images par oeil, comme un runtime reel
const uint32 kLargeur = 160;   // petites cibles : le test porte sur des nombres, pas sur l'image
const uint32 kHauteur = 180;

// La pose scriptee : lacet 30 degres, tangage -10 degres, tete en (0.25, 1.65, -0.40) metre.
NkXrSessionDesc DescriptionDuTest() {
    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    desc.window = nullptr;   // sans tete
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;
    desc.simulator.yawDegrees = 30.0f;
    desc.simulator.pitchDegrees = -10.0f;
    desc.simulator.position = math::NkVec3f(0.25f, 1.65f, -0.40f);
    desc.simulator.displayHz = 72.0f;
    return desc;
}

struct Releve {
    int trame = 0;
    long long instant = 0;
    int image = 0;
    int x = 0;
    int y = 0;
};

int Milliemes(float32 metres) {
    return static_cast<int>(std::lround(static_cast<double>(metres) * 1000.0));
}

// Le rendu sans fenetre : un peripherique, un renderer, trois cibles par oeil.
struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *renderer = nullptr;
    NkOffscreenTarget *cibles[2][kImages] = {};
};

bool Ouvre(Rendu &r, NkGraphicsApi api) {
    NkDeviceInitInfo init{};
    init.api = api;
    init.width = kLargeur;
    init.height = kHauteur;
    r.device = NkDeviceFactory::CreateForApi(api, init);
    if (r.device == nullptr) return false;
    r.renderer = NkRenderer::Create(r.device, NkRendererConfig::For2D(api, kLargeur, kHauteur));
    if (r.renderer == nullptr || !r.renderer->Initialize()) return false;
    for (int oeil = 0; oeil < 2; ++oeil) {
        for (uint32 i = 0; i < kImages; ++i) {
            NkOffscreenDesc od;
            od.width = kLargeur;
            od.height = kHauteur;
            od.hasDepth = false;
            od.hdr = false;
            od.colorFmt = NkGPUFormat::NK_RGBA8_UNORM;
            od.readable = true;
            od.readback = true;
            od.name = "Oeil";
            r.cibles[oeil][i] = r.renderer->CreateOffscreen(od);
            if (r.cibles[oeil][i] == nullptr) return false;
        }
    }
    return true;
}

// Une image par oeil : la cible est effacee avec une couleur tiree de la pose, rien d'autre.
bool Dessine(Rendu &r, NkOffscreenTarget *const cible[2], const math::NkVec4f couleur[2]) {
    if (!r.renderer->BeginFrame()) return false;
    NkICommandBuffer *cmd = r.renderer->GetCmd();
    for (int oeil = 0; oeil < 2; ++oeil) {
        cible[oeil]->BeginCapture(cmd, true, couleur[oeil]);
        cible[oeil]->EndCapture(cmd);
    }
    r.renderer->Present();
    r.renderer->EndFrame();
    return true;
}

void Ferme(Rendu &r) {
    if (r.renderer != nullptr) NkRenderer::Destroy(r.renderer);
    if (r.device != nullptr) NkDeviceFactory::Destroy(r.device);
}

void VideLesEvenements(NkXrSession &session) {
    NkXrEvent evenement;
    while (session.PollEvent(evenement)) {
        std::printf("[Test] evenement : etat %d\n", static_cast<int>(evenement.state));
    }
}

int Echec(const char *quoi) {
    std::printf("[Test] ECHEC : %s\n", quoi);
    return 1;
}

int FaitLeReleve(NkGraphicsApi api, const char *nom, const char *chemin) {
    NkXrSession *session = NkXrSession::Create(DescriptionDuTest());
    if (session == nullptr) return Echec("session refusee");
    std::printf("[Test] systeme : %s, fenetre : aucune\n", session->GetSystemInfo().systemName);

    Rendu rendu;
    if (!Ouvre(rendu, api)) return Echec("peripherique de rendu refuse");
    std::printf("[Test] rendu : %s\n", nom);

    NkXrSwapchain *chaines[2] = {nullptr, nullptr};
    for (int oeil = 0; oeil < 2; ++oeil) {
        NkXrSwapchainDesc sd;
        sd.width = kLargeur;
        sd.height = kHauteur;
        sd.imageCount = kImages;
        sd.eye = static_cast<NkXrEye>(oeil);
        sd.name = oeil == 0 ? "gauche" : "droit";
        chaines[oeil] = session->CreateSwapchain(sd);
        if (chaines[oeil] == nullptr) return Echec("swapchain refusee");
        for (uint32 i = 0; i < kImages; ++i) {
            chaines[oeil]->SetImageNative(i, reinterpret_cast<uint64>(rendu.cibles[oeil][i]));
        }
    }

    VideLesEvenements(*session);                       // READY
    if (!session->Begin()) return Echec("Begin refuse");
    VideLesEvenements(*session);                       // SYNCHRONIZED, VISIBLE, FOCUSED

    // Un tour de chauffe du peripherique, hors de la session : les premieres images coutent cher.
    for (uint32 i = 0; i < kImages; ++i) {
        NkOffscreenTarget *cible[2] = {rendu.cibles[0][i], rendu.cibles[1][i]};
        const math::NkVec4f noir[2] = {{0.f, 0.f, 0.f, 1.f}, {0.f, 0.f, 0.f, 1.f}};
        if (!Dessine(rendu, cible, noir)) return Echec("chauffe refusee");
    }

    const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
    Releve releves[kTrames];
    const NkXrTime depart = NkXrSession::Now();
    NkXrTime periode = 0;
    NkXrTime premier = 0;
    long long gigueMax = 0;
    NkOffscreenTarget *derniere = nullptr;

    for (int k = 0; k < kTrames; ++k) {
        // La cadence : sans ecran, rien ne retient la boucle ; le test attend l'echeance.
        while (k > 0 && NkXrSession::Now() < depart + k * periode) {
        }
        NkXrFrameState etat;
        if (!session->WaitFrame(etat)) return Echec("WaitFrame refuse");
        if (!session->BeginFrame()) return Echec("BeginFrame refuse");
        if (k == 0) {
            periode = etat.predictedDisplayPeriod;
            premier = etat.predictedDisplayTime;
        }
        NkXrView vues[NK_XR_EYE_COUNT];
        if (!etat.shouldRender) return Echec("la session ne demande aucun rendu");
        if (!session->LocateViews(sol, etat.predictedDisplayTime, vues)) {
            return Echec("LocateViews refuse");
        }

        NkOffscreenTarget *cible[2] = {nullptr, nullptr};
        math::NkVec4f couleur[2];
        for (int oeil = 0; oeil < 2; ++oeil) {
            uint32 index = 0;
            if (!chaines[oeil]->AcquireImage(index)) return Echec("acquisition refusee");
            cible[oeil] = rendu.cibles[oeil][index];
            couleur[oeil] = math::NkVec4f(vues[oeil].position.x, vues[oeil].position.y / 2.0f,
                                          oeil == 0 ? 0.25f : 0.75f, 1.0f);
        }
        if (!Dessine(rendu, cible, couleur)) return Echec("rendu refuse");
        derniere = cible[0];

        NkXrLayerProjection couche;
        couche.space = NkXrSpaceType::NK_XR_SPACE_STAGE;
        for (int oeil = 0; oeil < 2; ++oeil) {
            if (!chaines[oeil]->ReleaseImage()) return Echec("liberation refusee");
            couche.views[oeil].pose.position = vues[oeil].position;
            couche.views[oeil].pose.orientation = vues[oeil].orientation;
            couche.views[oeil].fov = vues[oeil].fov;
            couche.views[oeil].swapchain = chaines[oeil];
            couche.views[oeil].imageIndex = chaines[oeil]->GetLastReleasedIndex();
        }
        NkXrFrameEndInfo fin;
        fin.displayTime = etat.predictedDisplayTime;
        fin.projection = &couche;
        if (!session->EndFrame(fin)) return Echec("EndFrame refuse");

        const long long brut = etat.predictedDisplayTime - premier;   // nanosecondes
        const long long rang = std::llround(static_cast<double>(brut) /
                                            static_cast<double>(periode));
        const long long gigue = (brut - rang * periode) / 1000;
        if (std::llabs(gigue) > gigueMax) gigueMax = std::llabs(gigue);

        releves[k].trame = k;
        releves[k].instant = rang * periode / 1000;
        releves[k].image = static_cast<int>(couche.views[0].imageIndex);
        releves[k].x = Milliemes(vues[0].position.x);
        releves[k].y = Milliemes(vues[0].position.y);
        std::printf("[Test] trame %d : instant brut %lld us, grille %lld us, ecart %lld us\n",
                    k, brut / 1000, releves[k].instant, gigue);
    }
    std::printf("[Test] ecart brut maximal a la grille : %lld us (periode %lld us)\n", gigueMax,
                static_cast<long long>(periode / 1000));

    // La preuve que le rendu a eu lieu : le premier pixel de la derniere image de l'oeil gauche.
    static uint8 pixels[kLargeur * kHauteur * 4];
    if (derniere != nullptr && derniere->ReadbackPixels(pixels)) {
        std::printf("[Test] pixel relu (octets 0 a 3) : %d %d %d %d\n", pixels[0], pixels[1],
                    pixels[2], pixels[3]);
    } else {
        std::printf("[Test] relecture du pixel impossible\n");
    }

    session->RequestExit();
    VideLesEvenements(*session);                       // STOPPING
    if (!session->End()) return Echec("End refuse");
    VideLesEvenements(*session);
    session->DestroySwapchain(chaines[0]);
    session->DestroySwapchain(chaines[1]);
    NkXrSession::Destroy(session);
    Ferme(rendu);

    std::FILE *f = std::fopen(chemin, "wb");
    if (f == nullptr) return Echec("fichier de releve impossible a ouvrir");
    for (int k = 0; k < kTrames; ++k) {
        std::fprintf(f, "trame : %d, instant : %lld, image : %d, x : %d, y : %d\n",
                     releves[k].trame, releves[k].instant, releves[k].image, releves[k].x,
                     releves[k].y);
    }
    std::fclose(f);
    std::printf("[Test] %d trames ecrites dans %s\n", kTrames, chemin);
    return 0;
}

bool LitLeReleve(const char *chemin, Releve *releves) {
    std::FILE *f = std::fopen(chemin, "rb");
    if (f == nullptr) return false;
    bool bon = true;
    for (int k = 0; k < kTrames && bon; ++k) {
        Releve &r = releves[k];
        bon = std::fscanf(f, " trame : %d, instant : %lld, image : %d, x : %d, y : %d",
                          &r.trame, &r.instant, &r.image, &r.x, &r.y) == 5;
    }
    std::fclose(f);
    return bon;
}

int Compare(const char *cheminA, const char *cheminB, const char *sortie) {
    Releve a[kTrames];
    Releve b[kTrames];
    if (!LitLeReleve(cheminA, a) || !LitLeReleve(cheminB, b)) return Echec("releve illisible");
    std::FILE *f = std::fopen(sortie, "wb");
    if (f == nullptr) return Echec("comparaison impossible a ecrire");
    int differents = 0;
    for (int k = 0; k < kTrames; ++k) {
        if (a[k].trame != b[k].trame) return Echec("les trames des deux releves different");
        const long long instant = std::llabs(a[k].instant - b[k].instant);
        const int image = std::abs(a[k].image - b[k].image);
        const int x = std::abs(a[k].x - b[k].x);
        const int y = std::abs(a[k].y - b[k].y);
        if (instant != 0 || image != 0 || x != 0 || y != 0) ++differents;
        std::fprintf(f, "trame : %d, ecart instant : %lld, ecart image : %d, ecart x : %d, "
                        "ecart y : %d\n", a[k].trame, instant, image, x, y);
    }
    std::fclose(f);
    std::printf("[Test] trames qui different : %d sur %d\n", differents, kTrames);
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc == 3 && std::strcmp(argv[1], "materiel") == 0) {
        return FaitLeReleve(NkGraphicsApi::NK_GFX_API_DX11, "DirectX 11 (materiel)", argv[2]);
    }
    if (argc == 3 && std::strcmp(argv[1], "logiciel") == 0) {
        return FaitLeReleve(NkGraphicsApi::NK_GFX_API_SOFTWARE, "NKRHI logiciel", argv[2]);
    }
    if (argc == 5 && std::strcmp(argv[1], "comparer") == 0) {
        return Compare(argv[2], argv[3], argv[4]);
    }
    std::printf("usage : test materiel|logiciel <releve> ; test comparer <a> <b> <sortie>\n");
    return 2;
}
