// locomotion.cpp - se deplacer au manche SANS ecrire dans la pose.
//
// Le suivi de la tete est la verite : on ne l'ecrit jamais. Pour deplacer l'utilisateur, on
// deplace le MONDE sous lui. Un decalage (worldOffset) est ajoute aux poses lues AVANT de
// construire les cameras, et a tout ce qui est ancre dans le monde : les mains, les objets tenus.
//
// Trois versions du pas de deplacement, comparees sur le meme regard :
//   naturelle : l'avant et la droite de l'orientation, pris tels quels (la version FAUTIVE)
//   aplatie   : l'avant est aplati (y = 0) mais pas renormalise
//   juste     : aplati, renormalise, protege du regard vertical, droite par un quart de tour
// Le pas de temps est borne dans les trois : un pas non borne teleporterait l'utilisateur.
//
// La scene est rendue en stereo par NKRenderer en DirectX 11, sans fenetre. La session est celle
// du simulateur du module NKXR, a pose fixe : le regard est le meme a chaque execution.
//
// Usage :
//   locomotion capturer <naturelle|juste> <image.png> [--tangage DEGRES]
//       joue 90 images a 72 par seconde (temps simule, 1,25 s), manche pousse a fond vers
//       l'avant, et ecrit une capture : les deux yeux cote a cote, un bandeau de chiffres.
//       Le tangage vaut -60 par defaut : l'utilisateur regarde ses pieds.
//   locomotion tableau
//       calcule, sans moteur, le deplacement d'une seconde de manche pousse a fond pour cinq
//       regards et les trois versions, en millimetres.

#define NOMINMAX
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

#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace nkentseu;
using namespace nkentseu::renderer;
using namespace nkentseu::xr;

namespace {

const float kVitesse = 2.5f;          // metres par seconde, manche pousse a fond
const float kPasMaximal = 0.25f;      // secondes : borne du pas de temps
const int kImages = 90;               // images jouees par la capture
const float kPasSimule = 1.0f / 72.0f;
const uint32 kBandeau = 60;

enum class Version { NATURELLE, APLATIE, JUSTE };

const char *NomDeLaVersion(Version v) {
    switch (v) {
        case Version::NATURELLE: return "naturelle";
        case Version::APLATIE: return "aplatie";
        default: return "juste";
    }
}

// ================================================================================================
// LE CALCUL : le pas de deplacement d'une image, en metres, dans le monde.
// manche.x : droite (+) / gauche (-), manche.y : avant (+) / arriere (-), de -1 a 1.
// ================================================================================================

// Tout calcul qui multiplie par un temps ecoule doit borner ce temps : une pause du debogueur,
// un chargement ou un decrochage donneraient un pas de plusieurs secondes.
float BorneLePas(float dt) {
    return std::min(std::max(dt, 0.0f), kPasMaximal);
}

NkVec3f PasDeLocomotion(Version version, const NkQuatf &orientation, float mancheX, float mancheY,
                        float dt) {
    const float pas = kVitesse * BorneLePas(dt);

    if (version == Version::NATURELLE) {
        // La version fautive : l'avant et la droite de l'orientation, tels quels. Elle plonge si
        // on regarde en bas, monte si on regarde en haut, roule si la tete est inclinee, et se
        // deplace verticalement si le regard est vertical.
        const NkVec3f avant = NkXrForward(orientation);
        const NkVec3f droite = NkXrRight(orientation);
        return (avant * mancheY + droite * mancheX) * pas;
    }

    NkVec3f avantAplati = NkXrForward(orientation);
    avantAplati.y = 0.0f;   // l'aplatissement : sans lui, regarder ses pieds ferait plonger
    const float longueur = avantAplati.Len();

    if (version == Version::APLATIE) {
        // Aplati mais pas renormalise : la longueur vaut cos(tangage), donc on avance plus
        // lentement en regardant vers le haut ou vers le bas. La droite est celle de la tete.
        NkVec3f droiteAplatie = NkXrRight(orientation);
        droiteAplatie.y = 0.0f;
        return (avantAplati * mancheY + droiteAplatie * mancheX) * pas;
    }

    // Le garde-fou : regard exactement vertical, la longueur est nulle et on ne divise pas.
    // Le deplacement est alors inoperant, ce qui est le bon comportement.
    if (longueur <= 1e-4f) {
        return NkVec3f(0.0f, 0.0f, 0.0f);
    }
    // La renormalisation retablit la longueur un.
    avantAplati = avantAplati * (1.0f / longueur);
    // Le vecteur droit est calcule a la main, comme une rotation d'un quart de tour dans le plan
    // horizontal : on ne le redemande pas a l'orientation, qui serait inclinee si la tete l'est.
    const NkVec3f droiteAplatie(-avantAplati.z, 0.0f, avantAplati.x);
    return (avantAplati * mancheY + droiteAplatie * mancheX) * pas;
}

// L'orientation d'une tete : tangage (autour de x) puis roulis (autour de l'avant).
NkQuatf Orientation(float tangageDegres, float roulisDegres) {
    const NkMat4f m = NkMat4f::RotationX(NkAngle::FromDeg(tangageDegres)) *
                      NkMat4f::RotationZ(NkAngle::FromDeg(roulisDegres));
    return NkQuatf(m).Normalized();
}

// ================================================================================================
// TABLEAU : une seconde de manche pousse a fond, sans moteur, pour cinq regards.
// ================================================================================================

struct Cas {
    const char *nom;
    float tangage;
    float roulis;
    float mancheX;
    float mancheY;
};

int Tableau() {
    const Cas cas[] = {
        {"regard-horizontal", 0.0f, 0.0f, 0.0f, 1.0f},
        {"regard-en-bas", -60.0f, 0.0f, 0.0f, 1.0f},
        {"regard-en-haut", 60.0f, 0.0f, 0.0f, 1.0f},
        {"tete-inclinee", 0.0f, 25.0f, 1.0f, 0.0f},
        {"regard-vertical", -90.0f, 0.0f, 0.0f, 1.0f},
    };
    const Version versions[] = {Version::NATURELLE, Version::APLATIE, Version::JUSTE};

    std::printf("une seconde de manche pousse a fond a %.1f metres par seconde, 72 images, en mm\n",
                double(kVitesse));
    std::printf("%-18s %8s %7s %6s %6s %-10s %7s %7s %7s\n", "cas", "tangage", "roulis", "x",
                "y", "version", "dx", "dy", "dz");
    for (const Cas &c : cas) {
        const NkQuatf orientation = Orientation(c.tangage, c.roulis);
        for (Version v : versions) {
            NkVec3f total(0.0f, 0.0f, 0.0f);
            for (int image = 0; image < 72; ++image) {
                total = total + PasDeLocomotion(v, orientation, c.mancheX, c.mancheY, kPasSimule);
            }
            std::printf("%-18s %8.0f %7.0f %6.0f %6.0f %-10s %7.0f %7.0f %7.0f\n", c.nom,
                        double(c.tangage), double(c.roulis), double(c.mancheX), double(c.mancheY),
                        NomDeLaVersion(v), double(total.x * 1000.0f), double(total.y * 1000.0f),
                        double(total.z * 1000.0f));
        }
    }

    // Le pas de temps : un decrochage de trois secondes, borne ou non.
    const NkQuatf devant = Orientation(0.0f, 0.0f);
    const NkVec3f sansBorne = NkXrForward(devant) * (kVitesse * 3.0f);
    const NkVec3f borne = PasDeLocomotion(Version::JUSTE, devant, 0.0f, 1.0f, 3.0f);
    std::printf("un pas de 3 secondes : sans borne %.0f mm, borne a %.2f s %.0f mm\n",
                double(sansBorne.Len() * 1000.0f), double(kPasMaximal),
                double(borne.Len() * 1000.0f));
    return 0;
}

// ================================================================================================
// LA SESSION : le simulateur du module NKXR, pose fixe, tangage donne.
// ================================================================================================

NkXrSession *OuvreLaSession(float tangageDegres) {
    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    desc.window = nullptr;
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;   // le meme regard a chaque execution : captures comparables
    desc.simulator.yawDegrees = 0.0f;
    desc.simulator.pitchDegrees = tangageDegres;
    desc.simulator.position = math::NkVec3f(0.0f, 1.55f, 1.55f);
    NkXrSession *session = NkXrSession::Create(desc);
    if (session == nullptr) return nullptr;
    const NkXrTime limite = NkXrSession::Now() + 2000000000;
    NkXrEvent evenement;
    while (NkXrSession::Now() < limite) {
        while (session->PollEvent(evenement)) {
        }
        if (session->GetState() == NkXrSessionState::NK_XR_STATE_READY) {
            if (session->Begin()) {
                while (session->PollEvent(evenement)) {
                }
                return session;
            }
            break;
        }
    }
    NkXrSession::Destroy(session);
    return nullptr;
}

// ================================================================================================
// LE RENDU : un peripherique DirectX 11, un renderer de base et un renderer de scene.
// ================================================================================================

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;
    NkRenderer *scene = nullptr;
    NkOffscreenTarget *cible = nullptr;
    uint32 largeur = 0;
    uint32 hauteur = 0;
};

bool OuvreLeRendu(Rendu &r, uint32 largeur, uint32 hauteur) {
    r.largeur = largeur;
    r.hauteur = hauteur;
    NkDeviceInitInfo init{};
    init.api = NkGraphicsApi::NK_GFX_API_DX11;
    init.width = largeur;
    init.height = hauteur;
    r.device = NkDeviceFactory::CreateForApi(init.api, init);
    if (r.device == nullptr) return false;
    r.base = NkRenderer::Create(r.device, NkRendererConfig::For2D(init.api, largeur, hauteur));
    if (r.base == nullptr || !r.base->Initialize()) return false;
    NkOffscreenDesc od;
    od.width = largeur;
    od.height = hauteur;
    od.hasDepth = true;
    od.hdr = false;
    od.colorFmt = NkGPUFormat::NK_RGBA8_UNORM;
    od.readable = true;
    od.readback = true;
    od.name = "Oeil";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;

    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, largeur, hauteur);
    cfg.Disable(NK_SS_RENDER2D);
    cfg.Disable(NK_SS_TEXT);
    cfg.Disable(NK_SS_OVERLAY);
    cfg.Enable(NK_SS_OFFSCREEN);
    cfg.postProcess.ssao = false;   // pas de taches d'occultation ambiante sur ces captures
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
           const NkVec3f &teinte, bool ombres) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = NkMat4f::Translate(centre) * NkMat4f::Scale(taille);
    const float32 m = std::max(taille.x, std::max(taille.y, taille.z));
    dc.aabb = {{centre.x - m, centre.y - m, centre.z - m},
               {centre.x + m, centre.y + m, centre.z + m}};
    dc.castShadow = ombres;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 0.8f;
    r3d->Submit(dc);
}

// Les deux mains : des poses du suivi (espace de la piece), devant le torse. Elles sont ancrees
// dans le monde une fois le decalage ajoute : on les decale comme la camera.
const NkVec3f kMainGauche(-0.22f, 1.10f, 1.15f);
const NkVec3f kMainDroite(0.22f, 1.10f, 1.15f);

// La scene vue depuis la pose d'un oeil, DEJA decalee : un sol avec des reperes, un mur, une
// cible rouge et les deux mains (decalees du meme vecteur que la camera).
void DessineLaScene(NkRenderer *renderer, NkICommandBuffer *cmd, const NkXrView &oeil,
                    const NkVec3f &decalage, bool ombres) {
    NkRender3D *r3d = renderer->GetRender3D();
    NkMeshSystem *meshes = renderer->GetMeshSystem();
    renderer->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = renderer->GetMaterialCollection()) {
        mc->Upload();
    }

    // L'unique endroit ou le decalage de monde touche la camera : on l'ajoute a la pose lue.
    const NkVec3f position = oeil.position + decalage;
    const NkVec3f avant = NkXrForward(oeil.orientation);
    NkCamera3DData cd;
    cd.position = position;
    cd.target = position + avant;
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
    soleil.castShadow = ombres;
    sctx.lights.PushBack(soleil);

    r3d->BeginScene(sctx);
    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({14.f, 1.f, 14.f});
    sol.aabb = {{-7.f, 0.f, -7.f}, {7.f, 0.f, 7.f}};
    sol.castShadow = false;
    sol.tint = {0.42f, 0.40f, 0.37f};
    sol.metallic = 0.f;
    sol.roughness = 1.f;
    r3d->Submit(sol);

    // Des reperes au sol : une ligne blanche par metre (z de 2 a -4) et deux lignes de couloir.
    for (int z = 2; z >= -4; --z) {
        Boite(r3d, meshes, {0.f, 0.005f, float(z)}, {3.f, 0.01f, 0.07f}, {0.92f, 0.92f, 0.90f},
              false);
    }
    Boite(r3d, meshes, {-1.5f, 0.005f, -1.f}, {0.07f, 0.01f, 12.f}, {0.92f, 0.92f, 0.90f}, false);
    Boite(r3d, meshes, {1.5f, 0.005f, -1.f}, {0.07f, 0.01f, 12.f}, {0.92f, 0.92f, 0.90f}, false);
    // Le mur du fond et une cible rouge.
    Boite(r3d, meshes, {0.f, 1.5f, -6.f}, {9.f, 3.f, 0.2f}, {0.56f, 0.64f, 0.78f}, ombres);
    Boite(r3d, meshes, {0.f, 0.20f, -2.6f}, {0.4f, 0.4f, 0.4f}, {0.90f, 0.18f, 0.12f}, ombres);
    // Les mains : pose du suivi + le meme decalage que la camera.
    Boite(r3d, meshes, kMainGauche + decalage, {0.11f, 0.11f, 0.11f}, {0.98f, 0.62f, 0.12f},
          ombres);
    Boite(r3d, meshes, kMainDroite + decalage, {0.11f, 0.11f, 0.11f}, {0.12f, 0.75f, 0.35f},
          ombres);

    if (auto *graph = renderer->GetRenderGraph()) {
        graph->Execute(cmd);
    }
}

bool RendUnOeil(Rendu &r, const NkXrView &oeil, const NkVec3f &decalage, uint8 *pixels) {
    if (!r.base->BeginFrame()) return false;
    // Sans ombres : le moteur n'en dessine que dans le premier oeil rendu, ce qui rendrait les
    // deux yeux differents sans rapport avec la locomotion.
    DessineLaScene(r.scene, r.base->GetCmd(), oeil, decalage, false);
    r.base->Present();
    r.base->EndFrame();
    return pixels == nullptr || r.cible->ReadbackPixels(pixels);
}

bool CreeLesChaines(NkXrSession &session, uint32 largeur, uint32 hauteur,
                    NkXrSwapchain *chaines[2]) {
    for (int oeil = 0; oeil < 2; ++oeil) {
        NkXrSwapchainDesc sd;
        sd.width = largeur;
        sd.height = hauteur;
        sd.imageCount = 1;
        sd.eye = static_cast<NkXrEye>(oeil);
        sd.name = oeil == 0 ? "gauche" : "droit";
        chaines[oeil] = session.CreateSwapchain(sd);
        if (chaines[oeil] == nullptr) return false;
    }
    return true;
}

void FermeLaSession(NkXrSession &session, NkXrSwapchain *chaines[2]) {
    session.RequestExit();
    NkXrEvent evenement;
    while (session.PollEvent(evenement)) {
    }
    session.End();
    for (int oeil = 0; oeil < 2; ++oeil) {
        if (chaines[oeil] != nullptr) session.DestroySwapchain(chaines[oeil]);
    }
}

// ================================================================================================
// LA CAPTURE : un bandeau de chiffres au-dessus des deux yeux.
// ================================================================================================

struct Lettre {
    char code;
    const char *points;
};

// Une police de 5 x 7 points : chaque caractere, ligne par ligne, de haut en bas.
const Lettre kPolice[] = {
    {'A', "01110100011000111111100011000110001"}, {'B', "11110100011000111110100011000111110"},
    {'C', "01110100011000010000100001000101110"}, {'D', "11110100011000110001100011000111110"},
    {'E', "11111100001000011110100001000011111"}, {'F', "11111100001000011110100001000010000"},
    {'G', "01110100011000010111100011000101111"}, {'H', "10001100011000111111100011000110001"},
    {'I', "01110001000010000100001000010001110"}, {'J', "00111000100001000010100101001001100"},
    {'K', "10001100101010011000101001001010001"}, {'L', "10000100001000010000100001000011111"},
    {'M', "10001110111010110101100011000110001"}, {'N', "10001110011010110011100011000110001"},
    {'O', "01110100011000110001100011000101110"}, {'P', "11110100011000111110100001000010000"},
    {'Q', "01110100011000110001101011001001101"}, {'R', "11110100011000111110101001001010001"},
    {'S', "01111100001000001110000010000111110"}, {'T', "11111001000010000100001000010000100"},
    {'U', "10001100011000110001100011000101110"}, {'V', "10001100011000110001100010101000100"},
    {'W', "10001100011000110101101011101110001"}, {'X', "10001100010101000100010101000110001"},
    {'Y', "10001100010101000100001000010000100"}, {'Z', "11111000010001000100010001000011111"},
    {'0', "01110100011001110101110011000101110"}, {'1', "00100011000010000100001000010001110"},
    {'2', "01110100010000100010001000100011111"}, {'3', "11110000010000101110000010000111110"},
    {'4', "00010001100101010010111110001000010"}, {'5', "11111100001111000001000011000101110"},
    {'6', "00110010001000011110100011000101110"}, {'7', "11111000010001000100010000100001000"},
    {'8', "01110100011000101110100011000101110"}, {'9', "01110100011000101111000010001001100"},
    {':', "00000001000010000000001000010000000"}, {',', "00000000000000000000001000010001000"},
    {'-', "00000000000000011111000000000000000"}, {'.', "00000000000000000000000000011000110"},
    {'/', "00001000010001000100010001000010000"},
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

bool Ecrire(const char *chemin, const Rendu &r, const uint8 *gauche, const uint8 *droit,
            const char *ligne1, const char *ligne2) {
    const uint32 l = r.largeur;
    const uint32 h = r.hauteur;
    NkImage image;
    const math::NkColor fond(20, 20, 28, 255);
    if (!image.Create(2 * l, kBandeau + h, fond, 4)) return false;
    for (uint32 y = 0; y < h; ++y) {
        uint8 *rangee = image.RowPtr(static_cast<int32>(y + kBandeau));
        const uint32 octets = 4 * l;
        std::memcpy(rangee, gauche + y * octets, octets);
        std::memcpy(rangee + octets, droit + y * octets, octets);
        for (uint32 x = 0; x < 2 * l; ++x) rangee[4 * x + 3] = 255;
        std::memset(rangee + octets - 4, 255, 8);   // le trait entre les deux yeux
    }
    Ecrit(image, 12, 8, ligne1, 3);
    Ecrit(image, 12, 36, ligne2, 2);
    return image.SavePNG(chemin);
}

// Joue kImages images : a chacune, on localise les vues, on calcule le pas depuis l'orientation
// de l'oeil gauche, on l'ajoute au decalage de monde. La derniere image est rendue et lue.
int Capturer(Version version, const char *chemin, float tangage) {
    NkXrSession *session = OuvreLaSession(tangage);
    if (session == nullptr) {
        std::fprintf(stderr, "[Appli] aucune session\n");
        return 1;
    }
    const NkXrSystemInfo info = session->GetSystemInfo();
    const uint32 largeur = info.views[0].recommendedWidth;
    const uint32 hauteur = info.views[0].recommendedHeight;
    Rendu rendu;
    NkXrSwapchain *chaines[2] = {nullptr, nullptr};
    if (largeur == 0 || hauteur == 0 || !OuvreLeRendu(rendu, largeur, hauteur) ||
        !CreeLesChaines(*session, largeur, hauteur, chaines)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    std::vector<uint8> pg(size_t(largeur) * hauteur * 4);
    std::vector<uint8> pd(size_t(largeur) * hauteur * 4);
    uint8 *pixels[2] = {pg.data(), pd.data()};

    NkVec3f decalage(0.0f, 0.0f, 0.0f);   // worldOffset : la seule chose que la locomotion ecrit
    bool ecrite = false;
    int jouees = 0;
    for (int t = 0; t < kImages; ++t) {
        const bool derniere = (t == kImages - 1);
        NkXrFrameState etat;
        if (!session->WaitFrame(etat) || !session->BeginFrame()) break;
        const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
        NkXrView vues[NK_XR_EYE_COUNT];
        bool dessinee = etat.shouldRender &&
                        session->LocateViews(sol, etat.predictedDisplayTime, vues);
        NkXrLayerProjection couche;
        couche.space = NkXrSpaceType::NK_XR_SPACE_STAGE;
        if (dessinee) {
            // Le manche est pousse a fond vers l'avant. Le pas vient du regard de l'oeil gauche.
            decalage = decalage + PasDeLocomotion(version, vues[0].orientation, 0.0f, 1.0f,
                                                  kPasSimule);
            ++jouees;
        }
        for (int oeil = 0; dessinee && derniere && oeil < 2; ++oeil) {
            uint32 index = 0;
            dessinee = chaines[oeil]->AcquireImage(index) &&
                       RendUnOeil(rendu, vues[oeil], decalage, pixels[oeil]);
            chaines[oeil]->ReleaseImage();
            couche.views[oeil].pose.position = vues[oeil].position + decalage;
            couche.views[oeil].pose.orientation = vues[oeil].orientation;
            couche.views[oeil].fov = vues[oeil].fov;
            couche.views[oeil].swapchain = chaines[oeil];
            couche.views[oeil].imageIndex = chaines[oeil]->GetLastReleasedIndex();
        }
        NkXrFrameEndInfo fin;
        fin.displayTime = etat.predictedDisplayTime;
        fin.projection = (dessinee && derniere) ? &couche : nullptr;
        session->EndFrame(fin);
        if (derniere && dessinee) {
            const NkVec3f centre = (vues[0].position + vues[1].position) * 0.5f + decalage;
            char ligne1[160];
            char ligne2[160];
            std::snprintf(ligne1, sizeof(ligne1), "%s", version == Version::NATURELLE
                              ? "VERSION NATURELLE : AVANT ET DROITE DU REGARD TELS QUELS"
                              : "VERSION JUSTE : REGARD APLATI, RENORMALISE, GARDE-FOU");
            std::snprintf(ligne2, sizeof(ligne2),
                          "TANGAGE %.0f, %d IMAGES : OEIL A HAUTEUR %.2f M, SOL A 0, DECALAGE "
                          "X %.2f Y %.2f Z %.2f M",
                          double(tangage), jouees, double(centre.y), double(decalage.x),
                          double(decalage.y), double(decalage.z));
            ecrite = Ecrire(chemin, rendu, pixels[0], pixels[1], ligne1, ligne2);
            std::printf("version %s, tangage %.0f, %d images, decalage x %.3f y %.3f z %.3f m, "
                        "hauteur de l'oeil %.3f m\n", NomDeLaVersion(version), double(tangage),
                        jouees, double(decalage.x), double(decalage.y), double(decalage.z),
                        double(centre.y));
        }
    }
    std::fprintf(stderr, "[Appli] capture %s : %s\n", chemin, ecrite ? "ecrite" : "ECHEC");
    FermeLaSession(*session, chaines);
    FermeLeRendu(rendu);
    NkXrSession::Destroy(session);
    return ecrite ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // des fins de ligne LF, meme redirige dans un fichier

    if (argc >= 2 && std::strcmp(argv[1], "tableau") == 0) return Tableau();
    if (argc >= 4 && std::strcmp(argv[1], "capturer") == 0) {
        Version version = Version::JUSTE;
        if (std::strcmp(argv[2], "naturelle") == 0) {
            version = Version::NATURELLE;
        } else if (std::strcmp(argv[2], "juste") != 0) {
            std::fprintf(stderr, "version : naturelle ou juste\n");
            return 2;
        }
        float tangage = -60.0f;
        for (int i = 4; i + 1 < argc; ++i) {
            if (std::strcmp(argv[i], "--tangage") == 0) tangage = float(std::atof(argv[i + 1]));
        }
        return Capturer(version, argv[3], tangage);
    }
    std::fprintf(stderr, "usage : voir l'en-tete de locomotion.cpp\n");
    return 2;
}
