// table.cpp - la table de la salle : un plateau et quatre pieds, avec le calcul de chaque centre.
//
// Les dimensions sont celles de l'enonce :
//   1. la table fait 1.20 m de long, le long de x, et 0.80 m de profondeur, le long de z ; elle est
//      centree en x = 0.60 et z = 0.70 ; l'origine est au centre du sol ;
//   2. le dessus du plateau est a 0.75 m du sol, le plateau a 5 cm d'epaisseur ;
//   3. les quatre pieds ont une section de 6 cm sur 6 cm, un a chaque coin, entierement sous le
//      plateau (ils ne depassent pas) ;
//   4. le cube du moteur a une arete de 1 m et son centre est a l'origine : une echelle S donne une
//      arete S, et le centre reste a l'origine. On calcule donc le y du centre du plateau, puis la
//      hauteur des pieds et le y de leur centre.
//
// LE CALCUL
//   Plateau : la face du dessus est a 0.75 m, le plateau est epais de 0.05 m, son centre est donc
//   a mi-epaisseur sous cette face : y = 0.75 - 0.05 / 2 = 0.725 m. Ce n'est pas 0.75 : 0.75 est
//   la hauteur de la face du dessus, pas celle du centre, et le centre est ce qu'on donne a la
//   transformation.
//   Pieds : un pied va du sol (y = 0) au DESSOUS du plateau (y = 0.75 - 0.05 = 0.70) : il mesure
//   0.70 m, pas 0.75 m. Son centre est a la moitie : y = 0.70 / 2 = 0.35 m.
//   Coins : un pied de 6 cm de section, entierement sous le plateau et dans un coin, a son centre
//   a 3 cm (la moitie de sa section) de chacun des deux bords du coin :
//   x = 0.60 +/- (1.20 / 2 - 0.03) = 0.03 ou 1.17 ; z = 0.70 +/- (0.80 / 2 - 0.03) = 0.33 ou 1.07.
//
// USAGE (lancer depuis le dossier de l'executable, a cote de Resources/) :
//   table capturer <image.png>
//       dessine la table debout sur le sol, ecrit la capture (table.png), et affiche les valeurs
//       calculees ainsi que la verification : chaque piece, ses bornes en x, y, z.

#define NOMINMAX
#include "NKRHI/Core/NkDeviceFactory.h"
#include "NKRHI/Core/NkGraphicsApi.h"
#include "NKRenderer/NkRenderer.h"
#include "NKRenderer/Core/NkCamera.h"
#include "NKRenderer/Core/NkRenderGraph.h"
#include "NKRenderer/Core/NkSceneContext.h"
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
#include <vector>

using namespace nkentseu;
using namespace nkentseu::renderer;

namespace {

const uint32 kLargeur = 1280;
const uint32 kHauteur = 720;
const int kImages = 30;   // la carte d'ombre du moteur se remplit sur plusieurs images

// Les dimensions de l'enonce, en metres.
const float kCentreX = 0.60f;      // la table est centree en x = 0.60 ...
const float kCentreZ = 0.70f;      // ... et z = 0.70
const float kLongueur = 1.20f;     // le long de x
const float kProfondeur = 0.80f;   // le long de z
const float kDessus = 0.75f;       // la face du dessus du plateau, au-dessus du sol
const float kEpaisseur = 0.05f;    // l'epaisseur du plateau
const float kSection = 0.06f;      // la section des pieds : 6 cm sur 6 cm

// Les valeurs calculees (voir LE CALCUL, en tete de fichier).
const float kCentreYPlateau = kDessus - kEpaisseur / 2.f;    // 0.725
const float kHauteurPied = kDessus - kEpaisseur;              // 0.70
const float kCentreYPied = kHauteurPied / 2.f;                // 0.35

struct Piece {
    const char *nom;
    NkVec3f centre;
    NkVec3f taille;
    NkVec3f teinte;
};

// Une piece : un cube mis a l'echelle de sa taille, puis deplace a son centre. Sa boite englobante,
// en coordonnees du monde, va de centre - taille / 2 a centre + taille / 2.
void Soumet(NkRender3D *r3d, NkMeshHandle cube, const Piece &p) {
    NkDrawCall3D dc;
    dc.mesh = cube;
    dc.transform = NkMat4f::Translate(p.centre) * NkMat4f::Scale(p.taille);
    dc.tint = p.teinte;
    dc.roughness = 0.85f;
    dc.aabb = {{p.centre.x - p.taille.x / 2.f, p.centre.y - p.taille.y / 2.f,
                p.centre.z - p.taille.z / 2.f},
               {p.centre.x + p.taille.x / 2.f, p.centre.y + p.taille.y / 2.f,
                p.centre.z + p.taille.z / 2.f}};
    r3d->Submit(dc);
}

// Le plateau, puis les quatre pieds, un a chaque coin.
void LaTable(std::vector<Piece> &t) {
    t.push_back({"plateau", {kCentreX, kCentreYPlateau, kCentreZ},
                 {kLongueur, kEpaisseur, kProfondeur}, {0.55f, 0.35f, 0.20f}});
    const float dx = kLongueur / 2.f - kSection / 2.f;    // 0.57 : le pied est dans le coin
    const float dz = kProfondeur / 2.f - kSection / 2.f;  // 0.37
    const char *noms[4] = {"pied 1 (coin x-, z-)", "pied 2 (coin x+, z-)", "pied 3 (coin x-, z+)",
                           "pied 4 (coin x+, z+)"};
    const float sx[4] = {-1.f, 1.f, -1.f, 1.f};
    const float sz[4] = {-1.f, -1.f, 1.f, 1.f};
    for (int i = 0; i < 4; ++i)
        t.push_back({noms[i], {kCentreX + sx[i] * dx, kCentreYPied, kCentreZ + sz[i] * dz},
                     {kSection, kHauteurPied, kSection}, {0.35f, 0.22f, 0.12f}});
}

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;    // file de commandes et cible hors ecran
    NkRenderer *scene = nullptr;   // le renderer qui dessine la table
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
    od.name = "Table";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;
    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, kLargeur, kHauteur);
    cfg.subsystems = NK_SS_RENDER3D | NK_SS_SHADOW | NK_SS_OFFSCREEN;
    cfg.shadow.resolution = 2048;   // l'ombre au pied de la table montre qu'elle touche le sol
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

void Dessine(Rendu &r, const std::vector<Piece> &table) {
    NkRender3D *r3d = r.scene->GetRender3D();
    NkMeshSystem *meshes = r.scene->GetMeshSystem();
    r.scene->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = r.scene->GetMaterialCollection()) mc->Upload();

    NkCamera3DData cd;
    cd.position = {2.60f, 1.35f, 2.90f};
    cd.target = {kCentreX, 0.40f, kCentreZ};
    cd.up = {0.f, 1.f, 0.f};
    cd.fovY = 60.f;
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

    NkDrawCall3D sol;   // le sol : un plan de 4 m sur 4, a y = 0, autour de la table
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Translate({kCentreX, 0.f, kCentreZ}) * NkMat4f::Scale({4.f, 1.f, 4.f});
    sol.aabb = {{kCentreX - 2.f, 0.f, kCentreZ - 2.f}, {kCentreX + 2.f, 0.f, kCentreZ + 2.f}};
    sol.castShadow = false;
    sol.tint = {0.55f, 0.52f, 0.48f};
    sol.roughness = 1.f;
    r3d->Submit(sol);
    for (const Piece &p : table) Soumet(r3d, meshes->GetCube(), p);
    if (auto *graph = r.scene->GetRenderGraph()) graph->Execute(r.base->GetCmd());
}

// Affiche les valeurs calculees, puis les bornes de chaque piece et la verification : les pieds
// partent du sol, touchent le dessous du plateau, et restent entierement sous lui.
bool Verifie(const std::vector<Piece> &table) {
    std::printf("CALCUL centre du plateau y=%.4f ; hauteur des pieds=%.4f ;"
                " centre des pieds y=%.4f\n", kCentreYPlateau, kHauteurPied, kCentreYPied);
    const Piece &plateau = table[0];
    const float px0 = plateau.centre.x - plateau.taille.x / 2.f;
    const float px1 = plateau.centre.x + plateau.taille.x / 2.f;
    const float pz0 = plateau.centre.z - plateau.taille.z / 2.f;
    const float pz1 = plateau.centre.z + plateau.taille.z / 2.f;
    const float dessous = plateau.centre.y - plateau.taille.y / 2.f;
    const float dessus = plateau.centre.y + plateau.taille.y / 2.f;
    std::printf("plateau : x %.4f a %.4f, y %.4f a %.4f, z %.4f a %.4f\n",
                px0, px1, dessous, dessus, pz0, pz1);
    bool ok = std::fabs(dessus - kDessus) < 1e-5f;
    for (size_t i = 1; i < table.size(); ++i) {
        const Piece &p = table[i];
        const float x0 = p.centre.x - p.taille.x / 2.f, x1 = p.centre.x + p.taille.x / 2.f;
        const float y0 = p.centre.y - p.taille.y / 2.f, y1 = p.centre.y + p.taille.y / 2.f;
        const float z0 = p.centre.z - p.taille.z / 2.f, z1 = p.centre.z + p.taille.z / 2.f;
        const bool sous = x0 >= px0 - 1e-5f && x1 <= px1 + 1e-5f && z0 >= pz0 - 1e-5f &&
                          z1 <= pz1 + 1e-5f;
        const bool coin = (std::fabs(x0 - px0) < 1e-5f || std::fabs(x1 - px1) < 1e-5f) &&
                          (std::fabs(z0 - pz0) < 1e-5f || std::fabs(z1 - pz1) < 1e-5f);
        const bool sol = std::fabs(y0) < 1e-5f && std::fabs(y1 - dessous) < 1e-5f;
        std::printf("%s : x %.4f a %.4f, y %.4f a %.4f, z %.4f a %.4f : sous le plateau %s, "
                    "dans le coin %s, du sol au dessous du plateau %s\n",
                    p.nom, x0, x1, y0, y1, z0, z1, sous ? "oui" : "NON", coin ? "oui" : "NON",
                    sol ? "oui" : "NON");
        ok = ok && sous && coin && sol;
    }
    std::printf("verification : %s\n", ok ? "tout est en place" : "ECHEC");
    return ok;
}

int Capturer(const char *chemin) {
    std::vector<Piece> table;
    LaTable(table);
    bool ok = Verifie(table);
    Rendu r;
    if (!OuvreLeRendu(r)) {
        std::fprintf(stderr, "rendu DirectX 11 impossible\n");
        return 1;
    }
    std::vector<uint8> pixels(size_t(kLargeur) * kHauteur * 4);
    for (int i = 0; ok && i < kImages; ++i) {
        ok = r.base->BeginFrame();
        if (!ok) break;
        Dessine(r, table);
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
    std::printf("capture %s : %s\n", chemin, ok ? "ecrite" : "ECHEC");
    FermeLeRendu(r);
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // fins de ligne LF, meme redirige dans un fichier
    if (argc >= 3 && std::strcmp(argv[1], "capturer") == 0) return Capturer(argv[2]);
    std::fprintf(stderr, "usage : table capturer <image.png>\n");
    return 2;
}
