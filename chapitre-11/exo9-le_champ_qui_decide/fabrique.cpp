// fabrique.cpp - le champ qui decide.
//
// L'application choisit son backend dans UN champ de la description de session (desc.backend,
// la ligne marquee LE CHAMP, dans main). UN SEUL test le lit : celui de OuvreLaSession, la
// fabrique. La boucle, la scene et les captures ne savent pas sur quel backend elles tournent.
//
// Le runtime est le module NKXR du moteur (Kernel/Runtime/NKXR) : son simulateur et son backend
// OpenXR (le casque). Le rendu est fait par NKRenderer en DirectX 11, sans fenetre : les deux
// yeux sont rendus puis poses cote a cote dans l'image capturee, avec un bandeau.
//
// Usage : fabrique <capture.png>
//         fabrique comparer <a.png> <b.png>     compte les points differents des deux captures

#include "NKXR/NKXR.h"

#include "NKRHI/Core/NkDeviceFactory.h"
#include "NKRHI/Core/NkGraphicsApi.h"
#include "NKRenderer/NkRenderer.h"
#include "NKRenderer/Core/NkCamera.h"
#include "NKRenderer/Core/NkRenderGraph.h"
#include "NKRenderer/Core/NkTextureLibrary.h"
#include "NKRenderer/Materials/NkMaterialCollection.h"
#include "NKRenderer/Mesh/NkMeshSystem.h"
#include "NKRenderer/Tools/Offscreen/NkOffscreenTarget.h"
#include "NKRenderer/Tools/Render3D/NkRender3D.h"
#include "NKImage/Core/NkImage.h"

#include "NKMath/NkAngle.h"
#include "NKMath/NkMat.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace nkentseu;
using namespace nkentseu::renderer;
using namespace nkentseu::xr;

namespace {

// ================================================================================================
// LA FABRIQUE : le seul endroit du programme qui lit le champ du backend.
// ================================================================================================

struct Ouverture {
    NkXrSession *session = nullptr;   // une session deja commencee, ou rien
    const char *compteRendu = "";     // ce que la fabrique a fait, en clair
};

// Vide les evenements pendant au plus deux secondes, en attendant l'etat READY, puis commence la
// session. Rend faux si elle n'y arrive pas.
bool Commence(NkXrSession &session) {
    const NkXrTime limite = NkXrSession::Now() + 2000000000;
    NkXrEvent evenement;
    while (NkXrSession::Now() < limite) {
        while (session.PollEvent(evenement)) {
        }
        if (session.GetState() == NkXrSessionState::NK_XR_STATE_READY) {
            if (!session.Begin()) return false;
            while (session.PollEvent(evenement)) {
            }
            return true;
        }
    }
    return false;
}

Ouverture OuvreLaSession(const NkXrSessionDesc &voulue) {
    Ouverture o;
    o.compteRendu = "SIMULATEUR DEMANDE ET OBTENU";

    if (voulue.backend == NkXrBackendType::NK_XR_BACKEND_OPENXR) {   // LE SEUL TEST DU CHAMP
        std::printf("[Fabrique] casque demande : essai du backend OpenXR\n");
        NkXrSession *casque = NkXrSession::Create(voulue);
        if (casque != nullptr && Commence(*casque)) {
            o.session = casque;
            o.compteRendu = "CASQUE DEMANDE ET OBTENU";
            return o;
        }
        // Le repli : ce qui a ete cree est detruit (une creation refusee a deja ete nettoyee par
        // la fabrique du moteur), puis on repart de la description voulue, intacte.
        std::printf("[Fabrique] REPLI : le casque ne demarre pas, retour au simulateur\n");
        NkXrSession::Destroy(casque);
        o.compteRendu = "CASQUE DEMANDE, REPLI SUR LE SIMULATEUR";
    }

    NkXrSessionDesc simulee = voulue;
    simulee.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    NkXrSession *session = NkXrSession::Create(simulee);
    if (session != nullptr && !Commence(*session)) {
        NkXrSession::Destroy(session);
    }
    o.session = session;
    return o;
}

// ================================================================================================
// LE CODE METIER : il recoit une session commencee. Rien ici ne lit le champ du backend.
// ================================================================================================

const uint32 kLargeurOeil = 480;
const uint32 kHauteurOeil = 540;   // 480 / 540 : le meme rapport qu'une moitie de 1280 x 720
const uint32 kBandeau = 60;
const int kTrames = 8;             // la derniere est capturee, les premieres chauffent le rendu

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;    // porte la file de commandes et possede la cible
    NkRenderer *scene = nullptr;   // dessine la scene dans la cible
    NkOffscreenTarget *cible = nullptr;
};

bool OuvreLeRendu(Rendu &r) {
    NkDeviceInitInfo init{};
    init.api = NkGraphicsApi::NK_GFX_API_DX11;
    init.width = kLargeurOeil;
    init.height = kHauteurOeil;
    r.device = NkDeviceFactory::CreateForApi(init.api, init);
    if (r.device == nullptr) return false;
    r.base = NkRenderer::Create(r.device,
                                NkRendererConfig::For2D(init.api, kLargeurOeil, kHauteurOeil));
    if (r.base == nullptr || !r.base->Initialize()) return false;
    NkOffscreenDesc od;
    od.width = kLargeurOeil;
    od.height = kHauteurOeil;
    od.hasDepth = true;
    od.hdr = false;
    od.colorFmt = NkGPUFormat::NK_RGBA8_UNORM;
    od.readable = true;
    od.readback = true;
    od.name = "Oeil";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;
    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, kLargeurOeil, kHauteurOeil);
    cfg.Disable(NK_SS_RENDER2D);
    cfg.Disable(NK_SS_TEXT);
    cfg.Disable(NK_SS_OVERLAY);
    cfg.Enable(NK_SS_OFFSCREEN);
    cfg.Disable(NK_SS_POST_PROCESS);
    r.scene = NkRenderer::Create(r.device, cfg);
    if (r.scene == nullptr || !r.scene->Initialize()) return false;
    r.scene->SetFinalColorTarget(r.base->GetTextures()->GetRHIHandle(r.cible->GetColorResult()));
    return true;
}

void FermeLeRendu(Rendu &r) {
    if (r.scene != nullptr) NkRenderer::Destroy(r.scene);
    if (r.base != nullptr) NkRenderer::Destroy(r.base);
    if (r.device != nullptr) NkDeviceFactory::Destroy(r.device);
}

void Boite(NkRender3D *r3d, NkMeshSystem *meshes, const NkVec3f &centre, const NkVec3f &taille,
           const NkVec3f &teinte, float32 lacetRadians = 0.f) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = NkMat4f::Translate(centre) *
                   NkMat4f::RotationY(NkAngle::FromRad(lacetRadians)) * NkMat4f::Scale(taille);
    const float32 m = std::max(taille.x, std::max(taille.y, taille.z));
    dc.aabb = {{centre.x - m, centre.y - m, centre.z - m},
               {centre.x + m, centre.y + m, centre.z + m}};
    dc.castShadow = false;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 0.8f;
    r3d->Submit(dc);
}

// La scene : un sol, un mur, une table et trois objets, vue depuis la pose d'un oeil.
void DessineLaScene(NkRenderer *renderer, NkICommandBuffer *cmd, const NkXrView &oeil) {
    NkRender3D *r3d = renderer->GetRender3D();
    NkMeshSystem *meshes = renderer->GetMeshSystem();
    renderer->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = renderer->GetMaterialCollection()) {
        mc->Upload();
    }

    const NkVec3f avant = NkXrForward(oeil.orientation);
    NkCamera3DData cd;
    cd.position = oeil.position;
    cd.target = oeil.position + avant;
    cd.up = NkXrUp(oeil.orientation);
    cd.fovY = (oeil.fov.angleUp - oeil.fov.angleDown) * 180.f / math::NK_PI_F;
    cd.aspect = (std::tan(oeil.fov.angleRight) - std::tan(oeil.fov.angleLeft)) /
                (std::tan(oeil.fov.angleUp) - std::tan(oeil.fov.angleDown));
    cd.nearPlane = 0.05f;
    cd.farPlane = 100.f;

    NkSceneContext sctx;
    sctx.camera = NkCamera3D(cd);
    sctx.time = 0.f;
    r3d->SetIBLStrength(0.45f);
    NkLightDesc soleil;
    soleil.type = NkLightType::NK_DIRECTIONAL;
    soleil.direction = {-0.4f, -1.f, -0.5f};
    soleil.color = {1.f, 0.96f, 0.88f};
    soleil.intensity = 3.2f;
    soleil.castShadow = false;
    sctx.lights.PushBack(soleil);

    r3d->BeginScene(sctx);
    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({12.f, 1.f, 12.f});
    sol.aabb = {{-6.f, 0.f, -6.f}, {6.f, 0.f, 6.f}};
    sol.castShadow = false;
    sol.tint = {0.42f, 0.40f, 0.37f};
    sol.metallic = 0.f;
    sol.roughness = 1.f;
    r3d->Submit(sol);
    Boite(r3d, meshes, {0.f, 1.5f, -2.2f}, {9.f, 3.f, 0.2f}, {0.56f, 0.64f, 0.78f});   // le mur
    Boite(r3d, meshes, {0.f, 0.72f, 0.f}, {1.4f, 0.08f, 0.8f}, {0.55f, 0.35f, 0.18f});   // plateau
    Boite(r3d, meshes, {-0.62f, 0.34f, 0.f}, {0.08f, 0.68f, 0.7f}, {0.40f, 0.25f, 0.13f});
    Boite(r3d, meshes, {0.62f, 0.34f, 0.f}, {0.08f, 0.68f, 0.7f}, {0.40f, 0.25f, 0.13f});
    Boite(r3d, meshes, {-0.35f, 0.89f, 0.05f}, {0.26f, 0.26f, 0.26f}, {0.90f, 0.18f, 0.12f},
          0.55f);                                                                  // cube rouge
    Boite(r3d, meshes, {0.10f, 0.96f, -0.15f}, {0.18f, 0.40f, 0.18f}, {0.18f, 0.45f, 0.95f},
          0.25f);                                                                  // pilier bleu
    Boite(r3d, meshes, {0.42f, 0.84f, 0.18f}, {0.16f, 0.16f, 0.16f}, {0.25f, 0.80f, 0.30f},
          0.80f);                                                                  // cube vert

    if (auto *graph = renderer->GetRenderGraph()) {
        graph->Execute(cmd);
    }
}

// Rend un oeil et relit ses pixels (RGBA, de haut en bas).
bool RendUnOeil(Rendu &r, const NkXrView &oeil, uint8 *pixels) {
    if (!r.base->BeginFrame()) return false;
    DessineLaScene(r.scene, r.base->GetCmd(), oeil);
    r.base->Present();
    r.base->EndFrame();
    return r.cible->ReadbackPixels(pixels);
}

// Une police de 5 x 7 points pour le bandeau : chaque lettre, ligne par ligne.
struct Lettre {
    char code;
    const char *points;
};

const Lettre kPolice[] = {
    {'A', "01110100011000111111100011000110001"}, {'B', "11110100011000111110100011000111110"},
    {'C', "01110100011000010000100001000101110"}, {'D', "11110100011000110001100011000111110"},
    {'E', "11111100001000011110100001000011111"}, {'F', "11111100001000011110100001000010000"},
    {'G', "01110100011000010111100011000101111"}, {'H', "10001100011000111111100011000110001"},
    {'I', "01110001000010000100001000010001110"}, {'K', "10001100101010011000101001001010001"},
    {'L', "10000100001000010000100001000011111"}, {'M', "10001110111010110101100011000110001"},
    {'N', "10001110011010110011100011000110001"}, {'O', "01110100011000110001100011000101110"},
    {'P', "11110100011000111110100001000010000"}, {'Q', "01110100011000110001101011001001101"},
    {'R', "11110100011000111110101001001010001"}, {'S', "01111100001000001110000010000111110"},
    {'T', "11111001000010000100001000010000100"}, {'U', "10001100011000110001100011000101110"},
    {'V', "10001100011000110001100010101000100"}, {'X', "10001100010101000100010101000110001"},
    {'Y', "10001100010101000100001000010000100"}, {':', "00000001000010000000001000010000000"},
    {',', "00000000000000000000001000010001000"}, {'-', "00000000000000011111000000000000000"},
};

void Ecrit(NkImage &image, int x, int y, const char *texte, int taille) {
    for (const char *c = texte; *c != '\0'; ++c, x += 6 * taille) {
        const char majuscule = (*c >= 'a' && *c <= 'z') ? static_cast<char>(*c - 32) : *c;
        for (const Lettre &l : kPolice) {
            if (l.code != majuscule) continue;
            for (int p = 0; p < 35; ++p) {
                if (l.points[p] != '1') continue;
                for (int dy = 0; dy < taille; ++dy) {
                    uint8 *rangee = image.RowPtr(y + (p / 5) * taille + dy);
                    for (int dx = 0; dx < taille; ++dx) {
                        std::memset(rangee + 4 * (x + (p % 5) * taille + dx), 255, 4);
                    }
                }
            }
        }
    }
}

// L'image capturee : le bandeau en haut, l'oeil gauche a gauche, l'oeil droit a droite.
bool Capture(const char *chemin, const uint8 *gauche, const uint8 *droit, const char *ligne1,
             const char *ligne2) {
    NkImage image;
    const math::NkColor fond(20, 20, 28, 255);
    if (!image.Create(2 * kLargeurOeil, kHauteurOeil + kBandeau, fond, 4)) return false;
    for (uint32 y = 0; y < kHauteurOeil; ++y) {
        uint8 *rangee = image.RowPtr(static_cast<int32>(y + kBandeau));
        const uint32 octets = 4 * kLargeurOeil;
        std::memcpy(rangee, gauche + y * octets, octets);
        std::memcpy(rangee + octets, droit + y * octets, octets);
        for (uint32 x = 0; x < 2 * kLargeurOeil; ++x) rangee[4 * x + 3] = 255;
        std::memset(rangee + octets - 4, 255, 8);   // le trait entre les deux yeux
    }
    Ecrit(image, 16, 10, ligne1, 3);
    Ecrit(image, 16, 38, ligne2, 2);
    return image.SavePNG(chemin);
}

// La boucle : attendre, commencer, localiser, rendre les deux yeux, finir. Capture la derniere.
int Joue(NkXrSession &session, const char *compteRendu, const char *chemin) {
    Rendu rendu;
    if (!OuvreLeRendu(rendu)) {
        std::printf("[Appli] aucun rendu disponible\n");
        return 1;
    }
    NkXrSwapchain *chaines[2] = {nullptr, nullptr};
    for (int oeil = 0; oeil < 2; ++oeil) {
        NkXrSwapchainDesc sd;
        sd.width = kLargeurOeil;
        sd.height = kHauteurOeil;
        sd.imageCount = 1;
        sd.eye = static_cast<NkXrEye>(oeil);
        sd.name = oeil == 0 ? "gauche" : "droit";
        chaines[oeil] = session.CreateSwapchain(sd);
        if (chaines[oeil] == nullptr) return 1;
    }
    static uint8 pixels[2][kLargeurOeil * kHauteurOeil * 4];
    const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
    int rendues = 0;
    bool capture = false;

    for (int trame = 0; trame < kTrames; ++trame) {
        NkXrFrameState etat;
        if (!session.WaitFrame(etat) || !session.BeginFrame()) break;
        NkXrLayerProjection couche;
        couche.space = NkXrSpaceType::NK_XR_SPACE_STAGE;
        NkXrView vues[NK_XR_EYE_COUNT];
        bool dessinee = etat.shouldRender &&
                        session.LocateViews(sol, etat.predictedDisplayTime, vues);
        for (int oeil = 0; dessinee && oeil < 2; ++oeil) {
            uint32 index = 0;
            dessinee = chaines[oeil]->AcquireImage(index) &&
                       RendUnOeil(rendu, vues[oeil], pixels[oeil]);
            chaines[oeil]->ReleaseImage();
            couche.views[oeil].pose.position = vues[oeil].position;
            couche.views[oeil].pose.orientation = vues[oeil].orientation;
            couche.views[oeil].fov = vues[oeil].fov;
            couche.views[oeil].swapchain = chaines[oeil];
            couche.views[oeil].imageIndex = chaines[oeil]->GetLastReleasedIndex();
        }
        NkXrFrameEndInfo fin;
        fin.displayTime = etat.predictedDisplayTime;
        fin.projection = dessinee ? &couche : nullptr;
        session.EndFrame(fin);   // toujours, meme sans rien a montrer
        if (!dessinee) continue;
        ++rendues;
        if (trame == kTrames - 1) {
            for (int oeil = 0; oeil < 2; ++oeil) {
                std::printf("[Appli] oeil %d : x %.4f, y %.4f, z %.4f\n", oeil,
                            vues[oeil].position.x, vues[oeil].position.y, vues[oeil].position.z);
            }
            char ligne1[96];
            std::snprintf(ligne1, sizeof(ligne1), "SYSTEME : %s",
                          session.GetSystemInfo().systemName);
            capture = Capture(chemin, pixels[0], pixels[1], ligne1, compteRendu);
        }
    }
    std::printf("[Appli] %d trames rendues sur %d, capture %s : %s\n", rendues, kTrames, chemin,
                capture ? "ecrite" : "ECHEC");

    session.RequestExit();
    NkXrEvent evenement;
    while (session.PollEvent(evenement)) {
    }
    session.End();
    session.DestroySwapchain(chaines[0]);
    session.DestroySwapchain(chaines[1]);
    FermeLeRendu(rendu);
    return capture ? 0 : 1;
}

// La verification des deux captures : combien de points different, dans le bandeau et en dessous.
int Compare(const char *cheminA, const char *cheminB) {
    NkImage a;
    NkImage b;
    if (!a.Load(cheminA, 4) || !b.Load(cheminB, 4) || a.Width() != b.Width() ||
        a.Height() != b.Height()) {
        std::printf("[Appli] captures illisibles ou de tailles differentes\n");
        return 1;
    }
    unsigned bandeau = 0;
    unsigned scene = 0;
    for (int32 y = 0; y < a.Height(); ++y) {
        const uint8 *ra = a.RowPtr(y);
        const uint8 *rb = b.RowPtr(y);
        for (int32 x = 0; x < a.Width(); ++x) {
            if (std::memcmp(ra + 4 * x, rb + 4 * x, 4) == 0) continue;
            if (y < static_cast<int32>(kBandeau)) {
                ++bandeau;
            } else {
                ++scene;
            }
        }
    }
    const unsigned total = static_cast<unsigned>(a.Width()) *
                           static_cast<unsigned>(a.Height() - static_cast<int32>(kBandeau));
    std::printf("[Appli] points differents : %u dans la scene (sur %u), %u dans le bandeau\n",
                scene, total, bandeau);
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc == 4 && std::strcmp(argv[1], "comparer") == 0) return Compare(argv[2], argv[3]);
    const char *chemin = argc > 1 ? argv[1] : "capture.png";

    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;   // LE CHAMP
    desc.window = nullptr;
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;                  // la meme scene a chaque execution
    desc.simulator.yawDegrees = 0.0f;
    desc.simulator.pitchDegrees = -22.0f;
    desc.simulator.position = math::NkVec3f(0.0f, 1.55f, 1.55f);

    const Ouverture o = OuvreLaSession(desc);
    if (o.session == nullptr) {
        std::printf("[Appli] aucune session\n");
        return 1;
    }
    std::printf("[Appli] systeme : %s\n", o.session->GetSystemInfo().systemName);
    std::printf("[Appli] %s\n", o.compteRendu);
    NkXrSession *session = o.session;
    const int code = Joue(*session, o.compteRendu, chemin);
    NkXrSession::Destroy(session);
    return code;
}
