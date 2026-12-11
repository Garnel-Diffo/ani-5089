// cube.cpp - un seul cube blanc, a deux metres devant la camera, et la liste des causes qui le
// feraient disparaitre.
//
// La scene suit l'enonce, point par point (les numeros sont ceux de l'enonce) :
//   1. un peripherique, puis un renderer qui nomme son sous-systeme : NK_SS_RENDER3D ;
//   2. la camera debout pres de l'entree : position (0 ; 1.70 ; 1.5), cible (0 ; 1.40 ; -2), haut
//      (0 ; 1 ; 0), champ vertical de 70 degres, plan proche 0.05, plan lointain 200 ;
//   3. un soleil, lumiere directionnelle : direction (-0.4 ; -1 ; -0.3), couleur (1 ; 0.95 ; 0.85),
//      intensite 3, et l'ambiance du moteur reglee a 0.6 (SetIBLStrength ; le defaut est 0.3) pour
//      que les faces que le soleil n'atteint pas ne disparaissent pas dans le fond ;
//   4. le cube du systeme de maillages, GetCube() : 1 m d'arete, centre sur l'origine, teinte
//      blanche, place a DEUX METRES de la camera, exactement sur son regard ;
//   6. une capture, cube.png.
// Le cube est tourne (35 degres autour de y, 25 degres autour de x) pour qu'on voie trois faces,
// eclairees differemment : de face, il ne montrerait qu'un carre. La boite englobante (le champ
// aabb de NkDrawCall3D) est renseignee : c'est le plus petit pave droit qui contient le cube
// tourne, en coordonnees du MONDE (celles de la camera et du cube). Sans rotation, elle irait de
// -0.5 a +0.5 autour du centre ; avec la rotation, elle est plus large (voir SoumetLeCube).
//
// USAGE (lancer depuis le dossier de l'executable, a cote de Resources/) :
//   cube capturer <image.png>
//       dessine la scene de l'enonce et ecrit la capture (cube.png).
//   cube provoquer <cause> <image.png>
//       declenche UNE cause de la liste a dessein et mesure ce qu'elle produit. Causes :
//       sans_lumiere | echelle_zero | regard_ailleurs | aabb_absente | aabb_fausse
//       (sans_lumiere retire le soleil seulement : l'ambiance du moteur eclaire encore le cube.)
//   Dans les deux cas, le programme affiche combien de pixels different du fond.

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
#include "NKMath/NkAngle.h"

#include <fcntl.h>
#include <io.h>

#include <cmath>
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
const int kImages = 12;   // quelques images pour que la chaine de rendu soit chaude
const float kLacetDeg = 35.f;     // le cube tourne de 35 degres autour de y ...
const float kTangageDeg = 25.f;   // ... et de 25 degres autour de x, pour montrer trois faces
const float kRadParDeg = 3.14159265f / 180.f;
float gAmbiance = 0.6f;           // ambiance du moteur (SetIBLStrength), option ambiance=

enum class Cause { Aucune, SansLumiere, EchelleZero, RegardAilleurs, AabbAbsente, AabbFausse };

// Le point qui est a `distance` metres de `depart`, dans la direction de `cible`.
NkVec3f DevantLaCamera(const NkVec3f &depart, const NkVec3f &cible, float distance) {
    const NkVec3f d = {cible.x - depart.x, cible.y - depart.y, cible.z - depart.z};
    const float longueur = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    return {depart.x + d.x / longueur * distance, depart.y + d.y / longueur * distance,
            depart.z + d.z / longueur * distance};
}

// ------------------------------------------------------------------------------------------------
// LE CUBE : de la preparation a la soumission (ce sont ces lignes que diagnostic.txt recopie)
// ------------------------------------------------------------------------------------------------

// DEBUT CUBE
void SoumetLeCube(NkRender3D *r3d, NkMeshSystem *meshes, const NkVec3f &centre, float echelle,
                  Cause cause) {
    NkMeshHandle cube = meshes->GetCube();
    NkDrawCall3D dc;
    dc.mesh = cube;
    // Le cube est tourne de 35 degres autour de y et de 25 degres autour de x : vu de face, il ne
    // montrerait qu'un carre. L'ordre est Translate * Rotation * Scale : l'echelle agit la premiere
    // (sur les points du cube), puis la rotation, puis le deplacement au centre.
    dc.transform = NkMat4f::Translate(centre) * NkMat4f::RotationY(NkAngle::FromDeg(kLacetDeg)) *
                   NkMat4f::RotationX(NkAngle::FromDeg(kTangageDeg)) *
                   NkMat4f::Scale({echelle, echelle, echelle});
    dc.tint = {1.f, 1.f, 1.f};
    // La boite englobante, en coordonnees du monde : le plus petit pave droit qui contient le cube
    // tourne. Sa demi-arete sur chaque axe est la demi-arete du cube fois la somme des valeurs
    // absolues de la ligne correspondante de la matrice de rotation.
    const float cy = std::cos(kLacetDeg * kRadParDeg), sy = std::sin(kLacetDeg * kRadParDeg);
    const float cx = std::cos(kTangageDeg * kRadParDeg), sx = std::sin(kTangageDeg * kRadParDeg);
    const float demi = 0.5f * echelle;
    const float hx = demi * (std::fabs(cy) + std::fabs(sy * sx) + std::fabs(sy * cx));
    const float hy = demi * (std::fabs(cx) + std::fabs(sx));
    const float hz = demi * (std::fabs(sy) + std::fabs(cy * sx) + std::fabs(cy * cx));
    if (cause == Cause::AabbFausse) {
        dc.aabb = {{9.f, 0.f, 9.f}, {10.f, 1.f, 10.f}};   // une boite ailleurs que le cube
    } else if (cause != Cause::AabbAbsente) {
        dc.aabb = {{centre.x - hx, centre.y - hy, centre.z - hz},
                   {centre.x + hx, centre.y + hy, centre.z + hz}};
    }
    r3d->Submit(dc);
}
// FIN CUBE

// ------------------------------------------------------------------------------------------------
// LA SCENE
// ------------------------------------------------------------------------------------------------

struct Rendu {
    NkIDevice *device = nullptr;
    NkRenderer *base = nullptr;    // file de commandes et cible hors ecran
    NkRenderer *scene = nullptr;   // le renderer qui dessine le cube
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
    od.name = "Cube";
    r.cible = r.base->CreateOffscreen(od);
    if (r.cible == nullptr) return false;
    NkRendererConfig cfg = NkRendererConfig::ForGame(init.api, kLargeur, kHauteur);
    cfg.subsystems = NK_SS_RENDER3D | NK_SS_OFFSCREEN;   // le dessin de maillages suffit ici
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

void Dessine(Rendu &r, Cause cause) {
    NkRender3D *r3d = r.scene->GetRender3D();
    NkMeshSystem *meshes = r.scene->GetMeshSystem();
    r.scene->FlushGraphRebuilds();
    r3d->ResetFrame();
    if (auto *mc = r.scene->GetMaterialCollection()) mc->Upload();

    const NkVec3f position = {0.f, 1.70f, 1.5f};
    const NkVec3f cible = {0.f, 1.40f, -2.f};
    const NkVec3f centre = DevantLaCamera(position, cible, 2.f);   // deux metres devant la camera

    NkCamera3DData cd;
    cd.position = position;
    cd.target = (cause == Cause::RegardAilleurs) ? NkVec3f{0.f, 1.40f, 5.f} : cible;
    cd.up = {0.f, 1.f, 0.f};
    cd.fovY = 70.f;
    cd.aspect = float32(kLargeur) / float32(kHauteur);
    cd.nearPlane = 0.05f;
    cd.farPlane = 200.f;
    NkSceneContext ctx;
    ctx.camera = NkCamera3D(cd);

    if (cause != Cause::SansLumiere) {
        NkLightDesc soleil;
        soleil.type = NkLightType::NK_DIRECTIONAL;
        soleil.direction = {-0.4f, -1.f, -0.3f};
        soleil.color = {1.f, 0.95f, 0.85f};
        soleil.intensity = 3.f;
        ctx.lights.PushBack(soleil);
    }
    // L'ambiance du moteur (SetIBLStrength, defaut 0.3) : la lumiere que recoivent aussi les faces
    // que le soleil n'atteint pas. Plus forte, elle laisse voir les trois faces du cube.
    r3d->SetIBLStrength(gAmbiance);
    r3d->BeginScene(ctx);
    SoumetLeCube(r3d, meshes, centre, cause == Cause::EchelleZero ? 0.f : 1.f, cause);
    if (auto *graph = r.scene->GetRenderGraph()) graph->Execute(r.base->GetCmd());
}

// Compte les pixels qui different du fond (le fond = le pixel en haut a gauche) et donne la
// luminance moyenne de ceux-la, sur 255.
void Mesure(const std::vector<uint8> &px, long &nb, double &luminance) {
    const uint8 *fond = px.data();
    nb = 0;
    double somme = 0.0;
    for (size_t i = 0; i < size_t(kLargeur) * kHauteur; ++i) {
        const uint8 *p = px.data() + 4 * i;
        const int ecart = std::abs(int(p[0]) - fond[0]) + std::abs(int(p[1]) - fond[1]) +
                          std::abs(int(p[2]) - fond[2]);
        if (ecart > 12) {
            ++nb;
            somme += 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
        }
    }
    luminance = nb > 0 ? somme / double(nb) : 0.0;
}

int Capturer(const char *chemin, Cause cause, const char *nom) {
    Rendu r;
    if (!OuvreLeRendu(r)) {
        std::fprintf(stderr, "rendu DirectX 11 impossible\n");
        return 1;
    }
    std::vector<uint8> pixels(size_t(kLargeur) * kHauteur * 4);
    bool ok = true;
    for (int i = 0; ok && i < kImages; ++i) {
        ok = r.base->BeginFrame();
        if (!ok) break;
        Dessine(r, cause);
        r.base->Present();
        r.base->EndFrame();
        ok = r.cible->ReadbackPixels(pixels.data());
    }
    long nb = 0;
    double lum = 0.0;
    Mesure(pixels, nb, lum);
    NkImage image;
    ok = ok && image.Create(kLargeur, kHauteur, math::NkColor(0, 0, 0, 255), 4);
    for (uint32 y = 0; ok && y < kHauteur; ++y) {
        uint8 *rangee = image.RowPtr(int32(y));
        std::memcpy(rangee, pixels.data() + size_t(y) * kLargeur * 4, kLargeur * 4);
        for (uint32 x = 0; x < kLargeur; ++x) rangee[4 * x + 3] = 255;
    }
    ok = ok && image.SavePNG(chemin);
    const NkVec3f centre = DevantLaCamera({0.f, 1.70f, 1.5f}, {0.f, 1.40f, -2.f}, 2.f);
    std::printf("cause : %s\n", nom);
    std::printf("centre du cube : %.4f ; %.4f ; %.4f (a 2 m de la camera)\n", centre.x, centre.y,
                centre.z);
    std::printf("pixels qui different du fond : %ld sur %u (%.2f %%)\n", nb, kLargeur * kHauteur,
                100.0 * double(nb) / double(kLargeur * kHauteur));
    std::printf("luminance moyenne de ces pixels : %.1f sur 255\n", lum);
    std::printf("capture %s : %s\n", chemin, ok ? "ecrite" : "ECHEC");
    FermeLeRendu(r);
    return ok ? 0 : 1;
}

} // namespace

int main(int argc, char **argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    _setmode(_fileno(stdout), _O_BINARY);   // fins de ligne LF, meme redirige dans un fichier
    // Option facultative, n'importe ou apres le mode : ambiance=<force> (defaut 0.6).
    for (int i = 1; i < argc; ++i) {
        if (std::strncmp(argv[i], "ambiance=", 9) == 0) gAmbiance = float(std::atof(argv[i] + 9));
    }
    if (argc >= 3 && std::strcmp(argv[1], "capturer") == 0)
        return Capturer(argv[2], Cause::Aucune, "aucune (la scene de l'enonce)");
    if (argc >= 4 && std::strcmp(argv[1], "provoquer") == 0) {
        const std::string c = argv[2];
        Cause cause = Cause::Aucune;
        if (c == "sans_lumiere") cause = Cause::SansLumiere;
        else if (c == "echelle_zero") cause = Cause::EchelleZero;
        else if (c == "regard_ailleurs") cause = Cause::RegardAilleurs;
        else if (c == "aabb_absente") cause = Cause::AabbAbsente;
        else if (c == "aabb_fausse") cause = Cause::AabbFausse;
        else {
            std::fprintf(stderr, "cause inconnue : %s\n", c.c_str());
            return 2;
        }
        return Capturer(argv[3], cause, argv[2]);
    }
    std::fprintf(stderr, "usage : cube capturer <image.png> | cube provoquer <cause> <image.png>\n"
                         "causes : sans_lumiere | echelle_zero | regard_ailleurs | aabb_absente | "
                         "aabb_fausse\n");
    return 2;
}
