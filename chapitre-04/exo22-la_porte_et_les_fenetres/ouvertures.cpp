// ouvertures.cpp - la porte et les deux fenetres posees a plat sur les murs, et leur clignotement.
//
// LA SALLE : un interieur de 4 m sur 4, un plafond a 2.50 m, des murs de 0.10 m d'epaisseur.
// L'origine est au centre du sol, x vers la droite, y vers le haut, z vers l'entree. Le mur du
// fond est du cote des z negatifs, le mur gauche du cote des x negatifs.
//
// OU EST LA FACE INTERIEURE D'UN MUR : l'interieur fait 4 m, donc la face interieure du mur du
// fond est a z = -4 / 2 = -2.00. Le mur a 0.10 m d'epaisseur : son centre est a
// z = -2.00 - 0.10 / 2 = -2.05, et il va de z = -2.10 a z = -2.00. Meme calcul pour le mur gauche :
// centre en x = -2.05, face interieure en x = -2.00 (constantes kFaceFond et kFaceGauche).
//
// LES OUVERTURES : chaque ouverture est un cube mis a l'echelle, de 2 cm d'epaisseur (0.02 m),
// d'une autre couleur que le mur. Sa face avant (celle qui regarde la salle) est a
// face interieure + decalage, son centre a face interieure + decalage - 0.01.
//   - la porte : 0.90 m de large, 2.00 m de haut, posee au sol (centre a y = 1.00), dans le mur
//     du fond, centre en x = -0.70 ;
//   - les deux fenetres : 1.20 m de large, 1.00 m de haut, dans le mur gauche, centrees en
//     z = -0.90 et z = +0.90, leur centre a 1.40 m du sol. Sur un mur de cote, la largeur se
//     compte le long de z : le cube d'une fenetre est donc mis a l'echelle (0.02, 1.00, 1.20).
// Avec un decalage nul (etape 5), la face avant de chaque panneau est EXACTEMENT dans le plan de la
// face interieure de son mur. Le decalage retenu (etape 6) est kDecalage, justifie dans
// clignotement.txt par les comptes de la commande balayer.
//
// LE RENDU : NKRenderer en DirectX 11, sans fenetre, dans une cible hors ecran de 1280 x 720 relue
// en memoire. Seul le sous-systeme de rendu 3D est allume (pas d'ombres, pas de post-traitement) :
// la couleur d'un point d'un panneau ne depend alors que du panneau, ce qui permet de compter les
// points ou le mur passe devant. La camera a le champ, le plan proche et le plan lointain de la
// salle des exercices precedents (70 degres, 0.05 m, 200 m) : la precision de la profondeur, donc
// le clignotement, en depend.
//
// USAGE (lancer depuis le dossier de l'executable, a cote de Resources/) :
//   ouvertures capturer <image.png> [--decalage METRES] [--vue N]
//       rend la salle (vue 0 par defaut, celle de ouvertures.png) et ecrit la capture.
//   ouvertures balayer
//       pour cinq vues et douze decalages, compte les points des panneaux ou le mur passe devant.
//       Pour une vue et un decalage, trois rendus : A = la salle entiere ; B = la salle sans le
//       mur du fond ni le mur gauche, ou chaque panneau est remplace par sa seule face avant (un
//       panneau de 0.1 mm d'epaisseur a la meme place : sans les murs, les tranches de 2 cm se
//       verraient et seraient comptees a tort) ; C = B sans les panneaux. Les points de la face
//       avant sont ceux ou B differe de C (rognes d'un point sur leur bord, ou l'anticrenelage
//       melange les couleurs). Un point est "perdu" quand A y differe de B : c'est le mur qui
//       s'y est dessine a la place du panneau. Une ligne par vue et par decalage sur la sortie.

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

// La salle.
const float32 kInterieur = 4.00f;                  // interieur de 4 m sur 4
const float32 kPlafond = 2.50f;                    // hauteur sous plafond
const float32 kEpaisseurMur = 0.10f;
const float32 kFaceFond = -kInterieur * 0.5f;      // face interieure du mur du fond : z = -2.00
const float32 kFaceGauche = -kInterieur * 0.5f;    // face interieure du mur gauche : x = -2.00

// Les ouvertures.
const float32 kEpaisseurPanneau = 0.02f;           // 2 cm
const float32 kPorteLargeur = 0.90f;
const float32 kPorteHauteur = 2.00f;
const float32 kPorteX = -0.70f;                    // centre de la porte, dans le mur du fond
const float32 kFenetreLargeur = 1.20f;             // le long de z : les fenetres sont sur un cote
const float32 kFenetreHauteur = 1.00f;
const float32 kFenetreCentreY = 1.40f;             // hauteur du centre des fenetres
const float32 kFenetreZ[2] = {-0.90f, 0.90f};

// Le decalage retenu vers l'interieur de la salle (etape 6), en metres. Voir clignotement.txt.
const float32 kDecalage = 0.0001f;

const NkVec3f kTeinteMur = {0.72f, 0.70f, 0.66f};
const NkVec3f kTeintePorte = {0.45f, 0.26f, 0.12f};
const NkVec3f kTeinteFenetre = {0.40f, 0.62f, 0.88f};

// Les points de vue. La vue 0 est celle de ouvertures.png ; les quatre autres servent au balayage :
// la porte de face a 3.9 m, chaque mur vu en rasant, et le coin oppose (les points les plus loin).
struct Vue {
    const char *nom;
    NkVec3f position;
    NkVec3f cible;
};
const Vue kVues[5] = {
    {"capture (coin avant droit)", {1.55f, 1.60f, 1.75f}, {-1.00f, 1.15f, -1.10f}},
    {"porte de face a 3.9 m", {-0.70f, 1.60f, 1.90f}, {-0.70f, 1.00f, -2.00f}},
    {"mur du fond en rasant", {1.85f, 1.10f, -1.55f}, {-2.00f, 1.00f, -1.95f}},
    {"mur gauche en rasant", {-1.55f, 1.40f, 1.85f}, {-1.98f, 1.40f, -2.00f}},
    {"coin oppose sous le plafond", {1.90f, 2.40f, 1.90f}, {-1.60f, 0.60f, -1.60f}},
};

// Ce qu'on dessine : la salle entiere, ou sans ses deux murs porteurs, avec ou sans panneaux.
struct Contenu {
    bool mursPorteurs = true;   // le mur du fond et le mur gauche
    bool panneaux = true;       // la porte et les deux fenetres
    bool facesSeules = false;   // panneaux de 0.1 mm : la face avant seule (reference)
    float32 decalage = kDecalage;
};

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;    // file de commandes et cible hors ecran
    NkRenderer *scene = nullptr;   // le renderer de la salle : rendu 3D seul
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
    cfg.subsystems = NK_SS_RENDER3D | NK_SS_OFFSCREEN;   // rendu 3D seul, vers la cible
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
           const NkVec3f &teinte) {
    NkDrawCall3D dc;
    dc.mesh = meshes->GetCube();
    dc.transform = NkMat4f::Translate(centre) * NkMat4f::Scale(taille);
    const NkVec3f demi = {taille.x * 0.5f, taille.y * 0.5f, taille.z * 0.5f};
    dc.aabb = {{centre.x - demi.x, centre.y - demi.y, centre.z - demi.z},
               {centre.x + demi.x, centre.y + demi.y, centre.z + demi.z}};
    dc.castShadow = false;
    dc.tint = teinte;
    dc.metallic = 0.f;
    dc.roughness = 0.85f;
    r3d->Submit(dc);
}

void DessineLaSalle(Rendu &r, const Vue &vue, const Contenu &c) {
    NkRender3D *r3d = r.scene->GetRender3D();
    NkMeshSystem *meshes = r.scene->GetMeshSystem();
    r.scene->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = r.scene->GetMaterialCollection()) mc->Upload();

    NkCamera3DData cd;
    cd.position = vue.position;
    cd.target = vue.cible;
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
    soleil.castShadow = false;
    ctx.lights.PushBack(soleil);
    r3d->BeginScene(ctx);

    const float32 demi = kInterieur * 0.5f;                        // 2.00
    const float32 centreMur = demi + kEpaisseurMur * 0.5f;         // 2.05
    const float32 exterieur = kInterieur + 2.f * kEpaisseurMur;    // 4.20
    NkDrawCall3D sol;
    sol.mesh = meshes->GetPlane();
    sol.transform = NkMat4f::Scale({exterieur, 1.f, exterieur});
    const float32 bord = exterieur * 0.5f;
    sol.aabb = {{-bord, 0.f, -bord}, {bord, 0.f, bord}};
    sol.castShadow = false;
    sol.tint = {0.55f, 0.52f, 0.48f};
    sol.roughness = 1.f;
    r3d->Submit(sol);
    Boite(r3d, meshes, {0.f, kPlafond + 0.05f, 0.f}, {exterieur, 0.10f, exterieur},
          {0.85f, 0.85f, 0.85f});
    const float32 hMur = kPlafond * 0.5f;
    const NkVec3f murEnX = {exterieur, kPlafond, kEpaisseurMur};    // murs du fond et de l'entree
    const NkVec3f murEnZ = {kEpaisseurMur, kPlafond, exterieur};    // murs gauche et droit
    if (c.mursPorteurs) {
        Boite(r3d, meshes, {0.f, hMur, -centreMur}, murEnX, kTeinteMur);    // mur du fond
        Boite(r3d, meshes, {-centreMur, hMur, 0.f}, murEnZ, kTeinteMur);    // mur gauche
    }
    Boite(r3d, meshes, {0.f, hMur, centreMur}, murEnX, kTeinteMur);         // mur de l'entree
    Boite(r3d, meshes, {centreMur, hMur, 0.f}, murEnZ, kTeinteMur);         // mur droit

    if (c.panneaux) {
        // Le centre d'un panneau est a mi-epaisseur DERRIERE sa face avant.
        const float32 ep = c.facesSeules ? 0.0001f : kEpaisseurPanneau;
        const float32 demiPanneau = ep * 0.5f;
        // La porte : face avant en z = kFaceFond + decalage, debout sur le sol.
        Boite(r3d, meshes, {kPorteX, kPorteHauteur * 0.5f, kFaceFond + c.decalage - demiPanneau},
              {kPorteLargeur, kPorteHauteur, ep}, kTeintePorte);
        // Les fenetres : face avant en x = kFaceGauche + decalage, largeur le long de z.
        for (float32 z : kFenetreZ) {
            Boite(r3d, meshes, {kFaceGauche + c.decalage - demiPanneau, kFenetreCentreY, z},
                  {ep, kFenetreHauteur, kFenetreLargeur}, kTeinteFenetre);
        }
    }
    if (auto *graph = r.scene->GetRenderGraph()) graph->Execute(r.base->GetCmd());
}

// Rend une image et la relit (RGBA, de haut en bas).
bool RendEtRelit(Rendu &r, const Vue &vue, const Contenu &c, std::vector<uint8> &pixels) {
    pixels.assign(size_t(kLargeur) * kHauteur * 4, 0);
    if (!r.base->BeginFrame()) return false;
    DessineLaSalle(r, vue, c);
    r.base->Present();
    r.base->EndFrame();
    return r.cible->ReadbackPixels(pixels.data());
}

bool Ecrire(const char *chemin, const std::vector<uint8> &pixels) {
    NkImage image;
    if (!image.Create(kLargeur, kHauteur, math::NkColor(0, 0, 0, 255), 4)) return false;
    for (uint32 y = 0; y < kHauteur; ++y) {
        uint8 *rangee = image.RowPtr(int32(y));
        std::memcpy(rangee, pixels.data() + size_t(y) * kLargeur * 4, kLargeur * 4);
        for (uint32 x = 0; x < kLargeur; ++x) rangee[4 * x + 3] = 255;
    }
    return image.SavePNG(chemin);
}

bool Differe(const std::vector<uint8> &a, const std::vector<uint8> &b, size_t i) {
    for (int k = 0; k < 3; ++k) {
        if (std::abs(int(a[4 * i + k]) - int(b[4 * i + k])) > 2) return true;
    }
    return false;
}

int Capturer(const char *chemin, float32 decalage, int vue) {
    Rendu r;
    if (!OuvreLeRendu(r)) {
        std::fprintf(stderr, "rendu DirectX 11 impossible\n");
        return 1;
    }
    Contenu c;
    c.decalage = decalage;
    std::vector<uint8> pixels;
    // Deux images de chauffe : la premiere paie la compilation des nuanceurs.
    bool ok = RendEtRelit(r, kVues[vue], c, pixels) && RendEtRelit(r, kVues[vue], c, pixels) &&
              RendEtRelit(r, kVues[vue], c, pixels) && Ecrire(chemin, pixels);
    std::printf("capture %s : vue %d (%s), decalage %.5f m : %s\n", chemin, vue, kVues[vue].nom,
                double(decalage), ok ? "ecrite" : "ECHEC");
    FermeLeRendu(r);
    return ok ? 0 : 1;
}

int Balayer() {
    Rendu r;
    if (!OuvreLeRendu(r)) {
        std::fprintf(stderr, "rendu DirectX 11 impossible\n");
        return 1;
    }
    // Serre entre 0.03 et 0.1 mm, la ou le defaut disparait.
    const float32 decalages[] = {0.f,     0.00001f, 0.00003f, 0.00004f, 0.00005f, 0.00006f,
                                 0.00008f, 0.0001f, 0.0003f,  0.001f,   0.003f,   0.01f};
    std::vector<uint8> a, b, c, tmp;
    Contenu chauffe;
    RendEtRelit(r, kVues[0], chauffe, tmp);
    RendEtRelit(r, kVues[0], chauffe, tmp);
    for (int v = 0; v < 5; ++v) {
        for (float32 d : decalages) {
            Contenu entier;
            entier.decalage = d;
            Contenu sansMurs = entier;
            sansMurs.mursPorteurs = false;
            sansMurs.facesSeules = true;
            Contenu vide = sansMurs;
            vide.panneaux = false;
            if (!RendEtRelit(r, kVues[v], entier, a) || !RendEtRelit(r, kVues[v], sansMurs, b) ||
                !RendEtRelit(r, kVues[v], vide, c)) {
                std::fprintf(stderr, "rendu rate\n");
                FermeLeRendu(r);
                return 1;
            }
            // Points des panneaux : B differe de C, et les quatre voisins aussi (bord rogne).
            long porte = 0, fenetres = 0, portePerdus = 0, fenetresPerdus = 0;
            for (uint32 y = 1; y + 1 < kHauteur; ++y) {
                for (uint32 x = 1; x + 1 < kLargeur; ++x) {
                    const size_t i = size_t(y) * kLargeur + x;
                    if (!Differe(b, c, i) || !Differe(b, c, i - 1) || !Differe(b, c, i + 1) ||
                        !Differe(b, c, i - kLargeur) || !Differe(b, c, i + kLargeur)) {
                        continue;
                    }
                    // La porte est brune (rouge > bleu), les fenetres bleues (bleu > rouge).
                    const bool estPorte = b[4 * i] > b[4 * i + 2];
                    const bool perdu = Differe(a, b, i);
                    if (estPorte) {
                        ++porte;
                        portePerdus += perdu ? 1 : 0;
                    } else {
                        ++fenetres;
                        fenetresPerdus += perdu ? 1 : 0;
                    }
                }
            }
            std::printf("vue %d (%s), decalage %.5f m : porte %ld perdus sur %ld, "
                        "fenetres %ld perdus sur %ld\n",
                        v, kVues[v].nom, double(d), portePerdus, porte, fenetresPerdus, fenetres);
        }
    }
    FermeLeRendu(r);
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // fins de ligne LF, meme redirige dans un fichier
    if (argc >= 3 && std::strcmp(argv[1], "capturer") == 0) {
        float32 decalage = kDecalage;
        int vue = 0;
        for (int i = 3; i + 1 < argc; ++i) {
            if (std::strcmp(argv[i], "--decalage") == 0) decalage = float32(std::atof(argv[++i]));
            else if (std::strcmp(argv[i], "--vue") == 0) vue = std::atoi(argv[++i]);
        }
        if (vue < 0 || vue > 4) return 2;
        return Capturer(argv[2], decalage, vue);
    }
    if (argc >= 2 && std::strcmp(argv[1], "balayer") == 0) return Balayer();
    std::fprintf(stderr, "usage : ouvertures capturer <image.png> [--decalage M] [--vue N]\n"
                         "        ouvertures balayer\n");
    return 2;
}
