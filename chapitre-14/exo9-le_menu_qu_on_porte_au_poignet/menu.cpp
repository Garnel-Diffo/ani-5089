// menu.cpp - un menu porte au poignet gauche, qui apparait quand la paume se tourne vers le visage.
//
// Le geste est celui d'une montre : on tourne le poignet pour voir, on le baisse pour ranger.
//   1. Le menu est COMPOSE sur la pose de paume de la main gauche : menu = paume * decalage. Il n'a
//      pas de position propre, il suit la main.
//   2. Il n'apparait que si le produit scalaire entre la normale de la paume et la direction vers
//      le visage (l'oppose du regard) depasse un seuil. Deux seuils, pour ne pas clignoter : on
//      ouvre a 0,75 (41 degres), on ne ferme qu'en dessous de 0,60 (53 degres).
//   3. On pointe les boutons avec la pose de VISEE de la main droite (AIM_POSE), pas avec sa pose
//      de paume (GRIP_POSE). Le rayon est dessine ; les boutons sont grands ; une impulsion
//      haptique part quand le rayon entre sur un bouton.
//
// Les poses viennent du simulateur du module NKXR par des actions de pose (LocateActionPose). Le
// simulateur accroche les deux mains a la tete et ne les oriente pas : le poignet tourne et
// l'avant-bras leve sont donc SIMULES ici par une composition de poses (suivi * mouvement), et
// le texte des captures le dit. Son ApplyHaptic ne fait rien vibrer (il rend vrai sans rien faire).
//
// La scene est rendue par NKRenderer en DirectX 11, sans fenetre, pour l'oeil gauche, a 21 pixels
// par degre comme un Quest 2.
//
// Usage :
//   menu tableau
//       sans fenetre : produit scalaire pour plusieurs angles de poignet, et les points touches par
//       un rayon parti de la pose de visee et de la pose de paume, pour le meme geste.
//   menu capturer ouvert|range image.png
//       capture l'oeil gauche, poignet tourne vers le visage (0 degre) ou baisse (80 degres).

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

const double kPi = 3.14159265358979323846;
const double kPixelsParDegre = 21.0;   // Quest 2

// ================================================================================================
// LES REGLAGES DU MENU
// ================================================================================================

const double kSeuilOuvre = 0.75;   // cos(41 degres) : on ouvre au dessus
const double kSeuilFerme = 0.60;   // cos(53 degres) : on ne ferme qu'en dessous (hysteresis)
const float kDecalageMenu = 0.06f; // metres : le menu flotte 6 cm au dessus de la paume

// Le menu : trois boutons empiles, grands. Dimensions en metres, dans le repere du menu.
const char *kEtiquettes[3] = {"REPRENDRE", "RECOMMENCER", "QUITTER"};
const float kBoutonL = 0.14f;
const float kBoutonH = 0.032f;
const float kEspace = 0.008f;
const float kPlancheL = 0.16f;
const float kPlancheH = 3.0f * kBoutonH + 4.0f * kEspace;
const float kMargeDeVisee = 0.006f;   // tolerance autour d'un bouton : un rayon qui frole compte

// Une cible doit etre trois a quatre fois plus grande, en angle, que sur un ecran (exercice 4) :
// 0,5 degre sur un ecran, donc au moins 1,5 degre ici.
const double kAngleEcranDeg = 0.5;
const double kFacteurDeCible = 3.0;

// ================================================================================================
// LA POLICE : 5 colonnes sur 7 rangees, une lettre = 7 cellules de haut.
// ================================================================================================

struct Glyphe {
    char code;
    const char *points;   // 35 caracteres, rangee par rangee, de haut en bas
};

const Glyphe kPolice[] = {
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
    {'/', "00001000010001000100010001000010000"}, {'\'', "00100001000100000000000000000000000"},
    {'(', "00110010001000010000100001000100110"}, {')', "01100000100000100000100000100001100"},
};

const char *PointsDe(char c) {
    const char majuscule = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    for (const Glyphe &g : kPolice) {
        if (g.code == majuscule) return g.points;
    }
    return nullptr;   // l'espace, et tout ce que la police ne connait pas : rien a dessiner
}

// ================================================================================================
// LES POSES : composition, produit scalaire, rayon.
// ================================================================================================

double Produit(const NkVec3f &a, const NkVec3f &b) {
    return static_cast<double>(a.x) * b.x + static_cast<double>(a.y) * b.y +
           static_cast<double>(a.z) * b.z;
}

NkVec3f Normalise(const NkVec3f &v) {
    const float l = v.Len();
    return l > 1e-6f ? v * (1.0f / l) : NkVec3f(0.0f, 0.0f, -1.0f);
}

// Le mouvement de la main : un decalage puis une rotation du poignet autour de l'axe x de la main.
NkXrPose Mouvement(const NkVec3f &decalage, double poignetDegres) {
    NkXrPose m;
    m.position = decalage;
    const NkMat4f r = NkMat4f::RotationX(NkAngle::FromDeg(static_cast<float>(poignetDegres)));
    m.orientation = NkQuatf(r).Normalized();
    return m;
}

// L'orientation d'une visee : lacet puis tangage, pour que l'avant (-z) vaille `avant`.
void LacetTangage(const NkVec3f &avant, float &lacetDeg, float &tangageDeg) {
    const double x = static_cast<double>(avant.x);
    const double z = static_cast<double>(avant.z);
    lacetDeg = static_cast<float>(std::atan2(-x, -z) * 180.0 / kPi);
    tangageDeg = static_cast<float>(std::asin(std::max(-1.0, std::min(1.0, double(avant.y)))) *
                                    180.0 / kPi);
}

NkQuatf OrientationVers(const NkVec3f &avant) {
    float lacet = 0.0f;
    float tangage = 0.0f;
    LacetTangage(avant, lacet, tangage);
    const NkMat4f m = NkMat4f::RotationY(NkAngle::FromDeg(lacet)) *
                      NkMat4f::RotationX(NkAngle::FromDeg(tangage));
    return NkQuatf(m).Normalized();
}

// Le produit scalaire du menu : la normale de la paume (axe +z de la pose, qui revient vers le
// visage quand la main a l'orientation de la tete) contre la direction vers le visage, c'est a dire
// l'oppose du regard. 1 : paume face au visage. 0 : paume de profil. -1 : dos de la main.
double ProduitPaumeVisage(const NkXrPose &paume, const NkQuatf &tete) {
    const NkVec3f normale = paume.orientation * NkVec3f(0.0f, 0.0f, 1.0f);
    const NkVec3f versLeVisage = NkXrForward(tete) * -1.0f;
    return Produit(normale, versLeVisage);
}

// L'hysteresis : ouvert, le menu ne se ferme qu'en dessous du seuil bas.
bool MenuVisible(bool etaitVisible, double produit) {
    return etaitVisible ? produit >= kSeuilFerme : produit >= kSeuilOuvre;
}

// Le centre d'un bouton dans le repere du menu (z = 0 : le plan de la face des boutons).
NkVec3f CentreDuBouton(int i) {
    return NkVec3f(0.0f, (1 - i) * (kBoutonH + kEspace), 0.0f);
}

struct Touche {
    bool plan = false;     // le rayon coupe le plan du menu, devant lui
    NkVec3f point;         // le point touche, dans le repere du menu
    int bouton = -1;       // le bouton touche (marge comprise), ou -1
};

// Un rayon (origine, direction) contre le plan du menu et ses trois boutons.
Touche Vise(const NkXrPose &menu, const NkVec3f &origine, const NkVec3f &direction) {
    Touche t;
    const NkVec3f normale = menu.orientation * NkVec3f(0.0f, 0.0f, 1.0f);
    const double d = Produit(direction, normale);
    if (std::fabs(d) < 1e-4) return t;
    const double s = Produit(menu.position - origine, normale) / d;
    if (s <= 0.0) return t;
    t.plan = true;
    t.point = menu.Inverted().Transform(origine + direction * static_cast<float>(s));
    for (int i = 0; i < 3; ++i) {
        const NkVec3f c = CentreDuBouton(i);
        if (std::fabs(t.point.x - c.x) <= kBoutonL / 2.0f + kMargeDeVisee &&
            std::fabs(t.point.y - c.y) <= kBoutonH / 2.0f + kMargeDeVisee) {
            t.bouton = i;
        }
    }
    return t;
}

// ================================================================================================
// LA SESSION : les poses de la tete et des deux mains, par des actions.
// ================================================================================================

struct Mains {
    NkXrActionHandle paumeGauche = NK_XR_ACTION_INVALID;   // GRIP_POSE_LEFT : la paume
    NkXrActionHandle visee = NK_XR_ACTION_INVALID;         // AIM_POSE : la visee, main droite
    NkXrActionHandle paumeDroite = NK_XR_ACTION_INVALID;   // GRIP_POSE : pour comparer seulement
    NkXrActionHandle vibre = NK_XR_ACTION_INVALID;         // HAPTIC : la manette droite
};

NkXrSession *OuvreLaSession(Mains &mains) {
    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    desc.window = nullptr;
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;   // la meme tete a chaque execution : captures comparables
    desc.simulator.yawDegrees = 0.0f;
    desc.simulator.pitchDegrees = 0.0f;
    desc.simulator.position = math::NkVec3f(0.0f, 1.5f, 0.0f);
    NkXrSession *session = NkXrSession::Create(desc);
    if (session == nullptr) return nullptr;

    NkXrActionSet jeu;
    NkXrActionDesc a;
    a.type = NkXrActionType::NK_XR_ACTION_POSE;
    a.name = "paume gauche";
    a.usage = NkXrActionUsage::NK_XR_USAGE_GRIP_POSE_LEFT;
    mains.paumeGauche = jeu.CreateAction(a);
    a.name = "visee droite";
    a.usage = NkXrActionUsage::NK_XR_USAGE_AIM_POSE;
    mains.visee = jeu.CreateAction(a);
    a.name = "paume droite";
    a.usage = NkXrActionUsage::NK_XR_USAGE_GRIP_POSE;
    mains.paumeDroite = jeu.CreateAction(a);
    a.type = NkXrActionType::NK_XR_ACTION_HAPTIC;
    a.name = "vibration droite";
    a.usage = NkXrActionUsage::NK_XR_USAGE_HAPTIC;
    mains.vibre = jeu.CreateAction(a);
    if (!session->AttachActionSet(jeu)) {
        NkXrSession::Destroy(session);
        return nullptr;
    }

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

void FermeLaSession(NkXrSession *session) {
    session->RequestExit();
    NkXrEvent evenement;
    while (session->PollEvent(evenement)) {
    }
    session->End();
    NkXrSession::Destroy(session);
}

// Ce que le suivi donne a un instant : la tete (des deux yeux) et les poses d'action des mains.
struct Suivi {
    NkXrView vues[NK_XR_EYE_COUNT];
    NkXrPose paumeGauche;
    NkXrPose visee;
    NkXrPose paumeDroite;
};

// Joue quelques images (le simulateur a besoin d'un echantillon) puis lit les poses.
bool LitLeSuivi(NkXrSession &session, const Mains &mains, Suivi &suivi) {
    const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
    for (int t = 0; t < 4; ++t) {
        NkXrFrameState etat;
        if (!session.WaitFrame(etat) || !session.BeginFrame()) return false;
        session.SyncActions();
        const NkXrTime quand = etat.predictedDisplayTime;
        const bool vu = etat.shouldRender && session.LocateViews(sol, quand, suivi.vues);
        bool mainsVues = vu;
        mainsVues = mainsVues && session.LocateActionPose(mains.paumeGauche, sol, quand,
                                                          suivi.paumeGauche);
        mainsVues = mainsVues && session.LocateActionPose(mains.visee, sol, quand, suivi.visee);
        mainsVues = mainsVues && session.LocateActionPose(mains.paumeDroite, sol, quand,
                                                          suivi.paumeDroite);
        NkXrFrameEndInfo fin;
        fin.displayTime = etat.predictedDisplayTime;
        fin.projection = nullptr;
        session.EndFrame(fin);
        if (mainsVues) return true;
    }
    return false;
}

// Les mouvements simules : l'avant-bras gauche leve devant le visage avec le poignet tourne de
// `poignet` degres, la main droite avancee pour viser. Un mouvement s'applique AU suivi :
// pose finale = pose du suivi * mouvement.
// Gauche : de (-0,18 ; -0,30 ; -0,25) a (-0,10 ; -0,10 ; -0,55) par rapport a la tete, bras tendu.
const NkVec3f kLeveeGauche(0.08f, 0.20f, -0.30f);
const NkVec3f kLeveeDroite(-0.09f, 0.12f, 0.12f);   // la main droite vient devant le menu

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
    od.name = "OeilGauche";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;

    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, largeur, hauteur);
    cfg.Disable(NK_SS_RENDER2D);
    cfg.Disable(NK_SS_TEXT);
    cfg.Disable(NK_SS_OVERLAY);
    cfg.Enable(NK_SS_OFFSCREEN);
    cfg.postProcess.ssao = false;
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

// Une boite : transform = matrice de pose * echelle. Le volume englobant est large expres.
void BoiteMat(NkRender3D *r3d, NkMeshSystem *meshes, const NkMat4f &pose, const NkVec3f &centre,
              const NkVec3f &taille, const NkVec3f &teinte, const NkVec3f &monde) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = pose * NkMat4f::Translate(centre) * NkMat4f::Scale(taille);
    dc.aabb = {{monde.x - 1.f, monde.y - 1.f, monde.z - 1.f},
               {monde.x + 1.f, monde.y + 1.f, monde.z + 1.f}};
    dc.castShadow = false;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 1.f;
    r3d->Submit(dc);
}

// Le texte d'un bouton : UN maillage, centre a l'origine, cellule en metres.
struct Etiquette {
    NkMeshHandle maillage;
    float largeur = 0.0f;
};

bool CreeLEtiquette(NkMeshSystem *meshes, const char *texte, float cellule, Etiquette &e) {
    std::vector<NkVertex3D> sommets;
    std::vector<uint32> indices;
    const int n = static_cast<int>(std::strlen(texte));
    const float demiL = (static_cast<float>(n) * 6.0f - 1.0f) / 2.0f;
    e.largeur = (static_cast<float>(n) * 6.0f - 1.0f) * cellule;
    float xmin = 1e9f, ymin = 1e9f, xmax = -1e9f, ymax = -1e9f;
    for (int k = 0; k < n; ++k) {
        const char *points = PointsDe(texte[k]);
        if (points == nullptr) continue;
        for (int cel = 0; cel < 35; ++cel) {
            if (points[cel] != '1') continue;
            const float x0 = (static_cast<float>(k * 6 + cel % 5) - demiL) * cellule;
            const float y1 = (3.5f - static_cast<float>(cel / 5)) * cellule;
            const float xs[4] = {x0, x0 + cellule, x0 + cellule, x0};
            const float ys[4] = {y1 - cellule, y1 - cellule, y1, y1};
            const uint32 base = static_cast<uint32>(sommets.size());
            for (int i = 0; i < 4; ++i) {
                NkVertex3D s;
                s.pos = NkVec3f(xs[i], ys[i], 0.0f);
                s.normal = NkVec3f(0.f, 0.f, 1.f);
                s.tangent = NkVec3f(1.f, 0.f, 0.f);
                s.uv = NkVec2f(0.f, 0.f);
                s.uv2 = NkVec2f(0.f, 0.f);
                s.color = 0xFFFFFFFFu;
                sommets.push_back(s);
                xmin = std::min(xmin, xs[i]);
                xmax = std::max(xmax, xs[i]);
                ymin = std::min(ymin, ys[i]);
                ymax = std::max(ymax, ys[i]);
            }
            const uint32 modele[12] = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
            for (uint32 m : modele) indices.push_back(base + m);
        }
    }
    NkMeshDesc md = NkMeshDesc::Simple(renderer::NkVertexLayout::Default3D(), sommets.data(),
                                       static_cast<uint32>(sommets.size()), indices.data(),
                                       static_cast<uint32>(indices.size()));
    md.bounds = {{xmin, ymin, 0.0f}, {xmax, ymax, 0.0f}};
    md.debugName = NkString(texte);
    e.maillage = meshes->Create(md);
    return e.maillage.IsValid();
}

// Ce que la scene doit montrer.
struct Etat {
    bool visible = false;      // le menu est-il ouvert
    NkXrPose paume;            // pose de la paume gauche, mouvement compris
    NkXrPose menu;             // pose du menu : paume * decalage
    NkXrPose visee;            // pose de visee de la main droite, mouvement compris
    NkVec3f direction;         // direction du rayon
    Touche touche;             // ce que le rayon touche
};

void DessineLaScene(NkRenderer *renderer, NkICommandBuffer *cmd, const NkXrView &oeil,
                    const Etat &e, const Etiquette etiquettes[3]) {
    NkRender3D *r3d = renderer->GetRender3D();
    NkMeshSystem *meshes = renderer->GetMeshSystem();
    renderer->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = renderer->GetMaterialCollection()) {
        mc->Upload();
    }

    NkCamera3DData cd;
    cd.position = oeil.position;
    cd.target = oeil.position + NkXrForward(oeil.orientation);
    cd.up = NkXrUp(oeil.orientation);
    cd.fovY = (oeil.fov.angleUp - oeil.fov.angleDown) * 180.f / math::NK_PI_F;
    cd.aspect = (std::tan(oeil.fov.angleRight) - std::tan(oeil.fov.angleLeft)) /
                (std::tan(oeil.fov.angleUp) - std::tan(oeil.fov.angleDown));
    cd.nearPlane = 0.03f;
    cd.farPlane = 100.f;

    NkSceneContext sctx;
    sctx.camera = NkCamera3D(cd);
    sctx.time = 0.f;
    r3d->SetIBLStrength(0.30f);
    NkLightDesc lumiere;
    lumiere.type = NkLightType::NK_DIRECTIONAL;
    lumiere.direction = {0.0f, -0.25f, -1.f};
    lumiere.color = {1.f, 1.f, 1.f};
    lumiere.intensity = 2.2f;
    lumiere.castShadow = false;
    sctx.lights.PushBack(lumiere);

    r3d->BeginScene(sctx);
    const NkMat4f monde = NkMat4f::Identity();
    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({14.f, 1.f, 14.f});
    sol.aabb = {{-7.f, 0.f, -7.f}, {7.f, 0.f, 7.f}};
    sol.castShadow = false;
    sol.tint = {0.30f, 0.29f, 0.27f};
    sol.metallic = 0.f;
    sol.roughness = 1.f;
    r3d->Submit(sol);
    BoiteMat(r3d, meshes, monde, {0.f, 1.5f, -1.4f}, {9.f, 3.f, 0.2f}, {0.40f, 0.39f, 0.36f},
             {0.f, 1.5f, -1.4f});

    // La main gauche : une paume plate, normale +z. Elle est TOUJOURS dessinee, menu ou non.
    const NkMat4f paume = e.paume.ToMat4();
    BoiteMat(r3d, meshes, paume, {0.f, 0.f, -0.012f}, {0.09f, 0.10f, 0.02f}, {0.98f, 0.62f, 0.12f},
             e.paume.position);
    // La main droite : un bloc allonge DERRIERE l'origine du rayon, le long de l'axe de visee.
    BoiteMat(r3d, meshes, e.visee.ToMat4(), {0.f, 0.f, 0.045f}, {0.025f, 0.025f, 0.09f},
             {0.12f, 0.75f, 0.35f}, e.visee.position);

    if (e.visible) {
        const NkMat4f menu = e.menu.ToMat4();
        const NkVec3f p = e.menu.position;
        BoiteMat(r3d, meshes, menu, {0.f, 0.f, -0.006f}, {kPlancheL, kPlancheH, 0.006f},
                 {0.04f, 0.05f, 0.09f}, p);
        for (int i = 0; i < 3; ++i) {
            const bool survole = (e.touche.bouton == i);
            const NkVec3f teinte = survole ? NkVec3f(0.95f, 0.62f, 0.08f)
                                           : NkVec3f(0.01f, 0.05f, 0.14f);
            const NkVec3f c = CentreDuBouton(i);
            BoiteMat(r3d, meshes, menu, {c.x, c.y, -0.002f}, {kBoutonL, kBoutonH, 0.004f}, teinte,
                     p);
            NkDrawCall3D texte;
            texte.mesh = etiquettes[i].maillage;
            texte.transform = menu * NkMat4f::Translate(NkVec3f(c.x, c.y, 0.0005f));
            texte.aabb = {{p.x - 1.f, p.y - 1.f, p.z - 1.f}, {p.x + 1.f, p.y + 1.f, p.z + 1.f}};
            texte.castShadow = false;
            texte.tint = survole ? NkVec3f(0.05f, 0.05f, 0.05f) : NkVec3f(1.f, 1.f, 1.f);
            texte.metallic = 0.f;
            texte.roughness = 1.f;
            r3d->Submit(texte);
        }

        // Le rayon : de la pose de visee jusqu'au point touche (ou 0,6 m si rien n'est touche).
        // Un rayon invisible rendrait le menu inutilisable : personne ne saurait ou il pointe.
        const NkVec3f o = e.visee.position;
        float longueur = 0.6f;
        if (e.touche.plan) {
            longueur = (e.menu.Transform(e.touche.point) - o).Len();
        }
        float lacet = 0.f, tangage = 0.f;
        LacetTangage(e.direction, lacet, tangage);
        const NkMat4f rayon = NkMat4f::Translate(o) * NkMat4f::RotationY(NkAngle::FromDeg(lacet)) *
                              NkMat4f::RotationX(NkAngle::FromDeg(tangage));
        BoiteMat(r3d, meshes, rayon, {0.f, 0.f, -longueur / 2.0f}, {0.004f, 0.004f, longueur},
                 {0.15f, 0.95f, 1.0f}, o);
        if (e.touche.plan) {   // le point touche : un petit carre sur le menu
            BoiteMat(r3d, meshes, menu, {e.touche.point.x, e.touche.point.y, 0.001f},
                     {0.012f, 0.012f, 0.004f}, {1.0f, 0.15f, 0.15f}, p);
        }
    }

    if (auto *graph = renderer->GetRenderGraph()) {
        graph->Execute(cmd);
    }
}

bool RendUnOeil(Rendu &r, const NkXrView &oeil, const Etat &e, const Etiquette etiquettes[3],
                uint8 *pixels) {
    if (!r.base->BeginFrame()) return false;
    DessineLaScene(r.scene, r.base->GetCmd(), oeil, e, etiquettes);
    r.base->Present();
    r.base->EndFrame();
    return pixels == nullptr || r.cible->ReadbackPixels(pixels);
}

// ================================================================================================
// L'ETAT : du suivi et du poignet a ce que la scene montre.
// ================================================================================================

// Calcule tout ce qu'il faut a partir du suivi, du poignet simule et du bouton vise.
// `depuisLaPaume` : la FAUTE, le rayon part de la pose de paume au lieu de la pose de visee.
Etat Calcule(const Suivi &s, double poignet, int cible, bool etaitVisible, bool depuisLaPaume) {
    Etat e;
    e.paume = s.paumeGauche * Mouvement(kLeveeGauche, poignet);
    // Le menu est COMPOSE sur la paume : sa pose n'est pas ecrite, elle suit la main.
    NkXrPose decalage;
    decalage.position = NkVec3f(0.0f, 0.0f, kDecalageMenu);
    e.menu = e.paume * decalage;

    const NkQuatf tete = s.vues[0].orientation;
    e.visible = MenuVisible(etaitVisible, ProduitPaumeVisage(e.paume, tete));

    // La main droite : visee du suivi, avancee devant le menu, tournee vers le bouton vise.
    NkXrPose main = (depuisLaPaume ? s.paumeDroite : s.visee);
    NkXrPose levee;
    levee.position = kLeveeDroite;
    e.visee = main * levee;
    const NkVec3f but = e.menu.Transform(CentreDuBouton(cible));
    e.direction = Normalise(but - e.visee.position);
    e.visee.orientation = OrientationVers(e.direction);
    e.touche = Vise(e.menu, e.visee.position, e.direction);
    if (!e.visible) e.touche = Touche();   // menu range : rien a viser, rien n'est survole
    return e;
}

// ================================================================================================
// LA CAPTURE : un bandeau de chiffres au dessus de l'oeil gauche.
// ================================================================================================

const uint32 kBandeau = 96;

void Ecrit(NkImage &image, int x, int y, const std::string &texte, int taille) {
    for (const char c : texte) {
        const char *points = PointsDe(c);
        if (points != nullptr) {
            for (int p = 0; p < 35; ++p) {
                if (points[p] != '1') continue;
                for (int dy = 0; dy < taille; ++dy) {
                    const int ligne = y + (p / 5) * taille + dy;
                    if (ligne < 0 || ligne >= image.Height()) continue;
                    uint8 *rangee = image.RowPtr(ligne);
                    for (int dx = 0; dx < taille; ++dx) {
                        const int colonne = x + (p % 5) * taille + dx;
                        if (colonne < 0 || colonne >= image.Width()) continue;
                        std::memset(rangee + 4 * colonne, 255, 4);
                    }
                }
            }
        }
        x += 6 * taille;
    }
}

bool Ecrire(const char *chemin, const Rendu &r, const uint8 *oeil, const std::string &l1,
            const std::string &l2, const std::string &l3) {
    const uint32 l = r.largeur;
    const uint32 h = r.hauteur;
    NkImage image;
    const math::NkColor fond(20, 20, 28, 255);
    if (!image.Create(l, kBandeau + h, fond, 4)) return false;
    for (uint32 y = 0; y < h; ++y) {
        uint8 *rangee = image.RowPtr(static_cast<int32>(y + kBandeau));
        std::memcpy(rangee, oeil + static_cast<size_t>(y) * 4 * l, static_cast<size_t>(4) * l);
        for (uint32 x = 0; x < l; ++x) rangee[4 * x + 3] = 255;
    }
    Ecrit(image, 12, 8, l1, 3);
    Ecrit(image, 12, 38, l2, 3);
    Ecrit(image, 12, 68, l3, 2);
    return image.SavePNG(chemin);
}

const int kCible = 1;   // le geste simule vise le bouton du milieu : RECOMMENCER

int Capturer(bool ouvert, const char *chemin) {
    Mains mains;
    NkXrSession *session = OuvreLaSession(mains);
    Suivi suivi;
    if (session == nullptr || !LitLeSuivi(*session, mains, suivi)) {
        std::fprintf(stderr, "[Appli] aucune session ou aucune pose\n");
        return 1;
    }
    const NkXrView &gauche = suivi.vues[0];
    const double largeurTan = std::tan(gauche.fov.angleRight) - std::tan(gauche.fov.angleLeft);
    const double hauteurTan = std::tan(gauche.fov.angleUp) - std::tan(gauche.fov.angleDown);
    const double pixelsParTangente = kPixelsParDegre * 180.0 / kPi;
    const uint32 largeur = static_cast<uint32>(std::lround(pixelsParTangente * largeurTan));
    const uint32 hauteur = static_cast<uint32>(std::lround(pixelsParTangente * hauteurTan));

    Rendu rendu;
    if (!OuvreLeRendu(rendu, largeur, hauteur)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    Etiquette etiquettes[3];
    for (int i = 0; i < 3; ++i) {
        if (!CreeLEtiquette(rendu.scene->GetMeshSystem(), kEtiquettes[i], 0.0018f, etiquettes[i])) {
            std::fprintf(stderr, "[Appli] le moteur refuse le maillage d'une etiquette\n");
            return 1;
        }
    }

    const double poignet = ouvert ? 0.0 : 80.0;   // 0 : paume au visage ; 80 : poignet baisse
    const double produit = ProduitPaumeVisage(suivi.paumeGauche * Mouvement(kLeveeGauche, poignet),
                                              gauche.orientation);
    Etat e = Calcule(suivi, poignet, kCible, false, false);
    // Le survol fait vibrer la manette droite : une impulsion a l'entree du rayon sur un bouton.
    bool haptique = false;
    bool retourHaptique = false;
    if (e.visible && e.touche.bouton >= 0) {
        haptique = true;
        retourHaptique = session->ApplyHaptic(mains.vibre, 0.4f, 0.05f);
    }

    std::vector<uint8> pixels(static_cast<size_t>(largeur) * hauteur * 4);
    const bool rendue = RendUnOeil(rendu, gauche, e, etiquettes, pixels.data());
    bool ecrite = false;
    if (rendue) {
        const double distance = (e.menu.position - gauche.position).Len();
        const double angleBouton = 2.0 * std::atan(kBoutonH / 2.0 / distance) * 180.0 / kPi;
        char a[220];
        char b[220];
        char c[220];
        std::snprintf(a, sizeof(a), "%s : PRODUIT SCALAIRE %.2f, SEUIL %.2f : MENU %s",
                      ouvert ? "POIGNET TOURNE VERS LE VISAGE" : "POIGNET BAISSE", produit,
                      kSeuilOuvre, e.visible ? "VISIBLE" : "RANGE");
        if (e.visible) {
            std::snprintf(b, sizeof(b), "RAYON DE LA POSE DE VISEE, SURVOL : %s, HAPTIQUE %s",
                          e.touche.bouton >= 0 ? kEtiquettes[e.touche.bouton] : "AUCUN",
                          haptique ? "APPELE" : "NON");
            std::snprintf(c, sizeof(c),
                          "BOUTON DE %.1f DEG DE HAUT A %.0f CM (ECRAN : %.1f DEG, FACTEUR %.1f) - "
                          "LE SIMULATEUR NE FAIT PAS VIBRER",
                          angleBouton, distance * 100.0, kAngleEcranDeg,
                          angleBouton / kAngleEcranDeg);
        } else {
            std::snprintf(b, sizeof(b), "MENU RANGE : PLUS DE BOUTONS, PLUS DE RAYON");
            std::snprintf(c, sizeof(c),
                          "POIGNET ET AVANT-BRAS SIMULES PAR COMPOSITION DE POSES SUR LE SUIVI");
        }
        ecrite = Ecrire(chemin, rendu, pixels.data(), a, b, c);
        std::printf("%s : produit scalaire %.3f (seuil %.2f), menu %s, bouton survole %s, "
                    "haptique %s (retour %s)\n",
                    ouvert ? "ouvert" : "range", produit, kSeuilOuvre,
                    e.visible ? "visible" : "range",
                    e.touche.bouton >= 0 ? kEtiquettes[e.touche.bouton] : "aucun",
                    haptique ? "appele" : "non appele", retourHaptique ? "vrai" : "faux");
    }
    std::fprintf(stderr, "[Appli] capture %s : %s\n", chemin, ecrite ? "ecrite" : "ECHEC");
    FermeLeRendu(rendu);
    FermeLaSession(session);
    return ecrite ? 0 : 1;
}

// ================================================================================================
// TABLEAU : sans moteur de rendu, les chiffres du menu et de la visee.
// ================================================================================================

int Tableau() {
    Mains mains;
    NkXrSession *session = OuvreLaSession(mains);
    Suivi suivi;
    if (session == nullptr || !LitLeSuivi(*session, mains, suivi)) {
        std::fprintf(stderr, "[Appli] aucune session ou aucune pose\n");
        return 1;
    }
    const NkQuatf tete = suivi.vues[0].orientation;
    std::printf("seuil d'ouverture %.2f (%.0f deg), de fermeture %.2f (%.0f deg)\n", kSeuilOuvre,
                std::acos(kSeuilOuvre) * 180.0 / kPi, kSeuilFerme,
                std::acos(kSeuilFerme) * 180.0 / kPi);
    std::printf("poses du suivi (m) : paume gauche %.2f %.2f %.2f, visee %.2f %.2f %.2f, "
                "paume droite %.2f %.2f %.2f\n",
                double(suivi.paumeGauche.position.x), double(suivi.paumeGauche.position.y),
                double(suivi.paumeGauche.position.z), double(suivi.visee.position.x),
                double(suivi.visee.position.y), double(suivi.visee.position.z),
                double(suivi.paumeDroite.position.x), double(suivi.paumeDroite.position.y),
                double(suivi.paumeDroite.position.z));

    // 1. Le produit scalaire en fonction du poignet, avec et sans l'hysteresis.
    std::printf("poignet (deg)  produit  ouverture-seule  avec-hysteresis\n");
    const double angles[] = {0.0,  20.0, 35.0, 41.0, 45.0,  50.0,
                             53.0, 60.0, 80.0, 90.0, 120.0, 180.0};
    bool visible = false;
    for (double a : angles) {
        const NkXrPose paume = suivi.paumeGauche * Mouvement(kLeveeGauche, a);
        const double p = ProduitPaumeVisage(paume, tete);
        visible = MenuVisible(visible, p);
        std::printf("%13.0f  %7.3f  %-15s  %s\n", a, p, p >= kSeuilOuvre ? "VISIBLE" : "RANGE",
                    visible ? "VISIBLE" : "RANGE");
    }
    // Au retour, poignet baisse puis releve : le menu ne s'ouvre qu'au dessus de 0,75.
    visible = false;
    const double retour[] = {90.0, 60.0, 53.0, 50.0, 45.0, 41.0, 35.0, 20.0, 0.0};
    for (double a : retour) {
        const double p = ProduitPaumeVisage(suivi.paumeGauche * Mouvement(kLeveeGauche, a), tete);
        visible = MenuVisible(visible, p);
        std::printf("retour   %6.0f  %7.3f  menu ferme au depart : %s\n", a, p,
                    visible ? "VISIBLE" : "RANGE");
    }

    // 2. La visee : meme geste (meme direction), rayon parti de la pose de visee ou de la paume.
    const NkXrPose paume = suivi.paumeGauche * Mouvement(kLeveeGauche, 0.0);
    NkXrPose decalage;
    decalage.position = NkVec3f(0.0f, 0.0f, kDecalageMenu);
    const NkXrPose menu = paume * decalage;
    NkXrPose levee;
    levee.position = kLeveeDroite;
    const NkXrPose depart[2] = {suivi.visee * levee, suivi.paumeDroite * levee};
    std::printf("pose de depart  bouton vise -> point touche (mm, dans le menu), ecart\n");
    for (int i = 0; i < 3; ++i) {
        const NkVec3f but = menu.Transform(CentreDuBouton(i));
        // Le geste est celui de la pose de visee : meme direction pour les deux rayons.
        const NkVec3f direction = Normalise(but - depart[0].position);
        for (int p = 0; p < 2; ++p) {
            const Touche t = Vise(menu, depart[p].position, direction);
            const NkVec3f c = CentreDuBouton(i);
            const double dx = double(t.point.x - c.x);
            const double dy = double(t.point.y - c.y);
            const double ecart = std::hypot(dx, dy) * 1000.0;
            std::printf("%-14s %-12s -> x %6.1f y %6.1f, %-11s ecart %5.1f mm\n",
                        p == 0 ? "visee (AIM)" : "paume (GRIP)", kEtiquettes[i],
                        double(t.point.x) * 1000.0, double(t.point.y) * 1000.0,
                        t.bouton >= 0 ? kEtiquettes[t.bouton] : "AUCUN", ecart);
        }
    }

    // 3. La taille des boutons en angle, depuis l'oeil.
    const NkVec3f oeil = (suivi.vues[0].position + suivi.vues[1].position) * 0.5f;
    for (int i = 0; i < 3; ++i) {
        const double distance = (menu.Transform(CentreDuBouton(i)) - oeil).Len();
        const double haut = 2.0 * std::atan(kBoutonH / 2.0 / distance) * 180.0 / kPi;
        const double large = 2.0 * std::atan(kBoutonL / 2.0 / distance) * 180.0 / kPi;
        std::printf("bouton %-12s a %.0f mm : %.2f deg de haut, %.2f deg de large ; "
                    "minimum %.2f deg : %s\n",
                    kEtiquettes[i], distance * 1000.0, haut, large,
                    kFacteurDeCible * kAngleEcranDeg,
                    haut >= kFacteurDeCible * kAngleEcranDeg ? "ASSEZ GRANDE" : "TROP PETITE");
    }
    FermeLaSession(session);
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // des fins de ligne LF, meme redirige dans un fichier

    if (argc >= 2 && std::strcmp(argv[1], "tableau") == 0) return Tableau();
    if (argc >= 4 && std::strcmp(argv[1], "capturer") == 0) {
        if (std::strcmp(argv[2], "ouvert") == 0) return Capturer(true, argv[3]);
        if (std::strcmp(argv[2], "range") == 0) return Capturer(false, argv[3]);
    }
    std::fprintf(stderr, "usage : voir l'en-tete de menu.cpp\n");
    return 2;
}
