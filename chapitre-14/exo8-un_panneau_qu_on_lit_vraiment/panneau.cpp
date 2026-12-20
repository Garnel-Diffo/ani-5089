// panneau.cpp - un panneau de texte qu'on lit vraiment, aux trois distances de la zone confortable.
//
// La lisibilite est une affaire d'angle. Un casque comme le Quest 2 affiche environ 21 pixels par
// degre ; une lettre est lisible a partir de 20 pixels de haut, soit un degre. A une distance D,
// un degre mesure D / 57 : c'est la hauteur de lettre minimale, calculee ici, jamais posee en dur.
//
// Le programme pose un panneau ancre au MONDE (il ne bouge pas, c'est la tete qui s'eloigne), dont
// les lettres ont la hauteur calculee pour 75 cm, puis capture ce que voit l'oeil GAUCHE a 75 cm,
// 1,5 m et 3 m, en gardant la meme hauteur de lettre en millimetres.
//
// La scene est rendue par NKRenderer en DirectX 11, sans fenetre. La tete est celle du simulateur
// du module NKXR, a pose fixe. La capture est faite a la densite d'un Quest 2 (21 pixels par degre
// au centre) et non a celle de la vue recommandee du simulateur (640 x 720, soit 9 pixels par
// degre, mesure au lancement) : a 9 pixels par degre, une lettre de 13 mm ne ferait que 9 pixels
// de haut a 75 cm : sous le seuil de 10 pixels, donc illisible a la distance pour laquelle il est
// fait.
//
// Usage :
//   panneau tableau [--conception MM]
//       sans moteur : pour chaque distance, la hauteur minimale d'une lettre, l'angle et les pixels
//       de la lettre choisie (hauteur calculee pour la distance de conception, 750 mm par defaut).
//   panneau capturer DISTANCE_MM image.png [--conception MM]
//       capture l'oeil gauche a DISTANCE_MM d'un panneau dont la lettre vaut conception / 57.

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

// ================================================================================================
// LES REGLES DU COURS
// ================================================================================================

const double kPixelsParDegre = 21.0;       // Quest 2 : 2080 pixels sur 97 degres
const double kSeuilLisible = 20.0;         // pixels de haut pour une lettre lisible
const double kSeuilPenible = 10.0;         // en dessous : illisible
const double kDiviseur = 57.0;             // un degre mesure distance / 57
const size_t kCaracteresMax = 100;         // un panneau de casque ne se lit pas au dela
const double kPi = 3.14159265358979323846;

// Le texte du panneau : 75 caracteres, en capitales sans accent (la police n'en a pas).
// La version d'origine faisait 265 caracteres ; ce qui a ete retire est decrit dans reponse.txt :
//   "BIENVENUE DANS LA SALLE VR 51. POUR VOUS DEPLACER, FAITES LE GESTE APPRIS : PAS DE MANETTE.
//    EN CAS DE MALAISE, ENLEVEZ LE CASQUE. LES TROIS ESSAIS SONT ENREGISTRES ET LE JOURNAL EST
//    ECRIT A LA FIN. MERCI DE NE PAS TOUCHER AU PUPITRE, NI AUX CABLES, NI AUX CAPTEURS."
const char *kTexte = "EN CAS DE MALAISE, ENLEVEZ LE CASQUE. POUR AVANCER, FAITES LE GESTE APPRIS.";
const int kColonnes = 20;                  // caracteres par ligne

// La hauteur de lettre qu'il faut a une distance : la regle du cours. Distance en mm, lettre en mm.
double HauteurDeLettreMm(double distanceMm) {
    return distanceMm / kDiviseur;
}

// L'angle sous lequel on voit une lettre, en degres (petits angles : hauteur / distance).
double AngleEnDegres(double hauteurMm, double distanceMm) {
    return hauteurMm / distanceMm * 180.0 / kPi;
}

const char *Verdict(double pixels) {
    if (pixels >= kSeuilLisible) return "LISIBLE";
    if (pixels >= kSeuilPenible) return "PENIBLE";
    return "ILLISIBLE";
}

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
    {'=', "00000000001111100000111110000000000"}, {'%', "11001110100001000100010001011010011"},
};

const char *PointsDe(char c) {
    const char majuscule = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 32) : c;
    for (const Glyphe &g : kPolice) {
        if (g.code == majuscule) return g.points;
    }
    return nullptr;   // l'espace, et tout ce que la police ne connait pas : rien a dessiner
}

// ================================================================================================
// LE PANNEAU : mise en page en lignes de kColonnes caracteres, puis un maillage du texte.
// ================================================================================================

std::vector<std::string> MetEnLignes(const std::string &texte, int colonnes) {
    std::vector<std::string> lignes;
    std::string courante;
    size_t i = 0;
    while (i < texte.size()) {
        size_t fin = texte.find(' ', i);
        if (fin == std::string::npos) fin = texte.size();
        const std::string mot = texte.substr(i, fin - i);
        i = fin + 1;
        if (mot.empty()) continue;
        if (!courante.empty() && courante.size() + 1 + mot.size() > static_cast<size_t>(colonnes)) {
            lignes.push_back(courante);
            courante.clear();
        }
        courante += (courante.empty() ? "" : " ") + mot;
    }
    if (!courante.empty()) lignes.push_back(courante);
    return lignes;
}

struct Panneau {
    std::vector<std::string> lignes;
    double cellule = 0.0;   // metres : une lettre fait 7 cellules de haut
    double largeur = 0.0;   // metres, planche comprise
    double hauteur = 0.0;
    NkMeshHandle texte;     // le texte : UN maillage, repere du panneau (centre a l'origine)
};

const int kMarge = 3;    // cellules autour du texte
const int kPas = 6;      // cellules par caractere (5 + 1 d'espace)
const int kInterligne = 9;   // cellules par ligne (7 + 2)

bool CreeLePanneau(NkMeshSystem *meshes, double lettreMm, Panneau &p) {
    p.lignes = MetEnLignes(kTexte, kColonnes);
    p.cellule = lettreMm / 7.0 / 1000.0;
    size_t plusLongue = 0;
    for (const std::string &l : p.lignes) plusLongue = std::max(plusLongue, l.size());
    const int cellulesL = static_cast<int>(plusLongue) * kPas - 1 + 2 * kMarge;
    const int cellulesH = static_cast<int>(p.lignes.size()) * kInterligne - 2 + 2 * kMarge;
    p.largeur = cellulesL * p.cellule;
    p.hauteur = cellulesH * p.cellule;

    std::vector<NkVertex3D> sommets;
    std::vector<uint32> indices;
    const float c = static_cast<float>(p.cellule);
    float xmin = 1e9f, ymin = 1e9f, xmax = -1e9f, ymax = -1e9f;
    for (size_t r = 0; r < p.lignes.size(); ++r) {
        for (size_t k = 0; k < p.lignes[r].size(); ++k) {
            const char *points = PointsDe(p.lignes[r][k]);
            if (points == nullptr) continue;
            for (int cellule = 0; cellule < 35; ++cellule) {
                if (points[cellule] != '1') continue;
                const int col = static_cast<int>(k) * kPas + cellule % 5 + kMarge;
                const int rang = static_cast<int>(r) * kInterligne + cellule / 5 + kMarge;
                const float demiL = static_cast<float>(cellulesL) / 2.0f;
                const float demiH = static_cast<float>(cellulesH) / 2.0f;
                const float x0 = (static_cast<float>(col) - demiL) * c;
                const float y1 = (demiH - static_cast<float>(rang)) * c;
                const float xs[4] = {x0, x0 + c, x0 + c, x0};
                const float ys[4] = {y1 - c, y1 - c, y1, y1};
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
                // Deux triangles dans chaque sens : le texte se lit quel que soit le sens de face.
                const uint32 modele[12] = {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2};
                for (uint32 m : modele) indices.push_back(base + m);
            }
        }
    }
    NkMeshDesc md = NkMeshDesc::Simple(renderer::NkVertexLayout::Default3D(), sommets.data(),
                                       static_cast<uint32>(sommets.size()), indices.data(),
                                       static_cast<uint32>(indices.size()));
    md.bounds = {{xmin, ymin, 0.0f}, {xmax, ymax, 0.0f}};
    md.debugName = NkString("texte");
    p.texte = meshes->Create(md);
    return p.texte.IsValid();
}

// ================================================================================================
// LA SESSION : le simulateur du module NKXR, pose fixe, a la distance voulue du panneau.
// ================================================================================================

const double kHauteurDesYeux = 1.50;   // metres ; le panneau est a la meme hauteur, face a la tete

NkXrSession *OuvreLaSession(double distanceMm) {
    NkXrSessionDesc desc;
    desc.backend = NkXrBackendType::NK_XR_BACKEND_SIMULATOR;
    desc.window = nullptr;
    desc.ipdMeters = 0.063f;
    desc.simulator.poseFixed = true;   // la meme tete a chaque execution : captures comparables
    desc.simulator.yawDegrees = 0.0f;
    desc.simulator.pitchDegrees = 0.0f;
    // Le panneau est en (0, 1.5, 0), tourne vers +z ; la tete regarde vers -z, a distance de lui.
    // Le panneau est ancre au monde : on ne le deplace pas, on deplace la tete.
    desc.simulator.position = math::NkVec3f(0.0f, static_cast<float>(kHauteurDesYeux),
                                            static_cast<float>(distanceMm / 1000.0));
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
    od.name = "OeilGauche";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;

    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, largeur, hauteur);
    cfg.Disable(NK_SS_RENDER2D);
    cfg.Disable(NK_SS_TEXT);
    cfg.Disable(NK_SS_OVERLAY);
    cfg.Enable(NK_SS_OFFSCREEN);
    cfg.postProcess.ssao = false;   // pas de taches d'occultation ambiante sur le texte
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
           const NkVec3f &teinte) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = NkMat4f::Translate(centre) * NkMat4f::Scale(taille);
    const float32 m = std::max(taille.x, std::max(taille.y, taille.z));
    dc.aabb = {{centre.x - m, centre.y - m, centre.z - m},
               {centre.x + m, centre.y + m, centre.z + m}};
    dc.castShadow = false;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 1.f;
    r3d->Submit(dc);
}

// La scene vue depuis l'oeil : un sol, un mur au fond, et le panneau accroche au mur (ancre au
// monde : sa position ne depend pas de la tete). Le texte est un maillage pose devant la planche.
void DessineLaScene(NkRenderer *renderer, NkICommandBuffer *cmd, const NkXrView &oeil,
                    const Panneau &p) {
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
    cd.nearPlane = 0.05f;
    cd.farPlane = 100.f;

    NkSceneContext sctx;
    sctx.camera = NkCamera3D(cd);
    sctx.time = 0.f;
    r3d->SetIBLStrength(0.30f);
    NkLightDesc lumiere;   // de face : la face du panneau est une face +z
    lumiere.type = NkLightType::NK_DIRECTIONAL;
    lumiere.direction = {0.0f, -0.25f, -1.f};
    lumiere.color = {1.f, 1.f, 1.f};
    lumiere.intensity = 2.2f;
    lumiere.castShadow = false;
    sctx.lights.PushBack(lumiere);

    r3d->BeginScene(sctx);
    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({14.f, 1.f, 14.f});
    sol.aabb = {{-7.f, 0.f, -7.f}, {7.f, 0.f, 7.f}};
    sol.castShadow = false;
    sol.tint = {0.30f, 0.29f, 0.27f};
    sol.metallic = 0.f;
    sol.roughness = 1.f;
    r3d->Submit(sol);
    Boite(r3d, meshes, {0.f, 1.5f, -0.30f}, {9.f, 3.f, 0.2f}, {0.40f, 0.39f, 0.36f});   // le mur

    // La planche du panneau : face avant dans le plan z = 0 ; le texte 2 mm devant.
    const float e = 0.01f;
    Boite(r3d, meshes, {0.f, static_cast<float>(kHauteurDesYeux), -e / 2.f},
          {static_cast<float>(p.largeur), static_cast<float>(p.hauteur), e}, {0.01f, 0.02f, 0.07f});
    NkDrawCall3D texte;
    texte.mesh = p.texte;
    texte.transform = NkMat4f::Translate(NkVec3f(0.f, static_cast<float>(kHauteurDesYeux), 0.002f));
    const float32 m = static_cast<float32>(std::max(p.largeur, p.hauteur));
    texte.aabb = {{-m, static_cast<float>(kHauteurDesYeux) - m, -m},
                  {m, static_cast<float>(kHauteurDesYeux) + m, m}};
    texte.castShadow = false;
    texte.tint = {1.0f, 1.0f, 1.0f};
    texte.metallic = 0.f;
    texte.roughness = 1.f;
    r3d->Submit(texte);

    if (auto *graph = renderer->GetRenderGraph()) {
        graph->Execute(cmd);
    }
}

bool RendUnOeil(Rendu &r, const NkXrView &oeil, const Panneau &p, uint8 *pixels) {
    if (!r.base->BeginFrame()) return false;
    DessineLaScene(r.scene, r.base->GetCmd(), oeil, p);
    r.base->Present();
    r.base->EndFrame();
    return pixels == nullptr || r.cible->ReadbackPixels(pixels);
}

// ================================================================================================
// LA CAPTURE : un bandeau de chiffres au-dessus de l'oeil gauche.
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

int Capturer(double distanceMm, double conceptionMm, const char *chemin) {
    NkXrSession *session = OuvreLaSession(distanceMm);
    if (session == nullptr) {
        std::fprintf(stderr, "[Appli] aucune session\n");
        return 1;
    }
    // L'image est rendue a 21 pixels par degre au centre : largeur = 21 * 57,3 * (tan D - tan G).
    NkXrFrameState etat;
    NkXrView vues[NK_XR_EYE_COUNT];
    const NkXrSpace sol(NkXrSpaceType::NK_XR_SPACE_STAGE);
    bool vu = false;
    for (int t = 0; t < 4 && !vu; ++t) {
        if (!session->WaitFrame(etat) || !session->BeginFrame()) break;
        vu = etat.shouldRender && session->LocateViews(sol, etat.predictedDisplayTime, vues);
        NkXrFrameEndInfo fin;
        fin.displayTime = etat.predictedDisplayTime;
        fin.projection = nullptr;
        session->EndFrame(fin);
    }
    if (!vu) {
        std::fprintf(stderr, "[Appli] aucune vue\n");
        return 1;
    }
    const NkXrView &gauche = vues[0];
    const double largeurTan = std::tan(gauche.fov.angleRight) - std::tan(gauche.fov.angleLeft);
    const double hauteurTan = std::tan(gauche.fov.angleUp) - std::tan(gauche.fov.angleDown);
    const double pixelsParTangente = kPixelsParDegre * 180.0 / kPi;
    const uint32 largeur = static_cast<uint32>(std::lround(pixelsParTangente * largeurTan));
    const uint32 hauteur = static_cast<uint32>(std::lround(pixelsParTangente * hauteurTan));
    // La densite reelle au centre de l'image rendue, en pixels par degre.
    const double densite = static_cast<double>(largeur) / largeurTan * kPi / 180.0;
    // Pour comparaison : la vue recommandee par le simulateur, avec sa densite au centre.
    const NkXrSystemInfo info = session->GetSystemInfo();
    const double recommandee = static_cast<double>(info.views[0].recommendedWidth) / largeurTan *
                               kPi / 180.0;
    std::printf("vue recommandee du simulateur : %ux%u, %.2f px/deg au centre\n",
                info.views[0].recommendedWidth, info.views[0].recommendedHeight, recommandee);

    Rendu rendu;
    if (!OuvreLeRendu(rendu, largeur, hauteur)) {
        std::fprintf(stderr, "[Appli] aucun rendu disponible\n");
        return 1;
    }
    const double lettreMm = HauteurDeLettreMm(conceptionMm);
    Panneau panneau;
    if (!CreeLePanneau(rendu.scene->GetMeshSystem(), lettreMm, panneau)) {
        std::fprintf(stderr, "[Appli] le moteur refuse le maillage du texte\n");
        return 1;
    }
    std::string texte = kTexte;
    if (texte.size() > kCaracteresMax) {
        std::fprintf(stderr, "[Appli] panneau de %zu caracteres, au plus %zu\n", texte.size(),
                     kCaracteresMax);
        return 1;
    }

    std::vector<uint8> pixels(static_cast<size_t>(largeur) * hauteur * 4);
    const bool rendue = RendUnOeil(rendu, gauche, panneau, pixels.data());
    bool ecrite = false;
    if (rendue) {
        const double angle = AngleEnDegres(lettreMm, distanceMm);
        const double pixelsLettre = densite * angle;
        char a[200];
        char b[200];
        char c[200];
        std::snprintf(a, sizeof(a),
                      "PANNEAU A %.0f MM : LETTRE DE %.1f MM, CALCULEE POUR %.0f MM (DIST. / 57)",
                      distanceMm, lettreMm, conceptionMm);
        std::snprintf(b, sizeof(b),
                      "ANGLE %.2f DEG, DENSITE %.1f PX PAR DEG : LETTRE DE %.1f PX, %s", angle,
                      densite, pixelsLettre, Verdict(pixelsLettre));
        std::snprintf(c, sizeof(c),
                      "OEIL GAUCHE, %zu CARACTERES, %d LIGNES, PANNEAU ANCRE AU MONDE, LETTRE "
                      "MINIMALE A CETTE DISTANCE %.1f MM", texte.size(),
                      static_cast<int>(panneau.lignes.size()), HauteurDeLettreMm(distanceMm));
        ecrite = Ecrire(chemin, rendu, pixels.data(), a, b, c);
        std::printf("distance %.0f mm, lettre %.2f mm, angle %.3f deg, densite %.2f px/deg, "
                    "lettre %.2f px (%s), image %ux%u\n", distanceMm, lettreMm, angle, densite,
                    pixelsLettre, Verdict(pixelsLettre), largeur, hauteur);
    }
    std::fprintf(stderr, "[Appli] capture %s : %s\n", chemin, ecrite ? "ecrite" : "ECHEC");

    session->RequestExit();
    NkXrEvent evenement;
    while (session->PollEvent(evenement)) {
    }
    session->End();
    FermeLeRendu(rendu);
    NkXrSession::Destroy(session);
    return ecrite ? 0 : 1;
}

// ================================================================================================
// TABLEAU : sans moteur, la regle appliquee a plusieurs distances.
// ================================================================================================

int Tableau(double conceptionMm) {
    const double lettreMm = HauteurDeLettreMm(conceptionMm);
    std::printf("densite %.0f px/deg, lisible a partir de %.0f px, penible a partir de %.0f px\n",
                kPixelsParDegre, kSeuilLisible, kSeuilPenible);
    std::printf("lettre choisie : %.2f mm (= %.0f / %.0f), texte de %zu caracteres, au plus %zu\n",
                lettreMm, conceptionMm, kDiviseur, std::string(kTexte).size(), kCaracteresMax);
    std::printf("%9s %12s %9s %8s %-10s\n", "distance", "lettre mini", "angle", "pixels",
                "verdict");
    const double distances[] = {300.0, 500.0, 750.0, 1000.0, 1500.0, 2000.0, 3000.0};
    for (double d : distances) {
        const double angle = AngleEnDegres(lettreMm, d);
        const double pixels = kPixelsParDegre * angle;
        std::printf("%7.0f mm %9.2f mm %6.3f deg %8.1f %-10s\n", d, HauteurDeLettreMm(d), angle,
                    pixels, Verdict(pixels));
    }
    // Les distances ou la lettre choisie passe sous chaque seuil : pixels = densite * angle.
    const double parPixel = lettreMm * 180.0 / kPi * kPixelsParDegre;
    std::printf("LISIBLE jusqu'a %.0f mm, PENIBLE jusqu'a %.0f mm, ILLISIBLE au dela\n",
                parPixel / kSeuilLisible, parPixel / kSeuilPenible);
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::setvbuf(stderr, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // des fins de ligne LF, meme redirige dans un fichier

    double conception = 750.0;
    for (int i = 2; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--conception") == 0) conception = std::atof(argv[i + 1]);
    }
    if (argc >= 2 && std::strcmp(argv[1], "tableau") == 0) return Tableau(conception);
    if (argc >= 4 && std::strcmp(argv[1], "capturer") == 0) {
        return Capturer(std::atof(argv[2]), conception, argv[3]);
    }
    std::fprintf(stderr, "usage : voir l'en-tete de panneau.cpp\n");
    return 2;
}
