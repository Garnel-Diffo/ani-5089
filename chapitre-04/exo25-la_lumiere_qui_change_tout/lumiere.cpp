// lumiere.cpp - trois reglages du soleil de la salle, un a la fois, et ce que la salle y gagne ou y
// perd en lisibilite.
//
// LA SALLE : celle des exercices precedents. Interieur de 4 m sur 4, plafond a 2.50 m, murs de
// 0.10 m (face interieure a 2.00 m du centre), la porte et les deux fenetres avancees de 0.1 mm
// (exercice 22), et la table : plateau de 1.20 x 0.80 m, 0.05 m d'epaisseur, dessus a 0.75 m du
// sol, centre en x = 0.60 et z = 0.70, quatre pieds de 0.06 x 0.06 x 0.70 m (exercice 23). Sur la
// table, une boite rouge et une boite haute bleue, pour que les ombres aient des volumes a
// dessiner.
//
// LE SOLEIL DE DEPART : une lumiere directionnelle, direction (-0.4 ; -1 ; -0.3), couleur
// (1 ; 0.95 ; 0.85), intensite 3, castShadow = true. Les ombres ne sont calculees que si le
// renderer allume NK_SS_SHADOW en plus de NK_SS_RENDER3D : c'est le cas plus bas (cfg.subsystems),
// et le programme l'affiche au demarrage. NK_SS_OFFSCREEN sert seulement a rendre dans une image
// relue en memoire, sans fenetre.
//
// QUI PORTE OMBRE : les meubles et les objets (castShadow = true sur leur appel de dessin). Le
// plafond et les murs n'en portent pas : ce soleil tient lieu de l'eclairage de la piece, et une
// salle fermee par un plafond qui porte ombre serait entierement dans l'ombre du plafond (le soleil
// est dehors). C'est ce que donnait ma premiere version : la salle entiere s'assombrissait, au lieu
// de montrer l'ombre de la table.
//
// LES TROIS REGLAGES ESSAYES, chacun seul, les deux autres restant ceux du depart :
//   direction : (-0.95 ; -0.30 ; -0.10), un soleil bas (17 degres au-dessus de l'horizon) qui vient
//               de la droite, au lieu d'un soleil haut (63 degres) ;
//   intensite : 9, trois fois celle du depart ;
//   ombres    : castShadow = false.
//
// USAGE (lancer depuis le dossier de l'executable, a cote de Resources/) :
//   lumiere capturer <dossier>
//       ecrit depart.png, direction.png, intensite.png et ombres.png dans le dossier, dans le meme
//       processus, depuis la meme camera fixe.
//   lumiere comparer <depart.png> <autre.png>
//       compte les points qui changent entre les deux captures, le rectangle qui les contient,
//       leur luminance moyenne avant et apres, et les points satures (une composante a 255).
//   lumiere relever <capture.png>
//       donne la luminance (0 a 255) en neuf points nommes de l'image : sol, murs, plateau. Les
//       coordonnees des points sont celles de la camera fixe de ce programme (kPoints).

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

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace nkentseu;
using namespace nkentseu::renderer;

namespace {

const uint32 kLargeur = 1280;
const uint32 kHauteur = 720;
const int kImagesParCapture = 30;

// Le soleil de depart, et les trois reglages essayes.
const NkVec3f kDirectionDepart = {-0.4f, -1.f, -0.3f};
const NkVec3f kCouleur = {1.f, 0.95f, 0.85f};
const float32 kIntensiteDepart = 3.f;
const bool kOmbresDepart = true;

const NkVec3f kDirectionEssayee = {-0.95f, -0.30f, -0.10f};
const float32 kIntensiteEssayee = 9.f;
const bool kOmbresEssayees = false;

struct Soleil {
    NkVec3f direction = kDirectionDepart;
    float32 intensite = kIntensiteDepart;
    bool castShadow = kOmbresDepart;
};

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
    // Le rendu 3D ET les ombres : sans NK_SS_SHADOW, castShadow ne changerait rien.
    cfg.subsystems = NK_SS_RENDER3D | NK_SS_SHADOW | NK_SS_OFFSCREEN;
    // Des ombres franches. Avec les reglages par defaut du moteur (filtre PCSS, rayon 0.005), la
    // meme ombre se voyait ici granuleuse ou en plusieurs copies decalees, ce qui brouillait sa
    // direction sur les captures : filtre PCF, rayon cinq fois plus petit, carte de 4096 points.
    // (Sans aucun filtre, softShadows = false, le moteur ne dessinait plus d'ombre du tout.)
    cfg.shadow.resolution = 4096;
    cfg.shadow.pcss = false;
    cfg.shadow.softness = 0.001f;
    std::printf("sous-systemes : RENDER3D %s, SHADOW %s\n",
                cfg.Has(NK_SS_RENDER3D) ? "allume" : "eteint",
                cfg.Has(NK_SS_SHADOW) ? "allume" : "eteint");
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

// Un cube mis a l'echelle : centre et taille en metres, boite englobante exacte.
void Boite(NkRender3D *r3d, NkMeshSystem *meshes, const NkVec3f &centre, const NkVec3f &taille,
           const NkVec3f &teinte, bool porteOmbre) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = NkMat4f::Translate(centre) * NkMat4f::Scale(taille);
    const NkVec3f demi = {taille.x * 0.5f, taille.y * 0.5f, taille.z * 0.5f};
    dc.aabb = {{centre.x - demi.x, centre.y - demi.y, centre.z - demi.z},
               {centre.x + demi.x, centre.y + demi.y, centre.z + demi.z}};
    dc.castShadow = porteOmbre;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 0.85f;
    r3d->Submit(dc);
}

void DessineLaSalle(Rendu &r, const Soleil &s) {
    NkRender3D *r3d = r.scene->GetRender3D();
    NkMeshSystem *meshes = r.scene->GetMeshSystem();
    r.scene->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = r.scene->GetMaterialCollection()) mc->Upload();

    // La camera ne bouge pas d'une capture a l'autre.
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

    NkLightDesc soleil;   // LE SOLEIL
    soleil.type = NkLightType::NK_DIRECTIONAL;
    soleil.direction = s.direction;
    soleil.color = kCouleur;
    soleil.intensity = s.intensite;
    soleil.castShadow = s.castShadow;
    ctx.lights.PushBack(soleil);
    r3d->BeginScene(ctx);

    // La coquille de la salle : elle recoit les ombres mais n'en porte pas (voir l'en-tete).
    const NkVec3f mur = {0.72f, 0.70f, 0.66f};
    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({4.2f, 1.f, 4.2f});
    sol.aabb = {{-2.1f, 0.f, -2.1f}, {2.1f, 0.f, 2.1f}};
    sol.castShadow = false;
    sol.tint = {0.55f, 0.52f, 0.48f};
    sol.roughness = 1.f;
    r3d->Submit(sol);
    Boite(r3d, meshes, {0.f, 2.55f, 0.f}, {4.2f, 0.10f, 4.2f}, {0.85f, 0.85f, 0.85f}, false);
    Boite(r3d, meshes, {0.f, 1.25f, -2.05f}, {4.2f, 2.50f, 0.10f}, mur, false);   // fond
    Boite(r3d, meshes, {0.f, 1.25f, 2.05f}, {4.2f, 2.50f, 0.10f}, mur, false);    // entree
    Boite(r3d, meshes, {-2.05f, 1.25f, 0.f}, {0.10f, 2.50f, 4.2f}, mur, false);   // gauche
    Boite(r3d, meshes, {2.05f, 1.25f, 0.f}, {0.10f, 2.50f, 4.2f}, mur, false);    // droit
    // La porte et les fenetres (exercice 22), face avant a 0.1 mm devant le mur.
    Boite(r3d, meshes, {-0.70f, 1.00f, -2.0099f}, {0.90f, 2.00f, 0.02f}, {0.45f, 0.26f, 0.12f},
          false);
    for (float32 z : {-0.90f, 0.90f}) {
        Boite(r3d, meshes, {-2.0099f, 1.40f, z}, {0.02f, 1.00f, 1.20f}, {0.40f, 0.62f, 0.88f},
              false);
    }

    // La table (exercice 23), centree en (0.60 ; 0.70), et ses deux objets : ils portent ombre.
    const float32 tx = 0.60f;
    const float32 tz = 0.70f;
    const NkVec3f bois = {0.55f, 0.35f, 0.20f};
    Boite(r3d, meshes, {tx, 0.725f, tz}, {1.20f, 0.05f, 0.80f}, bois, true);   // plateau
    for (float32 dx : {-0.57f, 0.57f}) {
        for (float32 dz : {-0.37f, 0.37f}) {
            Boite(r3d, meshes, {tx + dx, 0.35f, tz + dz}, {0.06f, 0.70f, 0.06f},
                  {0.35f, 0.22f, 0.12f}, true);                                  // pieds
        }
    }
    Boite(r3d, meshes, {tx - 0.25f, 0.85f, tz + 0.05f}, {0.30f, 0.20f, 0.20f},
          {0.85f, 0.20f, 0.15f}, true);                                          // boite rouge
    Boite(r3d, meshes, {tx + 0.30f, 0.925f, tz - 0.10f}, {0.12f, 0.35f, 0.12f},
          {0.20f, 0.40f, 0.90f}, true);                                          // boite haute
    if (auto *graph = r.scene->GetRenderGraph()) graph->Execute(r.base->GetCmd());
}

bool RendEtRelit(Rendu &r, const Soleil &s, std::vector<uint8> &pixels) {
    pixels.assign(size_t(kLargeur) * kHauteur * 4, 0);
    if (!r.base->BeginFrame()) return false;
    DessineLaSalle(r, s);
    r.base->Present();
    r.base->EndFrame();
    return r.cible->ReadbackPixels(pixels.data());
}

bool Ecrire(const std::string &chemin, const std::vector<uint8> &pixels) {
    NkImage image;
    if (!image.Create(kLargeur, kHauteur, math::NkColor(0, 0, 0, 255), 4)) return false;
    for (uint32 y = 0; y < kHauteur; ++y) {
        uint8 *rangee = image.RowPtr(int32(y));
        std::memcpy(rangee, pixels.data() + size_t(y) * kLargeur * 4, kLargeur * 4);
        for (uint32 x = 0; x < kLargeur; ++x) rangee[4 * x + 3] = 255;
    }
    return image.SavePNG(chemin.c_str());
}

int Capturer(const std::string &dossier) {
    Rendu r;
    if (!OuvreLeRendu(r)) {
        std::fprintf(stderr, "rendu DirectX 11 impossible\n");
        return 1;
    }
    struct Capture {
        const char *nom;
        Soleil soleil;
    };
    Capture captures[4];
    captures[0].nom = "depart.png";
    captures[1].nom = "direction.png";
    captures[1].soleil.direction = kDirectionEssayee;   // la direction seule
    captures[2].nom = "intensite.png";
    captures[2].soleil.intensite = kIntensiteEssayee;   // l'intensite seule
    captures[3].nom = "ombres.png";
    captures[3].soleil.castShadow = kOmbresEssayees;    // les ombres seules
    int echecs = 0;
    std::vector<uint8> pixels;
    for (const Capture &c : captures) {
        // Trente images par capture, la derniere est ecrite : les premieres paient la compilation
        // des nuanceurs, et la carte d'ombre du moteur se remplit sur plusieurs images.
        bool ok = true;
        for (int i = 0; ok && i < kImagesParCapture; ++i) ok = RendEtRelit(r, c.soleil, pixels);
        ok = ok && Ecrire(dossier + "/" + c.nom, pixels);
        std::printf("%-14s direction (%.2f ; %.2f ; %.2f), intensite %.1f, castShadow %s : %s\n",
                    c.nom, double(c.soleil.direction.x), double(c.soleil.direction.y),
                    double(c.soleil.direction.z), double(c.soleil.intensite),
                    c.soleil.castShadow ? "true" : "false", ok ? "ecrite" : "ECHEC");
        echecs += ok ? 0 : 1;
    }
    FermeLeRendu(r);
    return echecs == 0 ? 0 : 1;
}

double Luminance(const uint8 *p) {
    return 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
}

// Les points releves, en coordonnees d'image (x vers la droite, y vers le bas, 1280 x 720).
struct Point {
    const char *nom;
    int x;
    int y;
};
const Point kPoints[] = {
    {"sol devant la table", 330, 600},
    {"sol sous la table", 545, 515},
    {"sol au pied du mur du fond", 900, 398},
    {"bas du mur du fond", 900, 355},
    {"plateau", 660, 500},
    {"plateau a cote de la boite bleue", 664, 418},
    {"mur gauche", 235, 390},
    {"mur gauche a gauche de la table", 420, 345},
    {"mur droit", 1180, 400},
};

int Relever(const char *chemin) {
    NkImage a;
    if (!a.Load(chemin, 4) || a.Width() != int32(kLargeur) || a.Height() != int32(kHauteur)) {
        std::fprintf(stderr, "capture illisible ou pas en 1280 x 720\n");
        return 1;
    }
    std::printf("%s :", chemin);
    for (const Point &p : kPoints) {
        std::printf(" %s (%d, %d) %.0f ;", p.nom, p.x, p.y, Luminance(a.RowPtr(p.y) + 4 * p.x));
    }
    std::printf("\n");
    return 0;
}

int Comparer(const char *cheminA, const char *cheminB) {
    NkImage a;
    NkImage b;
    if (!a.Load(cheminA, 4) || !b.Load(cheminB, 4) || a.Width() != b.Width() ||
        a.Height() != b.Height()) {
        std::fprintf(stderr, "captures illisibles ou de tailles differentes\n");
        return 1;
    }
    long changes = 0, saturesA = 0, saturesB = 0;
    double lumA = 0.0, lumB = 0.0;
    int x0 = a.Width(), y0 = a.Height(), x1 = -1, y1 = -1;
    for (int y = 0; y < a.Height(); ++y) {
        const uint8 *ra = a.RowPtr(y);
        const uint8 *rb = b.RowPtr(y);
        for (int x = 0; x < a.Width(); ++x) {
            const uint8 *pa = ra + 4 * x;
            const uint8 *pb = rb + 4 * x;
            saturesA += (pa[0] == 255 || pa[1] == 255 || pa[2] == 255) ? 1 : 0;
            saturesB += (pb[0] == 255 || pb[1] == 255 || pb[2] == 255) ? 1 : 0;
            bool differe = false;
            for (int k = 0; k < 3; ++k) differe = differe || std::abs(int(pa[k]) - int(pb[k])) > 8;
            if (!differe) continue;
            ++changes;
            lumA += Luminance(pa);
            lumB += Luminance(pb);
            x0 = x < x0 ? x : x0;
            y0 = y < y0 ? y : y0;
            x1 = x > x1 ? x : x1;
            y1 = y > y1 ? y : y1;
        }
    }
    const long total = long(a.Width()) * a.Height();
    std::printf("%s -> %s : %ld points changent de plus de 8 niveaux sur %ld (%.1f %%)",
                cheminA, cheminB, changes, total, 100.0 * double(changes) / double(total));
    if (changes > 0) {
        std::printf(", dans le rectangle (%d, %d)-(%d, %d), luminance moyenne %.0f -> %.0f", x0, y0,
                    x1, y1, lumA / double(changes), lumB / double(changes));
    }
    std::printf(" ; points satures %ld -> %ld\n", saturesA, saturesB);
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // fins de ligne LF, meme redirige dans un fichier
    if (argc >= 3 && std::strcmp(argv[1], "capturer") == 0) return Capturer(argv[2]);
    if (argc >= 4 && std::strcmp(argv[1], "comparer") == 0) return Comparer(argv[2], argv[3]);
    if (argc >= 3 && std::strcmp(argv[1], "relever") == 0) return Relever(argv[2]);
    std::fprintf(stderr, "usage : lumiere capturer <dossier> | comparer <a.png> <b.png> | "
                         "relever <capture.png>\n");
    return 2;
}
