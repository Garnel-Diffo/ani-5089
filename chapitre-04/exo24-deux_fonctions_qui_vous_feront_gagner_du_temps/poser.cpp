// poser.cpp - deux fonctions qui rendent la transformation d'un objet pose au sol ou sur la table,
// et la salle reecrite avec elles.
//
// LES DEUX FONCTIONS : taille = les trois dimensions de l'objet en metres, x et z = la place de son
// centre vue de dessus. Le cube du moteur va de -0.5 a +0.5 sur chaque axe : une fois mis a
// l'echelle, sa face du dessous est a -taille.y / 2 sous son centre. Pour que cette face touche le
// sol (y = 0), le centre doit etre a y = taille.y / 2 ; pour qu'elle touche le dessus de la table
// (y = 0.75), a y = 0.75 + taille.y / 2. La transformation applique d'abord l'echelle au cube, puis
// le deplace : Translate * Scale (la matrice de droite agit la premiere sur les points). Dans
// l'autre ordre, l'echelle s'appliquerait aussi a la translation et deplacerait le centre.
//
// LA SALLE : interieur de 4 m sur 4, plafond a 2.50 m, murs de 0.10 m (face interieure a 2.00 m du
// centre), la porte et les deux fenetres de l'exercice 22 (avancees de 0.1 mm), la table de
// l'exercice 23 (dessus a 0.75 m), une armoire contre le mur du fond et un tabouret. Sur la table :
// une boite rouge, une boite haute bleue et une feuille de papier A4 (21 x 29.7 cm, 5 mm de haut).
//
// Le programme garde les deux versions de la salle : SalleAvant, telle qu'elle etait ecrite avant
// les fonctions (chaque Translate * Scale a la main, chaque centre calcule a la main), et
// SalleApres, reecrite avec PoserAuSol et PoserSurTable. C'est SalleApres qui est dessinee.
//
// USAGE (lancer depuis le dossier de l'executable, a cote de Resources/) :
//   poser verifier
//       etape 4 : essaie chaque fonction sur des objets dont on connait la bonne place, dont des
//       tailles aux trois dimensions differentes, en transformant les huit coins du cube ; montre
//       ce que donnerait l'ordre inverse ; puis compare objet par objet les transformations de
//       SalleAvant et de SalleApres (la reecriture ne doit rien deplacer).
//   poser capturer <image.png>
//       dessine SalleApres et ecrit la capture (poser.png).
//   poser compter <poser.cpp>
//       compte les lignes de SalleAvant, et celles de SalleApres et des deux fonctions, de la meme
//       facon : de la ligne qui ouvre la fonction a son accolade fermante, sans les lignes vides
//       ni les lignes de commentaire seul (le compte se fait entre les reperes DEBUT et FIN).

#define NOMINMAX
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

#include <fcntl.h>
#include <io.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace nkentseu;
using namespace nkentseu::renderer;

const float kHauteurTable = 0.75f;   // le dessus de la table, au-dessus du sol

// ===== DEBUT FONCTIONS =====
// Un objet debout sur le sol : sa face du dessous a y = 0.
NkMat4f PoserAuSol(NkVec3f taille, float x, float z) {
    return NkMat4f::Translate({x, taille.y * 0.5f, z}) * NkMat4f::Scale(taille);
}

// Un objet pose sur la table : sa face du dessous sur le dessus de la table, a y = 0.75.
NkMat4f PoserSurTable(NkVec3f taille, float x, float z) {
    return NkMat4f::Translate({x, kHauteurTable + taille.y * 0.5f, z}) * NkMat4f::Scale(taille);
}
// ===== FIN FONCTIONS =====

namespace {

const uint32 kLargeur = 1280;
const uint32 kHauteur = 720;
const int kImagesParCapture = 30;   // la carte d'ombre du moteur se remplit sur plusieurs images

// La table de l'exercice 23 : centree en x = 0.60 et z = 0.70, pieds de 6 cm dans les coins.
const float kTableX = 0.60f;
const float kTableZ = 0.70f;

const NkVec3f kMur = {0.72f, 0.70f, 0.66f};
const NkVec3f kBois = {0.55f, 0.35f, 0.20f};
const NkVec3f kPied = {0.35f, 0.22f, 0.12f};

// Un objet de la salle : sa transformation, sa couleur, et s'il porte ombre.
struct Objet {
    const char *nom;
    NkMat4f transform;
    NkVec3f teinte;
    bool ombre;
};
using Salle = std::vector<Objet>;

} // namespace

// ===== DEBUT AVANT =====
// La salle COMPLETE avant la reecriture : chaque centre est calcule a la main (la moitie de la
// hauteur, et 0.75 de plus sur la table), puis compose a la main en Translate * Scale.
void SalleAvant(Salle &s) {
    s.push_back({"plafond", NkMat4f::Translate({0.f, 2.55f, 0.f}) *
                                NkMat4f::Scale({4.2f, 0.10f, 4.2f}), {0.85f, 0.85f, 0.85f}, false});
    for (float z : {-0.90f, 0.90f}) {
        s.push_back({"fenetre", NkMat4f::Translate({-2.0099f, 1.40f, z}) *
                                    NkMat4f::Scale({0.02f, 1.00f, 1.20f}), {0.40f, 0.62f, 0.88f},
                     false});
    }
    s.push_back({"plateau", NkMat4f::Translate({kTableX, 0.725f, kTableZ}) *
                                NkMat4f::Scale({1.20f, 0.05f, 0.80f}), kBois, true});
    s.push_back({"mur du fond", NkMat4f::Translate({0.f, 1.25f, -2.05f}) *
                                    NkMat4f::Scale({4.2f, 2.50f, 0.10f}), kMur, false});
    s.push_back({"mur de l'entree", NkMat4f::Translate({0.f, 1.25f, 2.05f}) *
                                        NkMat4f::Scale({4.2f, 2.50f, 0.10f}), kMur, false});
    s.push_back({"mur gauche", NkMat4f::Translate({-2.05f, 1.25f, 0.f}) *
                                   NkMat4f::Scale({0.10f, 2.50f, 4.2f}), kMur, false});
    s.push_back({"mur droit", NkMat4f::Translate({2.05f, 1.25f, 0.f}) *
                                  NkMat4f::Scale({0.10f, 2.50f, 4.2f}), kMur, false});
    s.push_back({"porte", NkMat4f::Translate({-0.70f, 1.00f, -2.0099f}) *
                              NkMat4f::Scale({0.90f, 2.00f, 0.02f}), {0.45f, 0.26f, 0.12f},
                 false});
    for (float dx : {-0.57f, 0.57f}) {
        for (float dz : {-0.37f, 0.37f}) {
            s.push_back({"pied", NkMat4f::Translate({kTableX + dx, 0.35f, kTableZ + dz}) *
                                     NkMat4f::Scale({0.06f, 0.70f, 0.06f}), kPied, true});
        }
    }
    s.push_back({"armoire", NkMat4f::Translate({1.30f, 0.90f, -1.79f}) *
                                NkMat4f::Scale({0.80f, 1.80f, 0.40f}), {0.30f, 0.45f, 0.35f},
                 true});
    s.push_back({"tabouret", NkMat4f::Translate({-0.90f, 0.225f, 1.20f}) *
                                 NkMat4f::Scale({0.35f, 0.45f, 0.35f}), {0.60f, 0.50f, 0.30f},
                 true});
    s.push_back({"boite rouge", NkMat4f::Translate({kTableX - 0.25f, 0.85f, kTableZ + 0.05f}) *
                                    NkMat4f::Scale({0.30f, 0.20f, 0.20f}), {0.85f, 0.20f, 0.15f},
                 true});
    s.push_back({"boite haute", NkMat4f::Translate({kTableX + 0.30f, 0.925f, kTableZ - 0.10f}) *
                                    NkMat4f::Scale({0.12f, 0.35f, 0.12f}), {0.20f, 0.40f, 0.90f},
                 true});
    s.push_back({"feuille A4", NkMat4f::Translate({kTableX + 0.05f, 0.7525f, kTableZ + 0.22f}) *
                                   NkMat4f::Scale({0.21f, 0.005f, 0.297f}), {0.95f, 0.95f, 0.92f},
                 true});
}
// ===== FIN AVANT =====

// ===== DEBUT APRES =====
// La meme salle COMPLETE reecrite : tout ce qui est debout sur le sol passe par PoserAuSol, tout
// ce qui est pose sur la table par PoserSurTable. Le plafond, les fenetres et le plateau, qui ne
// sont ni au sol ni poses sur la table, restent ecrits a la main, comme avant.
void SalleApres(Salle &s) {
    s.push_back({"plafond", NkMat4f::Translate({0.f, 2.55f, 0.f}) *
                                NkMat4f::Scale({4.2f, 0.10f, 4.2f}), {0.85f, 0.85f, 0.85f}, false});
    for (float z : {-0.90f, 0.90f}) {
        s.push_back({"fenetre", NkMat4f::Translate({-2.0099f, 1.40f, z}) *
                                    NkMat4f::Scale({0.02f, 1.00f, 1.20f}), {0.40f, 0.62f, 0.88f},
                     false});
    }
    s.push_back({"plateau", NkMat4f::Translate({kTableX, 0.725f, kTableZ}) *
                                NkMat4f::Scale({1.20f, 0.05f, 0.80f}), kBois, true});
    s.push_back({"mur du fond", PoserAuSol({4.2f, 2.50f, 0.10f}, 0.f, -2.05f), kMur, false});
    s.push_back({"mur de l'entree", PoserAuSol({4.2f, 2.50f, 0.10f}, 0.f, 2.05f), kMur, false});
    s.push_back({"mur gauche", PoserAuSol({0.10f, 2.50f, 4.2f}, -2.05f, 0.f), kMur, false});
    s.push_back({"mur droit", PoserAuSol({0.10f, 2.50f, 4.2f}, 2.05f, 0.f), kMur, false});
    s.push_back({"porte", PoserAuSol({0.90f, 2.00f, 0.02f}, -0.70f, -2.0099f),
                 {0.45f, 0.26f, 0.12f}, false});
    for (float dx : {-0.57f, 0.57f}) {
        for (float dz : {-0.37f, 0.37f}) {
            s.push_back({"pied", PoserAuSol({0.06f, 0.70f, 0.06f}, kTableX + dx, kTableZ + dz),
                         kPied, true});
        }
    }
    s.push_back({"armoire", PoserAuSol({0.80f, 1.80f, 0.40f}, 1.30f, -1.79f),
                 {0.30f, 0.45f, 0.35f}, true});
    s.push_back({"tabouret", PoserAuSol({0.35f, 0.45f, 0.35f}, -0.90f, 1.20f),
                 {0.60f, 0.50f, 0.30f}, true});
    s.push_back({"boite rouge",
                 PoserSurTable({0.30f, 0.20f, 0.20f}, kTableX - 0.25f, kTableZ + 0.05f),
                 {0.85f, 0.20f, 0.15f}, true});
    s.push_back({"boite haute",
                 PoserSurTable({0.12f, 0.35f, 0.12f}, kTableX + 0.30f, kTableZ - 0.10f),
                 {0.20f, 0.40f, 0.90f}, true});
    s.push_back({"feuille A4",
                 PoserSurTable({0.21f, 0.005f, 0.297f}, kTableX + 0.05f, kTableZ + 0.22f),
                 {0.95f, 0.95f, 0.92f}, true});
}
// ===== FIN APRES =====

namespace {

// ------------------------------------------------------------------------------------------------
// VERIFIER (etape 4)
// ------------------------------------------------------------------------------------------------

// Les bornes d'un objet : les huit coins du cube unite (-0.5 a +0.5) passes par sa transformation.
void Bornes(const NkMat4f &m, NkVec3f &bas, NkVec3f &haut) {
    bas = {1e9f, 1e9f, 1e9f};
    haut = {-1e9f, -1e9f, -1e9f};
    for (int i = 0; i < 8; ++i) {
        const NkVec3f coin = {(i & 1) ? 0.5f : -0.5f, (i & 2) ? 0.5f : -0.5f,
                              (i & 4) ? 0.5f : -0.5f};
        const NkVec3f p = m * coin;   // point homogene, w = 1
        bas = {std::fmin(bas.x, p.x), std::fmin(bas.y, p.y), std::fmin(bas.z, p.z)};
        haut = {std::fmax(haut.x, p.x), std::fmax(haut.y, p.y), std::fmax(haut.z, p.z)};
    }
}

// Compare les bornes obtenues a celles attendues ; rend vrai si tout est a 1e-5 m pres.
bool Essai(const char *quoi, const NkMat4f &m, const NkVec3f &basAttendu,
           const NkVec3f &hautAttendu) {
    NkVec3f bas, haut;
    Bornes(m, bas, haut);
    const float ecart = std::fmax(
        std::fmax(std::fmax(std::fabs(bas.x - basAttendu.x), std::fabs(bas.y - basAttendu.y)),
                  std::fmax(std::fabs(bas.z - basAttendu.z), std::fabs(haut.x - hautAttendu.x))),
        std::fmax(std::fabs(haut.y - hautAttendu.y), std::fabs(haut.z - hautAttendu.z)));
    const bool juste = ecart < 1e-5f;
    std::printf("%-58s x %.4f a %.4f, y %.4f a %.4f, z %.4f a %.4f : %s (ecart %.1e m)\n", quoi,
                double(bas.x), double(haut.x), double(bas.y), double(haut.y), double(bas.z),
                double(haut.z), juste ? "juste" : "FAUX", double(ecart));
    return juste;
}

int Verifier() {
    int faux = 0;
    std::printf("PoserAuSol et PoserSurTable sur des objets dont on connait la place :\n");
    // Un pied de la table de l'exercice 23 (calcul.txt) : du sol au dessous du plateau, a 0.70 m.
    faux += Essai("pied 0.06 x 0.70 x 0.06 au sol en (1.17 ; 1.07)",
                  PoserAuSol({0.06f, 0.70f, 0.06f}, 1.17f, 1.07f), {1.14f, 0.f, 1.04f},
                  {1.20f, 0.70f, 1.10f}) ? 0 : 1;
    // Un bloc plat aux trois dimensions differentes : un cube d'un metre ne prouverait rien.
    faux += Essai("bloc plat 0.60 x 0.10 x 0.40 au sol en (1 ; -1)",
                  PoserAuSol({0.60f, 0.10f, 0.40f}, 1.f, -1.f), {0.70f, 0.f, -1.20f},
                  {1.30f, 0.10f, -0.80f}) ? 0 : 1;
    faux += Essai("boite 0.30 x 0.20 x 0.20 sur la table en (0.35 ; 0.75)",
                  PoserSurTable({0.30f, 0.20f, 0.20f}, 0.35f, 0.75f), {0.20f, 0.75f, 0.65f},
                  {0.50f, 0.95f, 0.85f}) ? 0 : 1;
    faux += Essai("feuille A4 0.21 x 0.005 x 0.297 sur la table en (0.65 ; 0.92)",
                  PoserSurTable({0.21f, 0.005f, 0.297f}, 0.65f, 0.92f), {0.545f, 0.75f, 0.7715f},
                  {0.755f, 0.755f, 1.0685f}) ? 0 : 1;

    std::printf("\nLe meme bloc plat dans l'ordre inverse, Scale * Translate (pour comparer) :\n");
    const NkVec3f t = {0.60f, 0.10f, 0.40f};
    Essai("bloc plat, Scale * Translate({1, 0.05, -1})",
          NkMat4f::Scale(t) * NkMat4f::Translate({1.f, t.y * 0.5f, -1.f}), {0.70f, 0.f, -1.20f},
          {1.30f, 0.10f, -0.80f});

    std::printf("\nSalleAvant contre SalleApres, objet par objet :\n");
    Salle avant, apres;
    SalleAvant(avant);
    SalleApres(apres);
    if (avant.size() != apres.size()) {
        std::printf("nombre d'objets different : %zu contre %zu\n", avant.size(), apres.size());
        return 1;
    }
    float pire = 0.f;
    for (size_t i = 0; i < avant.size(); ++i) {
        float ecart = 0.f;
        for (int c = 0; c < 4; ++c) {
            for (int l = 0; l < 4; ++l) {
                const float d = avant[i].transform[c][l] - apres[i].transform[c][l];
                ecart = std::fmax(ecart, std::fabs(d));
            }
        }
        NkVec3f bas, haut;
        Bornes(apres[i].transform, bas, haut);
        std::printf("  %-16s ecart %.1e, dessous a y = %.4f m, dessus a y = %.4f m\n", apres[i].nom,
                    double(ecart), double(bas.y), double(haut.y));
        pire = std::fmax(pire, ecart);
    }
    std::printf("%zu objets, plus grand ecart entre les deux versions : %.1e\n", avant.size(),
                double(pire));
    std::printf("essais faux : %d\n", faux);
    return (faux == 0 && pire < 1e-5f) ? 0 : 1;
}

// ------------------------------------------------------------------------------------------------
// COMPTER
// ------------------------------------------------------------------------------------------------

// Compte les lignes entre "===== DEBUT <nom> =====" et "===== FIN <nom> =====", sans les lignes
// vides ni les lignes qui ne portent qu'un commentaire.
int CompteEntre(const std::vector<std::string> &lignes, const std::string &nom) {
    bool dedans = false;
    int n = 0;
    for (const std::string &l : lignes) {
        if (l.find("===== DEBUT " + nom + " =====") != std::string::npos) {
            dedans = true;
            continue;
        }
        if (l.find("===== FIN " + nom + " =====") != std::string::npos) return n;
        if (!dedans) continue;
        const size_t debut = l.find_first_not_of(" \t\r");
        if (debut == std::string::npos) continue;               // ligne vide
        if (l.compare(debut, 2, "//") == 0) continue;            // commentaire seul
        ++n;
    }
    return -1;   // reperes absents
}

int Compter(const char *chemin) {
    FILE *f = std::fopen(chemin, "rb");
    if (f == nullptr) {
        std::fprintf(stderr, "impossible de lire %s\n", chemin);
        return 1;
    }
    std::vector<std::string> lignes(1);
    for (int c = std::fgetc(f); c != EOF; c = std::fgetc(f)) {
        if (c == '\n') lignes.emplace_back();
        else lignes.back().push_back(char(c));
    }
    std::fclose(f);
    const int avant = CompteEntre(lignes, "AVANT");
    const int apres = CompteEntre(lignes, "APRES");
    const int fonctions = CompteEntre(lignes, "FONCTIONS");
    std::printf("SalleAvant : %d lignes\n", avant);
    std::printf("SalleApres : %d lignes, les deux fonctions : %d lignes, ensemble : %d lignes\n",
                apres, fonctions, apres + fonctions);
    return (avant > 0 && apres > 0 && fonctions > 0) ? 0 : 1;
}

// ------------------------------------------------------------------------------------------------
// CAPTURER
// ------------------------------------------------------------------------------------------------

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;    // file de commandes et cible hors ecran
    NkRenderer *scene = nullptr;   // le renderer de la salle
    NkOffscreenTarget *cible = nullptr;
};

bool OuvreLeRendu(Rendu &r) {
    NkDeviceInitInfo init{};
    init.api = NkGraphicsApi::NK_GFX_API_DX11;
    init.width = kLargeur;
    init.height = kHauteur;
    r.device = NkDeviceFactory::CreateForApi(init.api, init);
    if (r.device == nullptr) return false;
    r.base = NkRenderer::Create(r.device, NkRendererConfig::For2D(init.api, kLargeur, kHauteur));
    if (r.base == nullptr || !r.base->Initialize()) return false;
    NkOffscreenDesc od;
    od.width = kLargeur;
    od.height = kHauteur;
    od.hasDepth = true;
    od.hdr = false;
    od.colorFmt = NkGPUFormat::NK_RGBA8_UNORM;
    od.readable = true;
    od.readback = true;
    od.name = "Salle";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;
    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, kLargeur, kHauteur);
    cfg.subsystems = NK_SS_RENDER3D | NK_SS_SHADOW | NK_SS_OFFSCREEN;
    cfg.shadow.resolution = 4096;   // ombres franches (voir l'exercice 25)
    cfg.shadow.pcss = false;
    cfg.shadow.softness = 0.001f;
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

void Dessine(Rendu &r, const Salle &salle) {
    NkRender3D *r3d = r.scene->GetRender3D();
    NkMeshSystem *meshes = r.scene->GetMeshSystem();
    r.scene->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = r.scene->GetMaterialCollection()) mc->Upload();
    NkCamera3DData cd;
    cd.position = {1.90f, 1.95f, 1.90f};
    cd.target = {-0.50f, 0.15f, -0.60f};
    cd.up = {0.f, 1.f, 0.f};
    cd.fovY = 70.f;
    cd.aspect = float32(kLargeur) / float32(kHauteur);
    cd.nearPlane = 0.05f;
    cd.farPlane = 200.f;
    NkSceneContext ctx;
    ctx.camera = NkCamera3D(cd);
    r3d->SetIBLStrength(0.45f);
    NkLightDesc soleil;
    soleil.type = NkLightType::NK_DIRECTIONAL;
    soleil.direction = {-0.4f, -1.f, -0.3f};
    soleil.color = {1.f, 0.95f, 0.85f};
    soleil.intensity = 3.f;
    soleil.castShadow = true;
    ctx.lights.PushBack(soleil);
    r3d->BeginScene(ctx);

    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({4.2f, 1.f, 4.2f});
    sol.aabb = {{-2.1f, 0.f, -2.1f}, {2.1f, 0.f, 2.1f}};
    sol.castShadow = false;
    sol.tint = {0.55f, 0.52f, 0.48f};
    sol.roughness = 1.f;
    r3d->Submit(sol);
    for (const Objet &o : salle) {
        NkDrawCall3D dc;
        dc.mesh = meshes->GetCube();
        dc.transform = o.transform;
        NkVec3f bas, haut;
        Bornes(o.transform, bas, haut);   // la boite englobante, en coordonnees du monde
        dc.aabb = {bas, haut};
        dc.castShadow = o.ombre;
        dc.tint = o.teinte;
        dc.roughness = 0.85f;
        r3d->Submit(dc);
    }
    if (auto *graph = r.scene->GetRenderGraph()) graph->Execute(r.base->GetCmd());
}

int Capturer(const char *chemin) {
    Rendu r;
    if (!OuvreLeRendu(r)) {
        std::fprintf(stderr, "rendu DirectX 11 impossible\n");
        return 1;
    }
    Salle salle;
    SalleApres(salle);   // la salle reecrite
    std::vector<uint8> pixels(size_t(kLargeur) * kHauteur * 4);
    bool ok = true;
    for (int i = 0; ok && i < kImagesParCapture; ++i) {
        ok = r.base->BeginFrame();
        if (!ok) break;
        Dessine(r, salle);
        r.base->Present();
        r.base->EndFrame();
        ok = r.cible->ReadbackPixels(pixels.data());
    }
    NkImage image;
    ok = ok && image.Create(kLargeur, kHauteur, math::NkColor(0, 0, 0, 255), 4);
    for (uint32 y = 0; ok && y < kHauteur; ++y) {
        uint8 *rangee = image.RowPtr(int32(y));
        std::memcpy(rangee, pixels.data() + size_t(y) * kLargeur * 4, kLargeur * 4);
        for (uint32 x = 0; x < kLargeur; ++x) rangee[4 * x + 3] = 255;
    }
    ok = ok && image.SavePNG(chemin);
    std::printf("capture %s (%zu objets, plus le sol) : %s\n", chemin, salle.size(),
                ok ? "ecrite" : "ECHEC");
    FermeLeRendu(r);
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // fins de ligne LF, meme redirige dans un fichier
    if (argc >= 2 && std::strcmp(argv[1], "verifier") == 0) return Verifier();
    if (argc >= 3 && std::strcmp(argv[1], "capturer") == 0) return Capturer(argv[2]);
    if (argc >= 3 && std::strcmp(argv[1], "compter") == 0) return Compter(argv[2]);
    std::fprintf(stderr, "usage : poser verifier | poser capturer <image.png> | "
                         "poser compter <poser.cpp>\n");
    return 2;
}
